# Bug Fixes v1(取り込んだソース)

- 作者: meh321(Nexus Mods の Skyrim LE 用 mod 76747「Bug Fixes」)。
- 出所: `E:\work\work_skyrim\file_se\CDT対応\LE\Bug Fixes v1 - Source-76747-1`。`src\` の 7 個のヘッダー(`plugin.h`、`perk_apply.h`、`vertical_sens.h`、`lip_sync.h`、`slowtime_camera.h`、`lod.h`、`havok.h`)は元のファイルのまま。
- `src\plugin_header.h` は Skyshim が書いたもの(元のソースに含まれていなかったため。割り込みのマクロと書き換えの関数だけ)。
- 元の `main.cpp` と `BugFixPlugin.vcxproj` は取り込んでいない。`main.cpp` の代わりが `bugfixes.cpp`。
- ソースにライセンスの表示は無い。ユーザーの指示(2026-10-06)で取り込んだ。配布する前に、作者の許可を確認すること。
- 元との違いと確認の結果は `docs\BUILD.md` の 10.15。
