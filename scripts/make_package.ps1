# Skyshim の配布物を作る。Skyshim(ローダーと DLL、スクリプト)と、別の DLL のまま一緒に配る SKSE プラグイン
# (SSE Engine Fixes、SSE Display Tweaks)を、ライセンス文と説明書(README.txt)と一緒に、1 つのフォルダにまとめる。
# クラッシュの記録は Skyshim 自身が書く(crash-<日時>.log)ので、Crash Logger SSE(GPL)は普段は入れない(-WithCrashLogger で入れられる)。
#
# 使い方(PowerShell。このファイルは BOM 付き UTF-8 で保存する):
#   .\scripts\make_package.ps1                      # SE(1.5.97)用。build-se の成果物と、MO2 の MOD フォルダの DLL を使う
#   .\scripts\make_package.ps1 -Edition AE -EngineFixesDir <AE 用の EngineFixes.dll があるフォルダ>
#   .\scripts\make_package.ps1 -Zip                 # できたフォルダを .zip にもする
#   .\scripts\make_package.ps1 -WithCrashLogger     # Crash Logger SSE も入れる(GPL の文とソースの入手先を添える)
#
# 出力: dist\Skyshim-<版>-<日付>\(git の対象外)。中身は README.txt に書く。
# 入れないもの: Address Library(別途入れてもらう)、SkyUI、Bug Fixes SSE(ライセンスの表示が無く、作者の許可が要る)。
param(
    [ValidateSet('SE', 'AE')] [string] $Edition = 'SE',
    [string] $OutRoot = '',
    [string] $EngineFixesDir = 'E:\work\work_skyrim\mod_se\mods\0000(CDT)EngineFixes\SKSE\Plugins',
    [string] $CrashLoggerDir = 'E:\work\work_skyrim\mod_se\mods\0000(CDT)CrashLogger\SKSE\Plugins',
    [string] $DisplayTweaksDir = 'E:\work\work_skyrim\mod_se\mods\0000(CDT)SSE Display Tweaks\SKSE\Plugins',
    [string] $SourceRoot = 'E:\work\work_skyrim\src',
    [string] $DisplayTweaksVersion = '0.5.25',   # DLL に版の情報が無いので、ログ(SSEDisplayTweaks version ...)の値を書く
    [switch] $WithCrashLogger,
    [switch] $Zip
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
if (-not $OutRoot) { $OutRoot = Join-Path $repo 'dist' }
$build = Join-Path $repo $(if ($Edition -eq 'SE') { 'build-se' } else { 'build-ae' })
$game = if ($Edition -eq 'SE') { '1.5.97' } else { '1.7.104' }
$name = 'Skyshim-{0}-{1}-{2}' -f $Edition, $game, (Get-Date -Format 'yyyyMMdd')
$dst = Join-Path $OutRoot $name
$utf8bom = New-Object System.Text.UTF8Encoding($true)

function Need([string] $path) {
    if (-not (Test-Path $path)) { throw "見つからない: $path" }
    return $path
}

function CopyTo([string] $src, [string] $dir) {
    New-Item -ItemType Directory -Force $dir | Out-Null
    Copy-Item (Need $src) -Destination $dir -Force
    Get-Item (Join-Path $dir (Split-Path $src -Leaf))
}

function Describe([IO.FileInfo] $f) {
    $v = $f.VersionInfo.FileVersion
    if ([string]::IsNullOrWhiteSpace($v) -and $f.Name -eq 'SSEDisplayTweaks.dll' -and $DisplayTweaksVersion) { $v = $DisplayTweaksVersion }
    if ([string]::IsNullOrWhiteSpace($v)) { $v = '(版の情報なし)' } else { $v = $v.Trim() }
    return '{0} | {1:N0} バイト | {2} | ファイルの日付 {3}' -f $f.Name, $f.Length, $v, $f.LastWriteTime.ToString('yyyy-MM-dd')
}

if (Test-Path $dst) { throw "出力先が既にある: $dst(消してから、もう一度実行する)" }
New-Item -ItemType Directory -Force $dst | Out-Null

# ---- Skyshim ----
$skyshim = @()
$skyshim += CopyTo (Join-Path $build 'skyshim_loader.exe') (Join-Path $dst 'Skyshim')
$skyshim += CopyTo (Join-Path $build 'skyshim.dll') (Join-Path $dst 'Skyshim')
$pex = Get-ChildItem (Need (Join-Path $build 'Scripts')) -Filter *.pex
if ($pex.Count -lt 13) { throw ".pex が 13 個ない($($pex.Count) 個)。scripts\build_pex.ps1 で作る(docs\BUILD.md の 8 章)" }
New-Item -ItemType Directory -Force (Join-Path $dst 'Data\Scripts') | Out-Null
$pex | Copy-Item -Destination (Join-Path $dst 'Data\Scripts') -Force

# ---- 一緒に配る SKSE プラグイン ----
$plugDir = Join-Path $dst 'Data\SKSE\Plugins'
$plugins = @()
foreach ($f in 'EngineFixes.dll', 'EngineFixes.toml', 'EngineFixes_preload.txt', 'EngineFixes_SNCT.ini') { $plugins += CopyTo (Join-Path $EngineFixesDir $f) $plugDir }
if ($WithCrashLogger) { foreach ($f in 'CrashLogger.dll', 'msdia140.dll') { $plugins += CopyTo (Join-Path $CrashLoggerDir $f) $plugDir } }
foreach ($f in 'SSEDisplayTweaks.dll', 'SSEDisplayTweaks.ini') { $plugins += CopyTo (Join-Path $DisplayTweaksDir $f) $plugDir }

# ---- ライセンス文 ----
$lic = Join-Path $dst 'licenses'
New-Item -ItemType Directory -Force $lic | Out-Null
Copy-Item (Need (Join-Path $SourceRoot 'EngineFixesSkyrim64\LICENSE')) (Join-Path $lic 'EngineFixes-LICENSE.txt')
if ($WithCrashLogger) { Copy-Item (Need (Join-Path $SourceRoot 'CrashLoggerSSE\COPYING')) (Join-Path $lic 'CrashLogger-COPYING.txt') }
Copy-Item (Need (Join-Path $SourceRoot 'SSEDisplayTweaks\LICENSE')) (Join-Path $lic 'SSEDisplayTweaks-LICENSE.txt')
Copy-Item (Need (Join-Path $repo 'third_party\CommonLibSSE-NG-MIT\LICENSE')) (Join-Path $lic 'CommonLibSSE-NG-LICENSE.txt')
$skyshimLicense = Join-Path $repo 'LICENSE'
# Skyshim は配布者の独自のソース。オープンソースのライセンスは付けない(リポジトリに LICENSE を置けば、それを入れる)。
$skyshimLicenseNote = if (Test-Path $skyshimLicense) { Copy-Item $skyshimLicense (Join-Path $lic 'Skyshim-LICENSE.txt'); 'licenses\Skyshim-LICENSE.txt を参照' } else { '配布者の独自のソース(オープンソースのライセンスではない)。使っている CommonLibSSE-NG は MIT ライセンス' }

if ($WithCrashLogger) {
$crashLoggerCommit = ''
try { $crashLoggerCommit = (git -C (Join-Path $SourceRoot 'CrashLoggerSSE') rev-list -n 1 v1.25.0 2>$null) } catch {}
$notice = @"
Crash Logger SSE について

この配布物の Data\SKSE\Plugins\CrashLogger.dll と msdia140.dll は、Crash Logger SSE(作者: alandtse ほか)の配布物です。
Crash Logger SSE は GNU General Public License バージョン 3 以降で配られています(licenses\CrashLogger-COPYING.txt)。
対応するソースコードは、次の場所で入手できます。
  https://github.com/alandtse/CrashLoggerSSE  (タグ v1.25.0、コミット $crashLoggerCommit)
この配布物の配布者は、求めがあれば、同じソースコードを提供します。
msdia140.dll は、Microsoft の Debug Interface Access SDK の再配布可能ファイルで、Crash Logger SSE の配布物に含まれているものです。
"@
[IO.File]::WriteAllText((Join-Path $lic 'CrashLogger-NOTICE.txt'), $notice, $utf8bom)
}

# ---- README ----
$lines = @()
$lines += "Skyshim $Edition(Skyrim Special Edition $game 用)と、一緒に配る SKSE プラグイン"
$lines += ''
$lines += "作成日: $(Get-Date -Format 'yyyy-MM-dd')"
$lines += ''
$lines += '■ 中身'
$lines += ''
$lines += 'Skyshim\'
foreach ($f in $skyshim) { $lines += '  ' + (Describe $f) }
$lines += ('  Skyshim は、SKSE を使わずに SkyUI と SKSE プラグインを動かすための実行環境です。ゲームの版は {0} だけに対応します。' -f $game)
$lines += ''
$lines += 'Data\Scripts\'
$lines += ('  Skyshim 用の Papyrus スクリプト {0} 個(SKSE のスクリプトの代わり)。' -f $pex.Count)
$lines += ''
$lines += 'Data\SKSE\Plugins\'
foreach ($f in $plugins) { $lines += '  ' + (Describe $f) }
$lines += ''
$lines += '  SSE Engine Fixes(作者: aers)      MIT ライセンス      licenses\EngineFixes-LICENSE.txt'
if ($WithCrashLogger) { $lines += '  Crash Logger SSE(作者: alandtse)  GPL-3.0 以降       licenses\CrashLogger-COPYING.txt、licenses\CrashLogger-NOTICE.txt' }
$lines += '  SSE Display Tweaks(作者: SlavicPotato) MIT ライセンス licenses\SSEDisplayTweaks-LICENSE.txt'
$lines += '  Skyshim が使う CommonLibSSE-NG       MIT ライセンス      licenses\CommonLibSSE-NG-LICENSE.txt'
$lines += ('  Skyshim 自身のライセンス: {0}' -f $skyshimLicenseNote)
$lines += ''
$lines += '■ 入っていないもの(別に用意する)'
$lines += ''
$lines += '  - Address Library for SKSE Plugins(必須。Skyshim と各プラグインが、ゲームの中の場所を知るのに使う)'
$lines += '      Data\SKSE\Plugins\version-1-5-97-0.bin(1.5.97 用)または versionlib-1-7-104-0.bin(1.7.104 用)'
$lines += '  - SkyUI(任意。Skyshim は SkyUI が SKSE に求める機能を持っている)'
$lines += '  - Bug Fixes SSE(ライセンスの表示が無く、作者の許可なしには同梱できない。入れる場合は、自分で Data\SKSE\Plugins に置く)'
$lines += '  - SSE Engine Fixes の「Part 2」(d3dx9_42.dll)は要らない。Skyshim が同じ役目(プリロード)をする。'
if (-not $WithCrashLogger) { $lines += '  - Crash Logger SSE は要らない。Skyshim がクラッシュの記録(下の crash-<日時>.log)を書く。入れても動く。' }
$lines += ''
$lines += '■ 入れ方(Mod Organizer 2)'
$lines += ''
$lines += '  1. Data\ フォルダの中身を、1 つの MOD として入れる(Scripts と SKSE\Plugins が MOD の直下に来る)。'
$lines += '  2. Skyshim\ フォルダを、好きな場所に置く(ゲームのフォルダの中でなくてよい)。'
$lines += '  3. MO2 の「実行ファイル」に skyshim_loader.exe を登録する。'
$lines += ('     バイナリ = Skyshim\skyshim_loader.exe、開始フォルダ = ゲームのフォルダ(SkyrimSE.exe がある場所)、引数 = ゲームのフォルダのパス(例: "E:\Games\Skyrim Special Edition")' )
$lines += '  4. Address Library を入れて有効にし、skyshim_loader.exe で起動する。skse64_loader.exe は使わない。'
$lines += ''
$lines += '■ 確認とログ'
$lines += ''
$lines += '  - Skyshim のログ: <ドキュメント>\My Games\Skyrim Special Edition\Skyshim\skyshim.log'
$lines += '      PLUGIN file=... status=loaded の行が、読み込んだプラグイン。PLUGINS_LOADED=<成功> of <全体>。'
$lines += '  - 各プラグインのログ: <ドキュメント>\My Games\Skyrim Special Edition\SKSE\'
$lines += '  - クラッシュしたとき: <ドキュメント>\My Games\Skyrim Special Edition\Skyshim\crash-<日時>.log'
$lines += '      例外の種類と場所、呼び出しの経路、レジスタとスタックの値(フォームの ID や名前、クラス名)、読み込まれている DLL と esp の一覧。'
$lines += '      経路にゲーム本体の関数名を出すには、Crash Logger 用に配られている SkyrimSE.pdb(実行ファイルと同じ GUID のもの)を Data\SKSE\Plugins に置く。'
$lines += '  - プラグインを読み込まずに起動したいとき: Skyshim のログのフォルダに noplugins.txt(中身は空)を置く。'
$lines += ''
$lines += '■ 確認した範囲'
$lines += ''
$lines += ('  - Skyrim Special Edition {0} で、この {1} つのプラグインと SkyUI を入れて、起動、ゲームの開始、セーブ、ロードまで。' -f $game, $(if ($WithCrashLogger) { 3 } else { 2 }))
$lines += '  - 各修正が実際に効いているかは、確認していない。'
[IO.File]::WriteAllText((Join-Path $dst 'README.txt'), ($lines -join "`r`n") + "`r`n", $utf8bom)

if ($Zip) {
    # PowerShell の変数名は大文字小文字を区別しないので、スイッチの $Zip とは別の名前にする。
    $zipPath = "$dst.zip"
    if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
    Compress-Archive -Path (Join-Path $dst '*') -DestinationPath $zipPath
    Write-Host "zip: $zipPath"
}
Write-Host "できた: $dst"
Get-ChildItem $dst -Recurse -File | ForEach-Object { '  {0} ({1:N0})' -f $_.FullName.Substring($dst.Length + 1), $_.Length }
