# 内蔵 papyrusvm（Papyrus VM 調整）

Skyshim 本体にリンクされる自作モジュール。Nightfallstorm / PapyrusTweaks（GPL）のソースは含まない。

## 対応ランタイム

- **Skyrim SE 1.5.97 のみ**（`SKSE::RUNTIME_SSE_1_5_97`）
- **AE / VR は非対応**（実機検証とバイト署名が終わるまでインストール自体を拒否）

## 設定

`Data/SKSE/Plugins/SkyshimPapyrus.ini`

| キー | 意味 |
|------|------|
| `iMaxOpsPerFrame` | 0=無効。100=**パッチなし（バニラ等価）**。101–2000=有効（範囲外はクランプ） |
| `iStackDumpTimeoutMS` | -1=バニラ、0=パッチ無効、1–50000000=`add eax, imm32`（5 バイト固定） |
| `bFixToggleScriptsCommand` | **未検証のため INI true でも無視**（適用なし） |
| `bFixRecursionOverflow` | **未検証のため INI true でも無視**（適用なし） |
| `bPreferExternalPapyrusTweaks` | true かつ `PapyrusTweaks.dll` があるとき **内蔵パッチを適用しない** |

## 外部 `PapyrusTweaks.dll` との関係

| 状況 | 動作 |
|------|------|
| 内蔵で max_ops / stack_dump のいずれかが **APPLIED** | 重複書き換え防止のため外部 DLL をスキップ（**全機能の代替ではない**） |
| `bPreferExternalPapyrusTweaks=true` かつ DLL あり | 内蔵パッチは **SKIPPED**、外部 DLL は読み込まれる |
| 検証済みパッチがすべて OFF（max_ops=0/100、stack_dump≤0 等） | 外部 DLL を **妨げない** |

## ログ

- `Skyshim/skyshim.log` — `PAPYRUS_VM=` と `PAPYRUS_VM patch <name>=APPLIED|DISABLED|SKIPPED|FAILED`
- `Skyshim/SkyshimPapyrus.log` — 同上の詳細

## パッチの安全機構（PR #1 第3回）

1. **Validate → Prepare → Apply → Verify → Commit**（`PatchTransaction::Commit` でロールバック用スタックを解放）
2. Prepare で **期待バイト列の生成・トランポリン確保・（Apply 前の）コードケーブル書き込み**を完了
3. Apply 直前に **vanilla バイト再検証**；書き込み後 **FlushInstructionCache**
4. Verify で **サイト全体と分岐先ケーブル**を独立した期待列と読み戻し照合
5. アドレス: `.text`（ゲーム本体パッチ）または実行可能コミット領域（トランポリン）、**PAGE_GUARD / PAGE_NOACCESS 拒否**、範囲オーバーフロー拒否
6. ロールバック失敗時はスタック上の `SavedSite` を **削除せず**、`UnrecoverablePatchState()` → ランタイム `STOP: PAPYRUS_VM unrecoverable rollback`

## max_ops 実装概要

| 上限 | 方式 |
|------|------|
| 100 | パッチなし（バニラの `cmp r14d, 100` のまま） |
| 101–127 | 19 バイト列の **imm8 のみ**変更（`41 83 FE xx`） |
| 128–2000 | トランポリン: `inc/cmp r14d, imm32 / mov r8d / jb loopHead / mov rax, exit / jmp rax`（**r11/rcx 非使用**） |

## stack_dump_timeout 実装概要

- `0x05` + imm32 リトルエンディアンの **固定 5 バイト**（Xbyak 非依存）
- INI 値はクランプ後の **effective ms** を命令に反映し、ログに `ini` と `effective` を記録

## コード生成のオフライン確認

```powershell
skyshim\tools\papyrusvm_verify_codegen.ps1 -MaxOpsLimit 500 -StackDumpMs 15000
```

（`llvm-objdump` があれば生成バイトを逆アセンブル。vanilla 固定表示のみの旧スクリプトは置き換え済み。）

## 試験（PR #1 第3回 §6）

**未実施の項目は PASS と報告しない。** 実施後にチェックと数値を追記すること。

| 項目 | 状態 | 備考 |
|------|------|------|
| 生成機械語の逆アセンブル比較 | 未実施 | ツールは上記 PS1；実機トランポリンアドレスは起動時に異なる |
| MaxOps 100 バニラ等価 | 未実施 | コード上はパッチなし |
| レジスタ・フラグ・分岐先 | 未実施 | cave は jb rel32 + rax jmp |
| 不正アドレス / PAGE_GUARD / 署名不一致 | 未実施 | 単体・実機 |
| Prepare/Apply 失敗・ロールバック失敗 | 未実施 | |
| 全 OFF / 個別 ON / 両方 ON | 未実施 | |
| 旧 INI 未検証機能 true | 未実施 | |
| 外部 DLL 有無と `bPreferExternalPapyrusTweaks` | 未実施 | |
| SE 1.5.97 起動・セーブ・ロード | 未実施 | |
| AE 適用拒否 | 未実施 | `SupportedRuntime` で拒否 |
| 性能 max_ops 100/200/500/1000 | 未実施 | P50/P95/P99、VM 時間等 |

**ビルド:** SE 1.5.97 `build-se-local.bat` — 第3回対応後ローカルで **成功**（エージェントビルド 2026-12-22）。