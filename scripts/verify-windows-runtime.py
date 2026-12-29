#!/usr/bin/env python3
# GS-232B Open Control - rotator controller GUI.
# Copyright (C) 2026 BG5GEB <bg5geb@misakanet.team>
#
# SPDX-License-Identifier: GPL-3.0-only
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, version 3 of the License.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

"""检查 Windows x64/ARM64 发布文件及 Qt 5/6 TLS 运行库，拒绝不完整发布包。"""

import argparse
import os
import pathlib
import re
import struct
import subprocess
import sys


OPENSSL_RUNTIME_DLLS = ("libssl-1_1-x64.dll", "libcrypto-1_1-x64.dll")
QT6_TLS_PLUGIN = pathlib.Path("tls") / "qschannelbackend.dll"
PE_MACHINES = {
    "x64": 0x8664,
    "arm64": 0xAA64,
}


def read_pe_machine(path: pathlib.Path) -> int:
    """读取 PE 文件的 COFF Machine 字段。"""
    data = path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        raise ValueError(f"不是有效的 Windows PE：{path}")

    pe_offset = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_offset + 24 > len(data) or data[pe_offset:pe_offset + 4] != b"PE\x00\x00":
        raise ValueError(f"不是有效的 Windows PE：{path}")

    return struct.unpack_from("<H", data, pe_offset + 4)[0]


def inspect_pe_imports(path: pathlib.Path, arch: str = "x64") -> set[str]:
    """直接解析 PE32+ 头与导入表，避免依赖外部 objdump 并支持 x64/ARM64。"""
    expected_machine = PE_MACHINES.get(arch)
    if expected_machine is None:
        raise ValueError(f"不支持的 Windows 架构：{arch}")

    data = path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        raise ValueError(f"不是有效的 Windows PE：{path}")

    pe_offset = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_offset + 24 > len(data) or data[pe_offset:pe_offset + 4] != b"PE\x00\x00":
        raise ValueError(f"不是有效的 Windows PE：{path}")

    coff_offset = pe_offset + 4
    machine, num_sections, _, _, _, opt_header_size, _ = struct.unpack_from(
        "<HHIIIHH", data, coff_offset
    )
    if machine != expected_machine:
        raise ValueError(f"不是 Windows {arch} PE（machine=0x{machine:04X}）：{path}")

    opt_offset = coff_offset + 20
    sec_offset = opt_offset + opt_header_size
    if opt_header_size < 128 or sec_offset + num_sections * 40 > len(data):
        raise ValueError(f"PE 可选头或节表不完整：{path}")

    magic = struct.unpack_from("<H", data, opt_offset)[0]
    if magic != 0x20B:
        raise ValueError(f"不是 64 位 PE32+：{path}")

    num_rva_and_sizes = struct.unpack_from("<I", data, opt_offset + 108)[0]
    if num_rva_and_sizes <= 1:
        return set()

    import_rva, _ = struct.unpack_from("<II", data, opt_offset + 120)
    if import_rva == 0:
        return set()

    sections: list[tuple[int, int, int, int]] = []
    for index in range(num_sections):
        entry_offset = sec_offset + index * 40
        virtual_size, virtual_addr, raw_size, raw_ptr = struct.unpack_from(
            "<IIII", data, entry_offset + 8
        )
        sections.append((virtual_size, virtual_addr, raw_size, raw_ptr))

    def rva_to_offset(rva: int) -> int:
        for virtual_size, virtual_addr, raw_size, raw_ptr in sections:
            span = max(virtual_size, raw_size)
            if virtual_addr <= rva < virtual_addr + span:
                offset = rva - virtual_addr + raw_ptr
                if offset < raw_ptr + raw_size and offset < len(data):
                    return offset
        raise ValueError(f"PE 导入表 RVA 无效：{path}")

    imports: set[str] = set()
    desc_offset = rva_to_offset(import_rva)
    while True:
        if desc_offset + 20 > len(data):
            raise ValueError(f"PE 导入描述符截断：{path}")
        fields = struct.unpack_from("<IIIII", data, desc_offset)
        if not any(fields):
            break
        name_rva = fields[3]
        if name_rva != 0:
            name_offset = rva_to_offset(name_rva)
            end = data.find(b"\x00", name_offset)
            if end < 0:
                raise ValueError(f"PE 导入 DLL 名称缺少终止符：{path}")
            imports.add(data[name_offset:end].decode("ascii").lower())
        desc_offset += 20
    return imports


