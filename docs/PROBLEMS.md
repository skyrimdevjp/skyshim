# SkyUI を SKSE なしで動かす作業(Skyshim)の問題と原因

- 記載日: 2026-10-03(2026-09-30 からの作業の全記録。発見順)
- 対象: `E:\work\work_skyrim\独自SKSE\skyshim`(Git。GitHub は `skyrimdevjp/skyshim`)
- 目的: SKSE64 を入れずに SkyUI-Community を動かす、薄い実行環境(`skyshim.dll` と `skyshim_loader.exe`)。計画書は `独自SKSE\SkyUI_SKSE_compat_runtime_plan_rev4.md`
- 対応する版: Skyrim Special Edition 1.5.97(ビルド `build-se`)と 1.7.104(ビルド `build-ae`)
- 検証環境:
  - この PC(リモートデスクトップ経由): 1.5.97 は `E:\work\work_skyrim\skyrimSECK`(MO2 `E:\work\work_skyrim\mod_se`)、1.7.104 は `H:\game\steam\steamapps\common\Skyrim Special Edition`(MO2 `E:\work\work_skyrim\mod_ae17`)
  - 別 PC: 1.5.97 は `D:\work\skyrimSEFix`(MO2 `D:\work\mod_se`)、1.7.104 は `E:\steam\steamapps\common\Skyrim Special Edition`(MO2 `D:\work\mod_ae`)。リポジトリは `D:\work\skyshim`、vcpkg は `D:\work\vcpkg`
- 関連文書(すべてリポジトリの中): `docs\PROBLEMS.md`(この文書の正本。問題の番号は同じ)、`docs\BUILD.md`(ビルド手順)、`docs\SKYUI_SKSE_SURFACE.md`(SkyUI が使う SKSE の関数と、その実装状況)、`docs\PROVENANCE.md`(使った版の出所)、`STATUS.md`(英語の作業記録)
- この文書の読み方: 各問題は「症状 → 調べ方 → 原因 → 修正 → 確認」。同じ症状が出たら、まず「1. 確認の手順」の順に見てから、該当する問題を探す。
## 0. 用語

| 用語 | 意味 |
|---|---|
| SKSE | Skyrim Script Extender。Skyrim の機能を拡張する外部ソフト。SkyUI は SKSE があることを前提に作られている |
| Papyrus | Skyrim のスクリプト言語 |
| ネイティブ関数 | Papyrus から呼べる、ゲーム本体側の C++ で実装された関数。SKSE はこれを追加している |
| Address Library | ゲーム本体の関数や変数の場所を、バージョンをまたいで調べるための対応表(`version-1-5-97-0.bin` など) |
| 仮想ファイルシステム | MO2 が、複数の MOD のファイルを 1 つの `Data` フォルダに重ねて見せる仕組み。実際のフォルダには何も書き込まない |
| ローダー | `skyshim_loader.exe`。Skyrim を一時停止した状態で起動し、Skyshim の DLL を読み込ませてから再開する |
| CommonLib | Skyrim 本体の型や関数を C++ から使うためのライブラリ(`third_party\CommonLibSSE-NG-MIT`) |


## 1. 正しい起動と確認の手順(まずここを見る)

### 1.1 ビルド(両方の版)

Visual Studio の環境を読み込んでから `cmake --build` を実行する。読み込まないと `cl.exe` が見つからない。`build-se`(1.5.97)と `build-ae`(1.7.104)は別のフォルダで、中の `skyshim.dll` と `skyshim_loader.exe` は版ごとに違う。

```
rem この PC
call "D:\vs2026\VC\Auxiliary\Build\vcvars64.bat"
cd /d E:\work\work_skyrim\独自SKSE\skyshim
cmake --build build-se
cmake --build build-ae

rem 別 PC(ツールセットを 14.44 に固定しないとリンクに失敗する。問題 16)
call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" -vcvars_ver=14.44
cd /d D:\work\skyshim
cmake --build build-ae
```

- 初回の設定: `cmake -S . -B build-ae -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows-static-md -DSKYRIM_SUPPORT_AE=ON`(1.5.97 は `build-se` と `OFF`)
- ゲームを起動したままビルドすると、`LNK1104`(`skyshim.dll` を開けない)で止まる。ゲームを終了してから。
- エディタ(clang)の `RE/Skyrim.h file not found` などの赤い診断は、インクルードパスが無いだけで、ビルドの成否とは無関係。

### 1.2 スクリプト(.pex)の MOD

Skyshim が登録したネイティブ関数は、宣言のある `.pex` が無いと Papyrus に結び付かない(問題 24)。SKSE を入れていない環境では、次で作って MO2 の MOD として有効にする(PowerShell。パスは環境に合わせる)。

```
cd D:\work\skyshim\scripts
.\build_pex.ps1 -Compiler "<Creation Kit>\Papyrus Compiler\PapyrusCompiler.exe" `
  -VanillaSource "<ゲーム>\Data\Source\Scripts" `
  -Out "<MO2 の mods>\Skyshim Scripts\Scripts" `
  -SkyUISource "<SkyUI-Community>\source\scripts"
```

- 成功すると `OK  SKSE.pex` など 13 行と「追加した宣言は、すべて .pex に入っています。」が出る。
- MO2 で一覧を更新(F5)し、`Skyshim Scripts` に**チェックを入れる**。新しい MOD はチェックが外れた状態で末尾に出る。

### 1.3 MO2 への登録(版ごと)

| 版 | Binary | Start in |
|---|---|---|
| 1.5.97(この PC) | `E:\work\work_skyrim\独自SKSE\skyshim\build-se\skyshim_loader.exe` | `E:\work\work_skyrim\skyrimSECK` |
| 1.7.104(この PC) | `E:\work\work_skyrim\独自SKSE\skyshim\build-ae\skyshim_loader.exe` | `H:\game\steam\steamapps\common\Skyrim Special Edition` |
| 1.5.97(別 PC) | `D:\work\skyshim\build-se\skyshim_loader.exe` | `D:\work\skyrimSEFix` |
| 1.7.104(別 PC) | `D:\work\skyshim\build-ae\skyshim_loader.exe` | `E:\steam\steamapps\common\Skyrim Special Edition` |

- 引数は空欄でよい(ローダーは作業フォルダをゲームのフォルダとみなす)。「Apply」を押してから「OK」。
- 使うプロファイルで有効にする MOD: Address Library(`version-1-5-97-0.bin` または `versionlib-1-7-104-0.bin` を含むもの)、SkyUI、`Skyshim Scripts`。
- 版を取り違えると `STOP: build flavour SE(1.5.x) does not match runtime` で止まる(問題 32)。
- 1.7.104 では `hide_remote_desktop.dll`(SKSE プラグイン)は不要。同じ役目を `skyshim.dll` が持つ(問題 30)。

### 1.4 ログの場所と見方

| ファイル | 内容 |
|---|---|
| `<Documents>\My Games\Skyrim Special Edition\Skyshim\skyshim.log` | Skyshim のログ。起動のたびに上書き。別 PC は `C:\Users\Akihiro.Suzuki\Documents\...` |
| `<ビルドのフォルダ>\loader.log` | ローダーが受け取った引数、作業フォルダ、起動する `SkyrimSE.exe` |
| `<Documents>\My Games\Skyrim Special Edition\Logs\Script\Papyrus.0.log` | Papyrus のログ。`Skyrim.ini` の `[Papyrus]` に `bEnableLogging=1`、`bEnableTrace=1`、`bLoadDebugInformation=1`(重複させない。問題 4)、`Logs\Script` フォルダが必要(問題 5)。MO2 の `LocalSettings` によって読む `Skyrim.ini` が変わる |

`skyshim.log` の正常時の行(1.7.104 の例。1.5.97 では `REMOTE_SESSION_HIDE` の行が無い):

```
REMOTE_SESSION_HIDE=PASS (GetSystemMetrics hooked)
RUNTIME_VERSION=1.7.104.0
ADDRESS_DB_FILE=PASS ...\Data\SKSE\Plugins\versionlib-1-7-104-0.bin
REL_MODULE=PASS
ADDRESS_LIBRARY=PASS
KNOWN_ID_RESOLVE=PASS id(UI singleton)=514178
MAIN_THREAD_HOOK=PASS
MENU_MANAGER=PASS (RE::UI)
INPUT_MANAGER=PASS
PAPYRUS_VM_POINTER=PASS
PAPYRUS_CALL EQUIPSLOT_TYPE register=1 ... byID=1 byName=1
PAPYRUS_NATIVES_REGISTERED=PASS
TRANSLATIONS_IMPORTED=PASS files=1 entries=241
SKSE_JS_INJECT=PASS wrapped 36 menu creators
EXTEND_DATA_HOOK=PASS InventoryMenu ... (7 件)
EVENT_SINKS_INSTALLED=PASS
```

- 致命的な例外は `EXCEPTION code=... module=... +0x...` と、続く `STACK[n] SkyrimSE.exe+0x... / skyshim.dll+0x...`(スタックの中の戻り先)で分かる。
- 診断行(`DIAG_*`、`UI_INVOKE`、`CM_DIAG` など)の意味は「5. 調査の道具と診断行」。

### 1.5 同じ問題が起きたときの最短の確認順

1. `loader.log` の `cwd` と `exe` が、使う版のゲームのフォルダか(問題 1、問題 32)
2. `skyshim.log` が `STOP:` や `FAIL` で止まっていないか(`ADDRESS_DB_FILE`、`build flavour`)(問題 3、問題 32)
3. `PAPYRUS_NATIVES_REGISTERED=PASS` があるか
4. `Papyrus.0.log` の `Cannot open store for class "SKSE"` / `Unbound native function` / `could find no matching function`(`.pex` の MOD が無い、または宣言と型が合わない)(問題 24、問題 25)
5. `Papyrus.0.log` の `error:` のうち `SKI_` を含むもの(SkyUI のスクリプトの失敗)
6. `skyshim.log` の `EXCEPTION` と `STACK[...]`(クラッシュの位置と経路)(問題 21)

## 2. 問題一覧

各問題を「症状 → 原因 → 該当ソースまたは設定 → 修正 → 確認方法」の順に書く。

---

### 問題 1. MO2 から起動しても MOD が読み込まれない(Alternate Start が始まらない、SkyUI が出ない)

**症状**
- MO2 から `skyshim_loader` を起動すると、ゲームは起動するが、Alternate Start も SkyUI も動かない。
- `skyshim.log` の `ADDRESS_DB_FILE` が `E:\work\work_skyrim\skyrimSE\...` を指している。

**原因**
- MO2 が管理するゲームフォルダは `E:\work\work_skyrim\skyrimSECK`(`ModOrganizer.ini` の `gamePath`)。
- ローダーの起動設定(Start in と Arguments)が別のフォルダ `skyrimSE` を指していた。
- MO2 は `skyrimSECK\Data` にだけ MOD を重ねて見せる。`skyrimSE` 側の `SkyrimSE.exe` は、MOD を見ることができない。

**該当箇所**
- `ModOrganizer.ini` の `gamePath=@ByteArray(E:\\work\\work_skyrim\\skyrimSECK)`
- ローダー: `src\bootstrap\loader_main.cpp`。引数が無いときは現在の作業フォルダをゲームフォルダとして使う。

```cpp
std::wstring gameDir = argc > 1 ? argv[1] : L".";
```

**修正**
- MO2 の設定で Start in を `E:\work\work_skyrim\skyrimSECK` にし、Arguments を空欄にする。
- 診断用に、ローダーが受け取った内容を `loader.log` に書く処理を追加した(同じファイルの `Diagnostic` ブロック)。

**確認方法**
- `loader.log` の `cwd=` と `exe=` が `skyrimSECK` になっている。
- `skyshim.log` の `ADDRESS_DB_FILE` が `skyrimSECK` のパスになっている。

---

### 問題 2. ローダーがすぐ終了し、MO2 の仮想ファイルシステムが閉じるおそれがある

**症状**
- ローダーはゲームを再開した直後に終了していた。MO2 は、自分が起動したプログラムが終了すると、ファイルの重ね合わせを終える。

**原因**
- ローダーがゲームの終了を待たずに `return 0` していた。

**該当ソース**(修正後): `src\bootstrap\loader_main.cpp`

```cpp
ResumeThread(pi.hThread);
CloseHandle(pi.hThread);
// Stay alive until the game exits: a mod manager (MO2) tears down its VFS when the launched process ends.
WaitForSingleObject(pi.hProcess, INFINITE);
CloseHandle(pi.hProcess);
return 0;
```

**確認方法**
- ゲームを終了するまで、MO2 の実行ボタンが「実行中」のままになる。

---

### 問題 3. エラーコード 1「SKSE64 is not running」が出る(Address Library が見えない)

**症状**
- SkyUI が `SKYUI ERROR CODE 1` を出す。
- `skyshim.log` が `ADDRESS_DB_FILE=FAIL ...\skyrimSECK\Data\SKSE\Plugins\version-1-5-97-0.bin` で止まる。

**原因**
- MO2 の MOD の有効/無効は、プロファイルごとに別々に保存される(`mod_se\profiles\<名前>\modlist.txt`)。使ったプロファイルで `0000(system)Address Library All in One` が無効(行頭が `-`)だった。
- Address Library の `bin` が見つからないため、Skyshim が起動途中で止まり、Papyrus のネイティブ関数が登録されなかった。その結果、SkyUI から見ると SKSE が動いていない状態になった。
- `skyrimSECK\Data\SKSE\Plugins` は実際には空。ファイルは MO2 の MOD からだけ供給される。

**確認方法**
- `mod_se\profiles\<プロファイル名>\modlist.txt` の `0000(system)Address Library All in One` の行が `+` で始まっている。

**修正**
- 使うプロファイルで、この MOD にチェックを入れる。プロファイルを切り替えたら、毎回確認する。

---

### 問題 4. エラーコード 4「Papyrus INI settings are invalid」が出る

**症状**
- SkyUI が `SKYUI ERROR CODE 4` を出す。`Skyrim.ini` の `[Papyrus]` に正しい値を書いても消えなかった。

**原因(3 つが重なっていた)**

1. `Utility.GetINIInt` と `Utility.GetINIFloat` が、Skyrim 1.5.97 のバニラには存在せず、SKSE が追加していた。Skyshim が未実装で、ゲームは「未バインドのネイティブ関数」として 0 を返していた。
   - 証拠: `Papyrus.0.log` に `error: Unbound native function "GetINIInt" called` と出る。
   - SkyUI 側の判定: `SkyUI-Community\source\scripts\SKI_Main.psc` の 143〜144 行目

   ```papyrus
   if (Utility.GetINIInt("iMinMemoryPageSize:Papyrus") <= 0 || Utility.GetINIInt("iMaxMemoryPageSize:Papyrus") <= 0 || Utility.GetINIInt("iMaxAllocatedMemoryBytes:Papyrus") <= 0)
       Error(ERR_INI_PAPYRUS, "Your Papyrus INI settings are invalid. ...")
   ```

2. MO2 の設定 `LocalSettings=false` のため、ゲームが読む INI は MO2 のプロファイル内のファイルではなく、`C:\Users\kaiser\Documents\My Games\Skyrim Special Edition\Skyrim.ini` だった(`mod_se\profiles\<名前>\settings.ini` の `LocalSettings=false`)。
3. 同じファイルの `[Papyrus]` に `bEnableLogging` と `bEnableTrace` が 2 回書かれ、先に書かれた `0` が使われて Papyrus のログが出なかった(同じキーが重複したときは、先頭の値が使われる)。

**必要な設定**(`Documents\...\Skyrim.ini` の `[Papyrus]`)

```
iMinMemoryPageSize=128
iMaxMemoryPageSize=512
iMaxAllocatedMemoryBytes=1048576
```

**該当ソース**(修正後): `src\papyrus\register.cpp`

```cpp
RE::Setting* FindINI(const RE::BSFixedString& a_key)
{
    if (!a_key.data()) return nullptr;
    // Skyrim.ini first, then SkyrimPrefs.ini (iSize W/H:Display live there).
    if (auto* ini = RE::INISettingCollection::GetSingleton())
        if (auto* s = ini->GetSetting(a_key.c_str())) return s;
    if (auto* prefs = RE::INIPrefSettingCollection::GetSingleton())
        return prefs->GetSetting(a_key.c_str());
    return nullptr;
}
...
a_vm->RegisterFunction("GetINIInt", "Utility", GetINIInt);
a_vm->RegisterFunction("GetINIFloat", "Utility", GetINIFloat);
```

**確認方法**
- `Papyrus.0.log` に `Unbound native function "GetINIInt"` が出ない。
- エラーコード 4 の画面が出ない。

**注意**
- Papyrus のログは、`Documents\My Games\Skyrim Special Edition\Logs\Script` フォルダが存在しないと出力されなかった。フォルダを手で作成した。

---

### 問題 5. `Cannot divide by zero`(`SKI_ConfigMenu.ApplySettings`)

**症状**
- `Papyrus.0.log` に次のエラーが出る。

```
error: Cannot divide by zero
stack:
    [SKI_ConfigMenuInstance (05000820)].SKI_ConfigMenu.ApplySettings() ...
