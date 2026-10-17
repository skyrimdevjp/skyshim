# scripts のスクリプトをコンパイルして .pex を作る。
#
# 1) 新規スクリプト($newNames)は、scripts の .psc をそのままコンパイルする。
# 2) バニラのスクリプト($vanillaNames)は、バニラの .psc をコピーして、
#    additions\<名前>.txt(自作の最小限の宣言)を末尾に足してからコンパイルする。
#    バニラの .psc は、このリポジトリに含めない(Creation Kit 付属のものを使う)。
#
# 使い方:
#   .\build_pex.ps1 -Compiler "<...>\Papyrus Compiler\PapyrusCompiler.exe" `
#                   -VanillaSource "<...>\Data\Source\Scripts" -Out "<出力先>"

param(
    [Parameter(Mandatory = $true)] [string] $Compiler,
    [Parameter(Mandatory = $true)] [string] $VanillaSource,
    [Parameter(Mandatory = $true)] [string] $Out,
    # 指定すると、SkyUI のスクリプト(sourcescripts)を、この追加宣言だけでコンパイルして、足りない関数が無いか確認する。
    [string] $SkyUISource = "",
    # 指定すると、そのフォルダの .psc(SexLab のスクリプトなど)を、この追加宣言だけでコンパイルして、足りない関数が無いか確認する。
    # -CheckImport は、そのコンパイルに要る、ほかの MOD のスクリプトのフォルダ(SkyUI、FNIS など。こちらはコンパイルしない)。
    [string[]] $CheckSource = @(),
    [string[]] $CheckImport = @()
)

# 新規のスクリプトと、バニラに宣言を足すスクリプト。
$newNames = @('SKSE', 'UI', 'Input', 'StringUtil', 'EquipSlot', 'Camera', 'ModEvent', 'ArmorAddon', 'ColorForm', 'NetImmerse', 'GameData')
$vanillaNames = @('Form', 'Game', 'Utility', 'Math', 'Actor', 'Armor', 'Weapon', 'Spell', 'Keyword',
    'Quest', 'Alias', 'ActiveMagicEffect', 'ObjectReference', 'Enchantment', 'Potion', 'Ingredient', 'Scroll', 'Race', 'ActorBase', 'FormList', 'Ammo')

$ErrorActionPreference = 'Stop'

# パスの書き間違い(余計な文字など)は、ビルドを始める前に止める。
foreach ($pair in @(@('-Compiler', $Compiler), @('-VanillaSource', $VanillaSource))) {
    if (-not (Test-Path -LiteralPath $pair[1])) { throw "$($pair[0]) のパスが存在しません: $($pair[1])" }
}
if ($SkyUISource -ne "" -and -not (Test-Path -LiteralPath $SkyUISource -PathType Container)) {
    throw "-SkyUISource のパスが存在しません: $SkyUISource"
}

