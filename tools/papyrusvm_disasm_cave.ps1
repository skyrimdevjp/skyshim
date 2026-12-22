# 非推奨: papyrusvm_verify_codegen.ps1 を使用すること（生成バイト列を再現・逆アセンブル）。
param([uint32]$Limit = 500)
& (Join-Path $PSScriptRoot 'papyrusvm_verify_codegen.ps1') -MaxOpsLimit $Limit