# Community Shaders のビルドと導入(Skyrim SE、MO2、Skyshim)

Community Shaders(以下 CS)をソースからビルドし、Mod Organizer 2(MO2)に MOD として入れ、Skyshim で動かすまでの手順です。
この手順で、Skyrim SE 1.5.97 + Skyshim の環境で CS が動くことを確かめています(2026-10-13)。

- CS のソース: https://github.com/community-shaders/skyrim-community-shaders
- 確かめたソースのコミット: `27fb8c502`(2026-10-05)
- 作業時間の目安: 初回のビルドは 1 時間前後(vcpkg のライブラリのビルドを含む)。ディスクは、ソースとビルドで 5 GB ほど使います。

---

## 1. 用意するもの

| もの | 内容 |
|---|---|
| Windows 10/11(64 ビット) | |
| Visual Studio 2026(Community で可) | インストーラーで「**C++ によるデスクトップ開発**」を選ぶ。個別のコンポーネントの「**Windows 用 C++ CMake ツール**」も入れる。 |
| Git | https://git-scm.com/downloads |
| vcpkg | 手順 2 で入れる。 |
| CMake 4.2 以上 | Visual Studio 2026 に付属のものを使う(手順 3)。別に入れた古い CMake(3.x)では設定の段階で止まる。 |

ゲームの側で要るもの:

- Skyrim SE と MO2
- **Address Library for SKSE Plugins**(MO2 の MOD として有効にしておく)
- Skyshim(または SKSE64)

---

## 2. vcpkg を入れる

CS は、必要なライブラリを vcpkg で取ってきてビルドします。
**CS の `vcpkg.json` の `builtin-baseline`(版の基準のコミット)を含む vcpkg が必要です。** 古い vcpkg では、基準のコミットが見つからずに失敗します。ほかの用途で入れた古い vcpkg は使わず、CS 用に新しく入れるのが確実です。

PowerShell で、好きな場所(ここでは `E:\work\work_skyrim\src\vcpkg`)に入れます。

```powershell
cd E:\work\work_skyrim\src
git clone https://github.com/microsoft/vcpkg.git
cd vcpkg
.\bootstrap-vcpkg.bat
```

確認したときの vcpkg は `e456309491`(2026-10-10)です。CS の基準のコミットは `vcpkg.json` の `builtin-baseline` に書かれています(確認時は `dddca6fa87f177e0678e2545c4b4636a44aa05bd`)。これより新しい vcpkg なら使えます。

---

## 3. CS のソースを取ってくる

サブモジュール(`extern` の中の CommonLib など)も一緒に取るので、`--recursive` を必ず付けます。

```powershell
cd E:\work\work_skyrim\src
git clone https://github.com/community-shaders/skyrim-community-shaders.git --recursive
```

`--recursive` を付け忘れたときは、ソースのフォルダで次を実行します。

```powershell
git submodule update --init --recursive
```

---

## 4. ビルドする

### 4.1 コマンドの環境を整える

スタートメニューから「**Developer PowerShell for VS 2026**」を開きます(Visual Studio のコンパイラーが使える状態になります)。
そこで、使う vcpkg と CMake を指定します。**この 2 行は、PowerShell を開くたびに必要です。**

```powershell
$env:VCPKG_ROOT = "E:\work\work_skyrim\src\vcpkg"
$env:PATH = "D:\vs2026\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;" + $env:PATH
```

- 1 行目: 手順 2 で入れた vcpkg のフォルダ。
- 2 行目: Visual Studio 2026 に付属の CMake のフォルダ(`D:\vs2026` は Visual Studio をインストールした場所。既定では `C:\Program Files\Microsoft Visual Studio\18\Community`)。PATH の先頭に足して、古い CMake より先に見つかるようにします。

CMake の版を確かめます。**4.2 以上**と出れば大丈夫です。

```powershell
cmake --version
```

### 4.2 設定(初回だけ)

```powershell
cd E:\work\work_skyrim\src\skyrim-community-shaders
cmake --preset ALL
```

初回は、vcpkg がライブラリをダウンロードしてビルドするので、時間がかかります。最後に `Build files have been written to: .../build/ALL` と出れば成功です。

### 4.3 ビルド

```powershell
cmake --build --preset Dev
```

`Dev` は、ゲームのフォルダや MOD にそのままコピーできる形(AIO = All In One)を作る設定です。
成功すると、次のフォルダができます。

```
skyrim-community-shaders\build\ALL\aio\
    Interface\
    ParticleLights\
    Renderdoc\
    SKSE\Plugins\CommunityShaders.dll など
    Shaders\
    TerrainHelper.esp
    meshes\
    textures\
```

ソースのフォルダにある `BuildDev.bat` をダブルクリックしても、同じこと(設定がまだなら設定、そのあとビルド)をします。ただし、手順 4.1 の環境(VCPKG_ROOT と CMake)が整った PowerShell から実行してください。

### 4.4 うまくいかないとき

