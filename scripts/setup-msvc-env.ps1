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
$utf8NoBom = [System.Text.UTF8Encoding]::new($false)
$tempRoot = if ($env:RUNNER_TEMP) { $env:RUNNER_TEMP } else { [System.IO.Path]::GetTempPath() }
$tempCmd = Join-Path $tempRoot ("gs232b-vcvars-" + [System.Guid]::NewGuid().ToString("N") + ".cmd")

# NOTE: 通过临时 .cmd 文件调用 vcvarsall.bat，规避 PowerShell 7 传参给 cmd.exe 时的引号转义
# NOTE: 以及 `echo marker && set` 产生尾随空格导致标记匹配失败的问题。
$cmdContent = @(
    "@echo off"
    "call `"$vcvars`" $vcvarsArch"
    "if errorlevel 1 exit /b %errorlevel%"
    "echo $marker"
    "set"
) -join "`r`n"

try {
    [System.IO.File]::WriteAllText($tempCmd, $cmdContent + "`r`n", $utf8NoBom)
    $output = & cmd.exe /d /c $tempCmd
    $exitCode = $LASTEXITCODE
} finally {
    if (Test-Path -LiteralPath $tempCmd) {
        Remove-Item -LiteralPath $tempCmd -Force -ErrorAction SilentlyContinue
    }
}

$capturing = $false
$newEnv = @{}
foreach ($line in $output) {
    $text = [string]$line
    if (-not $capturing) {
        if ($text.Trim() -eq $marker) {
            $capturing = $true
        } else {
            Write-Host $text
        }
        continue
    }
    if ($text -match '^([A-Za-z_][A-Za-z0-9_() .-]*)=(.*)$') {
        $name = $matches[1]
        $value = $matches[2]
        if ($name -ieq "PROMPT") {
            continue
        }
        $newEnv[$name] = $value
    }
}

if ($exitCode -ne 0) {
    throw "vcvarsall.bat 执行失败（退出码：$exitCode）。"
}
if (-not $capturing) {
    throw "未能从 vcvarsall.bat 输出中读取环境变量。"
}

$pathLines = [System.Collections.Generic.List[string]]::new()
$envLines = [System.Collections.Generic.List[string]]::new()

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
            $pathLines.Add($added[$i])
        }
        continue
    }

    if (-not $oldEnv.ContainsKey($upper) -or $oldEnv[$upper] -ne $value) {
        if ($value -match "[\r\n]") {
            continue
        }
        $envLines.Add("$name=$value")
    }
}

if ($pathLines.Count -gt 0) {
    [System.IO.File]::AppendAllLines($env:GITHUB_PATH, $pathLines, $utf8NoBom)
}
if ($envLines.Count -gt 0) {
    [System.IO.File]::AppendAllLines($env:GITHUB_ENV, $envLines, $utf8NoBom)
}

Write-Host "Exported $($pathLines.Count) PATH entries and $($envLines.Count) environment variables."
