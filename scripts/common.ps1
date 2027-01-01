# 各スクリプトの共通部分（パスと小さな関数）。
$ErrorActionPreference = 'Stop'

$Root       = Split-Path -Parent $PSScriptRoot
$Charon     = Join-Path $Root 'external\CharonCore'
$SdkRelease = Join-Path $Root 'external\tsukuru-pets-sdk\stable'
$Build      = Join-Path $Root 'build'
$SdkDir     = Join-Path $Build 'pets-sdk'
$RunDir     = Join-Path $Build 'charon'
$EngineExe  = Join-Path $RunDir 'Release\CharonCore.exe'
$ImportExe  = Join-Path $Build 'tools\Release\pet_import.exe'
$MyPet      = Join-Path $Root 'userdata\pets\current.glb'   # 隣の current*.xml が、置くためのプレハブ

function Invoke-Native([string]$Exe, [string[]]$Arguments) {
    & $Exe @Arguments | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "$Exe が失敗しました（終了コード $LASTEXITCODE）。" }
}

# GStreamer の場所（既定のインストール先と環境変数の両方を見る）。
function Get-GStreamerRoot {
    $candidates = @($env:GSTREAMER_1_0_ROOT_MSVC_X86_64,
        "$env:ProgramFiles\gstreamer\1.0\msvc_x86_64", 'C:\gstreamer\1.0\msvc_x86_64')
    foreach ($dir in $candidates) {
        if ($dir -and (Test-Path (Join-Path $dir 'bin\gstreamer-1.0-0.dll'))) { return $dir.TrimEnd('\') }
    }
    throw 'GStreamer（MSVC 64-bit の runtime と development）が見つかりません。'
}

# HMD のつなぎ役（OpenXR のランタイム）。Windows の設定は変えず、この起動だけに効かせる。
function Select-OpenXrRuntime([string]$Name) {
    $key = 'HKLM:\SOFTWARE\Khronos\OpenXR\1'
    if ($Name) {
        $file = @{ meta = 'oculus_openxr_64.json'; steamvr = 'steamxr_win64.json' }[$Name]
        $found = (Get-Item "$key\AvailableRuntimes" -ErrorAction SilentlyContinue).Property |
            Where-Object { (Split-Path -Leaf $_) -eq $file -and (Test-Path -LiteralPath $_) } | Select-Object -First 1
        if (-not $found) { throw "$Name の OpenXR ランタイムが見つかりません。" }
        $env:XR_RUNTIME_JSON = $found
    } elseif (-not $env:XR_RUNTIME_JSON) {
        $active = (Get-ItemProperty $key -ErrorAction SilentlyContinue).ActiveRuntime
        if ($active -and -not (Test-Path -LiteralPath $active)) {
            Write-Warning "既定の OpenXR ランタイムのファイルがありません: $active"
            Write-Warning 'HMD で見るには -Runtime meta か -Runtime steamvr を付けてください。'
        }
    }
}
