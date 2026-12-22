# Papyrus VM 実機検証キット（SE 1.5.97 / PR #1）

## Release 成果物の場所

ビルド後（`skyshim\build-se-local.bat`）:

| ファイル | パス |
|----------|------|
| 起動用 | `d:\work\skyrim_dev\skyshim\build-se\skyshim_loader.exe` |
| ランタイム | `d:\work\skyrim_dev\skyshim\build-se\skyshim.dll` |
| Kernel 補助（同梱時） | `d:\work\skyrim_dev\skyshim\build-se\skyshim_kernalsegg.dll` |
| po3 転送 | `d:\work\skyrim_dev\skyshim\build-se\po3_Tweaks.dll` |
| EngineFixes スタブ | `d:\work\skyrim_dev\skyshim\build-se\EngineFixes.dll` |

MO2（例）:

- **Binary:** `d:\work\skyrim_dev\skyshim\build-se\skyshim_loader.exe`
- **Start in:** `d:\work\skyrim_dev\skyrimSECK`（`SkyrimSE.exe` が 1.5.97.0）

## 依存（データ側 MOD）

| 依存 | 用途 |
|------|------|
| Address Library `version-1-5-97-0.bin` | RVA 解決 |
| SkyUI + Skyshim Scripts（本リポジトリ MO2 例） | UI / Papyrus API |
| `modSE\mods\0097(system)Skyshim SKSE Plugins` | EngineFixes.toml 等 |

## INI の置き場所

ゲーム／MO2 仮想データ:

`Data\SKSE\Plugins\SkyshimPapyrus.ini`

本フォルダのサンプルを **1 つだけ**上記名でコピーして試験する（ケースごとに差し替え）。

| サンプル | 用途 |
|----------|------|
| `SkyshimPapyrus.all-off.ini` | 全機能 OFF |
| `SkyshimPapyrus.maxops-only.ini` | MaxOps 500 のみ |
| `SkyshimPapyrus.stack-only.ini` | StackDump 15000 のみ |
| `SkyshimPapyrus.both-on.ini` | 両方 ON |
| `SkyshimPapyrus.maxops-100.ini` 等 | 性能比較用 |

## ログの見方

| ログ | パス |
|------|------|
| Skyshim | `%USERPROFILE%\Documents\My Games\Skyrim Special Edition\Skyshim\skyshim.log` |
| Papyrus VM 詳細 | 同フォルダ `SkyshimPapyrus.log`（作成できた場合） |

### 正常時に期待する行（例）

- `PAPYRUS_VM=PASS` または `PAPYRUS_VM=WARN (no patches applied`（all-off）
- `PAPYRUS_VM max_ops applied limit=...`（MaxOps 有効時）
- `PAPYRUS_VM stack_dump_timeout applied ms=...`（Stack 有効時）
- `PAPYRUS_VM=SKIP builtin`（外部 DLL 優先時）

### 異常時

- `PAPYRUS_VM=FAIL` — 署名不一致・書込失敗等（**プロセスは継続**）
- `STOP: PAPYRUS_VM unrecoverable` — 復元不能（**即終了**）
- `runtime=FAIL` — 1.5.97 以外

## 性能測定

本キットには **専用プロファイラは同梱しない**。

| 測定可能 | 手段（例） |
|----------|------------|
| フレーム時間 P50/P95/P99 | SSE Display Tweaks の OSD、または ReShade/フレーム計測 MOD |
| VM / スクリプト処理量 | 現環境に Papyrus プロファイラが無ければ **未測定と明記**し、同一セーブ・同一地点でフレーム時間のみ比較 |

MaxOps は `maxops-100/200/500/1000.ini` を順に差し替え、各 2–3 分プレイして記録。

## 元の環境へ戻す

1. `SkyshimPapyrus.ini` を削除するか `all-off` に戻す
2. 必要なら `nopapyrusvm.txt` を `Documents\...\Skyshim\` に置いて内蔵 VM 調整を無効化
3. MO2 の Binary を従来の SKSE に戻す場合は別プロファイルで管理

## 実機試験ステータス

**NOT RUN**（自動化環境に SE 1.5.97 実機なし）。結果は `docs/PAPYRUS_VM.md` に日付付きで追記すること。