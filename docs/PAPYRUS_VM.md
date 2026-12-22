# 内蔵 papyrusvm（Papyrus VM 調整）

## 機械語方針（第4回承認・変更なし）

- **MaxOps 128+**: 27 バイト cave（`jb`/`jmp` rel32 のみ）
- **StackDump**: 固定 5 バイト `add eax, imm32`

## 自動試験（第5回）

```cmd
skyshim\build-se\papyrusvm_codegen_test.exe
skyshim\build-se\papyrusvm_post_commit_test.exe
skyshim\build-se\papyrusvm_patch_memory_test.exe
```

| 試験 | 結果 |
|------|------|
| `papyrusvm_codegen_test` | **PASS** 2026-12-22 |
| `papyrusvm_post_commit_test`（コミット後ログ失敗模擬含む） | **PASS** 2026-12-22 |
| `papyrusvm_patch_memory_test`（書込・保護復元・復元バイト） | **PASS** 2026-12-22 |
| SE `build-se-local.bat` | **PASS** 2026-12-22 |

## コミット後状態（第5回）

- `tx.Commit()` 直後に `CommitPatchInstallState()` で **外部 DLL スキップ判定を固定**
- ログは try-catch 外。コミット後の `MarkAppliedPatchesRolledBack` は **無視**（Applied のまま）
- 復元不能時は `HaltIfUnrecoverablePatchState` → **`TerminateProcess`**（署名不一致・未対応ランタイムでは停止しない）

## 実機試験（PR #1 第5回 §5）

**未実施 — PASS 禁止**

| 項目 | 状態 |
|------|------|
| 全機能 OFF / 個別 ON / 両方 ON（500, 15000） | 未実施 |
| 起動・セーブ・ロード・継続 | 未実施 |
| 外部 DLL 優先 | 未実施 |
| 旧 INI 未検証 true 無視 | 未実施 |
| MaxOps 100/200/500/1000 性能（P50/P95/P99、VM 時間） | 未実施 |
| 既定 500 の妥当性 | 未実施 |