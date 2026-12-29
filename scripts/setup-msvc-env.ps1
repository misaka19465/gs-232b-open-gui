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

<#
.SYNOPSIS
    通过 Visual Studio 自带的 vswhere.exe 与 vcvarsall.bat 初始化 MSVC 环境变量，
    并将变更写入 GitHub Actions 的 GITHUB_PATH 与 GITHUB_ENV。
#>

param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("x64", "arm64")]
    [string]$Arch
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$vswhereCandidates = @(
    "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe",
    "${env:ProgramFiles}\Microsoft Visual Studio\Installer\vswhere.exe"
)
$vswhere = $vswhereCandidates | Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -First 1
if (-not $vswhere) {
    throw "未找到 vswhere.exe。"
}

$component = if ($Arch -eq "arm64") {
    "Microsoft.VisualStudio.Component.VC.Tools.ARM64"
} else {
    "Microsoft.VisualStudio.Component.VC.Tools.x86.x64"
}

$vsPath = (& $vswhere -latest -products * -requires $component -property installationPath | Select-Object -First 1)
if (-not $vsPath) {
    $vsPath = (& $vswhere -latest -products * -property installationPath | Select-Object -First 1)
}
if (-not $vsPath) {
    throw "未找到 Visual Studio 安装目录。"
}

$vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvarsall.bat"
if (-not (Test-Path -LiteralPath $vcvars)) {
    throw "未找到 vcvarsall.bat：$vcvars"
}

$vcvarsArch = if ($Arch -eq "arm64") { "arm64" } else { "amd64" }
Write-Host "Using Visual Studio at: $vsPath (vcvarsall arch: $vcvarsArch)"

$oldEnv = @{}
foreach ($item in Get-ChildItem Env:) {
    $oldEnv[$item.Name.ToUpperInvariant()] = $item.Value
}

$marker = "___GS232B_VCVARS_ENV_START___"
$output = & cmd.exe /d /c "`"$vcvars`" $vcvarsArch && echo $marker && set"
if ($LASTEXITCODE -ne 0) {
    throw "vcvarsall.bat 执行失败（退出码：$LASTEXITCODE）。"
}

$capturing = $false
$newEnv = @{}
foreach ($line in $output) {
    if (-not $capturing) {
        if ($line -eq $marker) {
            $capturing = $true
        }
        continue
    }
    if ($line -match '^([A-Za-z_][A-Za-z0-9_() .-]*)=(.*)$') {
        $name = $matches[1]
        $value = $matches[2]
        if ($name -ieq "PROMPT") {
            continue
        }
        $newEnv[$name] = $value
    }
}

if (-not $capturing) {
    throw "未能从 vcvarsall.bat 输出中读取环境变量。"
}

foreach ($entry in $newEnv.GetEnumerator()) {
    $name = $entry.Key
    $value = $entry.Value
    $upper = $name.ToUpperInvariant()

    if ($upper -eq "PATH") {
        $oldEntries = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
        if ($oldEnv.ContainsKey("PATH")) {
            foreach ($p in ($oldEnv["PATH"] -split ';')) {
                if ($p) { [void]$oldEntries.Add($p.TrimEnd('\')) }
            }
        }
        $added = [System.Collections.Generic.List[string]]::new()
        $seenAdded = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
        foreach ($p in ($value -split ';')) {
            if (-not $p) { continue }
            $normalized = $p.TrimEnd('\')
            if (-not $oldEntries.Contains($normalized) -and $seenAdded.Add($normalized)) {
                $added.Add($p)
            }
        }
        # NOTE: GitHub Actions 逐行将 GITHUB_PATH 前置到 PATH，因此逆序写入以保持原有优先级。
        for ($i = $added.Count - 1; $i -ge 0; $i--) {
            $added[$i] | Out-File -FilePath $env:GITHUB_PATH -Encoding utf8 -Append
        }
        continue
    }

    if (-not $oldEnv.ContainsKey($upper) -or $oldEnv[$upper] -ne $value) {
        if ($value -match "[\r\n]") {
            continue
        }
        "$name=$value" | Out-File -FilePath $env:GITHUB_ENV -Encoding utf8 -Append
    }
}
