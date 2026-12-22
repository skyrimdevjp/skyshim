# 内蔵 papyrusvm（Papyrus VM 調整）

Skyshim 本体にリンクされる自作モジュール。Nightfallstorm / PapyrusTweaks（GPL）のソースは含まない。

## 対応ランタイム

- **Skyrim SE 1.5.97 のみ**（`SKSE::RUNTIME_SSE_1_5_97`）
- **AE / VR は非対応**（実機検証とバイト署名が終わるまでインストール自体を拒否）

## 設定

`Data/SKSE/Plugins/SkyshimPapyrus.ini`

| キー | 意味 |
|------|------|
| `iMaxOpsPerFrame` | 0=無効。有効時 100–2000（範囲外はクランプ） |
| `iStackDumpTimeoutMS` | -1=バニラ、0=パッチ無効、1–50000000=add eax, imm32 |
| `bFixToggleScriptsCommand` | **未検証のため INI true でも無視**（適用なし） |
| `bFixRecursionOverflow` | **未検証のため INI true でも無視**（適用なし） |

## 外部 `PapyrusTweaks.dll` との関係

- 内蔵が **適用に成功したパッチがあるときだけ**、重複書き換え防止のため外部 DLL をスキップする。
- 内蔵は **PapyrusTweaks の部分セット**であり、全機能の代替ではない。外部 DLL に残る tweak が必要なら、`nopapyrusvm.txt` で内蔵を止める。

## ログ

- `Skyshim/skyshim.log` — `PAPYRUS_VM=` と `PAPYRUS_VM patch <name>=APPLIED|DISABLED|FAILED`
- `Skyshim/SkyshimPapyrus.log` — 同上の詳細

## パッチの安全機構

1. `.text` 内・VirtualQuery で実行可能か確認
2. vanilla バイト列照合（1.5.97 採取済み署名）
3. **Validate 全通過後にのみ Apply**
4. `PatchTransaction`（RAII）と書き込み後・ロールバック後の読み戻し検証
5. ロールバックしたパッチは **APPLIED として報告しない**

## 試験（PR #1 第2回レビュー §6）

手動で実施し結果を PR コメントに記録すること。

- [ ] 全パッチ OFF / max_ops のみ ON / stack_dump のみ ON
- [ ] 旧 INI（`bFixToggleScriptsCommand=true` 等）で起動 → 無視されること
- [ ] 起動・セーブ・ロード（SE 1.5.97）
- [ ] max_ops 100 / 200 / 500 / 1000 の負荷比較（P95/P99 はフレーム計測ツール任せ）
- [ ] コード生成物の逆アセンブル（`tools/papyrusvm_disasm_cave.ps1` 参照）