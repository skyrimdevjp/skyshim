# Skyshim の配布物を作る。Skyshim(ローダーと DLL、スクリプト)と、別の DLL のまま一緒に配る SKSE プラグイン
# (SSE Display Tweaks)を、ライセンス文と説明書(README.txt)と一緒に、1 つのフォルダにまとめる。
# SSE Engine Fixes は、SE(1.5.97)用の Skyshim に内蔵している(src\enginefixes)ので、DLL は入れない。設定ファイル(EngineFixes.toml)だけ入れる。
# Bug Fixes SSE 6 も、作者の許可を得て SE 用の Skyshim に内蔵している(src\bugfixes)。設定ファイル(BugFixesSSE.json)だけ入れる。
# クラッシュの記録は Skyshim 自身が書く(crash-<日時>.log)ので、Crash Logger SSE(GPL)は普段は入れない(-WithCrashLogger で入れられる)。
#
# 使い方(PowerShell。このファイルは BOM 付き UTF-8 で保存する):
#   .\scripts\make_package.ps1                      # SE(1.5.97)用。build-se の成果物と、MO2 の MOD フォルダの DLL を使う
#   .\scripts\make_package.ps1 -Edition AE          # 1.7.104 用。Engine Fixes は内蔵していない(設定ファイルも入れない)
#   .\scripts\make_package.ps1 -Zip                 # できたフォルダを .zip にもする
#   .\scripts\make_package.ps1 -WithCrashLogger     # Crash Logger SSE も入れる(GPL の文とソースの入手先を添える)
#
# 出力: dist\Skyshim-<版>-<日付>\(git の対象外)。中身は README.txt に書く。
# 入れないもの: Address Library(別途入れてもらう)、SkyUI。
param(
    [ValidateSet('SE', 'AE')] [string] $Edition = 'SE',
    [string] $OutRoot = '',
    [string] $EngineFixesConfigDir = 'E:\work\work_skyrim\src\SE\EngineFixesSkyrim64\Skyrim\Data\SKSE\Plugins',   # EngineFixes.toml と EngineFixes_SNCT.ini(Engine Fixes のリポジトリのもの)
    [string] $CrashLoggerDir = 'E:\work\work_skyrim\mod_se\mods\0000(CDT)CrashLogger\SKSE\Plugins',
    [string] $DisplayTweaksDir = 'E:\work\work_skyrim\mod_se\mods\0000(CDT)SSE Display Tweaks\SKSE\Plugins',
    [string] $SourceRoot = 'E:\work\work_skyrim\src\SE',   # SE のプラグインのソース(2026-10-07 に src\SE へ移った)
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
# powerofthree's Tweaks は、SE(1.5.97)用の Skyshim だけに内蔵している(src\po3tweaks)。中継用の po3_Tweaks.dll(GetFormEditorID を skyshim.dll へ転送するだけ)を同じフォルダに置く。
$builtInPo3Tweaks = ($Edition -eq 'SE')
if ($builtInPo3Tweaks) { $skyshim += CopyTo (Join-Path $build 'po3_Tweaks.dll') (Join-Path $dst 'Skyshim') }
# 内蔵の Scrambled Bugs と Actor Limit Fix(KernalsEgg)は skyshim_kernalsegg.dll に入っている(問題 61)。skyshim.dll と同じフォルダに置く。SE 用だけ。
if ($Edition -eq 'SE') { $skyshim += CopyTo (Join-Path $build 'skyshim_kernalsegg.dll') (Join-Path $dst 'Skyshim') }
# SKSE Menu Framework の SDK で作ったプラグインの設定画面(src\menuframework)。AE 用でも、プラグインを読み込めるように DLL は入れる(画面は出ない)。
$menuFramework = ($Edition -eq 'SE')
$skyshim += CopyTo (Join-Path $build 'skyshim_menuframework.dll') (Join-Path $dst 'Skyshim')
$pex = Get-ChildItem (Need (Join-Path $build 'Scripts')) -Filter *.pex
if ($pex.Count -lt 32) { throw ".pex が 32 個ない($($pex.Count) 個)。scripts\build_pex.ps1 で作る(docs\BUILD.md の 8 章)" }
New-Item -ItemType Directory -Force (Join-Path $dst 'Data\Scripts') | Out-Null
$pex | Copy-Item -Destination (Join-Path $dst 'Data\Scripts') -Force
# 内蔵の po3 Tweaks の Papyrus スクリプト(po3_Tweaks.IsTweakInstalled の宣言。po3 Tweaks のリポジトリのもの)。
if ($builtInPo3Tweaks) { Copy-Item (Need (Join-Path $repo 'src\po3tweaks\Skyrim\Data\scripts\po3_Tweaks.pex')) (Join-Path $dst 'Data\Scripts') -Force }
# 中身の無い EngineFixes.dll(src\enginefixes\stub)。Community Shaders などの「Data\SKSE\Plugins\EngineFixes.dll があるか」の確認を通す(問題 68)。
$skyshim += CopyTo (Join-Path $build 'EngineFixes.dll') (Join-Path $dst 'Data\SKSE\Plugins')

# ---- 一緒に配る SKSE プラグイン ----
$plugDir = Join-Path $dst 'Data\SKSE\Plugins'
$plugins = @()
$builtInEngineFixes = $true   # SE(1.5.97)用も AE(1.7.104)用も、Engine Fixes と Bug Fixes SSE を内蔵している。AE は、Engine Fixes の一部を入れていない(docs\BUILD.md の 10.13)
# 内蔵の Engine Fixes の設定ファイル(DLL と EngineFixes_preload.txt は要らない)。
if ($builtInEngineFixes) { foreach ($f in 'EngineFixes.toml', 'EngineFixes_SNCT.ini') { $plugins += CopyTo (Join-Path $EngineFixesConfigDir $f) $plugDir } }
# 内蔵の Bug Fixes SSE の設定ファイル(作者のリポジトリの、1.5.97 用のコミット 1183d0b のもの)。
if ($builtInEngineFixes) {
    $bfText = (git -C (Need (Join-Path $SourceRoot 'SKSE64Plugins')) show '1183d0b:BugFixesSSE/BugFixesSSE.json') -join "`r`n"
    if ([string]::IsNullOrWhiteSpace($bfText)) { throw 'BugFixesSSE.json を取り出せない(SKSE64Plugins のコミット 1183d0b)' }
    $bfJson = Join-Path $plugDir 'BugFixesSSE.json'
    [IO.File]::WriteAllText($bfJson, $bfText + "`r`n", (New-Object System.Text.UTF8Encoding($false)))
    $plugins += Get-Item $bfJson
}
# 内蔵の Scrambled Bugs の設定ファイル(作者のリポジトリの、1.5.97 用のコミット 1183d0b のもの。src\scrambledbugs に写してある)。SE 用だけ。
# 無いと、元と同じく、全部の修正が無効になる。
$builtInScrambledBugs = ($Edition -eq 'SE')
if ($builtInScrambledBugs) { $plugins += CopyTo (Join-Path $repo 'src\scrambledbugs\ScrambledBugs.json') $plugDir }
# 内蔵の Actor Limit Fix の設定ファイル(作者のリポジトリの 1183d0b のもの。src\actorlimitfix に写してある)。SE 用だけ。
$builtInActorLimitFix = ($Edition -eq 'SE')
if ($builtInActorLimitFix) { $plugins += CopyTo (Join-Path $repo 'src\actorlimitfix\ActorLimitFix.json') $plugDir }
if ($menuFramework) {
    $menuSource = Join-Path $repo 'third_party\SKSE-Menu-Framework-SDK-MIT'
    $plugins += CopyTo (Join-Path $repo 'sdk\menuframework\SkyshimMenuFramework.ini') $plugDir
    foreach ($f in 'fa-solid-900.ttf', 'fa-regular-400.ttf', 'fa-brands-400.ttf') { $plugins += CopyTo (Join-Path $menuSource "fonts\$f") (Join-Path $plugDir 'Fonts') }
}
if ($WithCrashLogger) { foreach ($f in 'CrashLogger.dll', 'msdia140.dll') { $plugins += CopyTo (Join-Path $CrashLoggerDir $f) $plugDir } }
# 内蔵の SSE Display Tweaks は SE 用だけ(AE 用の DLL では、頼まれても off)。既定で有効かは、runtime.cpp の値に合わせる。
$builtInDisplayTweaks = ($Edition -eq 'SE')
$displayTweaksSwitch = [regex]::Match([IO.File]::ReadAllText((Join-Path $repo 'src\runtime.cpp')), 'constexpr bool kDisplayTweaksByDefault = (true|false);')
if (-not $displayTweaksSwitch.Success) { throw 'src\runtime.cpp に kDisplayTweaksByDefault が見つからない' }
$displayTweaksByDefault = $displayTweaksSwitch.Groups[1].Value -eq 'true'
foreach ($f in 'SSEDisplayTweaks.dll', 'SSEDisplayTweaks.ini') { $plugins += CopyTo (Join-Path $DisplayTweaksDir $f) $plugDir }

# ---- ライセンス文 ----
$lic = Join-Path $dst 'licenses'
New-Item -ItemType Directory -Force $lic | Out-Null
if ($builtInEngineFixes) { Copy-Item (Need (Join-Path $repo 'src\enginefixes\LICENSE')) (Join-Path $lic 'EngineFixes-LICENSE.txt') }
if ($builtInPo3Tweaks) { Copy-Item (Need (Join-Path $repo 'src\po3tweaks\LICENSE')) (Join-Path $lic 'po3Tweaks-LICENSE.txt') }
Copy-Item (Need (Join-Path $repo 'third_party\imgui-amateras\LICENSE.txt')) (Join-Path $lic 'DearImGui-LICENSE.txt')
Copy-Item (Need (Join-Path $repo 'third_party\SKSE-Menu-Framework-SDK-MIT\LICENSE')) (Join-Path $lic 'SKSE-Menu-Framework-SDK-LICENSE.txt')
if ($menuFramework) { Copy-Item (Need (Join-Path $menuSource 'fonts\FontAwesome-LICENSE.txt')) (Join-Path $lic 'FontAwesome-LICENSE.txt') }
# skyshim.dll に静的に入っているライブラリ(vcpkg)の著作権表示。
$thirdParty = @()
foreach ($d in Get-ChildItem (Need (Join-Path $build 'vcpkg_installed\x64-windows-static-md\share')) -Directory) {
    $c = Join-Path $d.FullName 'copyright'
    if ($d.Name -like 'vcpkg-*' -or -not (Test-Path $c)) { continue }
    # AE 用の DLL には、Engine Fixes とその依存(xbyak、safetyhook、zydis、zycore、tbb)は入っていない。
    if (-not $builtInEngineFixes -and $d.Name -in 'xbyak', 'safetyhook', 'zydis', 'zycore', 'tbb') { continue }
    # AE 用の DLL には、po3 Tweaks とその依存(simpleini、boost)は入っていない。
    if (-not $builtInPo3Tweaks -and ($d.Name -eq 'simpleini' -or $d.Name -like 'boost*')) { continue }
    Copy-Item $c (Join-Path $lic ('{0}-copyright.txt' -f $d.Name))
    $thirdParty += $d.Name
}
if ($WithCrashLogger) { Copy-Item (Need (Join-Path $SourceRoot 'CrashLoggerSSE\COPYING')) (Join-Path $lic 'CrashLogger-COPYING.txt') }
Copy-Item (Need (Join-Path $SourceRoot 'SSEDisplayTweaks\LICENSE')) (Join-Path $lic 'SSEDisplayTweaks-LICENSE.txt')
Copy-Item (Need (Join-Path $repo 'third_party\CommonLibSSE-NG-MIT\LICENSE')) (Join-Path $lic 'CommonLibSSE-NG-LICENSE.txt')
# OSD の組み込みのフォント(skyshim.dll の中)。
Copy-Item (Need (Join-Path $repo 'third_party\SSEDisplayTweaks-MIT\DroidSans-LICENSE.txt')) (Join-Path $lic 'DroidSans-LICENSE.txt')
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
if ($builtInEngineFixes) {
    $lines += '  SSE Engine Fixes 7.0.20(作者: aers、MIT ライセンス)と同じ修正を、skyshim.dll の中に持っています(EngineFixes.dll は要りません)。'
    $lines += '  Bug Fixes SSE(作者: KernalsEgg)と同じ修正も、作者の許可を得て、skyshim.dll の中に持っています(BugFixesSSE.dll は要りません)。'
    if ($Edition -eq 'AE') {
        $lines += '  1.7.104 用では、Engine Fixes の修正のうち、ゲームの構造体の配置を 1.7.104 で確かめられていないもの(約 25 個)を入れていません。'
        $lines += '  入れなかったものは、skyshim.log の「ENGINE_FIXES held back on 1.7.104」の行に並びます(メモリの割り当ての差し替えと、命令の書き換えだけの修正は入っています)。'
    }
    if ($builtInPo3Tweaks) {
        $lines += '  powerofthree''s Tweaks 1.16.0(作者: powerofthree、MIT ライセンス)と同じ修正も、skyshim.dll の中に持っています(po3 Tweaks の po3_Tweaks.dll は要りません)。'
        $lines += '  Skyshim\po3_Tweaks.dll は中継用の小さな DLL で、ほかの MOD が po3 Tweaks の EditorID の記録(GetFormEditorID)を使えるようにします。skyshim.dll と同じフォルダに置いてください。'
        $lines += '  設定ファイルは po3 Tweaks と同じ Data\SKSE\Plugins\po3_Tweaks.ini(無ければ、最初の起動で既定値のものができる)。ログは Skyshim のログのフォルダの po3_Tweaks.log。'
    }
    if ($builtInScrambledBugs) {
        $lines += '  Scrambled Bugs 17(作者: KernalsEgg)と同じ修正も、作者の許可を得て、skyshim.dll の中に持っています(ScrambledBugs.dll は要りません)。'
        $lines += '  セーブへの保存(.skse)も、ScrambledBugs.dll のときと同じ形で行います。'
        $lines += '  Scrambled Bugs と Actor Limit Fix の本体は Skyshim\skyshim_kernalsegg.dll にあります。skyshim.dll と同じフォルダに置いてください(SKSE プラグインではありません)。'
    }
    if ($builtInActorLimitFix) {
        $lines += '  Actor Limit Fix 5(作者: KernalsEgg)と同じ修正も、作者の許可を得て、skyshim.dll の中に持っています(ActorLimitFix.dll は要りません)。'
    }
    $lines += '  クラッシュの記録(Crash Logger に当たるもの)も、skyshim.dll が書きます。'
} else {
    $lines += '  クラッシュの記録(Crash Logger に当たるもの)は、skyshim.dll が書きます。SSE Engine Fixes の内蔵は、1.5.97 用だけです(この版には入っていません)。'
}
if ($menuFramework) {
    $lines += '  Skyshim\skyshim_menuframework.dll は、MOD の設定画面を出します。Skyshim のメニューの SDK で作られた MOD が使います。skyshim.dll と同じフォルダに置いてください(SKSE プラグインではありません)。'
    $lines += '  SKSE Menu Framework(SKSEMenuFramework.dll)用に作られた MOD は、そのままでは使えません。MOD の側を、Skyshim の SDK でビルドし直す必要があります。'
} else {
    $lines += '  Skyshim\skyshim_menuframework.dll は、Skyshim のメニューの SDK で作られた MOD を読み込むためのものです。この版では、設定画面は出ません。skyshim.dll と同じフォルダに置いてください。'
}
$lines += ''
$lines += 'Data\Scripts\'
$lines += ('  Skyshim 用の Papyrus スクリプト {0} 個(SKSE のスクリプトの代わり)。' -f $pex.Count)
$lines += ''
$lines += 'Data\SKSE\Plugins\'
foreach ($f in $plugins) { $lines += '  ' + (Describe $f) }
$lines += ''
if ($builtInEngineFixes) {
    $lines += '  EngineFixes.toml は、内蔵の Engine Fixes の設定ファイル(Engine Fixes のものと同じ書式・同じキー。無ければ既定値)。'
    $lines += '  EngineFixes_SNCT.ini は、MOD が足したサウンドの種類の音量の保存先(最初は空)。'
    $lines += '  BugFixesSSE.json は、内蔵の Bug Fixes SSE の設定ファイル(Bug Fixes SSE のものと同じ。無ければ 4 つの修正がすべて有効)。'
    if ($builtInScrambledBugs) { $lines += '  ScrambledBugs.json は、内蔵の Scrambled Bugs の設定ファイル(Scrambled Bugs 17 のものと同じ。無ければ、元と同じく全部の修正が無効)。' }
    if ($builtInActorLimitFix) { $lines += '  ActorLimitFix.json は、内蔵の Actor Limit Fix の設定ファイル(Actor Limit Fix 5 のものと同じ。上限の数をここで変える)。' }
    $lines += ''
    $lines += '  SSE Engine Fixes(作者: aers。skyshim.dll に内蔵) MIT ライセンス licenses\EngineFixes-LICENSE.txt'
    $lines += '  Bug Fixes SSE(作者: KernalsEgg。skyshim.dll に内蔵) 作者の許可を得て取り込んだもの(公開のライセンスの表示は無い)'
    if ($builtInPo3Tweaks) { $lines += '  powerofthree''s Tweaks(作者: powerofthree。skyshim.dll に内蔵) MIT ライセンス licenses\po3Tweaks-LICENSE.txt' }
    if ($builtInScrambledBugs) { $lines += '  Scrambled Bugs(作者: KernalsEgg。skyshim.dll に内蔵) 作者の許可を得て取り込んだもの(公開のライセンスの表示は無い)' }
    if ($builtInActorLimitFix) { $lines += '  Actor Limit Fix(作者: KernalsEgg。skyshim.dll に内蔵) 作者の許可を得て取り込んだもの(公開のライセンスの表示は無い)' }
}
if ($menuFramework) {
    $lines += '  SkyshimMenuFramework.ini は、MOD の設定画面の設定ファイル(開くキー、見た目、文字の大きさなど)。Fonts\ は、設定画面のアイコンの文字。'
    $lines += '  Font Awesome Free(Fonts\ のフォント)  SIL Open Font License 1.1  licenses\FontAwesome-LICENSE.txt'
}
$lines += '  SKSE Menu Framework SDK(作者: Thiago Kaique。API を移植) MIT ライセンス licenses\SKSE-Menu-Framework-SDK-LICENSE.txt'
$lines += '  Dear ImGui(作者: Omar Cornut。skyshim_menuframework.dll に内蔵) MIT ライセンス licenses\DearImGui-LICENSE.txt'
if ($WithCrashLogger) { $lines += '  Crash Logger SSE(作者: alandtse)  GPL-3.0 以降       licenses\CrashLogger-COPYING.txt、licenses\CrashLogger-NOTICE.txt' }
$lines += '  SSE Display Tweaks(作者: SlavicPotato) MIT ライセンス licenses\SSEDisplayTweaks-LICENSE.txt'
$lines += '  Skyshim が使う CommonLibSSE-NG       MIT ライセンス      licenses\CommonLibSSE-NG-LICENSE.txt'
$lines += '  Droid Sans(skyshim.dll に入っているフォント)  Apache License 2.0  licenses\DroidSans-LICENSE.txt'
$lines += ('  skyshim.dll に入っているライブラリの著作権表示: licenses\<名前>-copyright.txt({0})' -f ($thirdParty -join '、'))
$lines += ('  Skyshim 自身のライセンス: {0}' -f $skyshimLicenseNote)
$lines += ''
$lines += '■ 入っていないもの(別に用意する)'
$lines += ''
$lines += '  - Address Library for SKSE Plugins(必須。Skyshim と各プラグインが、ゲームの中の場所を知るのに使う)'
$lines += '      Data\SKSE\Plugins\version-1-5-97-0.bin(1.5.97 用)または versionlib-1-7-104-0.bin(1.7.104 用)'
$lines += '  - SkyUI(任意。Skyshim は SkyUI が SKSE に求める機能を持っている)'
if ($builtInEngineFixes) {
    $lines += '  - Bug Fixes SSE(BugFixesSSE.dll)は要らない。同じ修正を Skyshim が内蔵している。BugFixesSSE.dll が入っていても、読み込まない。'
} else {
    $lines += '  - Bug Fixes SSE(この版では内蔵していない。1.7.104 で動く BugFixesSSE.dll があれば、自分で Data\SKSE\Plugins に置く)'
}
if ($builtInEngineFixes) {
    $lines += '  - SSE Engine Fixes(EngineFixes.dll と「Part 2」の d3dx9_42.dll)は要らない。同じ修正を Skyshim が内蔵している。'
    $lines += '      EngineFixes.dll が Data\SKSE\Plugins に入っていても、読み込まない(同じ場所を 2 回書き換えないため)。'
    $lines += '      ただし、ゲームのフォルダに d3dx9_42.dll(プリローダー)と EngineFixes.dll の両方があるときは、そちらに任せて、内蔵のものは止まる。'
} else {
    $lines += '  - SSE Engine Fixes(この版では内蔵していない。1.7.104 で動く EngineFixes.dll があれば、Data\SKSE\Plugins に置く。「Part 2」の d3dx9_42.dll は要らない)'
}
if (-not $WithCrashLogger) { $lines += '  - Crash Logger SSE は要らない。Skyshim がクラッシュの記録(下の crash-<日時>.log)を書く。入れても動く。' }
$lines += ''
$lines += '■ 入れ方(Mod Organizer 2)'
$lines += ''
$lines += '  1. Data\ フォルダの中身を、1 つの MOD として入れる(Scripts と SKSE\Plugins が MOD の直下に来る)。'
$lines += '  2. Skyshim\ フォルダを、好きな場所に置く(ゲームのフォルダの中でなくてよい)。'
$lines += '     ただし、パスに日本語などの ASCII 以外の文字を含まない場所にする(例: E:\Games\Skyshim)。日本語を含むと、'
$lines += '     Crash Logger SSE がクラッシュの記録を書けなくなる(「bad conversion」で止まる)。Skyshim 自身の記録は影響を受けない。'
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
if ($builtInEngineFixes) {
    $lines += '  - 内蔵の Engine Fixes のログ: <ドキュメント>\My Games\Skyrim Special Edition\Skyshim\EngineFixes.log(入れた修正が 1 行ずつ出る)'
    $lines += '      skyshim.log には ENGINE_FIXES=PASS(有効)か ENGINE_FIXES=off(理由つき)が出る。'
    $lines += '  - 内蔵の Engine Fixes を止めたいとき: Skyshim のログのフォルダに noenginefixes.txt(中身は空)を置く(そのときは、EngineFixes.dll があれば、それが読み込まれる)。'
    $lines += '      個々の修正は、Data\SKSE\Plugins\EngineFixes.toml で切り替える。'
    $lines += '  - 内蔵の Bug Fixes SSE: skyshim.log に BUG_FIXES=PASS(入った修正が 1/0 で並ぶ)か BUG_FIXES=off(理由つき)が出る。'
    $lines += '      止めたいときは、Skyshim のログのフォルダに nobugfixes.txt(中身は空)を置く。個々の修正は、Data\SKSE\Plugins\BugFixesSSE.json で切り替える。'
}
if ($builtInPo3Tweaks) {
    $lines += '  - 内蔵の powerofthree''s Tweaks: skyshim.log に PO3_TWEAKS=PASS が出る。入れた修正は Skyshim のログのフォルダの po3_Tweaks.log。'
    $lines += '      止めたいときは、Skyshim のログのフォルダに nopo3tweaks.txt(中身は空)を置く(そのときは、po3_Tweaks.dll があれば、それが読み込まれる)。'
}
if ($menuFramework) {
    $lines += '  - MOD の設定画面: 対応する MOD を入れると、F1 で開く(Esc で閉じる)。対応する MOD が無ければ、何もしない。skyshim.log に MENU_FRAMEWORK=PASS か off(理由つき)が出る。'
    $lines += '      止めたいときは、Skyshim のログのフォルダに nomenuframework.txt(中身は空)を置く(MOD は動き、設定画面だけが出ない)。'
}
if ($builtInDisplayTweaks) {
    $lines += '  - SSE Display Tweaks: 外部の SSEDisplayTweaks.dll と、skyshim.dll の中の内蔵版があり、どちらか片方だけが動く。設定はどちらも SSEDisplayTweaks.ini(と SSEDisplayTweaks_custom.ini)。'
    if ($displayTweaksByDefault) {
        $lines += '      普段は内蔵版が動き、外部の DLL は読み込まない。'
    } else {
        $lines += '      普段は外部の DLL が動く。内蔵版は確認中なので、試すときだけ、Skyshim のログのフォルダに displaytweaks.txt(中身は空)を置く。そのとき、外部の DLL は読み込まない。'
    }
    $lines += '      内蔵版を止めるには、同じフォルダに nodisplaytweaks.txt(中身は空)を置く(displaytweaks.txt より優先)。次の起動から、外部の DLL に戻る。'
    $lines += '      内蔵版が起動時の準備に失敗したときも、ゲームのコードを元に戻して、外部の DLL を読み込む。skyshim.log の DISPLAY_TWEAKS=PASS(内蔵版が有効)か DISPLAY_TWEAKS=off(理由つき)で分かる。'
    $lines += '      起動した後に問題が起きると DISPLAY_TWEAKS=passive になり、その回はゲームの元の表示で続ける(外部の DLL は読み込まない)。'
}
if ($builtInScrambledBugs) {
    $lines += '  - 内蔵の Scrambled Bugs: skyshim.log に PLUGIN file=ScrambledBugs (built-in) ... status=loaded が出る。設定とセーブ・ロードの記録は Skyshim のログのフォルダの ScrambledBugs.log。'
    $lines += '      止めたいときは、Skyshim のログのフォルダに noscrambledbugs.txt(中身は空)を置く(そのときは、ScrambledBugs.dll があれば、それが読み込まれる)。'
}
if ($builtInActorLimitFix) {
    $lines += '  - 内蔵の Actor Limit Fix: skyshim.log に PLUGIN file=ActorLimitFix (built-in) ... status=loaded が出る。設定の記録は Skyshim のログのフォルダの ActorLimitFix.log。'
    $lines += '      止めたいときは、Skyshim のログのフォルダに noactorlimitfix.txt(中身は空)を置く(そのときは、ActorLimitFix.dll があれば、それが読み込まれる)。'
}
$lines += ''
$lines += '■ 確認した範囲'
$lines += ''
if ($builtInEngineFixes) {
    if ($Edition -eq 'AE') {
        $lines += ('  - Skyrim Special Edition {0} で、内蔵の Engine Fixes(確かめた分だけ)と Bug Fixes SSE を入れて、起動、小さい試験用のセルでのゲームの開始、セーブ、ロード、終了まで。' -f $game)
        $lines += '    広いセル(Riverwood)での確認と、同梱のプラグインとの組み合わせは、この版では確認できていない。'
    } else {
        $lines += ('  - Skyrim Special Edition {0} で、内蔵の Engine Fixes(入れた修正の一覧が、EngineFixes.dll 7.0.20 のログと同じ)、内蔵の Bug Fixes SSE(書き換えた命令列が、BugFixesSSE.dll 6 が書くものと同じ)と、同梱のプラグインで、起動、ゲームの開始、セーブ、ロードまで。' -f $game)
    }
} else {
    $lines += ('  - Skyrim Special Edition {0} で、起動、ゲームの開始、セーブ、ロードまで(確認用のプラグインで)。同梱のプラグインは、この版では確認していない。' -f $game)
}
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
