# 実行ファイルの中の関数のアドレス(RVA)が、どのクラスの仮想関数表に載っているかを調べる。
# 「どこからも直接呼ばれていない関数」(= 仮想関数)で落ちたときに、関数の持ち主と、表の中の位置(何番目の仮想関数か)を知るのに使う。
#
# 使い方:
#   .\vtable_lookup.ps1 -Exe "<...>\SkyrimSE.exe" -Bin "<...>\version-1-5-97-0.bin" -Rva 0x289D30
#
# 結果の例:
#   RVA=0x1569B68 (.rdata) -> vtable id=235511 +0xE8 (slot 29)  VTABLE_TESObjectREFR
#   → 関数 0x289D30 は、TESObjectREFR の仮想関数表の 29 番目。CommonLib の include\RE\T\TESObjectREFR.h で「// 1D」の関数を探す。
#
# 仕組み: 仮想関数表には、関数の絶対アドレス(0x140000000 + RVA)が 8 バイトで並ぶ。そのバイト列を実行ファイルから探し、
# 見つかった位置を Address Library で引くと、直前の ID が、その表の ID になる(CommonLib の Offsets_VTABLE.h で名前が分かる)。

param(
    [Parameter(Mandatory = $true)] [string] $Exe,
    [Parameter(Mandatory = $true)] [string] $Bin,
    [Parameter(Mandatory = $true)] [string] $Rva,
    [string] $VtableHeader = (Join-Path $PSScriptRoot "..\third_party\CommonLibSSE-NG-MIT\include\RE\Offsets_VTABLE.h")
)

$ErrorActionPreference = 'Stop'
foreach ($p in $Exe, $Bin) { if (-not (Test-Path -LiteralPath $p)) { throw "パスが存在しません: $p" } }

$rvaValue = [Convert]::ToUInt64($Rva.Replace('0x', ''), 16)
$va = [uint64]0x140000000 + $rvaValue
$pattern = [BitConverter]::GetBytes($va)

$bytes = [IO.File]::ReadAllBytes($Exe)

# セクションの表(ファイルの位置 → RVA の変換に使う)
$pe = [BitConverter]::ToInt32($bytes, 0x3C)
$sectionCount = [BitConverter]::ToUInt16($bytes, $pe + 6)
$optionalSize = [BitConverter]::ToUInt16($bytes, $pe + 20)
$sectionBase = $pe + 24 + $optionalSize
$sections = @()
for ($i = 0; $i -lt $sectionCount; $i++) {
    $o = $sectionBase + 40 * $i
    $sections += [pscustomobject]@{
        Name    = [Text.Encoding]::ASCII.GetString($bytes, $o, 8).Trim([char]0)
        VA      = [BitConverter]::ToUInt32($bytes, $o + 12)
        RawSize = [BitConverter]::ToUInt32($bytes, $o + 16)
        Raw     = [BitConverter]::ToUInt32($bytes, $o + 20)
    }
}

# 8 バイトのパターンを探す(8 バイト境界だけ見れば十分)
$hits = @()
for ($i = 0; $i -le $bytes.Length - 8; $i += 8) {
    if ($bytes[$i] -ne $pattern[0] -or $bytes[$i + 1] -ne $pattern[1]) { continue }
    $match = $true
    for ($k = 2; $k -lt 8; $k++) { if ($bytes[$i + $k] -ne $pattern[$k]) { $match = $false; break } }
    if ($match) { $hits += $i }
}
if ($hits.Count -eq 0) { "見つかりません: 0x{0:X} を載せている表が無い(関数のアドレスが正しいか、先頭のアドレスかを確認)" -f $va; return }

$lookup = Join-Path $PSScriptRoot "addrlib_lookup.ps1"
$names = if (Test-Path -LiteralPath $VtableHeader) { [IO.File]::ReadAllLines($VtableHeader) } else { @() }

foreach ($off in $hits) {
    $s = $sections | Where-Object { $off -ge $_.Raw -and $off -lt ($_.Raw + $_.RawSize) } | Select-Object -First 1
    if (-not $s) { continue }
    $hitRva = $off - $s.Raw + $s.VA
    $r = & $lookup -Bin $Bin -Rva ("0x{0:X}" -f $hitRva)
    # "nearest id=235511 offset=0x1569A80 (+0xE8)" から ID と差を取り出す
    if ($r -match 'nearest id=(\d+) offset=0x([0-9A-F]+) \(\+0x([0-9A-F]+)\)') {
        $id = $Matches[1]; $delta = [Convert]::ToInt64($Matches[3], 16); $slot = [int]($delta / 8)
        $name = ($names | Where-Object { $_ -match "VTABLE_\w+\{.*REL::ID\($id\)" } | Select-Object -First 1)
        $name = if ($name) { ($name -replace '.*(VTABLE_\w+)\{.*', '$1') } else { "(Offsets_VTABLE.h に無い)" }
        "RVA=0x{0:X} ({1}) -> vtable id={2} +0x{3:X} (slot {4})  {5}" -f $hitRva, $s.Name, $id, $delta, $slot, $name
    } else {
        "RVA=0x{0:X} ({1}) -> {2}" -f $hitRva, $s.Name, $r
    }
}