def inspect_imports(path: pathlib.Path, arch: str = "x64") -> set[str]:
    """读取 PE 导入表；无法读取或目标架构错误时拒绝继续打包。"""
    if os.name == "nt" or arch != "x64":
        return inspect_pe_imports(path, arch=arch)
    result = subprocess.run(
        ["objdump", "-p", str(path)], capture_output=True, text=True,
        env={**os.environ, "LC_ALL": "C"}, check=True,
    )
    if "file format pei-x86-64" not in result.stdout:
        raise ValueError(f"不是 Windows x64 PE：{path}")
    return {name.lower() for name in re.findall(r"DLL Name:\s*(\S+)", result.stdout)}


def verify(path: pathlib.Path, arch: str = "x64", qt_major: int = 5) -> None:
    """检查一个模块的运行库；Qt 和应用本体必须显式依赖共享 MSVC 运行库。"""
    imports = inspect_imports(path, arch=arch)
    forbidden = sorted(name for name in imports | {path.name.lower()} if (
        name.startswith("msvcr")
        or name.startswith(("libstdc++", "libgcc", "libwinpthread"))
        or (name.startswith("msvcp") and not name.startswith("msvcp140"))
        or re.fullmatch(r"(?:msvcp|vcruntime)\d+.*d\.dll", name)
        or name == "ucrtbased.dll"
    ))
    if forbidden:
        raise ValueError(f"{path}：混入不兼容或 Debug 运行库：{', '.join(forbidden)}")
    # NOTE: 中性系统辅助 DLL 可以没有 CRT 导入；应用和 Qt 必须使用动态 MSVC CRT。
    qt_prefix = f"qt{qt_major}"
    if path.suffix.lower() == ".exe" or path.name.lower().startswith(qt_prefix) or path.name.lower() == "qwindows.dll":
        if not any(name.startswith(("vcruntime140", "msvcp140")) for name in imports):
            raise ValueError(f"{path}：未发现动态 MSVC 运行库")
        if not any(name == "ucrtbase.dll" or name.startswith("api-ms-win-crt-") for name in imports):
            raise ValueError(f"{path}：未发现动态 UCRT")
    print(f"MSVC/UCRT {arch}：{path}")


def verify_directory(path: pathlib.Path, arch: str = "x64", qt_major: int = 5) -> None:
    """递归检查发布目录，并确保 Qt Network 的 TLS 运行库随包提供。"""
    files = sorted(file for file in path.rglob("*")
                   if file.is_file() and file.suffix.lower() in (".exe", ".dll"))
    if not files:
        raise ValueError(f"未找到 Windows 发布文件：{path}")
    for file in files:
        verify(file, arch=arch, qt_major=qt_major)
    if qt_major == 5 and (path / "Qt5Network.dll").is_file():
        missing = [name for name in OPENSSL_RUNTIME_DLLS if not (path / name).is_file()]
        if missing:
            raise ValueError(
                f"{path}：Qt5Network.dll 需要随包提供 OpenSSL 运行库：{', '.join(missing)}"
            )
    elif qt_major == 6 and (path / "Qt6Network.dll").is_file():
        if not (path / QT6_TLS_PLUGIN).is_file():
            raise ValueError(
                f"{path}：Qt6Network.dll 需要随包提供 Schannel TLS 插件：{QT6_TLS_PLUGIN}"
            )


def main() -> int:
    """检查文件或递归检查目录内的所有 EXE/DLL，任一失败返回非零状态。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--arch", choices=("x64", "arm64"), default="x64")
    parser.add_argument("--qt-major", type=int, choices=(5, 6), default=5)
    parser.add_argument("paths", nargs="+", type=pathlib.Path)
    args = parser.parse_args()
    try:
        for path in args.paths:
            if path.is_dir():
                verify_directory(path, arch=args.arch, qt_major=args.qt_major)
            else:
                verify(path, arch=args.arch, qt_major=args.qt_major)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        print(f"运行库检查失败：{error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
