# CharonCore・Pets SDK・取り込みツールを用意する。2 回目以降は差分だけビルドする。
#   .\scripts\build.ps1
. (Join-Path $PSScriptRoot 'common.ps1')

# ---- サブモジュール（描画と物理に使う物だけ。Multicore 用の blaze / thrust は不要）----
Write-Host '== サブモジュール'
Invoke-Native git @('-C', $Root, 'submodule', 'update', '--init')
$deps = 'chrono', 'eigen', 'luajit', 'json', 'cpp-httplib', 'cgltf', 'stb', 'openxr' |
    ForEach-Object { "third_parties/$_" }
Invoke-Native git (@('-C', $Charon, 'submodule', 'update', '--init', '--depth', '1', '--jobs', '8') + $deps)

# ---- Pets SDK ----
Write-Host '== つく～るPets SDK の展開'
& (Join-Path $PSScriptRoot 'unpack-sdk.ps1')

# ---- Visual Studio の開発者環境（LuaJIT のビルドに cl が要る）----
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw 'Visual Studio 2022 以降が必要です。' }
$query = '-latest', '-products', '*', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64'
$vsPath = & $vswhere @query -property installationPath
if (-not $vsPath) { throw 'Visual Studio の「C++ によるデスクトップ開発」が必要です。' }
$major = [int]((& $vswhere @query -property installationVersion).Split('.')[0])
$generator = @{ 17 = 'Visual Studio 17 2022'; 18 = 'Visual Studio 18 2026' }[$major]
if (-not $generator) { throw "未対応の Visual Studio です（$major）。" }
cmd /c "`"$vsPath\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
    $name, $value = $_ -split '=', 2
    if ($value) { Set-Item -LiteralPath "env:$name" -Value $value }
}
$gst = Get-GStreamerRoot
$env:PATH = "$gst\bin;$env:PATH"
$env:PKG_CONFIG_PATH = "$gst\lib\pkgconfig"
# これがあると LuaJIT の msvcbuild.bat（カレントのバッチを名前だけで呼ぶ）が見つからず、遅い実装に落ちる。
Remove-Item env:NoDefaultCurrentDirectoryInExePath -ErrorAction SilentlyContinue

# CMake へ渡すパスは / 区切り（\ だと Chrono の設定ファイルが読めなくなる）。
$rootSlash = $Root.Replace('\', '/')
$charonSlash = "$rootSlash/external/CharonCore"
$generate = '-G', $generator, '-A', 'x64', "-DCMAKE_GENERATOR_INSTANCE=$($vsPath.Replace('\', '/'))"
$jobs = [Math]::Max(1, [Environment]::ProcessorCount - 4)   # 画面操作が止まらないように残す

# ---- Project Chrono（1 回だけ）----
if (-not (Test-Path "$Build\chrono-install\cmake\ChronoConfig.cmake")) {
    Write-Host '== Project Chrono（初回のみ。数分かかります）'
    $env:CXXFLAGS = "/utf-8 /MP$jobs"
    Invoke-Native cmake (@('-S', "$charonSlash/third_parties/chrono", '-B', "$rootSlash/build/chrono") + $generate + @(
        "-DEIGEN3_INCLUDE_DIR=$charonSlash/third_parties/eigen",
        "-DCMAKE_INSTALL_PREFIX=$rootSlash/build/chrono-install",
        '-DBUILD_DEMOS=OFF', '-DBUILD_TESTING=OFF'))
    Remove-Item env:CXXFLAGS
    Invoke-Native cmake @('--build', "$Build\chrono", '--config', 'Release')
    Invoke-Native cmake @('--install', "$Build\chrono", '--config', 'Release')
}

# ---- Charon Core ----
Write-Host '== Charon Core'
Invoke-Native cmake (@('-S', $charonSlash, '-B', "$rootSlash/build/charon") + $generate + @(
    "-DCHRONO_ROOT=$rootSlash/build/chrono-install"))
Invoke-Native cmake @('--build', $RunDir, '--config', 'Release', '--parallel', '4')

# ---- ペットの取り込みツール ----
Write-Host '== pet_import'
Invoke-Native cmake (@('-S', "$rootSlash/tools/pet_import", '-B', "$rootSlash/build/tools") + $generate)
Invoke-Native cmake @('--build', "$Build\tools", '--config', 'Release')
Invoke-Native ctest @('--test-dir', "$Build\tools", '-C', 'Release', '--output-on-failure')

Write-Host ''
Write-Host '完了しました。次は .\scripts\run.ps1 で起動します。'