```

**原因**
- SkyUI は `Utility.GetINIInt("iSize W:Display")` と `iSize H:Display` を読んで割り算をする(`SkyUI-Community\source\scripts\SKI_ConfigMenu.psc` 1563〜1564 行目付近)。
- この 2 つの設定は `SkyrimPrefs.ini` に入っているが、最初の実装は `Skyrim.ini` 側の設定だけを検索していたため、0 を返した。

**修正**
- 問題 4 の `FindINI` のとおり、`Skyrim.ini` で見つからなければ `SkyrimPrefs.ini`(`RE::INIPrefSettingCollection`)を検索する。

**確認方法**
- `Papyrus.0.log` に `Cannot divide by zero` が出ない。

---

### 問題 6. システムメニューの項目が「$MOD CONFIGURATION」と表示される(翻訳が効かない)

**症状**
- SKSE で起動したときは「MOD設定」と表示される。Skyshim では `$MOD CONFIGURATION` とキーがそのまま表示される。
- MO2 から素の `SkyrimSE.exe`(SKSE なし、Skyshim なし)で起動しても、同じ表示になる。

**原因**
- バニラのゲーム本体は、公式ファイル(`Skyrim.esm` など)の翻訳ファイルしか読まない。MOD の翻訳ファイル `Data\Interface\Translations\<プラグイン名>_<言語>.txt` を読み込む処理は、SKSE が行っていた。
- 翻訳ファイル自体は正しく存在し、ゲームプロセスから見えていた(ファイルの存在確認と一覧取得の両方で確認済み)。ファイルの有無や言語設定(`sLanguage=ENGLISH`)は原因ではなかった。

**SKSE 側の動作の参照先**(挙動の把握にだけ使い、コードはコピーしていない)
- `E:\work\work_skyrim\src\SE\skse\skse64\skse64\Translation.cpp`
- `E:\work\work_skyrim\src\SE\skse\skse64\skse64\Hooks_Scaleform.cpp`(1512〜1532 行目。ゲームの Scaleform 読み込み処理を作った直後に、翻訳ファイルを取り込んでいる)

**SKSE の動作の要点**
1. `%LOCALAPPDATA%\Skyrim Special Edition\plugins.txt` を読む(行頭が `*` のプラグインが有効)。
2. 有効なプラグインごとに `Data\Interface\Translations\<プラグイン名>_<sLanguage>.txt` を探す。
3. ファイルの先頭が UTF-16 リトルエンディアンの BOM(`FF FE`)であることを確認する。
4. `$キー<タブ>翻訳文` の各行を、ゲームの翻訳テーブルに追加する。

**修正**
- `src\translation.cpp` を追加した(`ImportModTranslations`)。ゲームの翻訳テーブルは次で取得する。

```cpp
auto* mgr = RE::BSScaleformManager::GetSingleton();
if (!mgr || !mgr->loader) return false;
auto tr = mgr->loader->GetState<RE::BSScaleformTranslator>(RE::GFxState::StateType::kTranslator);
```

- 呼び出しは `src\engine.cpp` の `WaitForSingletons`。メインメニューが開いてから 1 回だけ実行する。

```cpp
if (!tr && ui) {
    if (auto* u = RE::UI::GetSingleton(); u && u->IsMenuOpen(RE::MainMenu::MENU_NAME)) tr = ImportModTranslations(a_log);
}
```

**制約**
- 対象は `Data` にあるファイル(仮想ファイルシステム経由を含む)だけ。BSA の中にある MOD の翻訳ファイルは読まない。

**確認方法**
- `skyshim.log` に `TRANSLATIONS_IMPORTED=PASS files=N entries=M`(N と M が 0 でない)。
- システムメニューに「MOD設定」と表示される。

---

### 問題 7. 翻訳の読み込みを追加したところ、ゲームが起動しなくなった(クラッシュ)

**症状**
- 翻訳の読み込みを追加した直後の起動で、ゲームが落ちた。`skyshim.log` が `INPUT_MANAGER=PASS` の行で止まっていた。

**原因**
- 最初の実装は、UI と入力の管理オブジェクトが現れた直後(ゲームの起動途中)に、翻訳テーブルを書き換えていた。この時点では Scaleform の読み込み処理がまだ作成途中で、テーブルが未完成だったと考えられる。SKSE が「読み込み処理を作った直後」に処理を割り込ませているのは、この理由と考えられる。
- 断定はできていない。ログに例外の位置が残っていなかったため。

**修正**
- 翻訳の読み込みを、メインメニューが開いた後に移した(問題 6 のソース)。
- Papyrus のネイティブ関数の登録は、翻訳の読み込みとは切り離し、Papyrus の仮想マシンが現れた時点で行う。翻訳が終わるのを待つと、登録が遅れてスクリプトが先に動くおそれがあるため。

```cpp
// Natives are registered as soon as the VM exists (scripts must not run before this).
if (!natives && ui && input && vm) {
    natives = true;
    const bool ok = skyshim::papyrus::RegisterAll(RE::SkyrimVM::GetSingleton()->impl.get());
    a_log("PAPYRUS_NATIVES_REGISTERED=%s", ok ? "PASS" : "FAIL");
}
```

- 次回のクラッシュ調査用に、致命的な例外の位置を出力する処理を追加した(`src\runtime.cpp` の `CrashLogger`)。ログに `EXCEPTION code=... module=... +0x...` が出る。

---

### 問題 8. 翻訳ファイルが 1 件も取り込まれない(`files=0 entries=0`)

**症状**
- `TRANSLATIONS_IMPORTED=PASS files=0 entries=0`。

**原因**
- パスを組み立てる文字列から、区切りの `\` が失われていた。コマンドで文字列を一括置換したときに、`\\`(C++ で `\` を表す書き方)が `\` 1 つに変わり、`L"Data\Interface\Translations"` になった。C++ では `\I` `\T` が不正なエスケープとなり、実際には `DataInterfaceTranslations` という存在しないパスを探していた。

**修正**(`src\translation.cpp`): 区切りを含む文字列リテラルを使わず、パスの部品を `/` 演算子でつなぐ。

```cpp
const auto p = std::filesystem::path(L"Data") / L"Interface" / L"Translations" / (name + L"_" + lang + L".txt");
```

**再発防止**
- パスの区切りを含む文字列を、コマンドの一括置換で編集しない。編集後は、対象行を読み直して `\` が残っているか確認する。

---

### 問題 9. 計画書の前提が誤っていた点

計画書 `SkyUI_SKSE_compat_runtime_plan_rev4.md` と、`docs\SKYUI_SKSE_SURFACE.md` の集計に、次の誤りと漏れがあった。

| 内容 | 誤り | 実際 |
|---|---|---|
| `Utility.GetINIInt` / `GetINIFloat` | 「バニラにあるので作業不要」と記載 | 1.5.97 のバニラには無く、SKSE が追加している。実装が必要(問題 4) |
| MOD の翻訳ファイルの読み込み | 依存として記載なし | SKSE が行っていた処理。実装が必要(問題 6) |
| `StringUtil.Substring` の第 3 引数の既定値 | `scripts\StringUtil.psc` で `len = 0` | SKSE 本来の既定値は `-1`(末尾まで)。`-1` に修正した |
| 検証したゲームのバージョン | 計画書の対象は 1.7.104 | 現在の検証は 1.5.97 のみ。1.7.104(`versionlib-1-7-104-0.bin` を使う)は、実機で未確認 |

---

### 問題 10. ビルド環境まわりの補足

- `cmake --build` だけを実行すると、コンパイラが見つからずに失敗する。必ず `vcvars64.bat` を先に呼ぶ(1.1 節)。
- 環境に Python が入っていないため、Python での一括置換はできない。ファイルの編集は Edit ツールで行う。
- ビルドの出力に、日本語で `メモ: インクルード ファイル:` の行が大量に出る場合がある。エラーではない。`error C` と `FAILED` を検索して確認する。

### 問題 11. MCM(MOD 設定)を開いても、SkyUI の項目が何も出ない

**症状**
- システムメニューに「MOD設定」は出るが、開いても SkyUI の設定項目が 1 つも表示されない。
- `Papyrus.0.log` に未バインドのネイティブ関数は出ていない(問題 1〜8 を解消した後の状態)。

**原因**
- MCM の画面は Scaleform(Flash)の SWF でできており、ActionScript が `_global.skse` というオブジェクトを通じて SKSE の関数を呼ぶ作りになっている。Skyshim がこのオブジェクトを提供していなかったため、次のような呼び出しが失敗していた。
  - `skse.SendModEvent(...)`(SWF から Papyrus へ通知する経路。SkyUI 全体で 34 か所)
  - `skse.version.releaseIdx`(70 以上で SkyUI の拡張機能を有効にする判定)
  - `skse.plugins.InventoryInjector`(未定義でも落ちないこと)
- SkyUI 側の該当箇所の例: `SkyUI-Community\source\actionscript\` 以下で `skse.` を検索する。

**修正**
- `src\scaleform\inject.cpp` を追加した。ゲームに登録されている全メニューの生成関数を、ラッパーに置き換える。メニューが作られた直後に `_global.skse` を作る。ゲーム本体のアドレスを推測して書き換える方法は使っていない。

```cpp
// 生成関数の置き換え(UI::menuMap の各項目の create を差し替える)
for (auto& entry : ui->menuMap) {
    g_original[n] = entry.second.create;
    entry.second.create = g_wrappers[n];
    ++n;
}
```

- 呼び出しは `src\engine.cpp` の `WaitForSingletons`。メインメニューが開いた後に 1 回だけ実行する。

**確認方法**
- `skyshim.log` に `SKSE_JS_INJECT=PASS wrapped N menu creators`(N は 35 前後)。
- 「MOD設定」を開くと、SkyUI の設定項目が表示される。

**残っている制限**
- `_global.skse` のうち、次は何もしない仮の実装で、呼ばれるとログに `SKSE_JS_STUB_CALLED <関数名>` を 1 回出す: `StartRemapMode`、`GetLastKeycode`、`GetLastControl`、`GetMappedKey`、`ShowOnMap`、`RequestActivePlayerEffects`、`ForceContainerCategorization`、`ExtendData`、`ExtendAlchemyCategories`、`EnableMapMenuMouseWheel`、`ExtendForm`。
- そのため、インベントリなどの拡張表示(並べ替えや絞り込み用の追加情報)、キー割り当て、地図やアクティブ効果の表示は、まだ SKSE 相当には動かない。

---

### 問題 12. UI 関連のネイティブ関数を実装するときの設計上の注意(今後の参照用)

- Scaleform(画面)への書き込みや関数呼び出しは、ゲームのメインスレッドで行う必要がある。Papyrus のネイティブ関数は別のスレッドから呼ばれることがある。
- SKSE のタスク機能(`SKSE::GetTaskInterface`)は、SKSE 本体を経由するため、Skyshim では使えない。
- そのため `src\mainthread.cpp` で、ゲームのメインループ内の `Main::Update` の呼び出し箇所(1.5.97 では ID 35565 の +0x748)を書き換え、1 フレームに 1 回タスクを実行する仕組みを作った。書き換える前に、その位置の先頭バイトが `call` 命令(`E8`)であることを確認し、違えば何もしない。
- この位置は、1.5.97 用の既知の値を使っている。AE(1.6 以降)や 1.7.104 では位置が異なるため、フックは付けない(ログに `MAIN_THREAD_HOOK=SKIPPED`)。1.7.104 対応の際は、別途位置の特定が必要。
- 読み取り系(`UI.GetInt` など)は、呼び出したスレッドで直接実行している。SKSE も同様の方針だが、まれに競合する可能性がある。


---

### 問題 13. MCM のページ名だけが「$General」のまま表示される(翻訳キーの大文字小文字)

**症状**
- SKSE 起動では、MCM の左側のページ名が「一般的」と表示される。
- Skyshim では、`$Controls`(操作方法)と `$Advanced`(高度な設定)は訳されるが、`$General` だけが `$General` のまま表示される。
- 翻訳テーブルの中身を確認すると、`$General` = 一般的 が入っているように見える。

**原因**
- ゲームの公式の翻訳ファイルは、`$GENERAL`、`$ARMOR`、`$MAP`、`$MAGIC`、`$OFF`、`$GROUP` のように**大文字のキー**で持っている。
- ゲームの文字列プール(`RE::BSFixedStringW`)は、大文字小文字を区別せず「同じ文字列」とみなす。最初に作られた綴りだけを正式な綴りとして保存する。
- 画面側の翻訳処理は、正式な綴りと同じ綴りでしか見つけられない。
  - `$GENERAL` で検索 → 見つかる
  - `$General` や `$general` で検索 → 見つからない
- SKSE は、公式の翻訳が読み込まれる前に MOD の翻訳を追加する。そのため MOD の綴り(`$General`)が正式な綴りになる。Skyshim は、公式の読み込みが終わった後に追加するため、公式の綴りが残り、SkyUI の綴りでは見つからなかった。
- 追加処理が「すでに同じキーがある」と判断していたため、確認用のログや `find` では見つかったように見えていた。

**該当ソース**(修正後): `src\translation.cpp` の `ParseFile`

```cpp
{
    RE::BSFixedStringW probe(key.c_str());
    if (auto it = map.find(probe); it != map.end()) {
        const std::wstring existingKey = it->first.c_str() ? it->first.c_str() : L"";
        ...
        if (existingKey != key) map.erase(it);  // probe releases its reference at the end of this block
    }
}
const auto result = map.insert({ RE::BSFixedStringW(key.c_str()), RE::BSFixedStringW(value) });
if (!result.second) result.first->second = RE::BSFixedStringW(value);
```

- 綴りが違う既存のエントリを、いったん削除する。その後、MOD の綴りで追加し直す。

**調べた方法**(同じ症状が別のキーで起きたときの手順)
1. SkyUI の SWF を取り出し、`FFDec`(`SkyUI-Community\tools\FFDec\ffdec-cli.jar`)で ActionScript を書き出す。
   `java -jar ffdec-cli.jar -export script <出力先> <SWF のパス>`
2. 翻訳処理 `skyui.util.Translator.translate` が、隠しテキストフィールドに `$キー` を入れて読み戻す方式だと確認する。
3. 同じ手順をゲーム内で再現する診断を書き、キーの綴りを変えて結果を比べた。`$GENERAL` だけが訳され、`$General` は訳されなかった。
4. 翻訳テーブルの全エントリを列挙し、実際に保存されている綴りが大文字だと確認した(`TRANSLATION_DUMP_ENTRY`)。

**確認方法**
- `skyshim.log` に `TRANSLATION_KEY_REPLACED existing=$GENERAL=一般 new=$General=一般的` が出る。
- MCM のページ名が「一般的」と表示される。

**残っている制限**
- 訳文(値)にも同じ性質がある。公式の文字列と大文字小文字だけが違う訳文は、先に作られた綴りで表示される(例: `Group` が `GROUP` と表示される)。SKSE でも、読み込み順が違うだけで同種の差が出る。見た目の違いだけで、機能には影響しない。

**診断用の道具(普段はオフ)**
- `src\scaleform\inject.cpp` の `TranslateProbe`: 隠しテキストフィールドで翻訳を再現する。`Wrapper` 内のコメントに、有効にする方法を書いてある。
- `src\translation.cpp` の `DumpTranslations`: 翻訳テーブルの一部を列挙する。`src\engine.cpp` のコメントに、有効にする方法を書いてある。

**問題 13 の修正の更新(最終版)**

最初の修正(綴りが違う公式のエントリを削除して入れ直す方法)には、副作用があった。ゲーム下部のメニュー(魔法、マップなど)は、公式の綴り(`$MAGIC`、`$MAP`)で検索するため、SkyUI の綴りに入れ替えると、こちらが訳されなくなった(`$MAGIC`、`$MAP` と表示された)。

- 原因: 画面側の検索は、保存されている綴りと完全に一致するキーでしか見つからない。公式(大文字)と SkyUI(大文字小文字が混在)の両方の綴りを、別々のエントリとして持つ必要がある。
- 修正: キーと訳文を、SKSE と同じ `RE::BSScaleformTranslator::GetCachedString` で作る。綴りを保持するキャッシュのため、綴りが違えば別のエントリになる(`RE::BSFixedStringW` の通常のコンストラクタは大文字小文字を区別しないため、使わない)。公式のエントリは削除しない。
- 該当ソース: `src\translation.cpp` の `ParseFile` 内の `cached` ラムダと、`map.insert({ cached(key), cached(value) })`。
- 確認: ゲーム下部のメニューが「魔法」「マップ」と表示され、MCM のページ名も「一般的」と表示される。
- ログ: `TRANSLATION_KEY_COLLAPSED` は、キャッシュが既存のエントリに吸収した場合にだけ出る。その場合は、既存のエントリの値を MOD の値に更新する。

**この問題から得られる一般的な注意**
- ゲームの文字列に関する処理では、「大文字小文字を区別するか」が、文字列の作り方(プールを通すか、別のキャッシュを通すか)で変わる。
- 画面に `$` 付きのキーがそのまま出るときは、キーが存在するかだけでなく、綴りが完全に一致しているか(大文字小文字を含む)を確認する。


---

### 問題 14. MCM でキー割り当てを始めると、何も操作できなくなる(画面が固まる)

**症状**
- MCM のキー割り当て項目を選ぶと、キー割り当ての小さな画面が開き、その後何を押しても反応せず、抜けられなくなる。

**原因**
- SkyUI は、キー割り当てを始めるときに `skse.StartRemapMode(this)` を呼ぶ。SKSE は、次に押されたキーを `this.EndRemapMode(キー番号)` に渡す。
- Skyshim では、この関数が何もしない仮の実装だったため、`EndRemapMode` が呼ばれなかった。SkyUI は、`EndRemapMode` が呼ばれるまで入力を受け付けない(`_bRemapMode` が真の間、`handleInput` が入力を捨てる)ため、固まった。
- SkyUI 側の該当箇所: `SkyUI-Community\source\actionscript\ModConfigPanel\ConfigPanel.as` の `initRemapMode`(635〜642 行目)、`EndRemapMode`(643〜651 行目)、`handleInput` の 372〜375 行目。

**修正**
- `src\events\events.cpp` に、キー入力の受け取り処理を追加した。割り当て待ちの間、次に押されたキーを `EndRemapMode(キー番号)` としてゲームのメインスレッドで呼ぶ。
- `src\scaleform\inject.cpp` の `_global.skse` に、`StartRemapMode` と `GetLastKeycode` を実装した。

```cpp
AddFn(a_view, skse, "StartRemapMode", [](FnHandler::Params& p) {
    if (p.argCount > 0 && p.args[0].IsObject()) events::StartRemap(p.args[0]);
});
```

- 割り当てを開いたキー(Enter やクリック)を、割り当て先と誤って受け取らないよう、割り当てを始めてから 0.25 秒以内の入力は無視する。
- キー番号は SKSE と同じ規則: キーボードはスキャンコード、マウスは 256 を足した値。ゲームパッドは未対応。

**確認方法**
- MCM のキー割り当て項目を選び、キーを押すと、画面が固まらず、押したキーが表示される。

---

### 問題 15. Papyrus のログに `Unbound native function "LogicalAnd" called` が出る

**症状**
- `Papyrus.0.log` に `error: Unbound native function "LogicalAnd" called` が出る。

**原因**
- `Math.LogicalAnd` などのビット演算は、Skyrim 1.5.97 のバニラには無く、SKSE が追加している(`skyrimSECK\Data\Scripts\Source\Math.psc` の 42 行目以降に `SKSE 64 additions` と書かれている)。
- `SkyUI-Community\source\scripts\SKI_FavoritesManager.psc` が使っている。

**修正**
- `src\papyrus\register.cpp` に、`Math` の 6 関数(`LeftShift`、`RightShift`、`LogicalAnd`、`LogicalOr`、`LogicalXor`、`LogicalNot`)を追加した。

**同じ種類の問題が起きたときの確認**
- `Papyrus.0.log` の `Unbound native function "<関数名>"` を、`skyrimSECK\Data\Scripts\Source` 以下の `.psc` で検索する。`SKSE additions` の記述があれば、SKSE 由来。Skyshim に追加する。


---

### 問題 16. 別の PC でビルドすると、`spdlog.lib` のリンクで未解決のシンボルが出る

**症状**
- `cmake --build` の最後に、次のエラーが出る。

```
spdlog.lib(spdlog.cpp.obj) : error LNK2019: 未解決の外部シンボル __std_find_first_of_trivial_pos_1 ...
skyshim.dll : fatal error LNK1120: 2 件の未解決の外部参照
```

**原因**
- 同じ Visual Studio 2022 の中に、複数のツールセット(コンパイラの版)が入っていた(`14.38.33130` と `14.44.35207`)。
- vcpkg は、新しい版(19.44)で `spdlog` をビルドした。一方、開発者コマンドプロンプトの既定は古い版(19.38)で、リンカーが古かった。新しい版の標準ライブラリで作ったライブラリを、古い版のリンカーでは解決できなかった。

**確認方法**
- 入っているツールセット: `dir "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Tools\MSVC"`
- vcpkg が使った版: `findstr /s /c:"compiler identification" <vcpkg のフォルダ>\buildtrees\spdlog\*.log`(`MSVC 19.44...` のように出る)

**修正**
- プロンプトの側を、vcpkg が使った版に合わせる。ビルドのたびに、次を実行する。

```
call "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" -vcvars_ver=14.44
cl
```

- `cl` が `Version 19.44.xxxxx` と表示されることを確認してから、`rmdir /s /q build-se` のあとで `cmake` を実行する。

**補足**
- ビルドの途中で `Performing Test CMAKE_HAVE_LIBC_PTHREAD - Failed` と出るのは、Windows に pthread が無いことの確認で、エラーではない(直後に `Found Threads: TRUE`)。

---

### 問題 17. メインメニューに入るときにゲームがクラッシュする(`EngineFixes.dll` の中)

**症状**
- Skyshim のログが、すべて `PASS` のまま、最後に次の行が出てクラッシュする。

```
EXCEPTION code=C0000005 addr=... module=...\Data\SKSE\Plugins\EngineFixes.dll +0x2EAFD
```

**原因(断定していない)**
- `EngineFixes.dll`(SSE Engine Fixes)は、SKSE が読み込む SKSE プラグインである。ゲームフォルダに入っているプリローダー(`d3dx9_42.dll` など)によって、SKSE なしでもプロセスの中で読み込まれていた。
- SKSE が提供する機能が無いことで失敗したのか、ゲームのメインループの呼び出し箇所を書き換える Skyshim のフックと衝突したのかは、特定できていない。

**修正**
- 次のファイルを、別のフォルダへ移動する(削除ではなく退避)。
  - ゲームフォルダの `d3dx9_42.dll`(あれば)
  - `Data\SKSE\Plugins\EngineFixes.dll`
- 結果: クラッシュしなくなった。

**判断の手がかり**
- クラッシュのログの `module=` に、Skyshim 以外の DLL が出ていれば、その DLL(多くは SKSE プラグイン)が原因の候補になる。
- 計画書のとおり、任意の SKSE プラグインの動作は対象外としている。必要になった場合は、衝突するかどうかを別途調べる。

**追記(2026-10-04)**
- SKSE プラグインの読み込みと、プリロード(`<名前>_preload.txt` の目印のあるプラグインの `Initialize` を、ゲームの初期化の前に呼ぶ)を実装した(`docs\BUILD.md` の 10 章、10.7)。SSE Engine Fixes 7.0.20 の 1.5.97 用の DLL(配布物)は、`d3dx9_42.dll` なしで、メインメニューまで起動し、正常に終了した。上の「修正」(ファイルの退避)は、もう要らない。
- 当時のクラッシュの原因は、確かめていない(当時の DLL が手元に無い)。考えられるのは、プリローダーが `Initialize` だけを呼び、SKSE が行うはずの `SKSEPlugin_Load` が呼ばれなかったこと。
- SSE Engine Fixes の本体の書庫に入っているのは、`EngineFixes.dll`、`EngineFixes.toml`、`EngineFixes_SNCT.ini`、`EngineFixes_preload.txt` だけ。`d3dx9_42.dll` は、別配布の Part 2 にある。

**教訓(2026-10-04)**
- 配布物に何が入っているかは、書庫を展開して確かめる。ソースのメッセージ文(「Part 2 の `d3dx9_42.dll` を確認してください」)だけから、「必要なファイルが利用者の手元にある」と決めない。
- プリローダーのように、SKSE の外にある仕組みに頼る MOD は、Skyshim の側でその役目を持てないかを、先に考える(Skyshim は、ゲームの起動の最初から動いている)。

---

### 問題 18. 日本語のコメントがあると、Papyrus のコンパイルで宣言が欠ける(エラーは出ない)

**症状**
- `scripts` のコメントを日本語にしたあと、`build_pex.ps1` は成功と表示する。
- ところが、できた `.pex` が小さくなり(例: `UI.pex` が 2080 → 1087 バイト、`Form.pex` が 5067 → 2338 バイト)、宣言した関数の一部が入っていない。エラーも警告も出ない。

**原因**
- Papyrus のコンパイラ(`PapyrusCompiler.exe`)は、UTF-8 の日本語を、別の文字コードとして読む。コメントの直後の宣言が、文字の途中として飲み込まれて、欠ける。

**確認方法**
- `.pex` が、期待より小さくないか確認する。
- 確実な確認: SkyUI のスクリプトを、この追加宣言だけでコンパイルして、足りない関数が無いか調べる(`build_pex.ps1 -SkyUISource ...`)。

**修正**
- ソースのコメントは日本語のまま残す。`build_pex.ps1` の `Remove-Comments` が、コンパイル用の一時コピーから、`;` で始まるコメント行を取り除く。

**再発防止**
- 「コンパイルが通る」ことは、宣言が欠けていないことの証明にならない。`build_pex.ps1` は、できた `.pex` に、`additions` の宣言が入っているかを、自分で検証する。

---

### 問題 19. 追加宣言を足したはずの `.pex` に、宣言が入らない(バニラの版が使われる)

**症状**
- `build_pex.ps1` で作った `Form.pex` などに、`RegisterForModEvent` などの追加宣言が入っていない。

**原因**
- Papyrus のコンパイラは、作業フォルダにある同名の `.psc`(例: `Form.psc`)を、指定したファイルより先に使う。
- `build_pex.ps1` が、作業フォルダを、バニラの `.psc` があるフォルダにしていたため、追加宣言の無い、バニラの `Form.psc` が使われた。
- 以前、`.pex` に宣言が入っていると確認したのは、SKSE の完全版の `.psc` があるフォルダで実行したときの結果で、誤りだった(SKSE の `GetName`、`SetName` などの宣言が入っていた)。

**修正**
- `build_pex.ps1` で、作業フォルダを、追加宣言を足した `.psc` を置く一時フォルダにする。フラグファイルは、絶対パスで指定する。

**確認方法**
- `build_pex.ps1` の最後に、「追加した宣言は、すべて .pex に入っています。」と出る。
- 手で確認するなら、`.pex` の文字列に、追加した関数名が含まれているか調べる。

---

### 問題 20. PowerShell のスクリプトで、日本語の文字列が壊れて構文エラーになる

**症状**
- `build_pex.ps1` に、日本語を含む文字列(`Write-Host "…"` など)を足すと、実行時に「文字列に終端記号がありません」などの構文エラーが出る。

**原因**
- Windows PowerShell 5.1 は、BOM の無い UTF-8 のファイルを、日本語の文字コード(CP932)として読む。日本語が壊れて、引用符が閉じなくなる(コメントだけなら、問題が出にくい)。

**修正**
- `build_pex.ps1` を、BOM 付き UTF-8 で保存する。編集したあとも、BOM 付きで保存する。

**補足**
- コンパイラの診断メッセージは、標準エラー出力に出る。`$ErrorActionPreference = 'Stop'` のままだと、正常な診断も実行時エラーになるため、その部分だけ `'Continue'` にしている。

---

### 問題 21. セーブのロードの直後に、ゲーム本体の中でクラッシュする

**症状**
- 鍛冶などでクラフトメニューを使ったあと、セーブをロードし直すと、ゲームが落ちた。
- `skyshim.log` の末尾:

```
EXCEPTION code=C0000005 addr=... module=...\SkyrimSE.exe +0x289D3C
```

**調べ方**(クラッシュの場所が、`SkyrimSE.exe +0x...` のときの手順)
1. Address Library で、アドレスを含む関数を求める。`tools\addrlib_lookup.ps1` を使う。

```
.\tools\addrlib_lookup.ps1 -Bin "<...>\version-1-5-97-0.bin" -Rva 0x289D3C
→ nearest id=19154 offset=0x289D30 (+0xC) | next id=19155 offset=0x289D50
```

2. `SkyrimSE.exe` を逆アセンブルして(`tools\disasm.bat`)、その関数の命令を読む。この例では、関数が 32 バイトしかなく、次の内容だった。

```
mov rcx,[rcx+40h]     ; this の +0x40 にあるオブジェクト
test rcx,rcx / je ... ; 無ければ false
mov rax,[rcx]         ; そのオブジェクトの仮想関数の表
jmp [rax+0E8h]        ← ここで落ちた
```

3. 「仮想関数の表の中身が壊れている」ことから、**解放ずみのオブジェクトを使った**と判断した。

**原因(状況からの推定。確定ではない)**
- 拡張データの割り込み(`src\scaleform\extend_data.cpp`)は、メニューの処理が終わったあとで、そのメニューの一覧やサブメニューを触る。
- メニューが閉じる最中や、セーブのロードで破棄される最中に、解放ずみの一覧やサブメニューを触った。

**修正**
- 割り込みを、`UI::IsMenuOpen(メニュー名)` が真の間だけ動かすようにした。
- クラッシュのログに、スタックの中のゲーム本体と Skyshim を指す戻り先(`STACK[n] SkyrimSE.exe+0x...`)を、出すようにした(`src\runtime.cpp` の `CrashLogger`)。

**確認**
- 同じ操作(クラフトのあと、セーブをロードし直す)で、落ちなくなった。

**再発したとき**
- `EXCEPTION` の行と、続く `STACK[...]` の行から、どこから呼ばれたかを調べる。`STACK[n] skyshim.dll+0x...` があれば、Skyshim の中が経路に含まれる(`skyshim.pdb` で、関数名を引ける)。

**追記(2026-10-03): クラッシュした関数の正体と、上の「原因」の訂正**
- 落ちた関数(1.5.97 の `+0x289D30`)は、どこからも直接呼ばれていない(仮想関数)。実行ファイルの中から、この関数のアドレスを載せている仮想関数表を探したところ(`tools\vtable_lookup.ps1`)、`TESObjectREFR`、`Actor`、`PlayerCharacter`、各種 `Projectile` など 15 のクラスの、同じ位置(29 番目)にあった。
- CommonLib の定義と照らすと、`TESObjectREFR::GetObstacle()`(`data.objectReference ? data.objectReference->GetObstacle() : false`)で、`data` は `+0x40` にある。命令の並びと一致する。
- つまり、**メニューの処理ではなく、オブジェクトの参照(セーブのロードのあとに残った古い参照)の衝突判定**で落ちている。「拡張データの割り込みが、解放ずみの一覧を触った」という上の推定は、合っていなかった。
- 上の修正(`IsMenuOpen` の検査)は、このクラッシュとは関係がない。再現しなかったのは、たまたまと考える。しかも、この検査が、お気に入りのグループを壊した(問題 26)。検査は、問題 26 のとおりに置き換えた。
- Skyshim が、古い参照を保持する箇所は、見つかっていない(フォームは、呼ばれた時点のものしか使わず、保存していない。登録の記録は、VM のハンドルで、ポインタではない)。ゲーム本体、または他の MOD の問題の可能性がある。再発したら、`STACK[...]` の行で、経路に `skyshim.dll` が含まれるかを確かめる。
**追記 2(2026-10-03): 1.5.97(この PC、MO2)で再発。呼び出し元まで特定**
- `skyshim.log`:

```
EXCEPTION code=C0000005 addr=000002B8B1006750 module= +0x2B8B1006750   ← ヒープ上のアドレスを実行しようとした(壊れた関数ポインタ)
  STACK[0] SkyrimSE.exe+0x283EB1   ← 戻り先。直前の命令が落ちた呼び出し
  STACK[14] SkyrimSE.exe+0x283A7E
  STACK[22] SkyrimSE.exe+0x29EAC4
  STACK[28] SkyrimSE.exe+0x5AF972  STACK[42] SkyrimSE.exe+0x5ACC0A   ← メインループ(Main::Update の周辺)