| 症状 | 原因と対処 |
|---|---|
| `CMake 4.2 or higher is required` などと出る | 古い CMake が使われている。手順 4.1 の 2 行目を実行して、`cmake --version` を確かめる。 |
| vcpkg が `builtin-baseline` のコミットを見つけられない | vcpkg が古い。手順 2 のとおり新しく入れ直すか、`git pull` で更新する。 |
| `VCPKG_ROOT` が無い、`vcpkg.cmake` が見つからない | 手順 4.1 の 1 行目を、このウィンドウで実行していない。 |
| コンパイラー(`cl`)が見つからない | 普通の PowerShell で実行している。「Developer PowerShell for VS 2026」から実行する。 |
| ビルドの途中で `C1060`(ヒープ不足)で止まる | メモリが足りない。ほかのアプリを閉じるか、`cmake --build --preset Dev -- /m:2` のように同時に動かす数を減らす。 |
| 設定を変えたあと、おかしなエラーが出る | `build\ALL` フォルダを消して、手順 4.2 からやり直す。 |

---

## 5. MO2 に入れる

### 5.1 CS の MOD を作る

1. MO2 の MOD のフォルダ(例: `E:\work\work_skyrim\mod_se\mods`)に、新しいフォルダ `Community Shaders (self-build)` を作る。
2. `build\ALL\aio` の**中身をすべて**、そのフォルダにコピーする(`aio` フォルダごとではなく、中身を入れる)。
3. MO2 で F5 を押して一覧を更新し、`Community Shaders (self-build)` にチェックを入れて有効にする。
4. MO2 の右側の「プラグイン」タブで、**`TerrainHelper.esp` にチェックを入れる**。

ソースを更新して作り直したときは、手順 4.3 のあと、2 の「中身をコピー」だけをやり直します(同じ名前のファイルは上書き)。

### 5.2 Skyshim で使う場合: 中身の無い EngineFixes.dll を入れる

CS は起動時に、`Data\SKSE\Plugins\EngineFixes.dll` を読み込めるかを確かめます。無いと、次のメッセージを出して、**全部の機能を止めます**。

```
Community Shaders
Required DLL Data/SKSE/Plugins/EngineFixes.dll was missing, will disable all hooks and features
```

Skyshim は SSE Engine Fixes を中に持っているので、Skyshim で遊ぶときは本物の Engine Fixes の MOD を無効にします。そのかわりに、Skyshim が用意している**中身の無い EngineFixes.dll**(読み込まれるだけで何もしない DLL)を入れて、この確認を通します。

1. Skyshim のビルドの出力 `build-se\EngineFixes.dll` を用意する(Skyshim の配布物では `Data\SKSE\Plugins\EngineFixes.dll`)。
2. MO2 の MOD のフォルダに `skyshim_EngineFixes\SKSE\Plugins\` を作り、そこに `EngineFixes.dll` を置く。
3. MO2 で F5 → `skyshim_EngineFixes` を有効にする。**本物の Engine Fixes の MOD は無効にする**(同じ名前のファイルなので、両方を有効にすると片方しか使われません)。

Skyshim は、自分の中の Engine Fixes が動いているとき、この EngineFixes.dll を SKSE プラグインとしては読み込みません。Engine Fixes が二重にかかることはありません。

**SKSE64(skse64_loader)で遊ぶときは逆にします。** `skyshim_EngineFixes` を無効にして、本物の Engine Fixes の MOD を有効にしてください。

### 5.3 SKSE64 で使う場合

5.2 は要りません。本物の SSE Engine Fixes と Address Library を有効にし、5.1 の CS の MOD を有効にするだけです。

---

## 6. 動作の確認

1. MO2 から Skyshim(または SKSE64)で起動する。
2. 起動中に 5.2 のメッセージが出ないこと。
3. ゲームの中で **End キー**を押すと CS の設定の画面が開くこと。
4. うまくいかないときは、CS のログを見る:
   `ドキュメント\My Games\Skyrim Special Edition\SKSE\CommunityShaders.log`

---

## 7. まとめ(手順の早見表)

```powershell
# 初回だけ
cd E:\work\work_skyrim\src
git clone https://github.com/microsoft/vcpkg.git
.\vcpkg\bootstrap-vcpkg.bat
git clone https://github.com/community-shaders/skyrim-community-shaders.git --recursive

# ビルドのたびに(Developer PowerShell for VS 2026 で)
$env:VCPKG_ROOT = "E:\work\work_skyrim\src\vcpkg"
$env:PATH = "D:\vs2026\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;" + $env:PATH
cd E:\work\work_skyrim\src\skyrim-community-shaders
cmake --preset ALL          # 初回だけ
cmake --build --preset Dev  # build\ALL\aio ができる

# 導入
#   build\ALL\aio の中身 → MO2 の MOD「Community Shaders (self-build)」へコピー → 有効化 → TerrainHelper.esp を有効化
#   Skyshim なら、中身の無い EngineFixes.dll の MOD「skyshim_EngineFixes」も有効化(本物の Engine Fixes は無効)
```
