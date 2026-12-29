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

"""在原生 Windows MSVC 环境中部署、校验并打包发布目录（支持 Qt 5 x64 与 Qt 6 ARM64）。"""

import argparse
import hashlib
import importlib.util
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
import zipfile


OPENSSL_VERSION = "1.1.1w"
OPENSSL_URL = "https://wiki.overbyte.eu/arch/openssl-1.1.1w-win64.zip"
OPENSSL_SHA256 = "89f22bcffe61279300c69a8b03a3c7ef9f5da179acb64f1b95e870217da0098c"
OPENSSL_MEMBERS = ("libssl-1_1-x64.dll", "libcrypto-1_1-x64.dll", "LICENSE")
REQUIRED_CRT_DLLS_BY_ARCH = {
    "x64": ("msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll"),
    "arm64": ("msvcp140.dll", "vcruntime140.dll"),
}


def load_runtime_verifier(project_dir: pathlib.Path):
    spec = importlib.util.spec_from_file_location(
        "verify_windows_runtime",
        project_dir / "scripts" / "verify-windows-runtime.py",
    )
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def find_executable(build_dir: pathlib.Path) -> pathlib.Path:
    for candidate in (
        build_dir / "gs_232b_open_gui.exe",
        build_dir / "Release" / "gs_232b_open_gui.exe",
    ):
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(f"未找到编译产物 gs_232b_open_gui.exe：{build_dir}")


def _crt_version_key(folder: pathlib.Path) -> tuple[tuple[int, ...], int]:
    # 目录示例：.../VC/Redist/MSVC/14.44.35207/arm64/Microsoft.VC143.CRT
    toolset_match = re.search(r"VC(\d+)\.CRT$", folder.name, re.IGNORECASE)
    toolset = int(toolset_match.group(1)) if toolset_match else 0
    version_parts = tuple(
        int(part) for part in folder.parent.parent.name.split(".") if part.isdigit()
    )
    return (version_parts, toolset)


def find_msvc_redist_dir(arch: str, explicit_dir: pathlib.Path | None) -> pathlib.Path:
    if explicit_dir is not None:
        return explicit_dir.resolve()

    candidates: list[pathlib.Path] = []
    vc_tools_redist = os.environ.get("VCToolsRedistDir")
    if vc_tools_redist:
        root = pathlib.Path(vc_tools_redist)
        candidates.extend(
            path for path in root.glob(f"{arch}/Microsoft.VC14*.CRT") if path.is_dir()
        )

    if not candidates:
        for base_env in ("ProgramFiles", "ProgramFiles(x86)"):
            base = os.environ.get(base_env)
            if not base:
                continue
            vs_root = pathlib.Path(base) / "Microsoft Visual Studio"
            if vs_root.is_dir():
                candidates.extend(
                    path
                    for path in vs_root.glob(f"*/*/VC/Redist/MSVC/*/{arch}/Microsoft.VC14*.CRT")
                    if path.is_dir()
                )

    required_dlls = REQUIRED_CRT_DLLS_BY_ARCH[arch]
    valid = [
        folder
        for folder in candidates
        if all((folder / dll).is_file() for dll in required_dlls)
    ]
    if not valid:
        raise FileNotFoundError(
            f"未找到 MSVC {arch} CRT 可再分发目录（需包含 {', '.join(required_dlls)}）。"
        )
    return max(valid, key=_crt_version_key).resolve()


def prepare_openssl(openssl_dir: pathlib.Path | None, cache_dir: pathlib.Path) -> pathlib.Path:
    if openssl_dir is not None:
        resolved = openssl_dir.resolve()
        missing = [name for name in OPENSSL_MEMBERS if not (resolved / name).is_file()]
        if missing:
            raise FileNotFoundError(f"OpenSSL 目录缺少文件：{', '.join(missing)}（{resolved}）")
        return resolved

    downloads_dir = cache_dir / "downloads"
    extract_dir = cache_dir / f"openssl-{OPENSSL_VERSION}"
    downloads_dir.mkdir(parents=True, exist_ok=True)
    archive = downloads_dir / f"openssl-{OPENSSL_VERSION}-win64.zip"

    if not archive.is_file():
        part = archive.with_suffix(".zip.part")
        last_error: Exception | None = None
        for attempt in range(1, 4):
            try:
                request = urllib.request.Request(
                    OPENSSL_URL,
                    headers={"User-Agent": "gs-232b-open-gui-ci"},
                )
                with urllib.request.urlopen(request, timeout=30) as response:
                    part.write_bytes(response.read())
                part.replace(archive)
                last_error = None
                break
            except (urllib.error.URLError, TimeoutError, OSError) as error:
                last_error = error
                if part.exists():
                    part.unlink()
                if attempt < 3:
                    time.sleep(2 * attempt)
        if last_error is not None:
            raise last_error

    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != OPENSSL_SHA256:
        raise ValueError(
            f"OpenSSL 归档 SHA-256 不匹配：期望 {OPENSSL_SHA256}，实际 {digest}"
        )

    if not all((extract_dir / member).is_file() for member in OPENSSL_MEMBERS):
        extract_dir.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(archive) as source:
            missing = [member for member in OPENSSL_MEMBERS if member not in source.namelist()]
            if missing:
                raise ValueError(f"OpenSSL 归档缺少：{', '.join(missing)}")
            for member in OPENSSL_MEMBERS:
                (extract_dir / member).write_bytes(source.read(member))

    return extract_dir.resolve()