# Papyrus のコンパイラは、日本語(UTF-8)のコメントを別の文字コードとして読み、直後の宣言を飲み込んでしまう。
# このリポジトリのソースのコメントは日本語なので、コンパイル用の一時コピーからは、コメントだけの行を取り除く。
function Remove-Comments([string] $path) {
    $lines = [IO.File]::ReadAllLines($path, [Text.Encoding]::UTF8) | Where-Object { $_ -notmatch '^\s*;' }
    return ($lines -join "`r`n") + "`r`n"
}
$here = $PSScriptRoot
$startDir = Get-Location
# 出力先は絶対パスにする(この先で作業フォルダを移すので、相対パスだと、コンパイルの出力と検証で別の場所を指す)。
if (-not [IO.Path]::IsPathRooted($Out)) { $Out = Join-Path $startDir $Out }  # 絶対パスに Join-Path すると、壊れたパスになる
$Out = [IO.Path]::GetFullPath($Out)
$work = Join-Path ([IO.Path]::GetTempPath()) ("skyshim_psc_" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $work, $Out | Out-Null

try {
    # バニラ + 追加宣言(UTF-8、BOM なし)
    foreach ($name in $vanillaNames) {
        $vanilla = Join-Path $VanillaSource "$name.psc"
        if (-not (Test-Path $vanilla)) { throw "バニラのソースが見つかりません: $vanilla" }
        $text = [IO.File]::ReadAllText($vanilla) + "`r`n" + (Remove-Comments (Join-Path $here "additions\$name.txt"))
        [IO.File]::WriteAllText((Join-Path $work "$name.psc"), $text, (New-Object Text.UTF8Encoding($false)))
    }
    # 新規スクリプト
    foreach ($name in $newNames) {
        [IO.File]::WriteAllText((Join-Path $work "$name.psc"), (Remove-Comments (Join-Path $here "$name.psc")), (New-Object Text.UTF8Encoding($false)))
    }

    # work を先頭に置く(追加済みの Form などを優先)。バニラの残りは、その後ろ。
    # コンパイラは、作業フォルダにある同名の .psc を、指定したファイルより先に使う。
    # 追加宣言を足した Form などが優先されるように、work フォルダを作業フォルダにする。
    Set-Location $work
    $flags = Join-Path $VanillaSource "TESV_Papyrus_Flags.flg"
    $import = "$work;$VanillaSource"
    $failed = 0
    foreach ($name in ($newNames + $vanillaNames)) {
        & $Compiler (Join-Path $work "$name.psc") "-f=$flags" "-i=$import" "-o=$Out" | Out-Null
        $pex = Join-Path $Out "$name.pex"
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path $pex)) { Write-Host "NG  $name" -ForegroundColor Red; $failed++ }
        else { Write-Host ("OK  {0}.pex ({1} bytes)" -f $name, (Get-Item $pex).Length) }
    }
    if ($failed -gt 0) { throw "$failed 個のスクリプトのコンパイルに失敗しました" }

    # 追加した宣言が、できた .pex に入っているか確認する(バニラの版が使われると、入らない)。
    $missing = 0
    foreach ($name in $vanillaNames) {
        $bytes = [IO.File]::ReadAllBytes((Join-Path $Out "$name.pex"))
        $strings = [Text.Encoding]::GetEncoding(28591).GetString($bytes)
        $declared = [regex]::Matches((Remove-Comments (Join-Path $here "additions\$name.txt")), '(?im)^\s*(?:\w+(?:\[\])?\s+)?Function\s+(\w+)') | ForEach-Object { $_.Groups[1].Value }
        foreach ($fn in $declared) {
            if ($strings.IndexOf($fn, [StringComparison]::OrdinalIgnoreCase) -lt 0) { Write-Host "NG  $name.pex に $fn がありません" -ForegroundColor Red; $missing++ }
        }
    }
    if ($missing -gt 0) { throw "追加した宣言が $missing 個、.pex に入っていません" }
    Write-Host "追加した宣言は、すべて .pex に入っています。"

    # SkyUI のスクリプトで確認する。追加済みの Form などがある work フォルダを、作業フォルダにする
    # (作業フォルダにバニラの Form.psc があると、そちらが優先されてしまうため)。
    if ($SkyUISource -ne "") {
        Set-Location $work
        $check = Join-Path $work "skyui_check"
        New-Item -ItemType Directory -Force $check | Out-Null
        $bad = 0
        $checked = 0
        # コンパイラは、診断メッセージを標準エラー出力に書く。ここでは、それを実行時エラーとして扱わない。
        $ErrorActionPreference = 'Continue'
        $sources = @(Get-ChildItem -LiteralPath $SkyUISource -Filter *.psc)
        if ($sources.Count -eq 0) { throw "-SkyUISource に .psc がありません: $SkyUISource" }
        foreach ($f in $sources) {
            $checked++
            $msg = & $Compiler $f.FullName "-f=$flags" "-i=$work;$SkyUISource;$VanillaSource" "-o=$check" 2>&1
            if (-not (Test-Path (Join-Path $check "$($f.BaseName).pex"))) {
                $bad++
                Write-Host "SkyUI NG  $($f.Name)" -ForegroundColor Red
                $msg | Where-Object { $_ -match "\(\d+,\d+\)" } | Select-Object -First 5 | ForEach-Object { Write-Host "    $_" }
            }
        }
        if ($bad -gt 0) { throw "SkyUI のスクリプト $bad 個がコンパイルできません(足りない SKSE の関数があります)" }
        Write-Host "SkyUI のスクリプト $checked 個は、すべてコンパイルできました。"
    }

    # ほかの MOD(SexLab など)のスクリプトで確認する。考え方は SkyUI の確認と同じ。
    if ($CheckSource.Count -gt 0) {
        foreach ($dir in $CheckSource + $CheckImport) {
            if (-not (Test-Path -LiteralPath $dir -PathType Container)) { throw "-CheckSource / -CheckImport のパスが存在しません: $dir" }
        }
        Set-Location $work
        $check = Join-Path $work "mod_check"
        New-Item -ItemType Directory -Force $check | Out-Null
        $importAll = (@($work) + $CheckSource + $CheckImport + @($VanillaSource)) -join ';'
        $bad = 0
        $checked = 0
        $ErrorActionPreference = 'Continue'
        foreach ($dir in $CheckSource) {
            foreach ($f in @(Get-ChildItem -LiteralPath $dir -Filter *.psc)) {
                $checked++
                $msg = & $Compiler $f.FullName "-f=$flags" "-i=$importAll" "-o=$check" 2>&1
                if (-not (Test-Path (Join-Path $check "$($f.BaseName).pex"))) {
                    $bad++
                    Write-Host "NG  $($f.Name)" -ForegroundColor Red
                    $msg | Where-Object { $_ -match "\(\d+,\d+\)" } | Select-Object -First 5 | ForEach-Object { Write-Host "    $_" }
                }
            }
        }
        if ($bad -gt 0) { throw "-CheckSource のスクリプト $bad 個がコンパイルできません(足りない SKSE の関数があります)" }
        Write-Host "-CheckSource のスクリプト $checked 個は、すべてコンパイルできました。"
    }
}
finally {
    Set-Location $startDir
    Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}
