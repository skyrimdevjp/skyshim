# 内蔵 papyrusvm（Papyrus VM 調整）

Skyshim 本体にリンクされる自作モジュール。Nightfallstorm / PapyrusTweaks（GPL）のソースは含まない。

## 対応ランタイム

- **Skyrim SE 1.5.97 のみ**（`SKSE::RUNTIME_SSE_1_5_97`）
- **AE / VR は非対応**（実機検証とバイト署名が終わるまでインストール自体を拒否）

## 設定

`Data/SKSE/Plugins/SkyshimPapyrus.ini`

| キー | 意味 |
|------|------|
| `iMaxOpsPerFrame` | 0=無効。100=**パッチなし（バニラ等価）**。1–99 は読込後 **100 に正規化**。101–2000=有効 |
| `iStackDumpTimeoutMS` | -1=バニラ、0=無効、**5000=パッチなし（バニラ等価）**、その他 1–50000000 |
| `bFixToggleScriptsCommand` | **未検証のため INI true でも無視** |
| `bFixRecursionOverflow` | **未検証のため INI true でも無視** |
| `bPreferExternalPapyrusTweaks` | true かつ `PapyrusTweaks.dll` があるとき内蔵パッチを適用しない |

読込時に **適用値へ正規化**し、保存可能な場合は INI に書き戻す。`SI_FILE` かつファイル実在時はアクセス拒否等として **上書きしない**。

## max_ops 実装（第4回）

| 上限 | 方式 |
|------|------|
| 0 / 100（および 1–99→100） | パッチなし |
| 101–127 | 19 バイト列の **cmp imm8 のみ**変更 |
| 128–2000 | **27 バイト cave**：`inc r14d` / `cmp r14d,imm32` / `mov r8d,10760` / `jb rel32→loopHead` / `jmp rel32→loopExit`（**汎用レジスタ非使用**） |

サイトは `E9 rel32` + NOP で cave へ。全 rel32 は Prepare で範囲検証・逆算検証。

トランポリンは **MaxOps が 128 以上のときのみ**確保。

## stack_dump_timeout 実装

- `0x05` + imm32 LE の固定 5 バイト（`stack_dump_codegen`）
- **5000 ms はパッチしない**（バニラ `add eax,5000` のまま）

## C++ コード生成試験（オフライン）

```cmd
skyshim\build-se\papyrusvm_codegen_test.exe
```

| 項目 | 結果 |
|------|------|
| MaxOps 0/1/99/100/101/127/128/200/500/1000/2000/2001 の有効値・パッチ要否 | **PASS**（2026-12-22 ビルド） |
| cave サイズ 27・容量不足拒否・rel32 範囲外拒否・分岐逆算 | **PASS** |
| cave に mov rax 等のスクラッチ無し | **PASS** |
| Timeout 境界値・5000 無パッチ | **PASS** |
| SE `build-se-local.bat` | **PASS** |

## パッチ安全機構

- Validate → Prepare → Apply → Verify → Commit
- `VirtualProtect` 復元・`FlushInstructionCache` 失敗を検出
- `PAGE_EXECUTE`（読取不可）拒否
- ロールバック不能時 `STOP: PAPYRUS_VM unrecoverable rollback`（通常の install FAIL と区別）
- Commit 後にファイルログ失敗しても `g_active` / 外部 DLL スキップ判定はコミット済み結果のみ

## 実機試験（PR #1 第4回 §5）

**未実施 — PASS 扱い禁止。**

| # | 内容 | 状態 |
|---|------|------|
| 1 | 全機能 OFF 起動 | 未実施 |
| 2 | MaxOps のみ | 未実施 |
| 3 | StackDump のみ | 未実施 |
| 4 | 両方 ON（500 / 15000） | 未実施 |
| 5 | セーブ・ロード | 未実施 |
| 6 | 外部 DLL 優先設定 | 未実施 |
| 7 | MaxOps 100/200/500/1000 性能（P50/P95/P99、VM 時間） | 未実施 |