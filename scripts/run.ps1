# ペットの部屋を起動する。終わるときは窓を閉じる（web は Ctrl + C）。
#   .\scripts\run.ps1                 HMD で見る（つながっていなければパソコンの窓）
#   .\scripts\run.ps1 -Runtime meta   OpenXR のランタイムをこの起動だけ選ぶ（meta / steamvr）
#   .\scripts\run.ps1 -Mode window    パソコンの窓だけ
#   .\scripts\run.ps1 -Mode web       ブラウザーのエディタ（http://127.0.0.1:8080/cam0/）
param(
    [ValidateSet('xr', 'window', 'web')][string]$Mode = 'xr',
    [ValidateSet('', 'meta', 'steamvr')][string]$Runtime = ''
)
. (Join-Path $PSScriptRoot 'common.ps1')

if (-not (Test-Path $EngineExe)) { throw '先に .\scripts\build.ps1 を実行してください。' }

# CharonCore は実行フォルダの config.json と assets/ を読むので、設定・シーン・ペットをそこへ写す。
Copy-Item -LiteralPath (Join-Path $Root 'app\config.json') -Destination $RunDir -Force
Copy-Item -Path (Join-Path $Root 'app\scenes\*.xml') -Destination (Join-Path $RunDir 'assets\scenes') -Force
$pet = Join-Path $RunDir 'assets\models\xrpets\pet.glb'
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $pet) | Out-Null
$prefabs = Join-Path $RunDir 'assets\prefabs'
if (Test-Path $MyPet) {
    $from = $MyPet
    Write-Host 'マイペットを表示します。'
    Copy-Item -LiteralPath $MyPet -Destination $pet -Force
} else {
    $from = $pet
    Write-Host 'マイペットが未登録なので、テスト用のペットを表示します（取り込みは .\scripts\import-pet.ps1）。'
    Invoke-Native $ImportExe @('--sample', $pet)
}
foreach ($part in '', '_head', '_body') {   # 取り込みツールが GLB の隣に書くプレハブ
    $file = [IO.Path]::ChangeExtension($from, $null).TrimEnd('.') + "$part.xml"
    if (-not (Test-Path -LiteralPath $file)) { throw '古い形式のマイペットです。.\scripts\import-pet.ps1 で取り込み直してください。' }
    Copy-Item -LiteralPath $file -Destination (Join-Path $prefabs "pet$part.xml") -Force
}

$gst = Get-GStreamerRoot
$env:PATH = "$gst\bin;$env:PATH"
$env:GST_PLUGIN_SCANNER = "$gst\libexec\gstreamer-1.0\gst-plugin-scanner.exe"
if ($Mode -eq 'xr') { Select-OpenXrRuntime $Runtime }
Push-Location $RunDir
try {
    & $EngineExe $Mode --scene pet_room
    if ($LASTEXITCODE -ne 0) { throw "CharonCore が終了コード $LASTEXITCODE で止まりました。" }
} finally {
    Pop-Location
}
