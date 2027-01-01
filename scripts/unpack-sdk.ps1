# サブモジュールの配布形式（stable/sdk-release.json + blobs/<SHA-256>.bin）から、
# XRPets が使うファイルだけを build/pets-sdk へ取り出す。SHA-256 の合わない物は使わない。
. (Join-Path $PSScriptRoot 'common.ps1')

$release = Get-Content -LiteralPath (Join-Path $SdkRelease 'sdk-release.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$core = [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($release.Core.Data)) | ConvertFrom-Json

# 公式のペット選択画面と、モーションを読む C++ ヘッダー。
$wanted = $core.Files | Where-Object { $_.Path -like 'Shared/Bin/Picker/*' -or $_.Path -like 'C++/SDK/*.h' }
if (-not $wanted) { throw 'Pets SDK の構成が変わりました。unpack-sdk.ps1 を見直してください。' }

foreach ($file in $wanted) {
    if ($file.Path -match '(^|/)\.\.(/|$)|^/|:|\\') { throw "不正なパスです: $($file.Path)" }
    $target = Join-Path $SdkDir $file.Path
    if ((Test-Path -LiteralPath $target) -and (Get-FileHash -LiteralPath $target).Hash -eq $file.Sha256) { continue }
    $blob = Join-Path $SdkRelease ("blobs\" + $file.Sha256.ToLowerInvariant() + '.bin')
    if ((Get-FileHash -LiteralPath $blob).Hash -ne $file.Sha256) { throw "SHA-256 が一致しません: $($file.Path)" }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $target) | Out-Null
    Copy-Item -LiteralPath $blob -Destination $target -Force
}
Write-Host "Pets SDK $($core.Version): $(@($wanted).Count) ファイルを確認しました。"