```

- `+0x283EB1` の直前(逆アセンブル): `cmp qword ptr [rdi+40h],0`(`data.objectReference` が有るか)→ `mov rax,[rdi]; call qword ptr [rax+0E8h]`。つまり **`TESObjectREFR` の仮想関数表の 29 番目(`GetObstacle`)を、`rdi` の参照に対して呼んでいる**。`[rdi]`(仮想関数表のポインタ)がヒープのごみを指していたので、この参照は解放ずみか、上書きされている。追記 1 の関数の呼び出し元にあたる(ID 19100 の中。メインループから、セルの参照を処理する経路)。
- 直前の操作(Papyrus のログ): 11:21 と 11:23 に「Saving game」(セル移動時の自動セーブ)と `OnCellLoad`、11:23:48 にクラッシュ。お気に入りのグループ(問題 26〜28 の確認)を試していた時間帯。
- Skyshim 側で疑わしい箇所: 装備の関数(`EquipItemEx` / `EquipItemById` / `UnequipItemEx`)が、`ActorEquipManager::EquipObject` の後ろの引数を「キューに入れず、その場で適用(`queueEquip = false`、`applyNow = true`)」で呼んでいた。Papyrus のスレッドから 3D の更新をその場で行うことになり、SKSE はこれをしない(SKSE の `EquipItemEx` は `(音, 外さない, false, NULL)`、`UnequipItemEx` は `(true, 着けない, true, false, NULL)`。`skyrimSE\src\skse64\skse64\PapyrusActor.cpp`)。グループの装備はこの経路を通る。
- 対処: 引数を SKSE と同じ値にした(`src\papyrus\equip_api.cpp`)。あわせて、装備と解除の呼び出しを `EQUIP ...` の行として常に記録する(最初の 30 件)。次に落ちたとき、直前に装備があったかが分かる。
- 原因として**確定はしていない**(再現の手順が分かっていない)。次に落ちたら、`EQUIP` の行の有無と、`diag.txt` を置いて `DIAG_MENU_EVENT` の並びを見る。
- 2026-10-03 11:34 の再実行(1.5.97、この PC、`diag.txt` あり、装備の引数を直したビルド): クラフトメニュー → お気に入り(グループの登録 2 回 → グループの装備で `EQUIP EquipItemById` が 2 件)→ 終了。クラッシュなし。再現はしなかったが、1 回だけなので確定ではない。
---

### 問題 22. Skyrim 1.7.104 で、メインスレッドのフック位置が 1.6 系と違う

**症状**
- 1.6 系で知られている位置(ID 36564 + 0xC26)にフックすると、ゲームがクラッシュした(`EXCEPTION` の次に `STACK[n] skyshim.dll+...` が続く)。

**原因**
- 1.7.104 では、その位置の `call` は、引数を取る別の関数(`call 0x140CDD7E0`、`rcx` に変数のアドレス、`edx` に 0)だった。フックは、引数なしで元の関数を呼ぶため、クラッシュした。

**修正**
- 1.5.97 で、フックしている呼び出しの形(引数なしの `call` が 3 つ並び、最後がフックの対象。直後が `mov rcx,[グローバル変数]`)と同じものを、1.7.104 の逆アセンブル(`tools\disasm.bat`)から探した。
- 見つかった位置: ID 36564 + 0xC3D(`call 0x141082490`)。
- 取り違えを防ぐため、`call`(E8)であることと、直後が `48 8B 0D`(`mov rcx,[rip+x]`)であることを、実行時に検査する(`src\mainthread.cpp`)。

**同じ版で見つかった、ほかの違い**
- `SkyrimVM::impl` は +0x210(CommonLib の定義は +0x200)。`src\vm_layout.h`。
- リモートデスクトップの中では、ゲームが `GetSystemMetrics(SM_REMOTESESSION)` で判定して終了する。`skyshim.dll` が、その問い合わせに 0 を返す(`src\runtime.cpp`)。
- Address Library は形式 5(`versionlib-1-7-104-0.bin`)。CommonLib の `REL\ID.h` に、読み込みを追加した。
---

### 問題 23. Skyrim 1.7.104 で、Papyrus の「オブジェクトに紐づく関数」だけが失敗する

**症状**
- `Papyrus.0.log` に、次のエラーが出る。`SKSE.GetVersionRelease` のような静的な関数は、呼べている。

```
error: Unable to call RegisterForModEvent - no native object bound to the script object, or object is of incorrect type
stack:
    [SKI_WidgetManagerInstance (...)].SKI_WidgetManager.RegisterForModEvent() - "<native>"
```

**調べ方**
- `skyshim.log` には `EXCEPTION` が出ない(クラッシュではない)。ゲームの Papyrus ログ(`Documents\My Games\Skyrim Special Edition\Logs\Script\Papyrus.0.log`)を見る。
- このエラーは、`NativeFunction::MarshallAndDispatch` で `Variable::Unpack<TESForm*>()` が null を返したときに出る(`include\RE\N\NativeFunction.h`)。
- `Unpack` は `Object::Resolve` を経て、`Internal::VirtualMachine::GetSingleton()` を使う。これは `SkyrimVM::impl` を読む(`src\RE\V\VirtualMachine.cpp`)。

**原因**
- `SkyrimVM::impl` の位置は、1.5.97 では +0x200、1.7.104 では +0x210(問題 22 の続き。実機で、vtable の位置から確認した)。
- CommonLib の `GetSingleton()` は +0x200 を読んでいたため、1.7.104 では VM が null になり、フォームを取り出せなかった。

**修正**
- CommonLib の `SkyrimVM` に `GetImpl()` を追加し、AE のビルドでは +0x210 を読む。`VirtualMachine::GetSingleton()` と `SkyrimVM::SendAndRelayEvent` を、これを使うように直した。
- Skyshim 側の `src\vm_layout.h` も、`GetImpl()` を使う。

**再発したとき・ほかの版で同じ種類の問題を疑うとき**
- CommonLib のクラスのメンバーを、直接読む処理は、版が変わると同じようにずれる可能性がある。ゲームのメモリ(`VM_DIAG` のように、ポインタを一覧する診断)と、1.5.97 の配置を比べて、ずれの大きさを確かめる。
---

### 問題 24. `.pex` を作っても、Papyrus のログに `Cannot open store for class "SKSE"` が出続ける

**症状**(`Papyrus.0.log`)
- `Cannot open store for class "SKSE" / "UI" / "StringUtil" / "EquipSlot", missing file?`
- `Native static function GetVersion could find no matching static function on linked type SKSE. Function will not be bound.`(`UI`、`Utility`、`Form`、`Actor` なども同様)
- `Method RegisterForModEvent not found on SKI_...`、`Static function GetINIInt not found on object utility`
- `skyshim.log` は、`PAPYRUS_NATIVES_REGISTERED=PASS` など、すべて PASS で、`EXCEPTION` も無い。

**原因**
- Skyshim が登録したネイティブ関数は、宣言のある `.pex`(`SKSE.pex`、`UI.pex`、`Form.pex` など)が、ゲームから見えていないと、結び付かない。
- `.pex` を作っても、その MOD が MO2 で有効になっていなければ、ゲームには見えない。
- 1.7.104 の確認では、`build_pex.ps1` で作った MOD を、MO2 で有効にする前の状態だった。

**確認の手順**
1. MO2 の右ペインの「データ」タブで、`Scripts` の中に `SKSE.pex`、`UI.pex` があり、「MOD」の列が `Skyshim Scripts` になっているか。
2. 無ければ、MOD の一覧を更新(F5)し、`Skyshim Scripts` にチェックを入れる。新しく作った MOD は、チェックが外れた状態で、一覧の末尾に出る。
3. `Papyrus.0.log` に、`Cannot open store for class "SKSE"` が出なくなっているか。

### 同じ時に見つかった、`build_pex.ps1` の不具合
- `-SkyUISource` のパスを書き間違えても(例: 末尾に `>` が入っていた)、エラーで止まらず、最後に「SkyUI のスクリプトは、すべてコンパイルできました」と出た。確認が実行されていないのに、成功と表示していた。
- 修正: パス(`-Compiler`、`-VanillaSource`、`-SkyUISource`)の存在を、ビルドの前に確認し、存在しなければエラーで止める。確認した SkyUI のスクリプトの個数も、表示する。
---

### 問題 25. `Native function GetEquipType ... does not match existing signature on linked type SPELL`

**症状**(`Papyrus.0.log`)
- `error: Native function GetEquipType in empty state does not match existing signature on linked type SPELL. Function will not be bound.`
- お気に入りのグループで、呪文を装備するときに、右手・左手の判定ができなくなるおそれがある(`Spell.GetEquipType()` が結び付かない)。

**原因**
- `Spell.GetEquipType()` は、`EquipSlot` 型のオブジェクトを返す。ゲーム本体は、`EquipSlot` という型名を知らないため、登録した関数の戻り値の型が、`.pex` の宣言と一致しなかった。
- SKSE は、起動時に、フォームの種類(EquipSlot)に型名を結び付けている。Skyshim では、この登録が未実装だった(`STATUS.md` に、懸念として残していた)。

**修正**
- 関数を登録する前に、`a_vm->RegisterObjectType(FormType::EquipSlot, "EquipSlot")` を呼び、さらに、その型を ID と名前で解決しておく(`GetScriptObjectType`、`GetTypeIDForScriptObject`)(`src\papyrus\equip_api.cpp`)。
- 型の登録だけでは、エラーは消えなかった。登録の直後に、型を解決する呼び出しを入れたところ、1.7.104 の実機で、エラーが消えた(`EQUIPSLOT_TYPE` の行を出す診断として入れたものが、効いた)。関数を作るときに、戻り値の型を ID から引くため、先に解決しておく必要があると考えている。

**確認**
- `Papyrus.0.log` に、`GetEquipType ... does not match existing signature` が出なくなること。
- お気に入りのグループに、呪文(右手・左手)を入れて、装備できること。
---

### 問題 26. お気に入りメニューで、グループの切り替え(A/D)と追加ができない(1.7.104 で発覚。1.5.97 にも影響)

**症状**
- お気に入りメニュー(Q)で、A/D キーを押してもグループが切り替わらず、項目をグループに追加できない。
- MCM、インベントリ、お気に入りの表示、魔法、クラフト、マップ、ウィジェットは動く。
- `skyshim.log` では、入力は正常(`DIAG_GETLASTKEYCODE isDown=1 -> 30`(A)、`-> 32`(D))。お気に入りメニューへのメッセージも届く(`DIAG_FAV_MSG type=1`(kShow)…)。しかし、お気に入りの項目を足す処理の記録(`DIAG_FAVORITES`)が、一度も出ない。

**原因**
- 問題 21 のクラッシュ対策で入れた検査 `UI::IsMenuOpen(メニュー名)` が、お気に入りメニューでは常に偽だった。
- `IsMenuOpen` は、メニューの印 `kOnStack`(スタックに載っている)を見る。お気に入りメニューには、開いている間もこの印が付かない(1.7.104 の実機で確認)。また、どのメニューも、`kShow` の時点ではまだ載っていない。お気に入りは `kShow` で項目を足す必要があるため、二重に通らなかった。
- インベントリなどは、開いたあとに `kInventoryUpdate` / `kUpdate` が届くので、検査を通って動いていた。
- この検査は、1.5.97 のビルドにも入っている。1.5.97 でも、同じように壊れているはず(クラッシュ対策のあと、1.5.97 ではグループを確認していなかった)。

**修正**(`src\scaleform\extend_data.cpp`)
- `IsMenuOpen` をやめ、次の検査に置き換えた。
  - `kShow`: 検査なし(自分の `ProcessMessage` の中なので、オブジェクトも、元の処理が作ったばかりの一覧も、生きている)。
  - それ以外: `UI::GetMenu(メニュー名)` が、いま処理しているインスタンスと同じであること(閉じたあとの古いインスタンスを除く)。
  - いずれも、`uiMovie`(Scaleform の映像)があること。
- 問題 21 のクラッシュは、メニューの処理ではなかった(問題 21 の追記)ので、この置き換えで、クラッシュ対策が弱まることはない。

**確認**
- 1.7.104 と 1.5.97 の両方で、お気に入りのグループ(A/D の切り替え、追加、呪文の右手・左手)が動くこと。
- `skyshim.log` に、お気に入りを開いたとき `DIAG_FAVORITES ... native=<件数> ... formId=<0 以外>` が出ること。

**教訓**
- 対策を入れたら、その対策が触る機能(今回は、拡張データを使うすべてのメニュー)を、両方の版で確認し直す。クラッシュの再現だけを確認して済ませたのが、見落としの原因。
---

### 問題 27. 1.7.104 で、お気に入りメニューの A/D(グループやカテゴリの切り替え)が効かない

**症状**
- お気に入りメニューで A/D を押しても、グループもカテゴリも切り替わらない。グループへの追加(F → Enter)は、実は最後まで動いている(`UI_INVOKE ... updateGroupData` が出る)が、A/D でグループを選べないので、意図した場所に入らない。
- 1.5.97 では A/D が効く。

**調べ方**(`skyshim.log` の診断行)
- `DIAG_GETLASTKEYCODE isDown=1 -> 30 / 32`: 入力は SkyUI に届いている。
- `DIAG_MAPPEDKEY Left/menu=30 Right/menu=32`: 操作名からキー番号を引く処理(ControlMap)は正しい。
- `DIAG_FAV_AS ... _platform=0 _leftKeycode=-1 _rightKeycode=-1`: SWF が控えているキー番号が -1。ここが原因。
- `DIAG_INPUT_BUTTON device=0 idCode=30 key=30 control=Strafe Left`: 1.7.104 では、お気に入りメニューの中の A が「Strafe Left」(ゲームプレイの操作名)として届く。

**原因**(2 つの重なり)
1. SkyUI の `FavoritesMenu.as` は、`SetPlatform` の中で `GlobalFunctions.getMappedKey("Left"/"Right")` を呼び、`_leftKeycode` / `_rightKeycode` に控える。`getMappedKey` は `_global.skse` が無ければ -1 を返す。ゲームは `SetPlatform` を**メニューの作成中**に呼ぶが、Skyshim の `skse` の注入は**作成が終わった後**(作成関数の包み)なので、その時点では `skse` が無く、-1 のままになる。SKSE は SWF の読み込み時(`BSScaleformManager::LoadMovie`)に注入するため、この問題が無い。
2. 1.5.97 では、メニュー内の A が「Left」操作として届き、Scaleform の矢印扱い(`navEquivalent == LEFT`)で切り替えが動くため、1 が表に出なかった。1.7.104 では A が「Strafe Left」として届き、矢印扱いにならないため、`skseKeycode == _leftKeycode` の判定だけが頼りになり、-1 では何も起きない。

**修正**(`src\scaleform\inject.cpp`)
- 作成関数の包みで、`skse` を注入した直後に `menu->RefreshPlatform()`(ゲームの仮想関数。`SetPlatform` を呼び直す)を呼ぶ。SkyUI の `getMappedKey` が、今度は正しい値を返す。
- `RefreshPlatform` は、入力装置(キーボード/ゲームパッド)が変わるたびにゲームが呼ぶものなので、繰り返し呼んでよい。

**確認**
- お気に入りを開いたときの `DIAG_FAV_AS` が `_leftKeycode=30 _rightKeycode=32` になること。A/D でカテゴリが、Space のあと A/D でグループが切り替わること。F → A/D → Enter でグループに追加できること。
- 1.5.97 でも同じ修正が入る。SkyUI の他のメニュー(インベントリなど)も `SetPlatform` でキー番号を控えるので、同じ恩恵がある。

**備考**
- 作成中に `skse.*` を呼ぶ SkyUI の処理(`InitExtensions` の `ExtendData` など)が届かない問題も、根は同じ(問題 21 の前の記録「ExtendData first cut」)。根本的には SKSE と同じく SWF の読み込み時に注入するのがよいが、関数の先頭を差し替える仕組みが要るため、今は `RefreshPlatform` の呼び直しで対応している。
---

### 問題 28. お気に入りのグループにアイテムを登録しても、グループに表示されない(アイテム ID が常に 0 だった)

**症状**
- お気に入りメニューで F → グループを選ぶ → E(Accept)としても、グループにアイテムが入らない。
- `skyshim.log` では、`UI_INVOKE ... updateGroupData argc=36 result=1` が出て、Papyrus 側の登録処理は「成功」している。

**原因**(2 つ)
1. Skyshim の拡張データは、`itemId` を常に 0 にしていた。SkyUI の SWF(`GroupDataExtender.processGroupData`)は、グループの項目が 0 なら「空き」として読み飛ばすため、itemId 0 のアイテムは、グループに表示されようがない。1.5.97 でも同じ。
2. `skse.SendModEvent` の 4 つ目の引数(送り手の formId)を無視していた。SkyUI は `SendModEvent("SKIFM_groupAdd", itemId, groupIndex, formId)` と渡し、Papyrus の `OnGroupAdd` が `a_sender` を Form として保存する。無視すると `None` が保存され、グループの装備(`GroupUse`)もできない。

**SKSE の仕組み**(`skyrimSE\src\skse64\skse64\PapyrusActor.cpp` の `CalcItemId`、`Hooks_Scaleform.cpp` の `favMenuDataHook`、`HashUtil.cpp`)
- `itemId = CRC32(表示名, formID & 0x00FFFFFF)`。所持品はエントリの表示名(付けた名前があればそれ)、呪文は名前そのもの。保存される番号ではなく、毎回この式で求める。CRC32 は標準の表(多項式 0xEDB88320)で、開始値を反転して回し、最後にもう一度反転する。
- `EquipItemById(item, itemId, slot)` は、同じ式で一致する山(extra list)を所持品から探し、その 1 個を装備する。`GetEquippedItemId` / `GetWornItemId` は、装備している山の表示名から求める。
- `SendModEvent` の 4 つ目は formId で、`LookupFormByID` で Form にして送り手にする。

**修正**
- `src\item_id.{h,cpp}`: 上の式を 1 か所に実装(所持品のエントリ、山、呪文の 3 通り)。
- `src\scaleform\extend_data.cpp`: 所持品・お気に入り・魔法メニューの項目に、この itemId を付ける。
- `src\papyrus\equip_api.cpp`: `GetEquippedItemId` / `GetWornItemId` は装備している山から求め、`EquipItemById` は一致する山を探して装備する(装備していない山を優先。SKSE の二刀流の細かい場合分けは省いた)。
- `src\scaleform\inject.cpp`: `SendModEvent` の 4 つ目を Form にして渡す。

**確認**
- お気に入りで F → A/D でグループを選ぶ → E で、アイテムがグループに入り、Space → A/D でそのグループを表示すると、そのアイテムだけが出ること。
- グループの装備(既定は R)で、グループの武器や呪文が装備されること。
- 1.5.97 でも同じ修正が入る(同じ不具合があった)。

**教訓**
- 「常に 0 でよい」とした実装は、SkyUI 側の条件(0 を空きとして扱う)を確かめないまま置いたもので、1.5.97 で「動いた」と見えたのは、登録の流れが最後まで走っただけだった。SKSE の実装を写すべき部分は、推測で代用せず、本家のソースを読んで同じ式にする。

---

### 問題 29. 1.7.104 で、MO2 から起動すると翻訳の取り込みで落ちる(`EXCEPTION ... SkyrimSE.exe +0x0`)

**症状**
- ゲームのフォルダから直接起動すると通る(有効なプラグインが 0 で、翻訳ファイルを読まない)。MO2 から起動(SkyUI が有効で翻訳ファイルがある)すると、`TRANSLATIONS plugins.txt=...` の直後に `EXCEPTION code=C0000005 addr=... module=SkyrimSE.exe +0x0`、`STACK[...]` に `skyshim.dll` が含まれる。

**原因**
- CommonLib の `BSScaleformTranslator::GetCachedString` は、AE 用の ID 69188 を使う。1.7.104 の Address Library ではこの ID が未登録(値 0)で、`REL::ID` はベースアドレス + 0、つまり実行ファイルの先頭を呼んだ。
- 形式 5 の Address Library は「無い ID」を 0 として持ち、CommonLib は 0 でも報告しない(問題 31)。

**調べ方**
- `versionlib-1-7-104-0.bin` で ID 69186〜69189 の値が 0、69190 は非 0 と確認。
- 1.5.97 の同じ関数(ID 67844、`+0xC29900`)の先頭の並び(`mov [rsp+8],rcx; push rbp; push rsi; push rdi; push r12; push r13; push r14; push r15; mov rbp,rsp; sub rsp,60h; mov qword ptr [rbp-10h],-2`)と同じものを、1.7.104 の逆アセンブル(`tools\disasm.bat`)から探す。2 件あり(`+0xEB1430` はバイト幅の文字列版、`+0xEB1D20` はワイド文字列版。`movzx eax, byte ptr [rdx]` と `word ptr [rdx]` の違い)、ワイド版が ID 443410。

**修正**
- `src\translation.cpp` の `GetCachedStringFor` で、版ごとに ID を切り替える(AE は `REL::ID(443410)`)。CommonLib 本体は変えていない。

**教訓**
- 直接起動と MO2 からの起動では、有効なプラグインが違い、通る経路が違う。1.7.104 の確認は、必ず MO2 から行う。

---

### 問題 30. リモートデスクトップの中では、1.7.104 が起動直後に終了する(終了コード 0)

**症状**
- ローダーで起動すると 2〜3 秒で終了する。`skyshim.dll` を入れない素の `SkyrimSE.exe` でも同じ。`skyshim.log` は `MENU_MANAGER=PASS` 付近で途切れる。クラッシュではない。

**原因**
- ゲームが `GetSystemMetrics(SM_REMOTESESSION)` でリモートセッションを判定し、終了する。これまで MO2 の SKSE プラグイン `hide_remote_desktop.dll` で回避していたが、Skyshim は SKSE プラグインを読まない。

**修正**
- `src\runtime.cpp`: 実行ファイルの取り込み表(IAT)で `USER32.dll` の `GetSystemMetrics` を差し替え、`SM_REMOTESESSION` の問い合わせにだけ 0 を返す(`REMOTE_SESSION_HIDE=PASS (GetSystemMetrics hooked)`)。1.5.97 のビルドにも入る。

**確認**
- `REMOTE_SESSION_HIDE=PASS` が出て、メインメニューまで進む。

---

### 問題 31. 1.7.104 の Address Library(形式 5)を、CommonLib が読めない

**症状**
- `ADDRESS_DB_FILE=PASS` のあと `REL_MODULE=PASS` まで出て、`ADDRESS_LIBRARY=PASS` が出ないまま終了する(問題 30 と重なって見つかった)。CommonLib の `REL\ID.h` は、形式 1(1.5 系)と 2(1.6 系)しか受け付けない。

**調べ方**
- `versionlib-1-7-104-0.bin` の先頭の int32 が 5。ヘッダは、形式(4 バイト)、版(16)、名前(固定 64)、ポインタ幅(4)、予約(4)、件数(8。= 最大の ID + 1)。そのあとに、ID 1 から順に 4 バイトのアドレスが並ぶ(0 は「無い」)。
- 1.6.1170 の既知の値(ID 400327 = UI の単一体、400000 など)と 1.7.104 の値を並べて、添え字が「ID - 1」であることを確認した。実機の `KNOWN_ID_RESOLVE=PASS` でも裏付けた。

**修正**
- `third_party\CommonLibSSE-NG-MIT\include\REL\ID.h` に、形式 5 の読み込みを追加(ヘッダの読み方と、ID 1 からの連番の展開)。

**注意**
- 形式 5 では「無い ID」が 0 で入っている。CommonLib は 0 でも報告しないので、新しい ID を使うときは値を確認する(問題 29)。`tools\addrlib_lookup.ps1` は形式 1 用。形式 5 は `[BitConverter]::ToUInt32(bytes, 100 + 4 * (id - 1))` で読める。

---

### 問題 32. 版の違うローダーを使った、または Address Library が見えない(別 PC の 1.7.104)

**症状 A**: `skyshim.log` が `STOP: build flavour SE(1.5.x) does not match runtime` で止まる。
- 原因: MO2 に登録したローダーが `build-se`(1.5.97 用)。1.7.104 には `build-ae` のローダーを使う(1.3 の表)。

**症状 B**: `ADDRESS_DB_FILE=FAIL ...\Data\SKSE\Plugins\versionlib-1-7-104-0.bin`。
- 原因: Address Library(1.7.104 用)が MO2 に無い、または使うプロファイルで無効(問題 3 と同じ)。
- 対処: MO2 で有効にするか、ゲームの `Data\SKSE\Plugins` に直接置く。

**症状 C**: `Papyrus.0.log` が出ない。
- 問題 4(`[Papyrus]` の重複、`LocalSettings` で読む INI が変わる)と問題 5(`Logs\Script` フォルダ)を順に確認する。

---

### 問題 33. 1.5.97 で、お気に入りの A/D とグループ追加が動かなかった(2026-10-01。入力の順序と拡張データ)

**症状**
- Q のお気に入りメニューで A/D が効かず、グループにも追加できない(1.5.97、MCM などは動いていた)。

**原因 1(入力)**
- SkyUI の `InputDelegate` は、メニューへのキー入力のたびに `skse.GetLastKeycode(true)` と `GetLastControl(true)` を読んで `details.skseKeycode` を作る。Skyshim の入力の受け取り(イベントシンク)が、メニューの入力処理より後に登録されていたため、読まれる時点で値が前のキーのままだった。
- `GetLastKeycode` の引数を「読んだらリセットするか」と誤解していた。正しくは「押した(true)/離した(false)の、最後のキー」。`GetLastControl` も仮の実装だった。

**修正 1**(`src\events\events.cpp`)
- `BSInputDeviceManager` のイベント源の**先頭**にシンクを登録する(`PrependEventSink`)。`GetLastKeycode` / `GetLastControl` は、押下と解放を別々に記録して返す。

**原因 2(拡張データ)**
- グループへの登録は、項目の `formId` と `itemId`(SKSE の ExtendData が付ける)を使う。SkyUI の SWF はメニューの作成中(`InitExtensions`)に `skse.ExtendData(true)` を呼ぶが、Skyshim の `skse` の注入は作成後なので、この呼び出しは届かない(問題 27 と同じ根)。

**修正 2**(`src\scaleform\extend_data.cpp`)
- 各メニュー(インベントリ、コンテナ、売買、贈り物、お気に入り、魔法、クラフト)の `ProcessMessage`(仮想関数表の 4 番)に割り込み、元の処理のあとに、一覧の各項目へ `formType`、`formId`、`itemId`、`keywords`、防具・武器・矢弾・本・魔法の項目を足し、`skyui_itemDataProcessed` を戻して `InvalidateData` で再処理させる。クラフトは、サブメニューの一覧と AS の一覧の件数が一致するときだけ(`CRAFTING_COUNT_MISMATCH` が出たら足していない)。
- `ExtendData` などの呼び出し自体は、何もしない実装にした(届かないため)。

**補足**
- このときの `itemId` は 0 のままで、問題 28 の原因が残った。A/D は 1.5.97 では矢印扱いで動いたため、問題 27 の原因も隠れていた。

---

## 3. 1.7.104 対応で見つかった、1.5.97 との差分一覧

| 項目 | 1.5.97 | 1.7.104 | 対応した場所 | 問題 |
|---|---|---|---|---|
| Address Library の形式 | 形式 1(`version-1-5-97-0.bin`) | 形式 5(`versionlib-1-7-104-0.bin`。ID 1 からの 4 バイト配列、無い ID は 0) | CommonLib `REL\ID.h` | 31 |
| リモートデスクトップ | 影響なし | `GetSystemMetrics(SM_REMOTESESSION)` で終了 | `src\runtime.cpp`(IAT 差し替え) | 30 |
| `SkyrimVM::impl`(Papyrus の VM 本体)の位置 | +0x200 | +0x210 | CommonLib `SkyrimVM::GetImpl()`、`src\vm_layout.h` | 23 |
| メインスレッドのフック位置(`Main::Update` の呼び出し) | ID 35565 + 0x748 | ID 36564 + 0xC3D(1.6 系の +0xC26 は引数つきの別の呼び出し) | `src\mainthread.cpp`(直後の命令 `48 8B 0D` も検査) | 22 |
| `GetCachedString`(翻訳キー用の文字列登録) | ID 67844 | ID 443410(CommonLib の 69188 は未登録) | `src\translation.cpp` | 29 |
| `EquipSlot` 型(`Spell.GetEquipType` の戻り値) | 未確認 | 型を登録したあと、ID と名前で解決しないと結び付かない | `src\papyrus\equip_api.cpp` | 25 |
| お気に入りメニューの `kOnStack` の印 | (未確認) | 開いている間も付かない。`UI::IsMenuOpen` は常に偽 | `src\scaleform\extend_data.cpp`(`GetMenu` と `uiMovie` で判定) | 26 |
| お気に入りメニューの中の A キーの操作名 | 「Left」(矢印扱いで動く) | 「Strafe Left」(矢印扱いにならず、`skseKeycode` だけが頼り) | `src\scaleform\inject.cpp`(注入後に `RefreshPlatform`) | 27 |
| `ControlMap`、`ItemList`、`FavoritesMenu` の配置 | — | 1.5.97 と同じ(`CM_DIAG`、`DIAG_ITEMLIST`、`DIAG_FAVORITES` で確認) | 変更なし | — |

## 4. 1.7.104 で動くことを確認した範囲(2026-10-03)

- MCM(表示、翻訳)、インベントリ、お気に入り(表示、A/D、グループの登録と装備。2026-10-03 に確認)、魔法、クラフト(見た目)、マップ(ホイール、F で移動)、HUD のアクティブ効果ウィジェット、セーブ。
- 未確認: MCM のキー割り当て、売買・贈り物・コンテナの拡張データ、クラフトの拡張データ、問題 21 のクラッシュの再現有無。

## 5. 調査の道具と診断行

| 道具 | 使い方 |
|---|---|
| `tools\addrlib_lookup.ps1` | `-Bin <version-1-5-97-0.bin> -Rva 0x289D3C` → その位置を含む関数の ID と先頭。クラッシュの `+0x...` を関数に直す(形式 1 用) |
| `tools\disasm.bat` | `SkyrimSE.exe` を `dumpbin` で逆アセンブル(300 MB ほど)。`0000000140289D30:` の行(0x140000000 + RVA)から読む |
| `tools\vtable_lookup.ps1` | `-Exe <SkyrimSE.exe> -Bin <bin> -Rva 0x289D30` → その関数を載せている仮想関数表(クラス名)と、表の中の位置。直接呼ばれない関数(仮想関数)の持ち主を知る |
| 1.7.104 の関数探し | 1.5.97 で分かっている関数の先頭の命令の並びを、1.7.104 の逆アセンブルから検索する(問題 22、29) |
| `EXCEPTION` + `STACK[n]` | `src\runtime.cpp` の `CrashLogger`。スタックの中のゲーム本体と `skyshim.dll` を指す値を出す。`skyshim.dll+0x...` は `skyshim.pdb` で関数名が引ける |
| `VM_DIAG` / `CM_DIAG` | オブジェクト(`SkyrimVM`、`ControlMap`)の先頭のポインタ値を一覧にして、CommonLib の配置と比べる(問題 23) |

`skyshim.log` の診断行(普段は出ない。ログのフォルダ `...\Skyshim\` に `diag.txt` という空のファイルを置くか、環境変数 `SKYSHIM_DIAG` を設定して起動すると出る。`skyshim.log` の先頭の `DIAG=on/off` で確認できる。各行は最初の数回だけ出る):

| 行 | 意味 |
|---|---|
| `DIAG_INPUT_BUTTON device= idCode= key= control=` | ボタン入力が Skyshim に届いたか。`control` はそのときの操作名(どの入力の場面が有効かが分かる) |
| `DIAG_GETLASTKEYCODE isDown= -> key` | SkyUI が読んだ最後のキー番号 |
| `DIAG_MAPPEDKEY ...` | 操作名からキー番号を引く処理の結果(起動時) |
| `DIAG_ITEMLIST` / `DIAG_FAVORITES` | 一覧の件数と最初の項目のフォーム(拡張データが届く前提の確認) |
| `DIAG_FAV_MSG type= flags= registered=` | お気に入りメニューに届いたメッセージの種類(1 = 表示、0 = 更新、7 = 所持品の更新、6 = ユーザー)と印 |
| `DIAG_FAV_AS _platform= _groupAddKey= ... _leftKeycode=` | SkyUI の SWF の内部変数(キー番号が届いているか) |
| `DIAG_MENU_EVENT <menu> open/close targets=` | メニュー開閉の通知の送り先(Papyrus の登録先)の件数 |
| `PAPYRUS_CALL UI_INVOKE values menu= target= argc= movie= result=` | Papyrus から画面への呼び出し(`UI.Invoke*`)の宛先と結果 |
| `PAPYRUS_CALL EQUIPSLOT_TYPE ...` | `EquipSlot` 型の登録と解決の結果 |

## 6. 現在の状態と残っている課題(2026-10-03)

**解決ずみ(両方の版)**
- MCM(表示、翻訳、キー割り当て(1.5.97 で確認))、インベントリ、お気に入り(表示、A/D、グループの登録と装備(1.7.104 で確認))、魔法、クラフト、マップ、ウィジェット、セーブとロード、SKSE のスクリプト無しの環境。

**両方の版で確認ずみ(2026-10-03)**
- 問題 26〜28 の修正(お気に入りの A/D、グループの登録と装備)。1.7.104 と 1.5.97(どちらもこの PC、MO2)で、画面上も正常に動くことを確認した。

**未解決・今後**
- 問題 21 のクラッシュ(`TESObjectREFR::GetObstacle`、ロード後の古い参照)の原因は未特定。再発したら `STACK[...]` で経路を見る。
- `skse` の注入が、SKSE より遅い(メニュー作成後)。作成中の `skse.*` 呼び出し(`ExtendData`、`SetPlatform` の `GetMappedKey`)は、別の手段(`ProcessMessage` の割り込み、`RefreshPlatform` の呼び直し)で補っている。根本対策は、SKSE と同じ `BSScaleformManager::LoadMovie` での注入(関数の先頭を差し替える仕組みが要る)。
- 付呪(`EnchantConstructMenu`)の拡張データは未対応。`ExtendForm`、`GetPluginVersion` は未実装(現行の SkyUI は使わない)。
- `EquipItemById` は、SKSE の二刀流の場合分けを省いている(問題 28)。
- 診断行は、普段は出さない設定にした(5 章)。調査のときだけ `diag.txt` で有効にする。
- `SkyrimSE.exe` の SHA256(1.7.104)を `PROVENANCE.md` に記録する。
---

### 問題 34. LE 用のローダーが、`HANDLE` や `MAX_PATH` が未定義でコンパイルできない(日本語コメントと行継続)

**症状**
- `le\loader_main.cpp` で `#include <windows.h>` を書いているのに、`'HANDLE': 定義されていない識別子です` など大量のエラー。同時に `warning C4819: ファイルは、現在のコード ページ (932) で表示できない文字を含んでいます`。

