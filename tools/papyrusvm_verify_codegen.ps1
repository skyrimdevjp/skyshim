# 内蔵 papyrusvm が Prepare 段階で生成する機械語をオフライン再現し、バイト列と簡易逆アセンブルを出す。
# llvm-objdump が PATH にあれば disassemble する。
param(
    [uint32]$MaxOpsLimit = 500,
    [int]$StackDumpMs = 15000
)

$ErrorActionPreference = 'Stop'

function Add-EaxImm32([uint32]$Imm) {
    $u = [uint32]$Imm
    [byte[]]@(0x05, [byte]($u -band 0xFF), [byte](($u -shr 8) -band 0xFF), [byte](($u -shr 16) -band 0xFF), [byte](($u -shr 24) -band 0xFF))
}

function Build-MaxOpsCave([uint64]$CaveAddr, [uint32]$Limit, [uint64]$LoopHead, [uint64]$LoopExit) {
    $buf = [System.Collections.Generic.List[byte]]::new()
    $buf.AddRange([byte[]](0x41, 0xFF, 0xC6)) # inc r14d
    $buf.AddRange([byte[]](0x41, 0x81, 0xFE))
    $limBytes = [BitConverter]::GetBytes([uint32]$Limit)
    $buf.AddRange($limBytes)
    $buf.AddRange([byte[]](0x41, 0xB8, 0x08, 0x2A, 0x00, 0x00))
    $buf.AddRange([byte[]](0x0F, 0x82))
    $jbFrom = $CaveAddr + $buf.Count + 4
    $jbRel = [int32]($LoopHead - $jbFrom)
    $buf.AddRange([BitConverter]::GetBytes($jbRel))
    $buf.AddRange([byte[]](0xE9))
    $jmpFrom = $CaveAddr + $buf.Count + 4
    $jmpRel = [int32]($LoopExit - $jmpFrom)
    $buf.AddRange([BitConverter]::GetBytes($jmpRel))
    return [byte[]]$buf.ToArray()
}

function Build-MaxOpsInline([uint32]$Limit) {
    $vanilla = [byte[]](0x41,0xFF,0xC6,0x41,0x83,0xFE,0x64,0x41,0xB8,0x08,0x2A,0x00,0x00,0x0F,0x82,0x15,0xFC,0xFF,0xFF)
    if ($Limit -eq 100) { return $vanilla }
  if ($Limit -le 127) {
        $vanilla[6] = [byte]$Limit
        return $vanilla
    }
    throw 'inline only for 101-127; use cave for higher limits'
}

function Try-Disasm([byte[]]$Code, [string]$Label) {
    $llvm = Get-Command llvm-objdump -ErrorAction SilentlyContinue
    if (-not $llvm) {
        Write-Host "$Label`: (no llvm-objdump; hex only)"
        return
    }
    $tmp = [System.IO.Path]::GetTempFileName()
    try {
        [System.IO.File]::WriteAllBytes($tmp, $Code)
        Write-Host "`n=== $Label (llvm-objdump -d) ==="
        & llvm-objdump -D -b binary -m i386:x86-64 $tmp
    } finally {
        Remove-Item $tmp -Force -ErrorAction SilentlyContinue
    }
}

Write-Host "stack_dump_timeout bytes (ms=$StackDumpMs):"
$sd = Add-EaxImm32 ([uint32]$StackDumpMs)
Write-Host ($sd | ForEach-Object { '{0:X2}' -f $_ }) -join ' '
Try-Disasm $sd "add eax, imm32 ($StackDumpMs)"

$boundaryMs = @(-1, 0, 1, 127, 128, 5000, 15000, 50000000)
Write-Host "`nstack_dump boundary lengths (fixed 5 when patched):"
foreach ($m in $boundaryMs) {
    if ($m -lt 0 -or $m -eq 0) { Write-Host "  ms=$m => patch disabled (vanilla or off)"; continue }
    $eff = [Math]::Min($m, 50000000)
    $b = Add-EaxImm32 ([uint32]$eff)
    Write-Host "  ms=$m effective=$eff len=$($b.Length) hex=$(( $b | ForEach-Object { '{0:X2}' -f $_ }) -join ' ')"
}

Write-Host "`nmax_ops limit=$MaxOpsLimit"
if ($MaxOpsLimit -eq 100) {
    Write-Host "  mode=vanilla (no patch in skyshim)"
} elseif ($MaxOpsLimit -le 127) {
    $inline = Build-MaxOpsInline $MaxOpsLimit
    Write-Host "  mode=inline site bytes:" ($inline | ForEach-Object { '{0:X2}' -f $_ }) -join ' '
    Try-Disasm $inline "max_ops inline"
} else {
    # ダミー cave アドレス（rel32 検証用）。実機ではトランポリン割当アドレスで再計算する。
    $caveAddr = 0x00007FF000001000
    $loopHead = 0x00007FF612785C0
    $loopExit = 0x00007FF612785AB
    $cave = Build-MaxOpsCave $caveAddr $MaxOpsLimit $loopHead $loopExit
    Write-Host "  mode=cave ($($cave.Length) bytes) sample caveAddr=0x$($caveAddr.ToString('X'))"
    Write-Host ($cave | ForEach-Object { '{0:X2}' -f $_ }) -join ' '
    Try-Disasm $cave "max_ops cave"
    $site = New-Object byte[] 19
    $site[0] = 0xE9
    $rel = [int32]($caveAddr - (0x00007FF61278598 + 5))
    [BitConverter]::GetBytes($rel).CopyTo($site, 1)
    for ($i=5; $i -lt 19; $i++) { $site[$i] = 0x90 }
    Write-Host "  expected site prefix (E9+NOP):" ($site | ForEach-Object { '{0:X2}' -f $_ }) -join ' '
}