def find_windeployqt(qt_prefix: pathlib.Path, qt_major: int) -> pathlib.Path:
    names = ["windeployqt6.exe", "windeployqt.exe"] if qt_major == 6 else ["windeployqt.exe"]
    for name in names:
        candidate = qt_prefix / "bin" / name
        if candidate.is_file():
            return candidate
    raise FileNotFoundError(f"Qt 目录缺少 windeployqt：{qt_prefix / 'bin'}")


def run_verify(project_dir: pathlib.Path, target: pathlib.Path, arch: str, qt_major: int) -> None:
    verify_script = project_dir / "scripts" / "verify-windows-runtime.py"
    subprocess.run(
        [sys.executable, str(verify_script), "--arch", arch, "--qt-major", str(qt_major), str(target)],
        check=True,
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qt-prefix", required=True, type=pathlib.Path)
    parser.add_argument("--build-dir", required=True, type=pathlib.Path)
    parser.add_argument("--output-dir", required=True, type=pathlib.Path)
    parser.add_argument("--package-name", required=True)
    parser.add_argument("--arch", required=True, choices=("x64", "arm64"))
    parser.add_argument("--qt-major", required=True, type=int, choices=(5, 6))
    parser.add_argument("--openssl-dir", type=pathlib.Path)
    parser.add_argument("--cache-dir", type=pathlib.Path)
    parser.add_argument("--msvc-redist-dir", type=pathlib.Path)
    args = parser.parse_args()

    project_dir = pathlib.Path(__file__).resolve().parents[1]
    qt_prefix = args.qt_prefix.resolve()
    build_dir = args.build_dir.resolve()
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    cache_dir = (args.cache_dir or (output_dir / ".package-cache")).resolve()

    exe_path = find_executable(build_dir)
    run_verify(project_dir, exe_path, args.arch, args.qt_major)

    redist_dir = find_msvc_redist_dir(args.arch, args.msvc_redist_dir)
    openssl_dir = prepare_openssl(args.openssl_dir, cache_dir) if args.qt_major == 5 else None
    windeployqt = find_windeployqt(qt_prefix, args.qt_major)

    staging_dir = pathlib.Path(tempfile.mkdtemp(prefix=".windows-package.", dir=output_dir))
    try:
        package_dir = staging_dir / args.package_name
        package_dir.mkdir(parents=True, exist_ok=True)
        packaged_exe = package_dir / "gs_232b_open_gui.exe"
        shutil.copy2(exe_path, packaged_exe)

        # NOTE: 仅部署所选 MSVC 的 Release 可再分发 CRT，且仅保留与目标架构一致的 PE；
        # NOTE: VS ARM64 可再分发目录可能包含 ARM64EC/x64 辅助 DLL（如 vcruntime140_1.dll）。
        runtime_verifier = load_runtime_verifier(project_dir)
        expected_machine = runtime_verifier.PE_MACHINES[args.arch]
        skipped_crt_dlls: set[str] = set()
        for dll in sorted(redist_dir.glob("*.dll")):
            if re.fullmatch(r"(?:msvcp|vcruntime|concrt|vccorlib)\d+.*d\.dll", dll.name, re.IGNORECASE):
                continue
            machine = runtime_verifier.read_pe_machine(dll)
            if machine != expected_machine:
                print(
                    f"跳过非 {args.arch} 的 CRT 辅助 DLL（machine=0x{machine:04X}）：{dll.name}"
                )
                skipped_crt_dlls.add(dll.name.lower())
                continue
            shutil.copy2(dll, package_dir / dll.name)

        if openssl_dir is not None:
            for dll in ("libssl-1_1-x64.dll", "libcrypto-1_1-x64.dll"):
                shutil.copy2(openssl_dir / dll, package_dir / dll)

        deploy_env = os.environ.copy()
        deploy_env["PATH"] = f"{qt_prefix / 'bin'}{os.pathsep}{deploy_env.get('PATH', '')}"
        subprocess.run(
            [
                str(windeployqt),
                "--release",
                "--no-compiler-runtime",
                "--no-opengl-sw",
                "--no-system-d3d-compiler",
                "--no-translations",
                "--dir",
                str(package_dir),
                str(packaged_exe),
            ],
            env=deploy_env,
            check=True,
        )

        # NOTE: Qt 6 在 Windows 上使用系统 Schannel TLS 插件，无需分发 OpenSSL DLL。
        if args.qt_major == 6:
            schannel_dst = package_dir / "tls" / "qschannelbackend.dll"
            if not schannel_dst.is_file():
                schannel_src = qt_prefix / "plugins" / "tls" / "qschannelbackend.dll"
                if not schannel_src.is_file():
                    raise FileNotFoundError(f"Qt 6 缺少 Schannel TLS 插件：{schannel_src}")
                schannel_dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(schannel_src, schannel_dst)
            openssl_plugin = package_dir / "tls" / "qopensslbackend.dll"
            if openssl_plugin.is_file():
                openssl_plugin.unlink()

        required_qt_files = [
            f"Qt{args.qt_major}Core.dll",
            f"Qt{args.qt_major}Gui.dll",
            f"Qt{args.qt_major}Widgets.dll",
            f"Qt{args.qt_major}Network.dll",
            f"Qt{args.qt_major}Pdf.dll",
            f"Qt{args.qt_major}SerialPort.dll",
            f"Qt{args.qt_major}WebSockets.dll",
            str(pathlib.Path("platforms") / "qwindows.dll"),
        ]
        missing_qt = [rel for rel in required_qt_files if not (package_dir / rel).is_file()]
        if missing_qt:
            raise FileNotFoundError(f"windeployqt 缺少必需的 Qt 运行库：{', '.join(missing_qt)}")

        (package_dir / "qt.conf").write_text(
            "[Paths]\nPrefix=.\nPlugins=.\nTranslations=translations\n",
            encoding="utf-8",
            newline="\n",
        )

        translations_dir = package_dir / "translations"
        translations_dir.mkdir(exist_ok=True)
        qt_translation = qt_prefix / "translations" / "qtbase_zh_CN.qm"
        if not qt_translation.is_file():
            qt_translation = qt_prefix / "translations" / "qt_zh_CN.qm"
        if not qt_translation.is_file():
            raise FileNotFoundError(f"Qt 缺少简体中文翻译文件：{qt_prefix / 'translations'}")
        shutil.copy2(qt_translation, translations_dir / qt_translation.name)

        shutil.copy2(project_dir / "LICENSE", package_dir / "LICENSE")
        build_licenses = build_dir / "licenses"
        dst_licenses = package_dir / "licenses"
        if build_licenses.is_dir():
            shutil.copytree(build_licenses, dst_licenses)
        else:
            dst_licenses.mkdir(exist_ok=True)
        if openssl_dir is not None:
            shutil.copy2(openssl_dir / "LICENSE", dst_licenses / "OpenSSL-LICENSE.txt")

        for license_name in ("LICENSES", "licenses"):
            qt_licenses = qt_prefix / license_name
            if qt_licenses.is_dir():
                shutil.copytree(qt_licenses, package_dir / "qt-licenses")
                break

        run_verify(project_dir, package_dir, args.arch, args.qt_major)

        # NOTE: 确认所有已部署的纯目标架构二进制均未引用被跳过的非目标架构 CRT 辅助 DLL。
        if skipped_crt_dlls:
            for binary in sorted(
                file
                for file in package_dir.rglob("*")
                if file.is_file() and file.suffix.lower() in (".exe", ".dll")
            ):
                imports = runtime_verifier.inspect_pe_imports(binary, arch=args.arch)
                used_skipped = sorted(imports & skipped_crt_dlls)
                if used_skipped:
                    raise ValueError(
                        f"{binary} 引用了非 {args.arch} 的 CRT DLL：{', '.join(used_skipped)}"
                    )

        zip_base = output_dir / args.package_name
        archive_path = pathlib.Path(
            shutil.make_archive(str(zip_base), "zip", str(staging_dir), args.package_name)
        )

        final_package_dir = output_dir / "package"
        if final_package_dir.exists():
            shutil.rmtree(final_package_dir)
        shutil.move(str(package_dir), str(final_package_dir))

        print(f"\nWindows 程序目录：{final_package_dir}")
        print(f"Windows ZIP 包：{archive_path}")
        return 0
    finally:
        if staging_dir.exists():
            shutil.rmtree(staging_dir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
