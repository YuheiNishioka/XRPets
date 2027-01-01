# つく～るPets のマイペットを取り込む。公式の選択画面が開くので、ブラウザーでログインして選ぶ。
#   .\scripts\import-pet.ps1
. (Join-Path $PSScriptRoot 'common.ps1')

if (-not (Test-Path $ImportExe)) { throw '先に .\scripts\build.ps1 を実行してください。' }
Write-Host 'ブラウザーでログインし、ペット選択画面で取り込むペットを選んでください。'
& $ImportExe --picker (Join-Path $SdkDir 'Shared\Bin\Picker\PetPicker.exe') $MyPet | Out-Host
switch ($LASTEXITCODE) {
    0 { Write-Host 'マイペットを取り込みました。.\scripts\run.ps1 で会えます。' }
    2 { Write-Host 'ペットの選択をキャンセルしました。前のペットはそのままです。' }
    default { throw 'マイペットを取り込めませんでした。' }
}
