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

"""下载并按 SHA-256 校验 Qt 5.15.2 QtPdf 官方头文件与许可证。

在 Windows 上仅提取 cmake/Qt5Pdf.cmake 所需的 7 个文件，避免完整解压
qtwebengine/Chromium 归档触发 MAX_PATH 或符号链接权限问题。
"""

import argparse
import hashlib
import os
import pathlib
import sys
import tarfile
import time
import urllib.error
import urllib.request


TARBALL_URL = "https://api.github.com/repos/qt/qtwebengine/tarball/v5.15.2"
TARBALL_SHA256 = "32cbea353267df6f13b22eb7561b5c358a36332c1a9215641cdb301f7fbb5021"
REQUIRED_FILES = {
    "src/pdf/api/qpdfdocument.h",
    "src/pdf/api/qpdfdocumentrenderoptions.h",
    "src/pdf/api/qpdfnamespace.h",
    "src/pdf/api/qpdfselection.h",
    "src/pdf/api/qtpdfglobal.h",
    "LICENSE.LGPL3",
    "LICENSE.GPL3",
}


def download_tarball(destination: pathlib.Path) -> None:
    if destination.is_file():
        digest = hashlib.sha256(destination.read_bytes()).hexdigest()
        if digest == TARBALL_SHA256:
            return
        destination.unlink()

    destination.parent.mkdir(parents=True, exist_ok=True)
    headers = {"User-Agent": "gs-232b-open-gui-ci"}
    token = os.environ.get("GITHUB_TOKEN")
    if token:
        headers["Authorization"] = f"Bearer {token}"

    part = destination.with_suffix(".tar.gz.part")
    last_error: Exception | None = None
    for attempt in range(1, 4):
        try:
            request = urllib.request.Request(TARBALL_URL, headers=headers)
            with urllib.request.urlopen(request, timeout=60) as response, part.open("wb") as out:
                hasher = hashlib.sha256()
                while True:
                    chunk = response.read(1024 * 1024)
                    if not chunk:
                        break
                    out.write(chunk)
                    hasher.update(chunk)
            digest = hasher.hexdigest()
            if digest != TARBALL_SHA256:
                raise ValueError(
                    f"QtWebEngine v5.15.2 归档 SHA-256 不匹配：期望 {TARBALL_SHA256}，实际 {digest}"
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


def extract_required_files(archive: pathlib.Path, output_dir: pathlib.Path) -> None:
    extracted: set[str] = set()
    with tarfile.open(archive, mode="r:gz") as tar:
        for member in tar:
            if not member.isfile() or "/" not in member.name:
                continue
            relative = member.name.split("/", 1)[1]
            if relative not in REQUIRED_FILES:
                continue
            target = output_dir / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            src = tar.extractfile(member)
            if src is None:
                continue
            with src:
                target.write_bytes(src.read())
            extracted.add(relative)
            if extracted == REQUIRED_FILES:
                break

    missing = sorted(REQUIRED_FILES - extracted)
    if missing:
        raise ValueError(f"QtWebEngine 归档缺少 QtPdf 必需文件：{', '.join(missing)}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", required=True, type=pathlib.Path)
    parser.add_argument("--archive", type=pathlib.Path)
    args = parser.parse_args()

    output_dir = args.output_dir.resolve()
    if all((output_dir / rel).is_file() for rel in REQUIRED_FILES):
        print(f"Qt 5.15.2 QtPdf 头文件已就绪：{output_dir}")
        return 0

    archive = (args.archive or (output_dir.parent / "qtwebengine-v5.15.2.tar.gz")).resolve()
    download_tarball(archive)
    extract_required_files(archive, output_dir)
    print(f"已提取 Qt 5.15.2 QtPdf 头文件：{output_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
