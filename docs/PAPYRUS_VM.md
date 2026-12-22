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

## 外部 `PapyrusTweaks.dll`（第5〜6回）

- `bPreferExternalPapyrusTweaks=true` かつ DLL 存在時、内蔵 max_ops / stack_dump を適用しない
- 内蔵が **コミット済み Applied** のパッチを持つとき、実行時に外部 DLL のロードをスキップ（`SetSkipped`）
- **`ShouldSkipExternalPapyrusTweaks()`** は **コミット後のスナップショットのみ**参照（未コミット時は常に false）
- `runtime.cpp` のスキップ判定は **`Install` の戻り値に依存しない**
- コミット後の `SkyshimPapyrus.log` 作成失敗・例外でもスナップショットは変わらず、重複パッチや FAILED への降格をしない

無効化: `nopapyrusvm.txt` / `SKYSHIM_NO_PAPYRUS_VM`（互換で `nopyrustweaks.txt` 等も可）。

## max_ops 実装（承認済み・27B）

| 上限 | 方式 |
|------|------|
| 0 / 100（および 1–99→100） | パッチなし |
| 101–127 | 19 バイト列の **cmp imm8 のみ**変更 |
| 128–2000 | **27 バイト cave**：`inc r14d` / `cmp r14d,imm32` / `mov r8d,10760` / `jb rel32→loopHead` / `jmp rel32→loopExit`（**汎用レジスタ非使用**） |

パッチサイトは `E9 rel32` + NOP で cave へ。全 rel32 は Prepare で範囲検証・逆算検証。トランポリンは **128 以上のときのみ**確保。既定 INI は **500**（実機性能で妥当性を評価する想定）。

## stack_dump_timeout 実装（承認済み・5B）

- `0x05` + imm32 LE の固定 5 バイト（`stack_dump_codegen`）
- **5000 ms はパッチしない**（バニラ `add eax,5000` のまま）

## パッチ安全機構

- Validate → Prepare → Apply → Verify → **Commit** → コミット後ログ
- 書込は **単一ページ内**（`SpanFitsSinglePage`）
- `WriteSpan` は `WriteIntent`（Install/Rollback）と `WriteFailure` で失敗種別を区別
- 書込前に `VirtualQuery.Protect`（修飾フラグ含む生値）を保存し、ロールバックで **元バイト + 元保護**を復元・検証
- `Save` / `WriteBytes` は `CapturePageProtection` 失敗時に書込まない。`SavedSite::ValidForRollback()` のみロールバックスタックへ
- Rollback は保存済み `page_protect_raw` のみ復元（**0 へのフォールバックなし**）
- 復元不能時 `UnrecoverablePatchState` → `HaltIfUnrecoverablePatchState`（**noexcept**、`TerminateProcess` → `ExitProcess` → `__fastfail`）
- 異常判定は `patch_write_policy::ApplyOutcome` の列挙型ベース（文字列ラベル比較に依存しない）

## 自動試験

```cmd
skyshim\build-se-local.bat
skyshim\build-se\papyrusvm_codegen_test.exe
skyshim\build-se\papyrusvm_post_commit_test.exe
skyshim\build-se\papyrusvm_patch_memory_test.exe
skyshim\build-se\papyrusvm_patch_memory_fault_test.exe
skyshim\build-se\papyrusvm_halt_path_test.exe
```

| 試験 | 主な内容 | 第6回 | 第7回（2026-12-22 ローカル） |
|------|----------|-------|------------------------------|
| codegen | 有効値・27B cave・rel32・5B timeout 等 | PASS | **PASS** |
| post_commit | Commit スナップショット・外部 DLL 判定 | PASS | **PASS** |
| patch_memory | 単一ページ・保護復元・**capture 失敗でバイト不変** | PASS | **PASS** |
| patch_memory_fault | VP/Flush/verify 注入 | PASS | **PASS** |
| halt_path | 子プロセスで `HaltIfUnrecoverablePatchState`（exit code 1） | — | **PASS** |
| SE ビルド | `build-se-local.bat` → `build-se\skyshim_loader.exe` / `skyshim.dll` | PASS | **PASS** |

## 実機検証キット

`skyshim/deploy/papyrusvm-realdevice/` — INI サンプル（all-off / max / stack / both / maxops 100–1000）、依存 DLL 一覧、ログ判定、MO2 パス、復元手順。

## 実機試験

**マトリクス全体は未完了**（全ケース・性能は NOT RUN）。下記はユーザー環境での部分結果のみ。

**環境（2026-12-22）:** MO2 実行ファイル `build-se\skyshim_loader.exe`、開始 `skyrimSECK`、「ライブラリを強制的にロードする」ON。ログ `%USERPROFILE%\Documents\My Games\Skyrim Special Edition\Skyshim\`。

| # | 内容 | 状態 |
|---|------|------|
| 1 | 全機能 OFF 起動 | 未実施 |
| 2 | MaxOps のみ ON | 未実施 |
| 3 | StackDump のみ ON | 未実施 |
| 4 | 両方 ON（500 / 15000） | **起動 OK**（2026-12-22。INI 未存在時の既定で両パッチ適用） |
| 5 | セーブ・ロード・短時間プレイ | 未報告 |
| 6 | `bPreferExternalPapyrusTweaks` と外部 DLL 優先 | 未実施 |
| 7 | 旧 INI の未検証機能 true が無視されること | **ログ確認**（2026-12-22 `toggle_scripts`/`recursion` DISABLED・ini true ignored） |
| 8 | MaxOps 100/200/500/1000 性能 | 未実施 |

### ログ抜粋（2026-12-22 14:52 頃・skyshim.log）

```
PAPYRUS_VM max_ops applied limit=500 ... mode=cave27
PAPYRUS_VM stack_dump_timeout applied ms=15000
PAPYRUS_VM patch toggle_scripts=DISABLED (unverified (ini true ignored))
PAPYRUS_VM=PASS (patches applied; ...)
```

`SkyshimPapyrus.log` も同セッションで作成済み（max_ops / stack_dump outcome=APPLIED）。

性能の VM 指標は専用ツールが無い場合 **フレーム時間のみ測定**とし、未測定項目は明記する（キット README 参照）。

結果は上表に **日付・ログ抜粋** を追記すること。