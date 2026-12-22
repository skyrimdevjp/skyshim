# max_ops 用コードケーブル（r11 分岐）をオフラインで生成し、バイト列を表示する。
# llvm-objdump が PATH にある場合は簡易逆アセンブルする。
param(
    [uint32]$Limit = 500
)

$ErrorActionPreference = 'Stop'
$py = 'C:\bin\python\python.exe'
if (-not (Test-Path $py)) { $py = 'python' }

$script = @"
import struct, subprocess, tempfile, os
limit = $Limit
# 手元で Xbyak 相当の長さ確認はビルド成果に依存するため、
# ここでは SE 1.5.97 の max_ops 署名のみ再表示（パッチ適用前検証用）。
vanilla = bytes.fromhex('41ffc64183fe6441b8082a00000f8215fcffff')
print('SE 1.5.97 max_ops vanilla (%d bytes):' % len(vanilla))
print(vanilla.hex())
"@

& $py -c $script