**原因**
- ソースは UTF-8(BOM なし)で、コメントが日本語。`/utf-8` を付けないと、コンパイラはコードページ 932(Shift-JIS)として読む。UTF-8 の日本語の末尾のバイトが `\`(0x5C)になることがあり、コメント行の末尾の `\` が「行継続」と解釈されて、次の行の `#include <windows.h>` がコメントに取り込まれて消えた。
- SE 版は `target_compile_options(skyshim PRIVATE /utf-8 ...)` を付けていたが、新しく作った LE のターゲットに付け忘れた。

**修正**
- `le\CMakeLists.txt` で、ディレクトリ全体に `add_compile_options(/utf-8 ...)` を付けた。

**教訓**
- 日本語のコメントを含むソースを持つターゲットには、必ず `/utf-8` を付ける。症状が「include した型が無い」でも、原因は文字コードのことがある(`warning C4819` が手がかり)。
---

## 7. Skyrim LE(1.9.32)版で見つかった問題(2026-10-03)

LE 版(`le\`)は、CommonLib と Address Library を使わず、SKSE 1.7.3 のソースにある固定アドレスで作る。割り込みの場所と確認方法は `docs\BUILD.md` の 9 章。

### 問題 35. 割り込み先のバイト列が合っているのに、`EXTEND_FAV_ITEM_HOOK=FAIL` などになる

**症状**
- `skyshim.log` に `EXTEND_FAV_ITEM_HOOK=FAIL (bytes at 0085C616: FF D0 8B CE E8 differ from the expected ones)`。表示されたバイト列は、期待していた `FF D0 8B CE E8` と同じ。

**原因**
- 確認用の関数が、「期待するバイト列の長さ」ではなく「書き換える長さ」(9 バイト)で `memcmp` していた。期待する配列は 5 バイトしかないので、配列の外のメモリと比べて、必ず一致しなかった。

**修正**
- `le\scaleform\extend_data.cpp` の `WriteJump` に、「比べる長さ」と「書き換える長さ」を別々に渡すようにした。

**教訓**
- 割り込み先の確認は、「命令の先頭の数バイト(飛び先の判定に十分な分)を比べ、置き換えはその命令全体の長さで行う」の 2 つの長さを、明示的に分ける。

### 問題 36. 型の分からないオブジェクトの `__thiscall` の関数を、メンバー関数ポインタの変換で呼ぶと、`static_assert(sizeof(Fn) == 4)` で止まる

**症状**
- `MemberFn<void (Dummy::*)()>(アドレス)` が、`Dummy` を前方宣言(`class Dummy;`)だけにしていると、`static_assert` で失敗する。

**原因**
- MSVC は、クラスの継承の形が分からない(宣言だけの)クラスのメンバー関数ポインタを、最も一般的な形(仮想継承に対応した、4 バイトより大きい表現)にする。単一継承(4 バイト)になるのは、クラスの定義が見えているときだけ。

**修正**
- `le\game\types.h` で `class Dummy {};` と、中身のないクラスとして定義した(宣言だけにしない)。

**教訓**
- SKSE の `DEFINE_MEMBER_FN` と同じ方法(共用体での読み替え)は、「定義が見えている、単一継承のクラス」でしか使えない。前方宣言のクラスでは使わない。

### 問題 37. `IFunctionArguments::Output` で `VMValue` の配列を添字で参照すると、`サイズが不明です`(C2036)になる

**症状**
- `le\game\vm.h` の `Output::Get` で `&data[a_idx]` と書いたところ、`'VMValue *': サイズが不明です`。

**原因**
- `IFunctionArguments` を `VMValue` の定義より前に置いたため(`QueueEvent` の宣言より前に必要)、`VMValue` が不完全な型の時点でポインタの加算をしていた。

**修正**
- 要素の大きさ(8 バイト)を明示して、バイト単位のアドレス計算にした(`VMValue` は 8 バイトで固定。`static_assert` で確認している)。

### 問題 38. LE で、ゲームを終了すると `EXCEPTION code=C0000005 addr=0055E05F` が記録される(原因は未確定)

**症状**
- ゲームを終了すると(メインメニューでウィンドウを閉じた場合)、`skyshim.log` の最後に次の行が出て、`TESV.exe` の終了コードが `0xC0000005` になる。遊んでいる間の動作には影響しない。
- MO2 と SkyUI を使った起動(ユーザーの実行)でも、ゲームのフォルダからの直接の起動(SkyUI なし)でも、同じ場所で起きた(2 回中 2 回)。

```
EXCEPTION code=C0000005 addr=0055E05F module=...\TESV.exe +0x15E05F
  STACK[3] TESV.exe+0x15E308
  STACK[5] TESV.exe+0x15E070
  STACK[10] TESV.exe+0x15E308
  STACK[12] TESV.exe+0x15E070
  STACK[17] TESV.exe+0x15E308
  STACK[19] TESV.exe+0x15FA48
  (中略)
  STACK[51] TESV.exe+0x37804
  STACK[57] TESV.exe+0x38318
  STACK[59] TESV.exe+0x29E365
  (中略)
  STACK[153] skyshim_le.dll+0x21AF
  STACK[160] skyshim_le.dll+0x22BEC
```

**原因**
- 未確定。分かっているのは、次のことまで。
- 場所は、ゲーム本体の終了処理の中。`WinMain` の後始末(0x0069E363)が `TES`(0x01B2E864)を削除し、そのデストラクター(0x00437670)が `DataHandler` の後始末(0x0043E910)を呼び、0x0055FA32 のループが `TESIdleForm`(待機動作のフォーム)を順に削除する。`TESIdleForm` のデストラクター(0x0055DF80)は、自分の子(`+0x20` の配列)を 1 つずつ取り出し、子の「親へのポインタ」(`+0x24`)を 0 にしてから削除する(子についても同じことを繰り返す)。
- 例外の命令は、0x0055E05F の `mov dword ptr [eax+24h],0`。子を取り出す関数(0x004885E0)は、番号が要素数以上のときに 0 を返すが、この場所は 0 かどうかを調べずに書き込む(0x0055FA3A のループの側は調べている)。取り出した子が 0 か、無効なポインタのときに落ちる。
- スタックにある Skyshim のアドレスは、`WinMain` を呼び出した枠(一番底)だけ。Skyshim は `TESIdleForm` を扱っていない。
- ゲーム本体だけ(Skyshim なし)でも起きるのか、Skyshim の割り込みが間接的に関係しているのかは、切り分けていない。Skyshim を読み込まない起動での終了は、まだ試していない(リモートデスクトップの中では、Skyshim の `SM_REMOTESESSION` の対策が無いと、ゲームが正常に起動しないおそれがある。問題 30)。

**修正**
- まだしていない。切り分けるには、割り込みを設置せず、`SM_REMOTESESSION` の対策と例外の記録だけを行う起動の方法を用意し、同じ手順(メインメニューでウィンドウを閉じる)で比べる。

**教訓**
- 例外の記録(`le\runtime.cpp` の `CrashLogger`)は、終了処理の中の例外も書く。ログの最後に `EXCEPTION` があっても、遊んでいる途中で落ちたとは限らない。`STACK` に `TESV.exe+0x29E365`(`WinMain` の後始末)と `TESV.exe+0x38318`(`TES` の削除)があれば、終了処理の中である。
- クラス名は、仮想関数表から分かる。関数(削除用のデストラクター)のアドレスを、`TESV.exe` の中から 4 バイトの値として探すと、仮想関数表の先頭が見つかる。その 4 バイト前が RTTI の情報で、そこから型の名前(`.?AVTESIdleForm@@`)をたどれる。0x0055E300 → `TESIdleForm`、0x00438310 → `TES`。
- 動作確認では、起動と画面だけでなく、終了のあとの `skyshim.log` と終了コードも見る。

**参照元**
- `le\runtime.cpp`(`CrashLogger`)。SKSE 1.7.3 の `GameData.cpp`(`g_TES` = 0x01B2E864、`DataHandler` = 0x012E2CB8)。`dumpbin /disasm` の出力の 0x0055DF80〜0x0055E085、0x0055FA02〜0x0055FA4D、0x00437670〜0x00437804、0x0069E353〜0x0069E365。

**LE 版の確認した範囲(2026-10-03)**
- ローカルの非 Steam 版 `TESV.exe` 1.9.32.0.8 で、メインメニューまで起動し、L1〜L5 の割り込みがすべて `PASS`。
- MO2「Skyrim LE」に、SkyUI(LE 版)と `Skyshim LE Scripts` を入れた構成で、ユーザーが起動と動作を確認した。`skyshim.log` では、割り込みがすべて `PASS` で、`Interface\Translations\SkyUI_JAPANESE.txt` から 241 件の翻訳を取り込んでいる。
- 終了時の例外(問題 38)は未解決。

## 8. SKSE プラグインの読み込み(SE/AE)で見つかった問題(2026-10-03)

SKSE プラグイン(`Data\SKSE\Plugins` の DLL)の読み込みは、`src\plugins\` にある。使い方、ログの行、機能の状態は `docs\BUILD.md` の 10 章。

### 問題 39. プラグイン用の中継メモリ(トランポリン)の確保が、常に失敗する

**症状**
- `skyshim.log` に `PLUGIN_TRAMPOLINE branch pool=0000000000000000 size=0x0`。
- プラグインは、確保に失敗すると自前の確保に切り替えるので、読み込みは `status=loaded` になる。ログのこの行を見ないと気づかない。

**原因**
- 実行ファイルの近く(相対 32 ビットの分岐が届く範囲)の空き領域を探すとき、`VirtualQuery(アドレス - 1)` の結果を「空き領域の全体(先頭と大きさ)」だと思っていた。
- `VirtualQuery` が返すのは、「指定したアドレスのページから上へ、同じ状態が続く範囲」。空き領域の先頭は返さない。直前の 1 ページ(4 KB)しか返らないので、必要な大きさ(256 KB)に足りず、1 ページずつ下がるだけで、最後まで見つからなかった。

**修正**
- `src\plugins\plugin_win.cpp` の `AllocNear`。候補のアドレスを、モジュールの手前から割り当て単位(64 KB)ずつ下げ、「そのアドレスから上へ、必要な大きさが空いているか」を調べて確保する。使用中のときは、その確保の先頭(`AllocationBase`)の手前まで飛ばす。
- 結果: `PLUGIN_TRAMPOLINE branch pool=00007FF7D58A0000 size=0x40000 (module 00007FF7D58E0000)`(実行ファイルのすぐ手前)。

**教訓**
- `VirtualQuery` は、上の方向にしか範囲を返さない。下の方向へ探すときは、候補のアドレスを自分で動かす。
- 失敗しても代わりの手段で動き続ける処理は、結果をログに出して、確かめる。

**参照元**
- `src\plugins\plugin_win.cpp`(`AllocNear`)。Windows の `VirtualQuery` の説明(`MEMORY_BASIC_INFORMATION` の `BaseAddress` と `RegionSize`)。

### 問題 40. クラッシュの記録(`crash-*.log`)が書かれない(上のフィルターをゲームが置き換える)。直したあと、自分の読み取りが「例外」として記録される

**症状**
- `SKYSHIM_SELFTEST=crash` でわざとクラッシュさせても、`skyshim.log` に `CRASH_LOG=` が出ず、`crash-*.log` ができない(終了コード 0xC0000005)。登録の `CRASH_HANDLER=PASS` は出ている。
- VEH(1 回目の例外)で書くようにしたあと、1 つのクラッシュで `crash-*.log` が 2 回書かれ(同じ名前で上書き)、中身が Skyshim 自身の VEH の中の読み取りの例外(`skyshim.dll+0x4820`)になっていた。
- さらに、書いている最中に `skyshim.dll` の中でアクセス違反(`CRASH_LOG=FAIL`)。

**原因**
1. `SetUnhandledExceptionFilter` で登録したフィルターを、ゲームが WinMain のあとで置き換える(`SkyrimSE.exe+0x5B8E70`。Skyshim の登録は WinMain の前、プラグインの読み込みの直後)。置き換えられると上のフィルターは呼ばれず、Windows の既定の処理でプロセスが終わる。
2. VEH(`runtime.cpp` の `CrashLogger`)のスタックの走査が `__try { v = stack[i]; } __except` でスタックの上端を越えて読み、その読み取りのアクセス違反が「1 回目の例外」として VEH 自身に届いていた。`__except` で捕まえて続く例外なので、クラッシュではないが、1 回目の例外の時点では区別できない。
3. `Readable(アドレス, 8)` が、アドレス + 8 が折り返す値(レジスタの -1 = 0xFFFFFFFFFFFFFFFF)で、`while (p < end)` が 1 回も回らずに true を返していた。`VirtualQuery` に通らない値が、読める扱いになった。

**修正**
1. VEH から例外のたびに `SetUnhandledExceptionFilter(自分のフィルター)` を呼び直し、置き換えられていたら、置き換えたフィルターを「前のフィルター」として覚えて、自分のあとに呼ぶ(`CRASH_HANDLER re-asserted (top-level filter had been replaced by <アドレス>)` を、相手が変わったときに 1 回出す)。
2. スタックの走査は、`__try` ではなく `VirtualQuery`(`win::IsReadable`)で読めるかを調べてから読む。
3. `Readable` で、末尾が折り返す値と、ユーザー空間(0x00007FFFFFFFFFFF)の外を先に弾く。
- 記録は、上のフィルターに来た例外(どの `__try` にも捕まえられなかったもの)だけ書く。例外は、上のフィルターを通らない /GS の破損(0xC0000409)とヒープの破損(0xC0000374)で、これは VEH で書く。
- 結果(1.5.97、2026-10-05): `CRASH_HANDLER re-asserted ... replaced by 00007FF691718E70` → `CRASH_FILTER code=C0000005` → `CRASH_LOG=...crash-2026-10-05-13-20-57.log`。記録に、経路、レジスタとスタックの説明(`(Main*)` など)、環境、esp と DLL の一覧が入った。Crash Logger SSE を一緒に入れた 6 個のプラグインの自動の確認も、セーブとロードまで通った(`docs\BUILD.md` の 10.10)。

**教訓**
- 上のフィルターは、あとから登録した者が勝つ。ゲームも登録するので、登録したままにはならない。VEH で毎回戻す。
- 例外の記録を書く処理は、自分が例外を起こさないように書く(`__try` で読んで捕まえる、は VEH には「例外」に見える)。
- 範囲の判定は、折り返し(オーバーフロー)を先に弾く。

**参照元**
- `src\crash\crash_log.cpp`、`src\runtime.cpp`(`CrashLogger`)、`src\engine.cpp`(`InstallCrashDescribers`)。`docs\BUILD.md` の 10.10。
- 例外の捕まえ方(VEH の中で上のフィルターを戻す)は、Crash Logger SSE の `CrashHandler.cpp` の該当の数行で確かめた。コードは写していない(GPL)。

### 問題 41. ビルドが `fatal error C1060: ヒープの領域を使い果たしました` で止まる(CommonLib を全部作り直すとき)

**症状**
- CMake の設定を変えたあとのビルド(CommonLib の約 400 ファイルの作り直しと、`RE/Skyrim.h` を取り込む Skyshim のファイル)で、複数のファイルが `C1060` で失敗する。少しのファイルだけを作り直すビルドは通る。

**原因**
- PC のコミット(確保できるメモリの合計)の残りが少なかった。ページファイルが無く、物理メモリ 128 GB のうち、ほかのアプリ(エディタや開発環境が多数)で約 125 GB が確保ずみで、残りは約 5 GB。
- Ninja は 16 並列で `cl.exe` を動かす。`RE/Skyrim.h` を取り込むファイルは、1 つで数 GB を使う。Skyshim の側の誤りではない。

**対処**
- 並列の数を減らす: `cmake --build build-se -j 2`。CommonLib の全部の作り直しでも、10 分ほどで終わった。
- CommonLib のビルドの設定(`SKSE_SUPPORT_XBYAK` など)を変えると、全部の作り直しになる。Engine Fixes の取り込みでは、CommonLib の設定を変えず、Xbyak 用の関数の本体を取り込んだ側に持たせた(`docs\BUILD.md` の 10.11)。

**教訓**
- 「ヒープ不足」は、物理メモリの空きではなく、コミットの残りで起きる。`Get-CimInstance Win32_OperatingSystem` の `FreeVirtualMemory` を見る(このときは、物理の空きは 27 GB あった)。
- 設定の変更で第三者のライブラリが全部作り直しになるなら、変えずに済む方法を先に考える。

**参照元**
- `CMakeLists.txt`(`SKSE_SUPPORT_XBYAK OFF`)、`src\enginefixes\enginefixes.cpp`(`SKSE::Trampoline::allocate(Xbyak::CodeGenerator&)`)。

### 問題 42. 自動の確認(`SKYSHIM_SELFTEST`)が、何もせずに「done」まで進むことがある

**症状**
- `SELFTEST step=coc`、`step=save`、`step=load`、`SELFTEST done` は出るのに、`SELFTEST state ...` と `PLUGIN_SAVE` が出ない(ゲームが始まっておらず、セーブもロードもしていない)。2026-10-04〜05 に、約 20 回のうち 4 回ほど。もう一度実行すると通ることが多い。
- 「done」の行だけを見ると、通ったように見える。

**原因**
- ゲームは、ウィンドウが非アクティブの間、メインループの更新を止める。自動の確認は、`coc`、セーブ、ロードをメインスレッドに回し、決まった秒数だけ待って次へ進んでいたので、回した処理が 1 つも動かないまま終わっていた。PC をほかの作業に使っていて、ゲームのウィンドウが背面に回ると起きる。
- 確かめ方: 各段階で、処理が実行されたかと、ゲームのウィンドウが最前面か(`foreground`)を記録した。実行されなかった回は `foreground=0` だった。ただし、`foreground=0` でも最後まで進む回がある(起動してから一度もアクティブになっていないときは、止まらないらしい。ここは未確認)。

**修正**
- `src\engine.cpp` の `RunOnMain`: 各段階を、メインスレッドで実行されたことを確かめてから次へ進める。60 秒たっても実行されなければ、`SELFTEST step=<名前> NOT EXECUTED in 60 s (...)` を出して止め、最後の行を `SELFTEST done INCOMPLETE (...)` にする。
- 確認用のスクリプトで、前の回のログの行を今回のものと読み違えていた所も直した(ログの更新時刻が、今回の起動より後かを見る)。

**教訓**
- 「決まった秒数だけ待つ」確認は、途中が動いていなくても最後まで進む。段階ごとに、行われたことを確かめる。
- 「まれに失敗する」を再実行で済ませない。失敗した回に何が出ていないかを見ると、原因が分かる。

**参照元**
- `src\engine.cpp`(`SelfTest`、`RunOnMain`)、`src\runtime.cpp`(`GameInForeground`)。`docs\BUILD.md` の 10.8 と 11。

### 問題 43. 自動の確認の最中に、背景のスレッドでのメッシュの複製でクラッシュした(1 回。原因は未確定)

**症状**
- 1.5.97、内蔵の Engine Fixes と Bug Fixes、プラグイン 4 個(Actor Limit Fix、Crash Logger、po3 Tweaks、Scrambled Bugs)で、`coc Riverwood` の最中に `EXCEPTION code=C0000005 addr=SkyrimSE.exe+0x27C94B`(アドレス 0 の読み取り)。
- クラッシュの記録の経路(`SkyrimSE.pdb` で名前に直した): `BackgroundProcessThread` → `QueuedReference` → `TESObjectREFR::Load3D` → `TESBoundObject::Clone3D` → `NiObject::Clone` → `BSFadeNode::CreateClone` → `NiNode::CopyChildTransformsAndCollision` → `NiTObjectArray` の関数 +0x12B。複製していたのは `FXSplashSmallParticles`(水しぶき。`BGSMovableStatic`)。
- 同じ組み合わせの再実行は、2 回とも通った。

**分かっていること**
- Bug Fixes の書き換え先(魔法効果の条件、移動速度、売買)とは関係の無い場所。書き換えた命令列は、配布物の `BugFixesSSE.dll` のものと同じ(`docs\BUILD.md` の 10.12)。経路に Skyshim のコードは無い。
- そのときの PC は、コミット(確保できるメモリの合計)の残りが約 4 GB だった(ページファイルなし、ほかのアプリで約 125 GB が確保ずみ。問題 41 と同じ状況)。ゲーム自身が 2.5〜4 GB を確保する。割り当てが失敗して null が返り、それを読んで落ちた、という疑いがある。配列の拡張(メモリの割り当て)の中での、アドレス 0 の読み取りであることと合う。
- 確定はしていない(その回の記録には、コミットの残りを出していなかった)。Engine Fixes のメモリの割り当ての差し替え(内蔵したばかり)が関係する可能性も、否定できていない。
- 追記(同じ日、あとの確認): 実行中のメモリを測ると、メモリ不足が実際に起きていた。1.5.97、内蔵 2 つとプラグイン 4 個、Riverwood の回で、ゲームの確保量の最大が 3,644 MB、システムのコミットの残りの最小が **0 MB**。この回は、テクスチャの読み込みの失敗(メモリ不足)が 7 件出て、ゲームのコードの中でアクセス違反が続いた(同じ症状)。1.7.104 は、メインメニューだけで 2.3 GB、小さいセルで 2.8 GB を確保し、残りが 0.1〜0.6 GB になった。起動の前の残りは、どの回も 3〜4.5 GB。
  小さいセル(`SKYSHIM_SELFTEST_CELL=qasmoke`)でプラグイン無しなら、残りが 2 GB 以上あり、通る。この PC では、ほかのアプリを閉じる(またはページファイルを置く)までは、広いセルでの確認はできない。
- 追記(同じ日の夜): ユーザーがメモリを空けたあと(コミットの残り 50〜60 GB)、1.5.97 の Riverwood + 内蔵 2 つ + 外部のプラグイン 6 個(Actor Limit Fix、Animation Queue Fix、Crash Logger、po3 Tweaks、Scrambled Bugs、SSE Display Tweaks)で、開始・セーブ・ロード・終了まで通った(ゲームの確保量の最大 4.0 GB)。この件はメモリ不足と結論する。

**対処**
- クラッシュの記録の「環境」に、コミットの残りと上限、このプロセスの確保量を出すようにした(`コミット: 残り <n> MB / 上限 <n> MB`。残りが 2 GB 未満なら、その旨を添える)。次に起きたら、ここを見る。
- この PC でゲームを動かして確認するときは、コミットの残りを見る(`Get-CimInstance Win32_OperatingSystem` の `FreeVirtualMemory`)。

**参照元**
- `src\crash\crash_log.cpp`(`WriteSystem`)。クラッシュの記録 `crash-2026-10-05-15-06-57.log`(ユーザーのドキュメントのフォルダ)。

### 問題 45. 1.7.104 で、Engine Fixes の DoublePerkApply が、ロードのあとで落ちる(CommonLib の構造体の配置が 1.7.104 と合わない)

**症状**
- AE 用のビルド(1.7.104)に Engine Fixes を全部入れて、セーブをロードすると、`skyshim.dll` の中でアドレス 0 の読み取り。クラッシュの記録の経路は、メインスレッドの処理 → `Fixes::DoublePerkApply::detail::ApplyBasePerksPlayerCharacter` のラムダ。

**原因**
- この修正は、C++ で `a_player->addedPerks`(プレイヤーの追加パークの配列)を回す。CommonLibSSE-NG の AE 用の `PlayerCharacter` の配置は古い AE の版のもので、1.7.104 では位置が違う。1.7.104 のゲーム自身の `PlayerCharacter::ApplyBasePerks`(仮想関数 0x101)は、配列を `+0x4C0`、個数を `+0x4D0` から読む(逆アセンブルで確認)。CommonLib の位置から読むと別の中身になり、null の要素を読んで落ちる。
- 書き換え先の命令(関数の位置、call、バイト列)は 1.7.104 で確かめてあったが、C++ の側が読む構造体の配置は確かめていなかった。

**対処**
- 1.7.104 では、CommonLib の構造体のメンバーに頼る修正 26 個を、配置を確かめるまで入れない(`enginefixes.cpp` の `HoldBackUnverified`。`ENGINE_FIXES held back on 1.7.104 (...)`)。命令の書き換えとスタブだけの修正と、メモリの割り当ての差し替えは入れる(`docs\BUILD.md` の 10.13)。
- 残り: 入れなかった修正を 1 つずつ、1.7.104 のゲームのコードと突き合わせて配置を確かめる。

**教訓**
- 「同じ AE」でも、版が違えば構造体の配置は違う。命令の位置を確かめるだけでは足りず、C++ から読む構造体も、その版のゲームのコードと突き合わせる。
- 確かめていないものは、入れない側に倒す(設定ファイルで有効になっていても止める)。

**参照元**
- `src\enginefixes\enginefixes.cpp`(`HoldBackUnverified`)、`src\enginefixes\fixes\double_perk_apply.h`。クラッシュの記録 `crash-2026-10-05-16-37-25.log`。`tools\ef_verify\`。

### 問題 44. セーブを上書きしたとき、前のセーブの `.skse`(co-save)が残る

**症状**
- プラグインを入れた状態で `SkyshimSelfTest` にセーブし(`.skse` ができる)、そのあとプラグイン無しで同じ名前に上書きセーブすると、`.ess` は新しくなるのに `.skse` は前のものが残る。次のロードで `PLUGIN_COSAVE_LOAD=PASS ... (sections=1)` と、古い `.skse` を読む。

**原因**
- 保存するプラグインが無いときは `.skse` を書かない、としていたが、同じ名前の古い `.skse` を消していなかった。あとでプラグインを入れると、別のセーブの時点の中身を読むことになる。

**修正**
- `src\plugins\serialization.cpp` の `Save`: 保存するプラグインが無いときは、同じ名前の `.skse` があれば消す(`PLUGIN_COSAVE_SAVE=none (removed the stale ...)`)。

**参照元**
- `src\plugins\serialization.cpp`(`Save`)。SKSE は、セーブのたびに `.skse` を書き直す。

**SKSE プラグインの確認した範囲(2026-10-03)**
- 1.5.97(ゲームのフォルダからの直接の起動、`SKYSHIM_PLUGIN_DIR` で指定)で、`BackportedESLSupport.dll`、`hide_remote_desktop.dll`、`PapyrusUtil.dll`、`po3_ConsolePlusPlus.dll` の 4 個が `status=loaded` になり、メインメニューまで起動して、正常に終了した(終了コード 0)。各プラグインのログにも、初期化と割り込みの設置が出ている。
- 目標の 9 個(SSE Engine Fixes など)は、この PC に DLL が無い。ソース(`E:\work\work_skyrim\src`)から、powerofthree's Tweaks 1.15.1 だけをビルドして、1.5.97 で読み込めることを確認した(`status=loaded`、プラグインのログに修正の設置と Papyrus の関数の登録、メインメニューまで起動、終了コード 0)。1.7.104 は、確認用のプラグインで、プリロード、割り込み、メッセージ、セーブとロード(co-save)が動くことを確認した(2026-10-04)。目標のプラグインは、1.7.104 では試していない。
- SSE Engine Fixes 7.0.20(配布物の 1.5.97 用の DLL)が、Skyshim のプリロードで読み込めることを確認した(2026-10-04。`PLUGIN_PRELOAD file=EngineFixes.dll status=Initialize called`、`EngineFixes.log` に約 50 個の修正の設置、メインメニューまで起動、終了コード 0)。
- 目標のプラグイン 6 個(SSE Engine Fixes 7.0.20、powerofthree's Tweaks 1.15.1、Bug Fixes SSE 6、Actor Limit Fix 5、Scrambled Bugs 17、Crash Logger SSE 1.25.0)を同時に入れて、1.5.97 で、ゲームの開始、セーブ、ロードまで進むことを確認した(2026-10-04。自動の確認 `SKYSHIM_SELFTEST`。`PLUGINS_LOADED=6 of 6`、`EXCEPTION` なし、終了コード 0。`docs\BUILD.md` の 10.8)。セーブへの保存(co-save)と、セーブ・ロード・セーブの削除のメッセージも、1.5.97 で動く。SSE Display Tweaks と Animation Queue Fix は、DLL が無く未確認。
- 1.5.97 で、メッセージ用の割り込み 3 か所(`InputLoaded`、`DataLoaded`、`NewGame`)が `PASS` になり、`PostLoad` → `PostPostLoad` → `InputLoaded` → `DataLoaded` の順で、メインメニューの前に届くことを確認した(`docs\BUILD.md` の 10.6)。
- LE(1.9.32、`le\plugins\`): 確認用に作ったプラグイン(`tests\le_plugin`)が `status=loaded` になり、`PostLoad`、`PostPostLoad`、`InputLoaded`、`DataLoaded` のメッセージ、Papyrus と Scaleform の登録の機会、`AddTask` のメインスレッドでの実行が、プラグインのログに出た。メッセージ用の割り込み 6 か所は、すべて `PASS`。セーブ、ロード、ニューゲーム、セーブの削除のメッセージは、ゲームの中では未確認。
- LE の目標の 6 個(Crash Fixes v12 など)は、この PC に DLL が無く、未確認。終了時の例外(問題 38)は、プラグインの読み込みの有無に関係なく出る。
- 2026-10-05: クラッシュの記録(Crash Logger に当たるもの。問題 40、`docs\BUILD.md` の 10.10)と、SSE Engine Fixes 7.0.20(MIT のソースを取り込んだ。1.5.97 だけ。`docs\BUILD.md` の 10.11)を、Skyshim に内蔵した。内蔵の Engine Fixes は、入れた修正の一覧が `EngineFixes.dll` 7.0.20 のログと同じで、ゲームの開始、セーブ、ロードまで通る。ほかの目標のプラグイン 5 個と一緒でも通る。外部の `EngineFixes.dll` は、内蔵が有効なら読み込まない。個々の修正の効果と、MO2 からの起動は未確認。
- 2026-10-05: Bug Fixes SSE 6 を、作者の許可を得て(ユーザーが確認)Skyshim に内蔵した(1.5.97 だけ。`docs\BUILD.md` の 10.12)。書き換えた命令列は、配布物の `BugFixesSSE.dll` 6 が書くものと同じ(ゲームのメモリを読んで比べた)。内蔵の Engine Fixes、ほかの目標のプラグイン 4 個と一緒に、ゲームの開始、セーブ、ロードまで通る。修正の効果そのものは未確認。
- 2026-10-05: AE 用のビルド(1.7.104)にも、Engine Fixes(書き換え先を 1.7.104 で確かめて 11 か所を直し、構造体の配置を確かめていない 26 個は入れない。問題 45)と Bug Fixes SSE(4 つとも)を内蔵した。小さい試験用のセルで、ゲームの開始、セーブ、ロード、終了(終了コード 0)まで通った。広いセルでの確認は、この PC のメモリ不足でできていない(問題 43)。`docs\BUILD.md` の 10.13。
- 1.7.104 で見たこと(2026-10-05。Skyshim の変更が原因とは言えないもの): (1) 自動の確認で、セーブの要求が行われないことがある(4 回のうち 2 回。`SELFTEST state` は出るのに `PLUGIN_SAVE` が出ない。原因は未確認)。(2) ゲームをロードしたあとの終了時に、ゲーム自身の終了処理(`exit` → 静的なオブジェクトの後始末 → 顔のモデルの解放)でアクセス違反が 1 回(`SkyrimSE.exe+0x435DBE`。経路に Skyshim のコードは無い。1.5.97 では、内蔵の Engine Fixes の SafeExit がこの種の終了処理を通らないようにしている)。

### 問題 46. Crash Logger を入れていたのに、Crash Logger のクラッシュの記録が残っていない(136 バイトで止まる)

**症状**
- Crash Logger SSE 1.25.0 を入れた状態でクラッシュしても、`SKSE\crash-*.log` が無いか、次の 136 バイトだけになる。
  ```
  CRASH TIME: ...
  Skyrim SSE v1.5.97
  CrashLoggerSSE v1-25-0-0 ...
  	print_exception:	bad conversion
  ```
- Crash Logger 自身のログ(`CrashLogger.log`)には `installed crash handlers` まで出ていて、読み込みも例外の受け取りも動いている。

**原因**
- **Skyshim(`skyshim.dll`)が、日本語を含むフォルダ(`E:\work\work_skyrim\独自SKSE\skyshim\build-se\`)に置かれていた。** Crash Logger は記録を書くときに、読み込まれている DLL のパスを文字列に変換する。ASCII 以外の文字があると変換に失敗(`bad conversion`)し、そこで記録を書くのをやめる。
- 確かめ方(2026-10-05): 同じ `skyshim.dll` を ASCII だけのフォルダに写して起動し、同じ方法(`SKYSHIM_SELFTEST=crash`)でクラッシュさせると、Crash Logger は 24,869 バイト・502 行の完全な記録を書いた(例外の場所、`skyshim.dll` の `.pdb` から関数名と行、命令の解析、レジスタ、スタック、モジュールの一覧)。日本語のフォルダのままだと、2 回とも 136 バイト。
- `msdia140.dll` が Crash Logger と同じフォルダに無いとき(`SKYSHIM_PLUGIN_DIR` で別のフォルダから読ませたとき)は、`Failed to manually load msdia140.dll` も出る。
- 今日の前半のクラッシュ(問題 43 など)で Crash Logger の記録が無かったのも、同じ理由(Skyshim は日本語のフォルダにあった)。Skyshim 自身の記録(`Skyshim\crash-*.log`)は影響を受けず、書かれていた。

**対処**
- Skyshim のフォルダ(`skyshim_loader.exe` と `skyshim.dll`)は、**パスに ASCII 以外の文字が無い場所に置く**。配布物の README と `docs\BUILD.md` に書いた。
- `skyshim.dll` が日本語などを含むパスにあるときは、`skyshim.log` の先頭に `WARNING: skyshim.dll is in a folder whose path has non-ASCII characters. Crash Logger SSE cannot write its crash logs then ...` を出す(`runtime.cpp` の `DllMain`)。
- `skyshim.dll` の `.pdb`(`skyshim.pdb`)を作るようにした(`/Zi` と `/DEBUG`。最適化はそのまま)。DLL の隣にあると、Skyshim と Crash Logger の両方の記録で、`skyshim.dll` の行に関数名と行番号が付く。

**教訓**
- 「ログが無い」ときは、そのツール自身のログ(`CrashLogger.log`)と、書きかけの記録の中身を見る。
- 作業用のフォルダ名(`独自SKSE`)が、ほかのプログラムに影響することがある。配布物は ASCII のパスで試す。

**参照元**
- `src\runtime.cpp`(`DllMain` の警告)、`CMakeLists.txt`(`/Zi`、`/DEBUG`)。Crash Logger の記録 `SKSE\crash-2026-10-05-19-32-33.log`(ASCII のパス)と `crash-2026-10-05-19-29-06.log`(日本語のパス)。

### 問題 47. 1.7.104 で、Engine Fixes の RenderPassCache を入れると、Riverwood で描画の中で落ちる

**症状**
- AE 用のビルド(1.7.104)に内蔵の Engine Fixes を入れて Riverwood に入ると、毎回(3 回とも)描画の処理の中でアクセス違反。経路は `SkyrimSE.exe+0x15603C2/+0x15603CD` ← `+0x155E052` ← `+0x15207E8` ← ...。2 回は、図形(`BSTriShape`。`"MountainTrimSlab:1"`、`"Block (0, 0)"`)のアドレスを「実行」しようとしていた(シェーダーのはずの所に図形が入っている)。
- 前回は小さいセルでしか確かめておらず、メモリ不足で Riverwood を試せなかったため、見つからなかった。メモリを空けた状態(コミットの残り 50 GB 以上)でも起きるので、メモリ不足ではない。

**切り分け**
- 内蔵の Engine Fixes を止める → Riverwood で開始・セーブ・ロードまで通る。Bug Fixes を止める → 落ちる。Engine Fixes のうち `bOverrideRenderPassCache` だけを止める(`EngineFixesCustom.toml`)→ 通る。
- RenderPassCache は、描画パス(`BSRenderPass`)の確保・解放・光源の設定を、Engine Fixes の自前の関数に置き換える。中で `RE::BSRenderPass` のメンバーを書く。1.7.104 では、その配置が CommonLib の AE 用の定義と合っていないと考えられる(問題 45 と同じ種類)。配置の違いそのものは、まだ確かめていない。

**対処**
- 1.7.104 では RenderPassCache も入れない(`HoldBackUnverified` の一覧に追加。止めるのは 27 個になった)。この状態で、1.7.104 の Riverwood での開始・セーブ・ロード・終了が 2 回とも通った(終了コード 0)。

**教訓**
- 小さいセルで通っても、描画やメモリの修正は、広いセルで試すまで「確かめた」と言わない。

**参照元**
- `src\enginefixes\enginefixes.cpp`(`HoldBackUnverified`)、`src\enginefixes\memory\renderpass_cache.h`。クラッシュの記録 `crash-2026-10-05-20-08-23.log`、`-20-08-54.log`、`-20-11-51.log`。

### 問題 48. SE 用の Engine Fixes の InitializeHitDataNullPtrCrash が、別の関数を書き換えていた(元の Engine Fixes の誤り)

**症状**(2026-10-06 のレビューで指摘。実際のゲームでは起きていない)
- `fixes\initialize_hit_data_nullptr_crash.h` の `RELOCATION_ID(44001, 44001)` は、SE 側も 44001 になっている。1.5.97 の ID 44001 は別の関数で、+0xE は関数の先頭の `lea rbp,[rax-5Fh]` の途中。そこを 6 バイトの jmp で書き換えると、戻り先(+0x14)が命令の途中になり、該当する戦闘の処理が呼ばれた時点で落ちる(既定で有効)。
- 正しい SE 側の ID は **42832**。+0xE に、パッチが置き換えるはずの `mov r15,r9; mov rbp,r8`(`4D 8B F9 49 8B E8`)がある。AE 側の 44001 +0x10 は正しかった。

**原因**
- 取り込み元の Engine Fixes のソースが同じ誤りを持っている。私は AE 側の書き換え先しか照合しておらず(10.13)、SE 側は「元のまま正しい」と扱っていた。

**修正**
- SE 側の ID を 42832 に直した。書き換える前に 6 バイトを確かめ、違えば入れずにログに出す。
- SE 側の書き換え先の残り約 60 か所も、1.5.97 の実行ファイルで照合した(`tools\ef_verify\ef_sites_se.py`)。合わないのはこの 1 か所だけ。

**教訓**
- 取り込み元と一致していることは、正しいことの証拠にならない。どの版も、実行ファイルと照合する。

### 問題 49. SKSEPlugin_Load が失敗したプラグインの受け口が残り、解放ずみのコードを呼ぶ

**症状**(2026-10-06 のレビューで指摘)
- プラグインが `SKSEPlugin_Load` の中で受け口(メッセージ、co-save、Scaleform、Papyrus)を登録したあとで `false` を返すと、Skyshim は DLL を解放するのに、登録は残っていた。次の `PostLoad` などで、解放ずみのコードを呼んでアクセス違反になる。SE/AE と LE の両方。SKSE64 本体も同じ作り(失敗したら解放する)。

**修正**
- ロードの失敗(`false` または例外)のときは、そのプラグインが登録したものを取り消す(メッセージの受け口、Scaleform と Papyrus の登録、co-save の関数)。そのうえで、**DLL は解放しない**(割り込みの設置や、取り消せない登録(タスク、イベントの受け口)が残っていても、その先のコードが消えないように)。`skyshim.log` に `note: registrations made during SKSEPlugin_Load were removed; the DLL stays loaded`。
- 確認(1.5.97): 確認用のプラグインに、登録してから `false` を返す動作を足し(環境変数 `SKYSHIM_TEST_PLUGIN_FAIL_LOAD`)、`listeners=0` になって、そのあとのメッセージ、セーブ、ロードがプラグインを呼ばずに通ることを確かめた。LE はビルドだけ(ゲームでは未確認)。

### 問題 50. AE 用のビルドが、1.6.629 より前の構造体の配置を使うプラグインを読み込んでいた

**症状**(2026-10-06 のレビューで指摘)
- `SKSEPlugin_Version` の判定で、「Address Library を使う」か「シグネチャで探す」の印があれば、それだけで読み込んでいた。1.6.629 からゲームの構造体の大きさが変わったため、SKSE64 は、そのどちらかの印があっても「1.6.629 以降の配置を使う」(`kVersionIndependent_StructsPost629`)か「構造体を使わない」(`kVersionIndependentEx_NoStructUse`)の印が無ければ、1.6.629 以降では断る。Skyshim にはこの判定が無く、1.7.104 で古い配置のプラグインを読み込んでいた(アドレスは合ってもメンバーの位置が違い、落ちるか、メモリを壊す)。

**修正**
- SKSE64 の `CheckPluginCompatibility` と同じ判定にした: 知らない印があれば断る、1.6.629 以降の配置の確認、版の一覧、必要な SKSE の版。
- 確認(1.7.104): 確認用のプラグインを正しい印(Address Library + 1.6.629 以降の配置)にして読み込まれること、その DLL の印だけを古い形に書き換えた複製が `disabled: only compatible with versions earlier than 1.6.629` で断られることを確かめた。
- 注意: これまで 1.7.104 で動いていた確認用のプラグインは、古い印のままだった(今回直した)。

### (記録)1.7.104 で、メインメニューですぐ閉じると、終了時にアクセス違反が出る

- 起動してメインメニューが出て数秒でウィンドウを閉じると、`SkyrimSE.exe+0x1012512` でアクセス違反(終了コード 0xC0000005)。内蔵の Engine Fixes の有無、プラグインの有無に関係なく出る(2026-10-06 に 4 回)。ゲームを始めてから閉じたとき(自動の確認の最後)は出ない。原因は調べていない。

### 問題 51. LE: Papyrus のオブジェクトの参照の数え方(VMIdentifier のロック)で、解放が抜けていた

**症状**(2026-10-06 のレビューで指摘。ゲームでの影響は測っていない)
- `le\game\vm.cpp` の `DecrementLock` が、2 → 1 のときに `IObjectHandlePolicy::Release` を呼んでいなかった。1 → 2 のときに `AddRef` しているので、行き来のたびに参照が 1 つずつ残る(抜き出したテストで、1→2→1 を 1 万回で `AddRef=10000 / Release=0`)。
- `IncrementLock` も、SKSE 1.7.3 と違い、ロックの印を立てずに `AddRef` を呼んでいた(ほかのスレッドと競合しうる)。

**修正**
- SKSE 1.7.3 の `PapyrusVM.cpp` と同じ手順にした: 1 → 2 と 2 → 1 のときは、ロックの印を立ててから `AddRef` / `Release` を呼び、値を 2 / 1 にする。
- 確認: LE のビルドと、メインメニューまでの起動(Papyrus の関数の登録まで)。この関数が実際に使われる場面(SkyUI の画面の操作)での確認は、していない。

### 問題 52. Papyrus のイベントの登録(MOD イベント、メニュー、キー)が、セーブに保存されず、ロードでも消えなかった

**症状**(2026-10-06 のレビューで指摘)
- `RegisterForModEvent`、`RegisterForMenu`、`RegisterForKey` の登録は、起動中のメモリにしか無かった。SKSE は、これらを co-save に保存し、ロードとニューゲームの前に消して、ロードで戻す。
- そのため、(1) 初期化(`OnInit`)のときだけ登録するスクリプトは、ゲームを起動し直してセーブをロードすると通知が来ない。(2) 同じ起動の中で別のセーブをロードすると、前のセーブの登録が残る。SkyUI は、ロードのたびに登録し直すので、目立たなかった。

**修正**(SE/AE)
- co-save の SKSE 本体の領域(識別番号 0)に、Skyshim 専用の記録('SKMR' メニュー、'SKKR' キー、'SKME' MOD イベント。版 1)を書く。ロードとニューゲームの前に消し(`serialization::Revert`)、ロードで戻す。保存したハンドルは、ロード順の変化に合わせて直し、元の esp が無くなったものは捨てる。
- SKSE64 が書いた `.skse` の登録('MENR'、'KEYR'、'MCBR')は、形式が違うので読まない(SKSE から Skyshim に移ったセーブでは、登録は戻らない。スクリプトが登録し直すまで)。→ 2026-10-12 に読むようにした(問題 65)。
- セーブ・ロードの割り込みは、プラグインが 1 つも無くても(`noplugins.txt` のときも)設置するようにした。登録があれば、プラグインが無くても `.skse` を作る。
- 確認(1.5.97 の小さいセル、1.7.104 の Riverwood): 自動の確認に `SKYSHIM_SELFTEST_EVENTS=1` を足した。セーブの前に 3 種類を登録 → セーブ → 保存されない登録(キー 49)を足す → ロード: 保存した 3 つが戻り、キー 49 は消えた。1.5.97 では、ゲームを起動し直して(`SKYSHIM_SELFTEST=loadonly`)ロードだけしても、3 つが戻った。
- LE: co-save が未実装のため、この修正は入っていない(問題として残る)。

### 問題 53. ローダーが、DLL の読み込みの待ち時間切れを、成功と取り違えていた

**症状**(2026-10-06 のレビューで指摘)
- SE/AE と LE のローダーは、`LoadLibraryW` を動かすスレッドを 10 秒待ったあと、待機の結果を見ずに終了コードを読んでいた。まだ動いているスレッドの終了コードは `STILL_ACTIVE`(259)で、0 でないため成功とみなし、相手が使っているかもしれないメモリを解放して、ゲームを再開していた。読み込みが遅い環境では、Skyshim の初期化の前にゲームが進みうる。

**修正**
- 60 秒待ち、終わっていなければ失敗(ゲームを終了させる)。そのときは、書き込んだパスのメモリを解放しない。終了コードの取得の失敗と `STILL_ACTIVE` も失敗として扱う。
- 注意: SE/AE のローダー(`src\bootstrap\loader_main.cpp`)は `/utf-8` なしでビルドされるので、コメントは ASCII で書く(日本語のコメントが次の行を飲み込み、問題 34 と同じことが起きた)。

### (記録)錬金・付呪などのメニューの拡張データの処理の負荷(未測定)

- レビューで、`src\scaleform\extend_data.cpp` の更新の処理が、通知のたびに一覧の全体(処理ずみの項目を含む)を見直し、錬金では材料の効果の表を作り直す、と指摘された。所持品やレシピが多い環境で重くなりうる。体感の遅れや FPS の低下は確かめていない。測るまでは手を入れない。

### 問題 54. クラッシュの記録の上のフィルターが、ほかの DLL のフィルターと互いに呼び合うことがある

**症状**(2026-10-06 のレビューで指摘。導入している DLL での発生は未確認)
- ほかの DLL が「前のフィルター = Skyshim」を覚えて自分を登録し、Skyshim が例外のたびに自分を登録し直して、その DLL を「前のフィルター」として覚えると、Skyshim → その DLL → Skyshim → … と呼び合う。クラッシュの処理の途中でスタックが尽きうる。

**修正**
- `src\crash\crash_log.cpp` の `Filter`: スレッドごとの印で、同じスレッドで 2 回目に入ってきたら、次へ渡さずに抜ける。前のフィルターが自分自身のときも呼ばない。
- 確認(1.5.97): Crash Logger と一緒にわざとクラッシュさせ、Skyshim の記録と Crash Logger の記録(27 KB)の両方が書かれることを確かめた。循環そのものの再現はしていない。

### 問題 55. イベントの登録の間、受け取るオブジェクトを VM に保持させていなかった

**症状**(2026-10-06 のレビューで指摘。ゲームでの再現は未確認)
- SKSE は、MOD イベント・メニュー・キーの登録(と復元)のたびに `IObjectHandlePolicy::PersistHandle` を呼び、解除と消去で `ReleaseHandle` を呼ぶ。Skyshim は番号を覚えるだけだったので、セルのアンロードなどでオブジェクトが VM から外れると、登録が残っていても通知が届かなくなりうる(プレイヤーのように常にいるオブジェクトでは起きない)。

**修正**(SE/AE)
- 新しく登録したときと復元したときに `PersistHandle`、解除したときと、ロード・ニューゲームの前の消去で `ReleaseHandle`(登録 1 つにつき 1 回。同じ登録の繰り返しでは増やさない)。
- 確認: 問題 52 と同じ手順(セーブ、保存しない登録の追加、ロード、起動し直してのロード)が通る。セルのアンロードをまたぐ場面での確認はしていない。LE は、登録時の保持(`AddRef`)と解除時の解放(`Release`)が、以前から `le\events\events.cpp` にある(この問題は SE/AE だけ。前の版のこの文書で「LE は未対応」と書いたのは誤り。LE で未対応なのは、co-save による登録の保存と復元(問題 52)のほう)。

### 問題 56. `StringUtil.Substring` の長さの既定値と、`Math.RightShift` の符号が SKSE と違った

**症状**(2026-10-06 のレビューで指摘)
- `Substring(s, start, 0)` が空の文字列を返していた。SKSE は、長さ 0(宣言の既定値)を「末尾まで」として扱う。Skyshim の宣言(`scripts\StringUtil.psc`)の既定値も、SKSE と違う `-1` にしていた。SKSE 用にコンパイルされたスクリプトは `0` を渡すので、Skyshim では空になっていた。
- `RightShift` が算術シフト(符号を残す)だった。SKSE は符号なし: `RightShift(-1, 1)` は SKSE で 2147483647、Skyshim は -1。`RightShift(-1, 32)` は SKSE で 0、Skyshim は -1。

**修正**(SE/AE と LE)
- `Substring`: 長さが 0 以下なら末尾まで(SKSE は符号なしで受けるので、負の数も末尾まで)。宣言の既定値を `0` にして、SE の `.pex` を作り直した(LE の `.pex` も、2026-10-07 に LE の Papyrus コンパイラで作り直し、MO2 の `Skyshim LE Scripts` に入れた)。
- `RightShift`: 符号なしで右へずらす。32 以上と負の数は 0。
- 確認: ビルドだけ。ゲームの中での呼び出しは確かめていない(式は SKSE64 の `PapyrusStringUtil.cpp` と `PapyrusMath.cpp` と同じ)。

### 問題 57. LE: SkyUI を入れると、NewGame の直後に落ちる(`GFxMovieView::Invoke` の仮想関数の番号の誤り)

**症状**
- MO2 で SkyUI を有効にして、Skyshim LE から NewGame を押すと、数秒でゲームが落ちる。SkyUI を無効にすると落ちない。
- 落ち方は回ごとに違う。(1) `UI_INVOKE_BEGIN menu=HUD Menu target=.setModes` の直後に `EXCEPTION code=C0000005`(`TESV.exe+0x5569F8`、`+0x571255`、`+0x571257` など。どれも Scaleform の中で、画面のオブジェクトの +0x30 のポインターをたどったところ)。(2) 同じ呼び出しが `result=0` で戻った直後に、例外の記録も Windows の障害の記録も無く、ゲームが消える。
- Skyshim の内蔵の修正(Crash Fixes など)を止めても、`_global.skse` の差し込みや翻訳の取り込みを止めても、同じように落ちる。
- 同じ SkyUI を入れた SKSE 1.7.3(MO2 を通さない別のフォルダ)では、NewGame が通る。
- それまでの Skyshim の記録では、Papyrus からの画面の呼び出し(`UI.Invoke*`)が、一度も成功していなかった(すべて `result=0`)。

**原因**
- `le\game\scaleform.h` の `GFxMovieView` の宣言に、配列の引数の `Invoke(name, result, args, numArgs)` だけを書いていた。そのため、コンパイラーはこれを仮想関数表の 22 番目として呼んでいた。
- ゲームの仮想関数表(0x01103298 から)では、22 番目(0x00971E30)は可変長の引数の `Invoke(name, result, fmt, ...)` で、`this` もスタックで受け取る(終わりは `ret`、`[esp+1Ch]` を自分として読む)。配列の引数の `Invoke` は 23 番目(0x00972F70。`ecx` を自分として読み、`ret 10h`)。
- 22 番目を呼ぶと、呼び出し先の名前の文字列(`".setModes"` など)を画面のオブジェクトとして読む。その +0x30 や +0x23CC にあるでたらめな値をたどって、落ちるか、何も起きずに失敗する。
- SKSE 1.7.3 の `ScaleformMovie.h` は、2 つの `Invoke` を両方宣言している。MSVC は同じ名前の仮想関数をまとめて逆の順に並べるので、配列の版が 23 番目になって正しく動く。Skyshim は、写すときに可変長の版を省いていた。
- SkyUI だけで起きたのは、SkyUI が NewGame の直後に、HUD のウィジェットの初期化で必ずこの呼び出しを使うため。10-03 の確認(L7)はセーブのロードで行っていて、この呼び出しがすぐには走らないので、見つからなかった。

**修正**
- `le\game\scaleform.h`: 22 番目を `InvokeFormat(name, result, fmt, ...)`、23 番目を `Invoke(name, result, args, numArgs)` と、別の名前で宣言して番号を明示した。DLL の逆アセンブルで、`+58h` の読み出しが無くなり、`+5Ch` を呼ぶことを確認した。
- 確認(2026-10-06、ユーザーの MO2): SkyUI と Alternate Start を入れ、内蔵の修正をすべて有効にした状態で、NewGame、SkyUI のウィジェットと MCM、セーブ、アイテムの画面が動き、ユーザーが終了するまで落ちなかった。画面の呼び出しは 31 回成功した(`result=1`)。残る 9 回の `result=0` は、ウィジェットの登録の前の呼び出し(`.setModes` のように、名前が空で始まるもの)。SKSE でも同じように失敗する。

**同じ調べで直したこと**
- Papyrus の関数の NoWait: Skyshim LE は、登録するすべての関数に NoWait を付けていた。SKSE 1.7.3 が付けるのは、`UI.Invoke*`、`Form.RegisterFor*`、`Math.*` などの一部だけ。`UI.GetInt` などの画面を読む・書く関数や、アクターとフォームの関数(26 個)は、ゲームのメインスレッドと同期して実行させる。`le\papyrus\native.h` の `NoWaitLikeSKSE` で、SKSE と同じ指定にした(このクラッシュの原因ではなかった)。
- 診断: `skyshim.log` に、`ExitProcess` と `TerminateProcess` の呼び出し元(`PROCESS_EXIT`)と、DLL が外されたこと(`DllMain detach`)を残す。切り分け用に、ログのフォルダに置くと処理を止めるファイルを足した(`noscaleforminject.txt`、`notranslations.txt`、`noextenddata.txt`、`nouiinvoke.txt`)。

**教訓**
- SKSE の宣言を写すときは、使わない仮想関数も省かない。とくに、同じ名前の仮想関数(オーバーロード)は、MSVC が仮想関数表で逆の順に並べるので、片方を省くと番号がずれる。仮想関数は、ゲームの仮想関数表で番号を確かめる(RTTI の名前が無いクラスは、既知の関数のアドレスを `.rdata` で探して表を見つける)。
- 呼び出しの結果を記録していれば、「一度も成功していない」ことに早く気づけた。成功するはずの呼び出しが、いつも失敗していたら疑う。
- 切り分けは、SKSE での同じ構成との比較が早い。MO2 の SKSE が動かないときは、MO2 を通さない別のフォルダで比べる。
- この環境の `build-le`(Ninja)は、ヘッダーを変えても `.cpp` を作り直さないことがあった。ヘッダーを変えたら、それを使う `.cpp` を触ってから作り直す。

**参照元**
- SKSE 1.7.3 `ScaleformMovie.h`(`GFxMovieView` の仮想関数の並び)、`PapyrusUI.cpp`(`UIInvokeDelegate::Run`、`SetFunctionFlags`)、`Papyrus*.cpp`(NoWait の指定)。
- `le\game\scaleform.h`、`le\papyrus\native.h`、`le\papyrus\ui_api.cpp`、`le\runtime.cpp`、`le\engine.cpp`。
- SkyUI のソース `E:\work\work_skyrim\SkyUI-Community\source\scripts\SKI_WidgetBase.psc`(`OnGameReload` → `OnVersionUpdate` → `Modes` の設定 → `UpdateWidgetModes`)。
- MO2 経由の SKSE が `skse.log` の `imagebase` の行で止まる件は、この問題とは別(10-03 から起きている。Skyshim は読み込まれない)。

### 問題 58. SexLab の MCM に「CRITICAL ERROR: File Integrity」が出て、インストールできない(SKSE の Papyrus の関数の不足)

**症状**
- MO2(SE 1.5.97、`skyrimSECK`)で SexLab Framework 1.63 SE beta 8(`0300(sexlab)sexlab system`)を有効にして Skyshim で起動すると、MCM の SexLab のページに「CRITICAL ERROR: File Integrity」が出る。前提の確認の行は灰色のまま、インストールのボタンが出ない。
- 同じ MO2 の構成を SKSE で起動すると、正しくインストールできる。

**原因**
- MCM のスクリプト `sslConfigMenu.LoadLibs` は、`SystemAlias = SexLab.GetNthAlias(0) as sslSystemAlias` で、SexLab の中心のクエストの Alias を取る。`Quest.GetNthAlias` は SKSE が加える関数で、Skyshim(SE)は登録していなかった。登録の無い関数は None を返すので `SystemAlias` が None になり、`InstallMenu` の `if !SexLab || !SystemAlias || ...` で、このエラーを出していた。
- そのほかにも、インストールの判定 `CheckSystem` の `Quest.GetQuest("SKI_ConfigManagerInstance")`(SkyUI の確認)、フックのイベントの `ModEvent.*`、`Utility.Create*Array`、`Game.GetCameraState`(SKSE の `Game.pex` から `Camera.GetCameraState`)、表情の `Actor.SetExpression*`、`ReferenceAlias` からの `RegisterForModEvent` などが無かった。
- Skyshim(SE)の Papyrus の関数は、SkyUI と目標のプラグインに必要な 51 個だけだった。SexLab は目標の範囲の外だった。

**修正**
- SexLab のスクリプトのソースと SKSE64 の `.psc` を照らし合わせ、SexLab が使う SKSE の関数を `src\papyrus\skse_api.cpp` に加えた(一覧は `docs\BUILD.md` の 10.19)。ゲームの構造体を読む関数は 1.5.97 だけで登録する。
- Alias と魔法効果からのイベントの登録、照準の対象の変化の通知(co-save の記録 `SKCR`)、`ModEvent` の値を積んで送る処理を `src\events\events.cpp` に加えた。
- SKSE が NoWait にしている関数は、同じく NoWait で登録する(既存の関数もそろえた)。
- 確認: 自動の確認 `SKYSHIM_SELFTEST_PAPYRUS` で、加えた関数を Papyrus の VM を通して呼び、58 項目がすべて通った。SexLab の `SexLabUtil.dll` と `PapyrusUtil.dll` も、Skyshim で読み込まれ、co-save まで通った。ユーザーの MO2 でのインストールは確認待ち。

**教訓**
- 「SKSE で動くが Skyshim で動かない」MOD は、まず SKSE の関数の不足を疑う。MOD のスクリプトのソースから呼び出しを集め、SKSE64 の `scripts\modified\*.psc`(SKSE が加えた宣言だけが入っている)の関数名と突き合わせると、足りない関数の候補がすぐに出る。名前だけで照らし合わせるので候補は少し多めに出る。呼び出し箇所で型を確かめて絞る。
- 登録の無い関数は、エラーにならずに None や 0 を返すことがある。MOD のメッセージ(ここでは「ファイルの上書き」)が原因を指しているとは限らない。Papyrus のログの `Unbound native function` を見る。
- NoWait の指定を落とすと、動くが遅い。SKSE の `SetFunctionFlags` の指定に合わせる。

**参照元**
- SexLab のソース `E:\work\work_skyrim\mod_se\mods\0300(sexlab)sexlab system\Source\Scripts`(`sslConfigMenu.psc` の `LoadLibs` と `InstallMenu`、`sslSystemConfig.psc` の `CheckSystemPart`)。
- SKSE64 2.0.17 の `E:\work\work_skyrim\src\SE\skse\skse64\scripts\modified\*.psc` と `skse64\Papyrus*.cpp`(宣言、動作、NoWait の指定。コードは写していない)。
- `src\papyrus\skse_api.cpp`、`src\events\events.cpp`、`src\selftest_papyrus.cpp`。

### 問題 59. 問題 58 を直しても、SKSE を入れていない PC では SexLab をインストールできない(自作の `.pex` に宣言が無い)

**症状**
- 問題 58 の修正(SKSE の関数の追加)のあと、別の PC(1.5.97、`D:\work\skyrimSEFix`、SKSE は入れていない)の MO2 から Skyshim で起動しても、SexLab のインストールが動かなかった。
- `skyshim.log` には `SKSE_API registered (1.5.97: all)`、`PLUGINS_LOADED=2 of 2`(PapyrusUtil と SexLabUtil)が出ていて、関数の登録までは正しく進んでいた。

**原因**
- Papyrus のスクリプトが関数を呼べるのは、その関数がスクリプト(`.pex`)に `native` と宣言されているときだけ。DLL の側で登録しても、宣言が無ければ呼べない。
- SKSE を入れていない環境では、Skyshim の配布物の自作の `.pex`(13 個)が SKSE のスクリプトの代わりになる。この `.pex` は SkyUI に必要な宣言だけで、`Quest.GetNthAlias`、`ModEvent`、`Alias` のイベントの登録などの宣言が無かった。
- 問題 58 の確認は、このPC のゲームのフォルダ `skyrimSE` で行った。そこには SKSE の本物の `.pex` が入っているので、宣言の不足に気づかなかった。
- コンパイルで確かめて、問題 58 で見落としていた関数も見つかった。`Race.GetRace(editorId)`(SKSE の静的な関数。呼び出し側では、バニラの `ActorBase.GetRace()` と名前だけで見分けられなかった)と、NiOverride が使う `ArmorAddon` 型(SKSE が加えるスクリプト)。

**修正**
- `scripts\additions`(バニラのスクリプトへの追加)に、Quest、Alias、ActiveMagicEffect、ObjectReference、Enchantment、Potion、Ingredient、Scroll、Race を加えた。既存の Form、Game、Utility、Actor、Armor、Spell と、`scripts\StringUtil.psc`、`Input.psc`、`SKSE.psc` に追記した。新しいスクリプトとして `Camera.psc`、`ModEvent.psc`、`ArmorAddon.psc` を加えた(`.pex` は 25 個)。
- `src\papyrus\skse_api.cpp` に `Race.GetRace` を加え、`ArmorAddon` の型の名前をフォームの種類(ARMA)に結び付けた(EquipSlot と同じ手順)。
- `scripts\build_pex.ps1` に `-CheckSource` と `-CheckImport` を加えた。ほかの MOD のスクリプトを、自作の宣言だけでコンパイルして、足りない宣言を見つける。あわせて、出力先に絶対パスを渡すと止まる不具合を直した。
- 確認: SexLab と FNIS のスクリプト 52 個が、自作の宣言だけでコンパイルできた。自動の確認(1.5.97)で `Race.GetRace` も含めて全項目が通った。別の PC での確認は、ユーザーの確認待ち。

**教訓**
- Skyshim に Papyrus の関数を加えたら、自作の `.pex` の宣言も同時に加える。確認は、SKSE の `.pex` が無い環境で行う。SKSE が入ったフォルダで通っても、配布物では動かないことがある。
- 「どの関数が足りないか」は、名前の照らし合わせより、MOD のソースを自作の宣言だけでコンパイルするほうが確実。型も見るので、見落としが残らない(`build_pex.ps1 -CheckSource`)。

**参照元**
- `scripts\build_pex.ps1`、`scripts\additions\*.txt`、`scripts\*.psc`、`src\papyrus\skse_api.cpp`。
- 別の PC の `skyshim.log`(ユーザーが 2026-10-08 に貼ったもの)。
- SKSE64 の `scripts\modified\Race.psc`、`ArmorAddon.psc`(宣言の確認だけ)。

### 問題 60. 内蔵の po3 Tweaks で、PostLoad の途中から先の修正が入らない(Xbyak の「bad mem size」)

**症状**
- powerofthree's Tweaks を内蔵した最初のビルド(2026-10-09、1.5.97)で、`skyshim.log` に `PO3_TWEAKS exception during message 0: bad mem size` が出た。
- `po3_Tweaks.log` は「Installed toggle global AI fix」で止まり、そのあとの修正(家具の戦闘中の使用、EditorID の記録、武器の装着の制限、MagicItemFindKeywordFunctor のクラッシュ)と、調整・実験的な機能が入らなかった。ゲームは落ちなかった(例外は Skyshim の受け口で止めている)。

**原因**
- `Fixes\UseFurnitureInCombat.cpp` が Xbyak で `call(qword[rax + 0x830])` の命令を作る。Skyshim の vcpkg の Xbyak は 7.28 で、`call` に `qword` の大きさを付けた形を受け付けず、`bad mem size` の例外を投げる。po3 Tweaks は Xbyak を 7.23.1 に固定していて、そちらでは通る。
- 例外は、PostLoad の処理(元の `MessageHandler`)の外まで伝わり、その時点より後の処理がすべて飛ばされた。

**修正**
- `call(ptr[rax + 0x830])` に変えた。64 ビットでは、どちらも同じ命令(`FF 90 30 08 00 00`、8 バイトのアドレスを読んで呼ぶ)になる。ほかの Xbyak の使い方(`ptr[...]`)は、大きさを付けていないので影響しない。
- 確認: 作り直したあと、`po3_Tweaks.log` に PostLoad のすべての修正の「Installed ...」が出て、例外は出なくなった。自動の確認で、開始・セーブ・ロードまで通った。

**教訓**
- 取り込んだソースが依存の版を固定している(vcpkg の `overrides`)ときは、Skyshim の vcpkg の版と比べる。新しい版で受け付けなくなる書き方がある。
- 取り込んだプラグインの入口は、例外を止めて記録する作りにしておく。止めなければゲームが落ち、止めても記録が無ければ「途中から入っていない」ことに気づけない。修正の数は、元の DLL のログの「Installed」の行と見比べる。

**参照元**
- `src\po3tweaks\Fixes\UseFurnitureInCombat.cpp`、`src\po3tweaks\po3tweaks.cpp`(`MessageHandler`)。
- po3 Tweaks のコミット `c53dc8a` の `vcpkg.json`(`"overrides": [{ "name": "xbyak", "version": "7.23.1" }]`)。
- `build-se\vcpkg_installed\x64-windows-static-md\include\xbyak\xbyak.h`(例外の文の一覧に `bad mem size`)。

### 問題 61. MO2 から起動すると「ScrambledBugs.dll: AddressLibrary.cpp(116,31): Failed to open ...\Data\SKSE\Plugins\version-1-5-97-0.bin」で止まる(内蔵の Scrambled Bugs)

**症状**
- Scrambled Bugs と Actor Limit Fix を `skyshim.dll` に内蔵したビルド(2026-10-09)を、ユーザーが MO2(「Skyrim Special Edition」、`skyrimSECK`)の skyshim_loader から起動すると、題名「ScrambledBugs.dll」のエラーの箱が出て、OK で終了した。
- `skyshim.log` は 1 行も書かれなかった(前の回の中身のまま)。ゲームのフォルダからの直接の起動(自動の確認)では起きなかった。
- エラーの箱が出ている間のゲームのプロセスには、`skyshim.dll` は読み込まれていたが、MO2 の仮想フォルダの DLL(`usvfs_x64.dll`)はまだ読み込まれていなかった(`tasklist /m`)。

**原因**
- 取り込んだ Scrambled Bugs(と Actor Limit Fix)は、アドレスを名前空間の変数(`Addresses.h` の `inline const std::uintptr_t X{ AddressLibrary::GetSingleton().GetAddress(...) }`)で持つ。この変数は DLL の静的な初期化で決まるので、DLL が読み込まれた瞬間に Address Library を開く。
- 元の `ScrambledBugs.dll` は、SKSE がプラグインを読み込む時点(仮想フォルダが働いたあと)に読み込まれる。内蔵にすると、この初期化が `skyshim.dll` の読み込みの瞬間に動く。`skyshim.dll` は、ローダーがゲームを止めたまま(`CREATE_SUSPENDED`)別のスレッドで読み込ませるので、その時点では MO2 の仮想フォルダがまだ働いていない。
- MO2 では Address Library は MOD の中にあり、ゲームのフォルダの実物には `Data\SKSE\Plugins` が無い。そのため開けず、`Shared` がエラーの箱を出して `std::terminate` した。`skyshim.dll` の `DllMain` の中(ログを開く前)なので、ログも残らなかった。
- ゲームのフォルダに Address Library が実在する直接の起動では、開けるので見つからなかった。

**修正**
- Scrambled Bugs と Actor Limit Fix(とそれぞれの `Shared`)を、`skyshim.dll` から外して、別の DLL `skyshim_kernalsegg.dll`(`skyshim.dll` と同じフォルダ。SKSE プラグインではない)に入れた(`src\kernalsegg_shared\skyshim_kernalsegg.cpp` と `.def`)。
- Skyshim は、プラグインの読み込みの直前(`RuntimeInit` の `InstallActorLimitFix`、`InstallScrambledBugs`。ゲームのメインスレッドで、仮想フォルダが働いたあと)にこの DLL を読み込み、入口(`<名前>_SKSEPlugin_Query`、`_Load`)を内蔵のプラグインとして登録する。静的な初期化の時点が、元の DLL と同じになる。DLL が無いときは `SCRAMBLED_BUGS=FAIL` / `ACTOR_LIMIT_FIX=FAIL` を出し、外部の DLL があればそれを読み込む。
- ログの場所(`ScrambledBugsLogPath`、`ActorLimitFixLogPath`)は `skyshim_kernalsegg.dll` の側で決める(Skyshim のログのフォルダ)。
- 配布物の `Skyshim\` に `skyshim_kernalsegg.dll` を入れる(`make_package.ps1`)。
- 確認: MO2 から起動して、`ADDRESS_DB_FILE=PASS ...\skyrimSECK\Data\SKSE\Plugins\version-1-5-97-0.bin`、内蔵の 2 つが `loaded`、MOD のプラグイン 7 個と一緒に `DataLoaded` まで進み、例外なし(2026-10-09)。

**教訓**
- 取り込むソースが、名前空間の変数や静的なオブジェクトの初期化でファイルを開いたりゲームのアドレスを解決したりしていないかを、先に確かめる。そういうコードは `skyshim.dll` に入れず、元の DLL と同じ時点で読み込む別の DLL にする。
- 内蔵したものの確認は、ゲームのフォルダからの直接の起動だけでなく、MO2 からの起動(Address Library などが仮想フォルダの中にある状態)でも行う。直接の起動では、ファイルが実在するので見つからない問題がある。
- `skyshim.log` が更新されないときは、`DllMain` の前後(静的な初期化)で止まっている。

**参照元**
- `src\scrambledbugs\ScrambledBugs\HeaderFiles\Addresses.h`、`src\kernalsegg_shared\Shared\SourceFiles\Shared\Relocation\AddressLibrary.cpp`(116 行の `Failed to open`)。
- `src\bootstrap\loader_main.cpp`(`CREATE_SUSPENDED` と `Inject`)、`src\kernalsegg_shared\skyshim_kernalsegg.cpp`、`src\scrambledbugs\scrambledbugs.cpp`、`src\actorlimitfix\actorlimitfix.cpp`。

### 問題 62. Skyshim で AddItemMenuSE と Enhanced Character Edit が動かない(SKSE の関数と CustomMenu が無い)

**症状**
- ユーザーの MO2(「Skyrim Special Edition」、`skyrimSECK`)で、AddItemMenuSE(1.1.4)と Enhanced Character Edit(ECE)が動かなかった(2026-10-10)。
- `skyshim.log` では、`AddItemMenuSE.dll` と `characterMakingExtender_64.dll` を含むプラグイン 11 個がすべて `loaded`、`PLUGIN_API_NOT_IMPLEMENTED` も無かった。JContainers SE と PapyrusUtil SE のログも正常。
- Papyrus のログは、MO2 のプロファイルの `skyrim.ini` で無効(`bEnableLogging=0`)だったので残っていなかった。

**原因**
- 各 MOD の `.pex` の文字列と、SKSE が加える native 関数の一覧(SKSE の `Data\Scripts\Source` とバニラの `Data\Source\Scripts` の差)と、Skyshim が登録している関数を突き合わせて見つけた。
- AddItemMenuSE と、その前提の UIExtensions: `UI.OpenCustomMenu` / `CloseCustomMenu` と、SKSE が持つメニュー「CustomMenu」(MOD の swf をメニューとして開く仕組み)が無かった。UIExtensions はすべてのメニュー(一覧、文字入力など)をこれで開くので、メニューが開かない。ほかに `UI.InvokeForm`、`InvokeBoolA`、`SetBool`、swf の `skse.CloseMenu` と `skse.ExtendForm`(空の関数だった)、`Game.GetFormEx`、`Form.SetName`、`ObjectReference.SetDisplayName` が無かった。
- ECE: `ActorBase.GetFacePreset` / `SetFacePreset` / `SetHairColor`、`ColorForm.SetColor`、`Game.UpdateHairColor` が無かった。ECE のスクリプトは、SKSE の `UI.psc` にある Papyrus の関数 `UI.InvokeNumber`(`InvokeFloat` を呼ぶだけ)も使う。
- 名前だけの照合なので、別のクラスに同じ名前の関数があるもの(`ModEvent.Create` と `UICallback.Create` など)は、登録のクラスを個別に確かめた。

**修正**
- `src\scaleform\custom_menu.cpp`: メニュー「CustomMenu」を CommonLib の `IMenu` で作り、メインメニューが開いた時点で、メニューの作成関数の包み(`InstallMenuWrappers`)より先に登録する(包みが `_global.skse` を入れる)。`UI.OpenCustomMenu(swf)` は swf の名前を控えて開く要求を送り、作成関数で `BSScaleformManager::LoadMovie` で読み込む。入力は `IMenu` の既定の処理が swf に渡す。
- `src\papyrus\ui_api.cpp`: `SetBool`、`GetBool`、`GetFloat`、`InvokeBoolA`、`InvokeForm`、`OpenCustomMenu`、`CloseCustomMenu`。`src\scaleform\inject.cpp`: `skse.CloseMenu`、`skse.ExtendForm`。フォームの情報は `extend_data.cpp` の `FillFormData`(SkyUI 向けの拡張データと同じ項目に、名前を足したもの)。
- `src\papyrus\form_api.cpp`(新規): `Game.GetFormEx`(どの版でも)と、1.5.97 だけの `ActorBase.Get/SetFacePreset`、`Get/SetHairColor`、`ColorForm.Get/SetColor`、`Game.UpdateHairColor`(三人称と一人称の 3D)、`Form.SetName`、`ObjectReference.SetDisplayName`。
- 自作の `.pex`: `scripts\UI.psc` に宣言と、古い名前の関数(`SetNumber`、`GetNumber`、`InvokeNumber`、`InvokeNumberA`)、新規 `scripts\ColorForm.psc`、`additions\ActorBase.txt`(ActorBase を対象に追加)、`Game.txt`、`Form.txt`、`ObjectReference.txt` に宣言。`.pex` は 27 個。ECE のスクリプト 4 個(`yarc` に依存する `GenericRaceController` を除く)が、この宣言だけでコンパイルできる。
- 確認(2026-10-10、1.5.97、`skyrimSE` からの直接の起動、`SKYSHIM_PLUGIN_DIR` に `skee64.dll`、`AddItemMenuSE.dll`、`characterMakingExtender_64.dll`、UIExtensions の `listmenu.swf` を一時的に `Data\Interface` に置く): `PLUGINS_LOADED=5 of 5`、`CUSTOM_MENU open swf=listmenu loaded=1`、`SKYSHIM_SELFTEST_PAPYRUS` の 80 項目がすべて PASS(CustomMenu の開閉、`UI.SetBool`/`GetBool`、`InvokeForm`、顔のプリセット、名前の変更)、qasmoke でのセーブとロードまで例外なし。

**教訓**
- 「MOD が動かない」が、プラグインの DLL のログで説明できないときは、MOD の `.pex` が呼ぶ SKSE の関数を、Skyshim の登録と突き合わせる(`.pex` の文字列 ∩ SKSE だけの native 関数 − Skyshim の登録)。BSA の中のスクリプトも見る(UIExtensions は BSA に入っている。SE の BSA は LZ4 で圧縮)。
- SKSE は Papyrus の関数だけでなく、メニュー(CustomMenu)と swf 向けの `skse` の関数も持つ。swf の定数の表(`skse` の後ろの名前)も確かめる。
- SKSE の `.psc` には、native でない関数(古い名前の関数など)もある。自作の `.pex` に宣言を写すときは、それも要る。

**参照元**
- `src\scaleform\custom_menu.cpp/.h`、`src\scaleform\inject.cpp`、`src\scaleform\extend_data.cpp`(`FillFormData`)、`src\papyrus\ui_api.cpp`、`src\papyrus\form_api.cpp`、`src\selftest_papyrus.cpp`、`src\engine.cpp`(`RegisterCustomMenu`)。
- `scripts\UI.psc`、`scripts\ColorForm.psc`、`scripts\additions\ActorBase.txt`、`Game.txt`、`Form.txt`、`ObjectReference.txt`、`scripts\build_pex.ps1`。
- `docs\BUILD.md` の 10.23。

### 問題 63. 問題 62 を直しても、AddItemMenu のメニューが出ず、ECE の追加の項目も出ない(swf の最初のフレームで skse が無い)

**症状**
- 問題 62 の版を、ユーザーが MO2 から起動して試した(2026-10-10)。AddItemMenu のメニューは画面に出ず、Enhanced Character Edit の RaceSex Menu の追加の項目も出なかった。
- `skyshim.log` には `CUSTOM_MENU open swf=listmenu loaded=1` が 3 回あり、メニューを開く処理と swf の読み込みは成功していた。例外は無い。

**原因**
- Skyshim は `_global.skse` を、メニューの作成関数が終わったあと(`InstallMenuWrappers` の包み)に入れていた。ゲームのムービーの読み込み(`BSScaleformManager::LoadMovie`)は、作成関数の中で、ムービーを作ったあとに最初のフレームを進めるので、swf の最初のフレームの ActionScript(初期化)は、`skse` が無い状態で走っていた。
- UIExtensions の一覧メニューは、初期化で `skse.SendModEvent("UIListMenu_LoadMenu")` を送り、これを受けた Papyrus 側(AddItemMenu)が一覧の中身を入れる。`skse` が無いので送られず、空のまま。ECE の swf も、初期化で `skse.plugins.ExCharGen` を使う。
- SKSE は、LoadMovie の途中(ムービーを作った直後、最初のフレームを進める前の SetViewScaleMode の呼び出し)で入れている(SKSE64 の `Hooks_Scaleform.cpp` の `kInstallHooks_Enter`。場所だけを確かめた)。
- 問題 27(SkyUI の `skse.GetMappedKey` が -1)も、同じ原因の一部だった。

**修正**
- `src\scaleform\inject.cpp`: メインメニューが開いた時点で、メインメニューのムービーから仮想関数の表(ゲームのムービーはすべて `GFxMovieRoot`)を取り、`SetViewScaleMode`(0x1B)の欄を差し替える(`REL::Relocation::write_vfunc`)。差し替えた関数は、元の関数を呼んだあとで `skse` を入れる。そのあとに作られるメニューには、最初のフレームの前に `skse` が入る。ログ `SKSE_JS_LOAD_INJECT=PASS vtable=... original=...`。
- `Inject` は、`_global.skse` が既にあるムービーには入れ直さない(作成関数の包みは、メインメニューより前に作られたメニューのために残す)。
- CustomMenu の深さ、フラグ、拡大の方法を、SKSE の CustomMenu と同じ値にした(深さ 10、`kPausesGame`、`kModal`、ゲームパッドでないときだけ `kUsesCursor` と `kUpdateUsesCursor`、`kNoBorder`)。
- 確認用に、swf からの `skse.SendModEvent` の名前を、最初の 30 件だけ `SKSE_JS SendModEvent <名前>` で書く。
- 確認(2026-10-10、問題 62 と同じ自動の確認): `SKSE_JS_LOAD_INJECT=PASS`、`listmenu` を開くと `SKSE_JS SendModEvent UIListMenu_LoadMenu`(直す前は出なかった)、80 項目すべて PASS。
- ユーザーの MO2 での確認(2026-10-11): AddItemMenu のメニューが出て、ECE の追加の項目も出た(swf から `ExCharGen_*` の ModEvent が届く)。途中のクラッシュ(`SkyrimSE.exe+0x3635D8`、顔のメッシュが「Marker_error」)は、MOD「Marie_Rose」の nif が LE 形式(BS 版 83)だったためで、Skyshim とは関係が無い(MOD を外して解消)。

**教訓**
- `_global.skse` は、swf の最初のフレームより前に入れる。作成関数のあとでは遅い。初期化で skse を使う swf は多い。
- 「メニューを開く処理が成功しているのに、画面に何も出ない」ときは、swf の初期化が skse を使えているか(swf からの ModEvent が届くか)を確かめる。

**参照元**
- `src\scaleform\inject.cpp`(`InstallLoadTimeInject`、`SetViewScaleMode_Hook`)、`src\scaleform\custom_menu.cpp`。
- CommonLib の `GFxMovieView.h`(仮想関数 0x1B = `SetViewScaleMode`)、`BSScaleformManager.cpp`(`LoadMovieEx` の手順)。

### 問題 64. Skyshim で SOS(Schlongs of Skyrim SE)の Futanari CBBE アドオンが動かない(SKSE の関数の不足)

**症状**
- ユーザーの MO2(SE)で、「SOS - Futanari CBBE SSE V1.1b」が、Skyshim では動かず、SKSE では動いた(2026-10-12)。
- `skyshim.log` では `SchlongsOfSkyrim.dll` が `status=loaded`。DLL の読み込みの問題ではなかった。

**原因**
- アドオン自体は esp だけで、SOS 本体のスクリプトに登録されるだけ。SOS 本体のスクリプト(`scripts\source` の `.psc`)が呼ぶ関数のうち、SKSE だけにある native 関数(SKSE の `scripts\modified` とバニラの差)を、Skyshim の登録と突き合わせた。
- 足りなかったもの:
  - `NetImmerse.HasNode`: 骨格の判定(`IsSkeletonSOSCompatible`)が常に偽になり、MCM で「No SOS skeleton」になる。
  - `Actor.QueueNiNodeUpdate`: 性器の装備や骨の大きさの変更が、見た目に反映されない。
  - `Armor.AddSlotToMask` / `RemoveSlotFromMask`: 防具にスロット 52 を足して「隠す防具」にできない。
- SOS のスクリプトを Skyshim の宣言だけでコンパイルして、さらに 2 つ見つけた: `Armor.kSlotMask52`(SKSE の Armor.psc の定数。プロパティなので、実行時に Armor のスクリプトから読む)と、`Form.HasKeywordString`(SKSE の Form.psc の中の Papyrus の関数。中で native の `Keyword.GetKeyword` を呼ぶ。これも Skyshim に無かった)。
- 登録の無い native 関数を呼ぶと、Papyrus はエラーを記録して None を返し、処理を続ける。そのため止まらず、「付かない」「見た目が変わらない」という症状になる。

**修正**
- `src\papyrus\skse_api.cpp`(1.5.97 だけ): `NetImmerse.HasNode`、`Actor.QueueNiNodeUpdate`(CommonLib の `Actor::DoReset3D(false)`。SKSE64 2.0.17 の 0x693110 = ID 39181)、`Armor` と `ArmorAddon` の `AddSlotToMask` / `RemoveSlotFromMask`、`Keyword.GetKeyword`。
- 自作の `.pex`: 新規 `scripts\NetImmerse.psc`、`additions\Keyword.txt`、`Actor.txt`、`Armor.txt`(`kSlotMask30`〜`61`)、`ArmorAddon.psc`、`Form.txt`(`HasKeywordString`)。`.pex` は 29 個(`make_package.ps1` の確認も 29 個に)。
- 確認(2026-10-12、1.5.97、`skyrimSE` からの直接の起動、qasmoke、`SchlongsOfSkyrim.dll` も読み込む): `SKYSHIM_SELFTEST_PAPYRUS` に加えた 12 項目がすべて PASS、セーブとロードまで例外なし。ユーザーの MO2 での SOS の動作は未確認。

**教訓**
- 名前の突き合わせは native 関数しか見ない。SKSE の `.psc` にあるプロパティ(定数)と、Papyrus で書かれた関数(その中で呼ぶ native 関数も)は、MOD のスクリプトを自作の宣言だけでコンパイルして見つける(`build_pex.ps1 -CheckSource`)。
- SKSE のアドレスを写すときは、ソースの版を確かめる。手元の `src\SE\skse\skse64` は AE 用で、1.5.97 のアドレスではない。1.5.97 の関数は、CommonLib の ID と Address Library で確かめる。
- 自動の確認で、Armor などの関数を `DispatchMethodCall` で呼ぶには、その型で結び付いたオブジェクトが要る。CommonLib はポインターの静的な型でオブジェクトを作る(`TESForm*` を返す `Game.GetFormEx` では Form 型になる)。

**参照元**
- `src\papyrus\skse_api.cpp`、`src\selftest_papyrus.cpp`、`scripts\NetImmerse.psc`、`scripts\ArmorAddon.psc`、`scripts\additions\Keyword.txt`、`Actor.txt`、`Armor.txt`、`Form.txt`、`scripts\build_pex.ps1`、`scripts\make_package.ps1`。
- SOS 本体のスクリプト: `mod_se\mods\0601(ちんこ 体)SOS Schlongs of Skyrim SE\scripts\source`(`SOS_SetupQuest_Script.psc` の `IsSkeletonSOSCompatible` と `UpdateNiNodes`、`SOS_ActorMagicEffect_Script.psc` の `MarkArmorAsConcealing`)。
- SKSE の宣言: `src\SE\skse\skse64\scripts\modified`(`Armor.psc`、`Form.psc`、`NetImmerse.psc`)。CommonLib の `Actor.cpp`(`DoReset3D`)、`PackUnpack.h`(`PackValue`)。
- `docs\BUILD.md` の 10.24。

### 問題 65. SOS の PgUp/PgDn(性器の上下)が、SKSE では動き、Skyshim では動かない(SKSE64 が書いた co-save の登録を読まない)

**症状**
- 問題 64 を直したあと、SOS は動いたが、PgUp と PgDn で性器を上下する機能だけが、Skyshim では動かなかった(2026-10-12、ユーザーの MO2)。SKSE では動く。

**原因**
- SOS は、キーの登録(`SOS_PlayerAliasScript` の `RegisterForKey(201)` / `RegisterForKey(209)`。ReferenceAlias から)を `OnInit` で 1 回だけ行い、ロードのたびには登録し直さない。登録は、SKSE が co-save(`.skse`)に保存して、ロードで戻す前提。
- ユーザーがロードしたセーブ(10-11 19:21)の `.skse` は SKSE64 が書いたもので、識別番号 0 の領域の `KEYR` に、キー 201 と 209(SOS のプレイヤーの Alias)が入っていた。
- Skyshim は、自分の形式の記録(`SKKR` など)しか読まず、SKSE64 の `MENR`・`KEYR`・`MCBR`・`CHRR` を読み捨てていた(問題 52 のときに「形式が違うので読まない」とした)。そのため、SKSE から Skyshim に移ったセーブでは、初期化のときだけ登録するスクリプトのキー・メニュー・ModEvent・照準の登録が失われていた。

**修正**
- `src\events\events.cpp` の `CoreLoad` で、SKSE64 の形式の登録も読む(`MENR`、`KEYR`、`MCBR` は 見出し → `REGS` × 鍵の数 → `REGE`。`CHRR` は記録の中に数とハンドル)。Skyshim が持たない種類(`CTLR`、`AACT`、`CAMR`、`NINU`)は読み飛ばす。戻した数を `PLUGIN_COSAVE_CORE skse_registrations=<数>` でログに書く(`serialization.h` の `CoreData::loadSummary`)。
- 確認用に、環境変数 `SKYSHIM_COSAVE_SKSE_FORMAT` で、SKSE64 と同じ形式で書けるようにした。自動の確認(`SKYSHIM_SELFTEST_EVENTS`)に照準の登録を加えた。
- 確認(2026-10-12、1.5.97): SKSE の形式で書いたセーブをロードして 4 つの登録が戻り、保存しなかった登録は消えた。従来の形式でも同じ結果。ユーザーの MO2 での PgUp/PgDn は未確認。

**教訓**
- 「SKSE では動く」MOD が、初期化のときだけ登録するスクリプトを使うと、SKSE で作ったセーブの登録を読まないことが原因になる。SKSE から Skyshim に移るセーブを想定して、SKSE の記録も読む。
- 調べるときは、ロードしたセーブの `.skse` の中身(記録の種類と登録)を読むと早い(作業用のスクリプトで、プラグインの節・記録・`REGS` の鍵とハンドルを一覧にした)。

**参照元**
- `src\events\events.cpp`(`CoreLoad`、`LoadSkseRegs`、`CoreSaveSkseFormat`、`CoreLoadSummary`)、`src\plugins\serialization.cpp/.h`、`src\engine.cpp`(`SelfTest` の照準の登録)。
- SKSE64 の形式: `src\SE\skse\skse64\skse64\PapyrusEvents.h`(`RegistrationMapHolder::Save/Load`、`RegistrationSetHolder::Save/Load`、`EventRegistration`、`ModCallbackParameters`)、`InternalSerialization.cpp`(記録の種類)、`Serialization.cpp`(文字列 = 長さ 2 バイト + 文字)。
- SOS: `SOS_PlayerAliasScript.psc`(`RegisterKeys`、`OnKeyDown`)、`SOS_Config.psc`(MCM のキー設定で `ReRegisterKeys`)。
- `docs\BUILD.md` の 10.25。

### 問題 66. SOS の PgDn で、性器が少ししか下に曲がらない(プラグインに NiNodeUpdate と Camera のイベントを送っていない)

**症状**
- 問題 65 を直したあと、PgUp/PgDn は効くようになったが、PgDn で性器が少ししか下に曲がらなかった(2026-10-12、ユーザーの MO2。SKSE では正常)。

**調べたこと**
- キーの登録(PgUp 201、PgDn 209 とも SOS の Alias 1 件)と、キーのイベントの送り方(押したときに 1 回だけ OnKeyDown)は正常だった。SOS のスクリプトは、押すたびに `SOSBend<数>`(-9〜9)と `SOSFlaccid` のアニメーションのイベントを送るだけ。
- プラグインが SKSE のイベント(`GetEventDispatcher`)に登録した受け口を数えると、`hdtsmp64.dll` が Camera に、`skee64.dll`(RaceMenu の NiOverride)が NiNodeUpdate に登録していた。Skyshim は、どちらも送っていなかった(ModEvent だけ送っていた)。

**原因(推定)**
- SKSE は、アクターの 3D を作り直すたび(`Actor::QueueNiNodeUpdate` = `DoReset3D` の中)に NiNodeUpdate を送り、skee64 がボディのモーフとノードの変形をかけ直す。Skyshim ではこれが届かないので、SOS が 3D を作り直したあと(性器の装備、大きさの変更)に、モーフや変形がかからないままになる。(あとで分かったこと: 曲がり方は、これとは関係が無かった。下の「その後の調べ」を参照。)

**修正**
- `src\plugins\plugin_host.cpp`: `DoReset3D` の中の `AIProcess::Update3DModel` の呼び出しに割り込み、呼んだあとで NiNodeUpdate を送る(SKSE と同じ場所)。フレームごとにプレイヤーのカメラの状態を見て、変わったら Camera を送る。受け口の数と持ち主の DLL をログに書く。
- 確認(2026-10-12、1.5.97): ユーザーの DLL を読み込んで、Camera が hdtsmp64 に、NiNodeUpdate が skee64 に送られることを確かめた。

**その後の調べ**(同日)
- 診断の記録(キーのイベント、`Input.IsKeyPressed`、NiNodeUpdate を 1 件ずつ)を一時的に入れて、ユーザーの MO2 で確かめた。キーは押すたびに 1 回ずつ届き、Shift の判定も正しく、NiNodeUpdate はキーでは送られていなかった。NiNodeUpdate を止めても、CBPC を外しても、症状は同じだった。
- ユーザーが SKSE で、内蔵の修正にあたる MOD(Bug Fixes SSE、po3 Tweaks、Scrambled Bugs、Actor Limit Fix、Animation Queue Fix)を有効にしても無効にしても、同じ動きだった。SKSE と Skyshim で違いは無かった。
- 動きは SOS の作りどおり: 曲げ具合は −9〜9 の 19 段で、キーを 1 回押すごとに 1 段だけ動く(押し続けても繰り返さない。SKSE も、OnKeyDown は押した瞬間に 1 回だけ送る)。最初は垂れた状態なので、最初の Shift+PgDn(`SOSBend-1` = 勃起して少し下向き)は「上がった」ように見える。−9 からもう 1 回下げると `SOSFlaccid` に戻る。SOS のビヘイビア(`meshes\auxbones\SOS\Behaviors\SOSFemaleBehavior.hkx`)には `SOS_Bend-9`〜`SOS_Bend9` の状態があり、上向きは `SOSBendUp.hkx`、下向きは `SOSBendDown.hkx` を使う。
- 診断の記録は、調べ終えたので外した(プラグインの受け口の一覧 `PLUGIN_EVENT_SINK` と、最初に送ったときの記録は残した)。
- 教訓: 「SKSE では動く」という比較は、同じ条件(同じ MOD の構成、同じ操作)で取り直してから原因を探す。

**教訓**
- 「受け口の登録だけ受け付けて、送らない」機能は、ログに何も出ないので気づきにくい。プラグインが実際に登録した受け口を数えて、持ち主の DLL を書くと、何が使われているかが分かる。
- SKSE のイベントには、ゲームの関数への割り込みで送るものがある。Papyrus の関数だけ揃えても足りない。

**参照元**
- `src\plugins\plugin_host.cpp`(`Update3DModel_Hook`、`PollCamera`、`Dispatch` の `PLUGIN_EVENT_SINKS`)、`src\plugins\plugin_win.cpp`(`ModuleNameOf`)、`src\engine.cpp`(自動の確認のカメラの切り替え)。
- SKSE64: `src\SE\skse\skse64\skse64\Hooks_NetImmerse.cpp`(`UpdateEquipment_Hooked`)、`Hooks_Camera.cpp`、`PapyrusEvents.h`(`SKSENiNodeUpdateEvent`、`SKSECameraEvent`)。CommonLib の `AIProcess.cpp`(`Update3DModel`、ID 38404)、`Actor.cpp`(`DoReset3D`、ID 39181)、`SKSE/Events.h`。
- `docs\BUILD.md` の 10.26。

### 問題 67. LE で SOS が「SchlongsOfSkyrim.dll not found ... Found 0, expected 300004」と警告し、ECE も動かない(SKSE の Papyrus の関数が足りない)

**症状**
- MO2「Skyrim LE」で Skyshim から起動すると、SOS(Schlongs of Skyrim 3.00.004)が「SOS Warning! SchlongsOfSkyrim.dll not found, or the installed version is too old. Found 0, expected 300004.」のメッセージを出した。Enhanced Character Edit(ECE)も動かなかった。SKSE では正常(2026-10-12、ユーザーの報告)。
- `skyshim.log` では、`SchlongsOfSkyrim.dll` は `version=000493E4`(= 300004)で読み込まれていた。

**原因**
- SOS は `SKSE.GetPluginVersion("SchlongsOfSkyrim")` で DLL の版を確かめる(`SOS_Maintenance.psc` の `CheckDependencies`)。LE の Skyshim はこの関数を登録していなかったので、呼び出しが失敗して 0 になった。
- LE の Skyshim が登録していた SKSE の関数は、SkyUI 用の約 60 個だけだった。有効な MOD の `.pex`(BSA の中も)の文字列と、SKSE 1.7.3 の `.psc` の native 関数を突き合わせると、SOS、ECE、SexLab、XPMSE、Rape Spell などが使う約 90 個が足りなかった(Quest.GetQuest、Race.GetRace、ModEvent.*、Utility.Create*Array、Actor.QueueNiNodeUpdate、NetImmerse.HasNode、ActorBase の顔のプリセットと髪の色、Alias と ActiveMagicEffect のキー・メニュー・ModEvent の登録、照準とカメラのイベントなど)。
- 自作の `.pex` にも宣言の不足があった(FormList.ToArray/AddForms、GameData.GetAllAmmo、Ammo.IsBolt、RegisterForCameraState と OnPlayerCameraState、ActorBase.GetHeight、Race.IsRaceFlagSet、Game.GetCurrentCrosshairRef、NetImmerse.SetNodeScale)。LE の MOD のソースを、自作の宣言だけでコンパイルして見つけた。

**修正**
- `le\papyrus\skse_api.cpp`(新規): 足りなかった関数を SKSE 1.7.3 と同じ働きで実装した(一覧は `docs\BUILD.md` の 10.27)。構造体の位置と関数のアドレスは SKSE 1.7.3 のヘッダーのもの。
- `le\events\events.cpp/.h`: 登録の相手をハンドルで表すようにして、Alias(型 0x88)と ActiveMagicEffect(型 0x8B)からも登録できるようにした。照準の対象(SKSE と同じ 0x00739FD0 + 0x64 の割り込み)とカメラの状態(フレームごとの監視)の登録とイベント、押されているキーの一覧(Input.IsKeyPressed)、SKSE 1.7.3 が書いた co-save の登録(MENR、KEYR、MCBR、CHRR、CAMR)の読み込みを加えた。
- `le\papyrus\native.h`: 配列(Form[]、Alias[]、int[] など)を返す・受け取る仕組みと、NoWait の一覧を SKSE 1.7.3 のソースから抜き出した全部(`nowait_list.inc`、382 個)にした。
- `le\plugins\plugin_host.cpp`: `PluginVersion`(SKSE.GetPluginVersion の中身)。
- 自作の `.pex`: 宣言を加え、新規 `GameData.psc`、`additions\FormList.txt`、`additions\Ammo.txt`。`.pex` は 32 個。
- 確認(2026-10-12、LE、`skyrimLE` からの直接の起動): データの読み込みのあとの自己確認(`SKSE_API_CHECK`)が 13 項目すべて PASS。割り込みはすべて PASS(`CROSSHAIR_HOOK=PASS site=0073A034`)。

**つまずいた点**
- TESRace のエディター ID の位置は、SKSE 1.7.3 のヘッダーの並びから数えると 0x1CC だが、実際は 0x1D0 だった(ヘッダーの途中のコメントの位置がずれている)。データの読み込みのあとに NordRace の中で "NordRace" を探して確かめるようにし、既定値も 0x1D0 にした。
- LE の MOD のソースのコンパイル確認では、FNIS の `fnis.psc` が FNIS Creature Pack の `FNISCreatureVersion` を参照していて、FNIS を使うスクリプトが全部失敗し、ほかのエラーが隠れた。確認のときだけ、仮の `FNISCreatureVersion.psc` を読み込み先に足した。

**教訓**
- SE で足した関数は、LE には自動では入らない(LE は別の実装)。SE で MOD に対応したら、同じ MOD の LE 版も、`.pex` の文字列と登録の突き合わせで確かめる。
- ヘッダーのコメントの位置は、途中でずれていることがある。バニラのフォームで値を確かめられるものは、起動時に確かめてログに出す。

**参照元**
- `le\papyrus\skse_api.cpp`、`le\papyrus\native.h`、`le\papyrus\nowait_list.inc`、`le\events\events.cpp/.h`、`le\mainthread.cpp/.h`(`AddFrameCallback`)、`le\plugins\plugin_host.cpp/.h`、`scripts\`。
- SKSE 1.7.3: `E:\work\work_skyrim_backup\skse_1_07_03\src\skse\skse\` の `Papyrus*.cpp`、`GameData.h`(DataHandler)、`GameForms.h`(TESQuest、TESRace、BGSBaseAlias、BGSListForm、BGSColorForm)、`GameObjects.h`(TESNPC、TESAmmo、TESObjectARMO/ARMA、TESObjectWEAP)、`GameReferences.h`(Actor、仮想関数の番号)、`NiObjects.h`(NiAVObject)、`Hooks_Gameplay.cpp`(照準)、`PapyrusEvents.h`(co-save の形式)。
- SOS: `SOS_Maintenance.psc`(`CheckDependencies`)。
- `docs\BUILD.md` の 10.27。

### 問題 68. Community Shaders が「Required DLL Data/SKSE/Plugins/EngineFixes.dll was missing」と出して、全部の機能を止める(SE)

**症状**
- SE の MO2 で Skyshim から起動すると、Community Shaders(自前のビルド)が起動時に「Community Shaders Required DLL Data/SKSE/Plugins/EngineFixes.dll was missing, will disable all hooks and features」のメッセージを出した(2026-10-13、ユーザーの報告)。

**原因**
- Community Shaders は、SKSEPlugin_Load の中で `LoadLibrary(L"Data/SKSE/Plugins/EngineFixes.dll")` を呼び、失敗すると全部の機能を止める(`src\skyrim-community-shaders\src\XSEPlugin.cpp`)。Engine Fixes の働きを調べるのではなく、ファイルがあるかだけを見る。
- Skyshim は SSE Engine Fixes を内蔵している(10.11)ので、ユーザーの MO2 では EngineFixes の MOD(`0000(CDT)EngineFixes`)を無効にしていた。そのため `EngineFixes.dll` が無かった。

**修正**
- 中身の無い `EngineFixes.dll`(`src\enginefixes\stub\stub.cpp`。DllMain が TRUE を返すだけ。SKSE プラグインではない)を作り、`Data\SKSE\Plugins` に置くようにした。CMake のターゲット `enginefixes_stub`(出力は `build-se\EngineFixes.dll`)。`scripts\make_package.ps1` も配布物の `Data\SKSE\Plugins` に入れる。
- ユーザーの SE の MO2 に、MOD「skyshim_EngineFixes」(`SKSE\Plugins\EngineFixes.dll`)を作った。
- Skyshim は、内蔵の Engine Fixes が有効なとき、`Data\SKSE\Plugins` の `EngineFixes.dll` を SKSE プラグインとして読み込まない(`SetSkipped`)ので、この DLL は Community Shaders の LoadLibrary でだけ読み込まれる。

**注意**
- SKSE64(skse64_loader)で遊ぶときは、この MOD を無効にして、本物の EngineFixes の MOD を有効にする(同じ名前のファイルなので、両方を有効にすると MO2 の優先順位で片方だけになる)。
- `noenginefixes.txt` で内蔵の Engine Fixes を止めた場合も、この空の DLL が置かれていると、Engine Fixes が無いまま Community Shaders の確認だけが通る。
- Community Shaders そのものが Skyshim で動くか(描画の割り込み)は、まだ確かめていない。

**教訓**
- 他の DLL の有無を、ファイルの読み込みで確かめるプラグインがある。内蔵した機能の DLL を外すときは、その名前を確かめに来るプラグインが無いかを調べる。

**参照元**
- `src\enginefixes\stub\stub.cpp`、`CMakeLists.txt`(`enginefixes_stub`)、`scripts\make_package.ps1`、`src\runtime.cpp`(`PreloadEngineFixes`、`SetSkipped`)。
- Community Shaders: `E:\work\work_skyrim\src\skyrim-community-shaders\src\XSEPlugin.cpp`(`LoadLibrary(L"Data/SKSE/Plugins/EngineFixes.dll")`)。

### 問題 69. 送り元を指定せずに登録した受け口に、あとから読み込まれたプラグインのメッセージが届かない(LE)

**症状**
- SexLabUtil の LE 移植(2026-10-16)で、NiOverride 3.4.4(`nioverride.dll`)からインターフェースの一覧を受け取る `Dispatch(0x9E3779B9, ..., "nioverride")` が、届かずに false を返すことが分かった(ゲームでの確認の前に、コードを読んで見つけた)。

**原因**
- NiOverride は、`RegisterListener(自分, nullptr, 受け口)`(送り元の指定なし)で受け口を登録する。
- Skyshim LE の `Msg_RegisterListener` は、送り元の指定なしのとき、その時点で読み込みずみのプラグインの分だけ登録していた(表 `g_listeners` を読み込みのたびに広げていた)。DLL はファイル名の順に読み込むので、`nioverride.dll` より後の `SexLabUtil.dll` からの Dispatch には、NiOverride の受け口が無かった。
- SKSE は、読み込みの前にプラグインの数だけ表を確保するので、後から読み込まれたプラグインにも付く。

**修正**
- `le\plugins\plugin_host.cpp`: 読み込みの前に、表を DLL の数 + 1 だけ確保する(`g_listeners.resize(files.size() + 1)`)。
- 受け口に「送り元の指定なしで登録した」印(`anySender`)を付け、読み込みに失敗したプラグインの枠を片付けるときは、名指しの登録だけ外す(同じハンドルを使う次のプラグインのために、指定なしの登録は残す)。

**教訓**
- SKSE の API は、プラグインが全部読み込まれたあとの状態を前提にしていることがある。読み込みの順で結果が変わる作りにしない。

**参照元**
- `le\plugins\plugin_host.cpp`(`Msg_RegisterListener`、`LoadOne`、`LoadAll`)。
- NiOverride 3.4.4 の受け口: `SKSEPlugin_Load` で `RegisterListener(h, nullptr, 0x100495e0)`。種類 0x9E3779B9 のとき `*(IInterfaceMap**)msg->data` に一覧を書く(逆アセンブルで確認)。

### 問題 70. LE で SexLab の行為を始めると「Task is not on valid thread」と出て、行動グラフの処理(0x00CD7C2A)で落ちる

**症状**
- 別の PC の LE(SexLab P+ の LE 版、SLAL の Leito のパック)で、行為を始めて装備を外した直後に `EXCEPTION code=C0000005 addr=00CD7C2A`(TESV.exe +0x8D7C2A)で落ちた(2026-10-16)。
- その少し前に、SexLabUtil.log に `Task is not on valid thread, this should never happen and can cause random CTD/freezes` が出ていた。
- 落ちた場所は、Havok の行動グラフの更新(Main::Update の中の 0x006923D7 から 0x00C8CD50 → 0x00CAFE8A → 0x00CD7C20)。第 2 引数のノードのポインタが壊れていて、`mov eax,[esi+3Ch]` で読みに行って落ちる。

**原因**
- Skyshim LE は、プラグインのタスク(`TaskInterface::AddTask`)と、SKSE で BSTaskPool に積む処理(髪の色、表情、`NetImmerse.SetNodeScale` などの世界の座標の更新)を、UI の処理(`UIManager::ProcessEventQueue`、WinMain のループの 0x0069DB13 から)のあとで実行していた。
- SKSE 1.7.3 は、これを BSTaskPool の処理(0x006A0B30)の呼び出しに割り込んで実行する(`Hooks_Threads.cpp`。Main::Update + 0x578 と 0x006910F0 + 0x16)。ここはゲームのスレッドの印(TLS +0x348)が立っている間で、SexLab が調べる関数(0x006F3590、SE の ID 38079)は false を返す。UI の処理の場所は Main::Update の外なので、印が立っていない。
- SexLab は、このタスクの中で役者の位置や行動グラフを触る。ゲームが行動グラフを扱う場所の外で触ったため、グラフの状態が崩れて落ちたと考えられる(断定はできていない。修正後にゲームで確かめる)。

**修正**
- `le\mainthread.cpp`: BSTaskPool の処理の呼び出し(0x0069D148 と 0x00691106 の `call 0x006A0B30`)に割り込み、ゲームのタスクの列(`PostGame`)をそこで実行する(`GAME_TASK_HOOK`、`GAME_TASK_HOOK2`)。UI の処理(`Post`)は今までの場所のまま。
- `le\plugins\plugin_host.cpp` の `Task_Add` と、`le\papyrus\skse_api.cpp` の BSTaskPool 相当の 4 か所を `PostGame` に変えた。

**教訓**
- 「メインスレッドで動かす」だけでは足りない。SKSE がタスクを動かす場所(フレームの中のどの時点か)まで合わせる。

**参照元**
- SKSE 1.7.3 `Hooks_Threads.cpp`(`Hooks_Threads_Commit`)、`Hooks_UI.cpp`。
- SexLabpp `src\Thread\ThreadCtor.cpp`(`InitializeCenter` のタスク)、`src\Registry\Util\RayCast\Offsets.h`(`NotOnGameThread`)。

### 問題 71. ニューゲームやメニューの操作の後に、Bethesda.net の利用規約の処理(+0xECB316)で落ちる(SE 1.5.97。ゲーム本体の不具合)

**症状**
- MO2「SE Dev」(ゲームは `D:\work\skyrim_dev\skyrimSECK`)で起動し、ニューゲームを始めると、しばらくして `EXCEPTION_ACCESS_VIOLATION` で落ちる。2026-12-28 の 2:11〜3:49 に 12 件。
- 起動の直後に、Bethesda.net の「アカウント登録」の画面が出ている。
- 落ちた場所は `SkyrimSE.exe+0xECB316`(10 件)、`+0xECB6D4`(1 件)、`+0xF473F8`(1 件)。どれも、経路に `+0x52C5DA` か `+0x52C473`(同じ関数)があり、その先は `+0x5329E3` ← `+0x533727` ← `+0x524685` ← `+0xEBF46A` ← `+0x5B3620`(メインループ)で同じ。
- 落ちる時点が毎回違うので、ニューゲーム、Esc のメニュー、セーブの中身などが原因に見える。

**調べ方**
- 12 件の記録を並べ、経路の関数を `tools\addrlib_lookup.ps1` で ID にし、逆アセンブルして、参照している文字列を調べた。
- 使っていた `skyshim.dll` は 3 種類(別のクローンのビルド 9 件、2026-10-15 のビルド 2 件、PR #2 のビルド 1 件)。PR #2 の変更を含まない 10 月のビルドでも、同じ場所で落ちている。

**原因**

逆アセンブルで確かめたこと:

| 関数(1.5.97) | 働き |
|---|---|
| ID 33022(0x52C2F0) | 引数が 0 なら、利用規約を通信で取り寄せる。0 以外なら、届いた規約を、画面の配列 `EULAPagesA` に 1 ページずつ足す |
| ID 33063(0x5303C0)の +0x261E | 規約の通信が成功していたら、33022 を引数 1 で呼ぶ。**画面がまだ開いているかは調べない** |
| ID 80248(0xECB300) | Scaleform の配列に要素を足す。配列の実体が無い(null)まま呼ばれると、+0x16 で落ちる |
| ID 90963(0x113F9A0) | 規約の取り寄せ。Bethesda.net が無効なら、通信せずに戻る |

- 33022 は、画面から `EULAPagesA` を取り出せたかを確かめずに使う。取り出せなければ配列の実体が null のままなので、`+0xECB316` で落ちる。画面の値が壊れていれば、取り出すところ(`+0xECB6D4`、`+0xF473F8`)で落ちる。

ここから考えられる流れ(推定。落ちる瞬間をデバッガーで見たわけではない):

1. 起動すると登録の画面が開き、裏で規約の取り寄せが始まる。
2. 届く前に画面を閉じて(Skip)、ニューゲームへ進む。
3. 後から規約が届き、もう無い画面の配列に書き込もうとして落ちる。落ちる時点は、通信にかかる時間で決まる。

**対処**(Skyshim のコードは変えていない)
- MO2 のプロファイルの `skyrimcustom.ini` に、次の 2 行を足す。Bethesda.net を使わなくなり、規約を取り寄せない。

      [Bethesda.net]
      bEnablePlatform=0

- この設定の既定値は 1。ID 90941(0x113E1F0)が起動のときに 1 回だけ読み、90963 がその値を見る。`SkyrimPrefs.ini` ではなく、`Skyrim.ini` の側の設定。
- 使えなくなるのは、ゲームの中の Bethesda.net の機能(MOD の一覧、アカウント)。MO2 で入れた MOD には影響しない見込み。
- 入れたのは、SE Dev の `Kagura-P1-Perf-Kagura` だけ。ほかのプロファイルでは、同じように落ちるおそれがある。

**確認**(2026-12-28)
- 設定を足し、PR #2 の DLL で MO2 から起動した。ニューゲームとオートセーブ(`.ess` と `.skse`)まで進み、落ちなかった。ユーザーも、落ちなくなったことを確認した。

**分かっていないこと**
- MO2「Skyrim Special Edition」(`E:\work\work_skyrim\skyrimSECK`)では落ちないとされる理由。2 つのプロファイルの ini に、Bethesda.net の設定の差は無かった。
- SKSE で起動したときも落ちるか。ゲーム本体の処理なので落ちうるが、試していない。

**残っている案**
- Skyshim で直すなら、33022 が `EULAPagesA` を取り出した後に、配列かどうかを確かめ、違えば何もせずに戻す。設定を変えなくても防げる。作るときは、PR #2 とは別のブランチにする。

**教訓**
- 落ちた記録は、1 件ずつではなく並べて比べる。経路が同じなら、直前の操作が違っていても、原因は 1 つのことが多い。
- スタックに見えるクラス名だけで決めない。今回は `ModManager::AsyncModRequest` が見えたので、「Esc → MOD を開くと落ちる」「古いセーブを読むと落ちる」と考えられていたが、関数が参照する文字列は規約の処理だった。`ModManager` は、Bethesda.net の通信の結果を受け取る部品の名前。
- 通信の結果を待つ処理が関わると、落ちる時点が操作と合わない。

**参照元**
- 記録: `<ドキュメント>\My Games\Skyrim Special Edition\Skyshim\crash-2026-12-28-*.log`(12 件)。
- 道具: `tools\addrlib_lookup.ps1`、`dumpbin /disasm:nobytes /range`。