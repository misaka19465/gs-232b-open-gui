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

"""下载、校验并解压 Qt 6.10.3 Windows ARM64 官方 QtPdf 扩展包。

说明：aqtinstall 3.3.0 处理 windows_arm64 扩展路径时未去除 win64_ 前缀，
且 Qt 官方从 6.9.2 起才发布 windows_arm64 的 QtPdf 扩展包。
本脚本直接从 Qt 官方仓库获取并按 SHA-1 校验 6.10.3 msvc2022_arm64 的 QtPdf 归档。
"""

import argparse
import hashlib
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request


QTPDF_URL = (
    "https://download.qt.io/online/qtsdkrepository/windows_arm64/extensions/"
    "qtpdf/6103/msvc2022_arm64/extensions.qtpdf.6103.win64_msvc2022_arm64/"
    "6.10.3-0-202603310405qtpdf-Windows-Windows_11_23H2-MSVC2022-Windows-Windows_11_23H2-AARCH64.7z"
)
QTPDF_SHA1 = "71981a89f821622f0549f4fdf847cfa9736d96bb"
REQUIRED_FILES = (
    pathlib.Path("bin") / "Qt6Pdf.dll",
    pathlib.Path("lib") / "Qt6Pdf.lib",
    pathlib.Path("lib") / "cmake" / "Qt6Pdf" / "Qt6PdfConfig.cmake",
    pathlib.Path("include") / "QtPdf" / "QPdfDocument",
)


def is_installed(qt_prefix: pathlib.Path) -> bool:
    return all((qt_prefix / rel).is_file() for rel in REQUIRED_FILES)


def download_archive(destination: pathlib.Path) -> None:
    part = destination.with_suffix(".7z.part")
    last_error: Exception | None = None
    for attempt in range(1, 4):
        try:
            request = urllib.request.Request(
                QTPDF_URL,
                headers={"User-Agent": "gs-232b-open-gui-ci"},
            )
            with urllib.request.urlopen(request, timeout=60) as response, part.open("wb") as out:
                hasher = hashlib.sha1()
                while True:
                    chunk = response.read(1024 * 1024)
                    if not chunk:
                        break
                    out.write(chunk)
                    hasher.update(chunk)
            digest = hasher.hexdigest()
            if digest != QTPDF_SHA1:
                raise ValueError(
                    f"Qt 6.10.3 Windows ARM64 QtPdf 归档 SHA-1 不匹配：期望 {QTPDF_SHA1}，实际 {digest}"
                )
            part.replace(destination)
            return
        except (urllib.error.URLError, TimeoutError, OSError) as error:
            last_error = error
            if part.exists():
                part.unlink()
            if attempt < 3:
                time.sleep(2 * attempt)
    assert last_error is not None
    raise last_error


def find_sevenzip() -> str | None:
    found = shutil.which("7z")
    if found:
        return found
    for env_name in ("ProgramFiles", "ProgramFiles(x86)"):
        base = os.environ.get(env_name)
        if not base:
            continue
        candidate = pathlib.Path(base) / "7-Zip" / "7z.exe"
        if candidate.is_file():
            return str(candidate)
    return None


def extract_archive(archive: pathlib.Path, qt_prefix: pathlib.Path) -> None:
    sevenzip = find_sevenzip()
    if sevenzip:
        subprocess.run(
            [sevenzip, "x", "-y", f"-o{qt_prefix}", str(archive)],
            check=True,
        )
        return

    import py7zr  # type: ignore[import-not-found]

    with py7zr.SevenZipFile(archive, mode="r") as source:
        source.extractall(path=qt_prefix)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qt-prefix", required=True, type=pathlib.Path)
    args = parser.parse_args()

    qt_prefix = args.qt_prefix.resolve()
    if not qt_prefix.is_dir():
        raise FileNotFoundError(f"Qt 安装目录不存在：{qt_prefix}")

    if is_installed(qt_prefix):
        print(f"Qt 6.10.3 Windows ARM64 QtPdf 已就绪：{qt_prefix}")
        return 0

    with tempfile.TemporaryDirectory(prefix="gs232b-qtpdf-") as tmp:
        archive = pathlib.Path(tmp) / "qtpdf-6.10.3-win-arm64.7z"
        print(f"正在下载 Qt 6.10.3 Windows ARM64 QtPdf：{QTPDF_URL}")
        download_archive(archive)
        extract_archive(archive, qt_prefix)

    missing = [str(rel) for rel in REQUIRED_FILES if not (qt_prefix / rel).is_file()]
    if missing:
        raise FileNotFoundError(f"解压后仍缺少 QtPdf 文件：{', '.join(missing)}")

    print(f"已安装 Qt 6.10.3 Windows ARM64 QtPdf 到：{qt_prefix}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
