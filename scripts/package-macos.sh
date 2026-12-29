#!/usr/bin/env bash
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

set -Eeuo pipefail

[[ $# == 4 ]] || {
    printf '用法：%s <Qt 前缀> <构建目录> <输出目录> <包名>\n' "$0" >&2
    exit 2
}

qt_prefix=$(cd -- "$1" && pwd)
build_dir=$(cd -- "$2" && pwd)
output_dir=$3
package_name=$4
mkdir -p -- "$output_dir"
output_dir=$(cd -- "$output_dir" && pwd)

project_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
app_name="GS-232B Open Control.app"
source_bundle="$build_dir/$app_name"
[[ -d $source_bundle ]] || {
    printf '错误：未找到 macOS 应用包：%s\n' "$source_bundle" >&2
    exit 1
}

macdeployqt=$qt_prefix/bin/macdeployqt
[[ -x $macdeployqt ]] || {
    printf '错误：未找到 macdeployqt：%s\n' "$macdeployqt" >&2
    exit 1
}

staging_dir=$(mktemp -d "$output_dir/.macos-package.XXXXXX")
trap 'rm -rf -- "$staging_dir"' EXIT

dmg_root=$staging_dir/dmg
mkdir -p -- "$dmg_root"
app_bundle="$dmg_root/$app_name"
cp -R -- "$source_bundle" "$app_bundle"

# 生成 macOS AppIcon.icns 并放入应用资源目录。
iconset_dir=$staging_dir/AppIcon.iconset
mkdir -p -- "$iconset_dir"
logo_png=$project_dir/assets/logo.png
for size in 16 32 128 256 512; do
    sips -z "$size" "$size" "$logo_png" --out "$iconset_dir/icon_${size}x${size}.png" >/dev/null
    retina=$((size * 2))
    sips -z "$retina" "$retina" "$logo_png" --out "$iconset_dir/icon_${size}x${size}@2x.png" >/dev/null
done
mkdir -p -- "$app_bundle/Contents/Resources"
iconutil -c icns "$iconset_dir" -o "$app_bundle/Contents/Resources/AppIcon.icns"

# 部署 Qt 框架与插件（跳过内置签名，稍后执行完整的嵌套 ad-hoc 签名）。
"$macdeployqt" "$app_bundle" -verbose=1

# 确保 Qt 简体中文基础翻译随包部署并在 qt.conf 中可解析。
mkdir -p -- "$app_bundle/Contents/Resources/translations"
qt_translation=$qt_prefix/translations/qtbase_zh_CN.qm
if [[ ! -f $qt_translation ]]; then
    qt_translation=$qt_prefix/translations/qt_zh_CN.qm
fi
[[ -f $qt_translation ]] || {
    printf '错误：Qt 缺少简体中文翻译文件：%s/translations\n' "$qt_prefix" >&2
    exit 1
}
cp -- "$qt_translation" "$app_bundle/Contents/Resources/translations/"

qt_conf=$app_bundle/Contents/Resources/qt.conf
if [[ ! -f $qt_conf ]]; then
    cat > "$qt_conf" <<'EOF'
[Paths]
Plugins = PlugIns
Translations = Resources/translations
EOF
elif ! grep -qE '^[[:space:]]*Translations[[:space:]]*=' "$qt_conf"; then
    printf 'Translations = Resources/translations\n' >> "$qt_conf"
fi

# 移除未随包分发 OpenSSL 的插件，确保 macOS 稳定使用系统 SecureTransport。
rm -f -- "$app_bundle/Contents/PlugIns/tls/libqopensslbackend.dylib"

# 校验核心 Qt 框架、平台插件与 TLS 后端均已打包。
for required in \
    "Contents/Frameworks/QtCore.framework" \
    "Contents/Frameworks/QtGui.framework" \
    "Contents/Frameworks/QtWidgets.framework" \
    "Contents/Frameworks/QtNetwork.framework" \
    "Contents/Frameworks/QtPdf.framework" \
    "Contents/Frameworks/QtSerialPort.framework" \
    "Contents/Frameworks/QtWebSockets.framework" \
    "Contents/PlugIns/platforms/libqcocoa.dylib" \
    "Contents/PlugIns/tls/libqsecuretransportbackend.dylib"; do
    [[ -e $app_bundle/$required ]] || {
        printf '错误：macdeployqt 缺少必需组件：%s\n' "$required" >&2
        exit 1
    }
done

# 复制许可证到应用包与 DMG 根目录。
mkdir -p -- "$app_bundle/Contents/Resources/licenses" "$dmg_root/licenses"
cp -- "$project_dir/LICENSE" "$app_bundle/Contents/Resources/LICENSE"
cp -- "$project_dir/LICENSE" "$dmg_root/LICENSE"
if [[ -d $build_dir/licenses ]]; then
    cp -R -- "$build_dir/licenses/." "$app_bundle/Contents/Resources/licenses/"
    cp -R -- "$build_dir/licenses/." "$dmg_root/licenses/"
fi
for license_dir in LICENSES licenses; do
    if [[ -d $qt_prefix/$license_dir ]]; then
        cp -R -- "$qt_prefix/$license_dir" "$app_bundle/Contents/Resources/qt-licenses"
        break
    fi
done

# 将官方 Qt 通用二进制框架与插件瘦身为纯 arm64，减小发布包体积。
thin_macho_to_arm64() {
    local target=$1
    local archs
    if ! archs=$(lipo -archs "$target" 2>/dev/null); then
        return 0
    fi
    if [[ $archs == *" "* ]]; then
        [[ " $archs " == *" arm64 "* ]] || {
            printf '错误：二进制缺少 arm64 切片：%s（%s）\n' "$target" "$archs" >&2
            exit 1
        }
        lipo -thin arm64 "$target" -output "$target.arm64"
        mv -- "$target.arm64" "$target"
    fi
}

while IFS= read -r -d '' file; do
    thin_macho_to_arm64 "$file"
done < <(find "$app_bundle/Contents/Frameworks" "$app_bundle/Contents/PlugIns" -type f -print0)

# 校验主程序为纯 arm64，且不引用构建机上的绝对 Qt/用户路径。
main_binary="$app_bundle/Contents/MacOS/GS-232B Open Control"
archs=$(lipo -archs "$main_binary")
[[ $archs == "arm64" ]] || {
    printf '错误：期望纯 arm64 架构，实际为：%s\n' "$archs" >&2
    exit 1
}
deps=$(otool -L "$main_binary" | tail -n +2)
if printf '%s\n' "$deps" | grep -Fq "$qt_prefix" ||
   printf '%s\n' "$deps" | grep -Eq '(/Users/|/opt/homebrew/)'; then
    printf '错误：主程序仍依赖未重写路径的外部库：\n%s\n' "$deps" >&2
    exit 1
fi

# NOTE: macdeployqt 修改 Mach-O 加载路径后会破坏链接器默认签名；
# NOTE: Apple Silicon 要求有效签名，因此按依赖层级从内到外执行 ad-hoc 重签。
while IFS= read -r -d '' lib; do
    codesign --force --sign - "$lib"
done < <(find "$app_bundle/Contents/PlugIns" -type f -name '*.dylib' -print0)
while IFS= read -r -d '' lib; do
    codesign --force --sign - "$lib"
done < <(find "$app_bundle/Contents/Frameworks" -type f -name '*.dylib' -print0)
while IFS= read -r -d '' fw; do
    codesign --force --sign - "$fw"
done < <(find "$app_bundle/Contents/Frameworks" -type d -name '*.framework' -print0)
codesign --force --sign - "$app_bundle"
codesign --verify --deep --strict --verbose=2 "$app_bundle"

ln -s /Applications "$dmg_root/Applications"

dmg_path="$output_dir/$package_name.dmg"
rm -f -- "$dmg_path"
created=0
for attempt in 1 2 3; do
    if hdiutil create -volname "GS-232B Open Control" \
        -srcfolder "$dmg_root" -ov -format UDZO "$dmg_path"; then
        created=1
        break
    fi
    printf 'hdiutil 创建 DMG 第 %s 次失败，稍后重试...\n' "$attempt" >&2
    sleep 3
done
[[ $created == 1 ]] || {
    printf '错误：无法创建 DMG：%s\n' "$dmg_path" >&2
    exit 1
}

rm -rf -- "$output_dir/$app_name"
cp -R -- "$app_bundle" "$output_dir/$app_name"
printf '\nmacOS 应用包：%s/%s\nmacOS DMG 包：%s\n' "$output_dir" "$app_name" "$dmg_path"
