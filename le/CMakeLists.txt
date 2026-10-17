# Skyrim LE(1.9.32.0.8、32 ビット)用の Skyshim。
# 依存ライブラリは無い(Address Library も CommonLib も LE には無く、アドレスは固定なので、必要な宣言は le/game/ に自分で持つ)。
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
	message(FATAL_ERROR "Skyrim LE 用は 32 ビットでビルドする。vcvars32.bat(または vcvarsamd64_x86.bat)を呼んでから設定する(今は ${CMAKE_SIZEOF_VOID_P} バイトのポインタ)")
endif()

# ソースは UTF-8(コメントが日本語)。/utf-8 が無いと、コンパイラがコードページ 932 として読み、
# 行末のバイトが行継続(\)と解釈されて次の行(#include など)が消える。
add_compile_options(/utf-8 /permissive- /Zc:preprocessor)

# ローダー: TESV.exe を一時停止で起動し、skyshim_le.dll を読み込ませてから再開する。
add_executable(skyshim_loader_le loader_main.cpp)

# 実行環境の DLL。
add_library(skyshim_le SHARED
	runtime.cpp engine.cpp hook.cpp mainthread.cpp translation.cpp item_id.cpp
	preload.cpp loadgamefix.cpp animfix.cpp crashfixes/crashfixes.cpp bugfixes/bugfixes.cpp
	game/vm.cpp
	papyrus/register.cpp papyrus/ui_api.cpp papyrus/equip_api.cpp papyrus/skse_api.cpp
	events/events.cpp
	plugins/plugin_host.cpp plugins/serialization.cpp
	scaleform/inject.cpp scaleform/extend_data.cpp)
target_include_directories(skyshim_le PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# 割り当ての関数の切り替え(le/crashfixes/heap_backend.cpp、Hyperion Suite と同じ働き)が使う TBB と mimalloc(32 ビット、静的)。
# vcpkg で build-le\deps に入れておく(docs\BUILD.md の 10.16)。
set(SKYSHIM_LE_DEPS "${CMAKE_BINARY_DIR}/deps/x86-windows-static-md" CACHE PATH "32-bit TBB and mimalloc (vcpkg x86-windows-static-md)")
if(NOT EXISTS "${SKYSHIM_LE_DEPS}/include/mimalloc.h" OR NOT EXISTS "${SKYSHIM_LE_DEPS}/include/tbb/scalable_allocator.h")
	message(FATAL_ERROR "TBB と mimalloc の 32 ビット版が ${SKYSHIM_LE_DEPS} に無い。docs/BUILD.md の 10.16 の手順で vcpkg から入れる")
endif()
target_sources(skyshim_le PRIVATE crashfixes/heap_backend.cpp)
target_include_directories(skyshim_le PRIVATE "${SKYSHIM_LE_DEPS}/include")
target_link_libraries(skyshim_le PRIVATE "${SKYSHIM_LE_DEPS}/lib/mimalloc.lib" "${SKYSHIM_LE_DEPS}/lib/tbbmalloc.lib")
# mimalloc の静的ライブラリは、Windows の版の情報などの関数を使う。
target_link_libraries(skyshim_le PRIVATE advapi32 bcrypt psapi)
# クラッシュの記録の skyshim_le.dll+0x... を関数名に直すための対応表(build-le\skyshim_le.map)。コードの配置は変わらない。
target_link_options(skyshim_le PRIVATE /MAP)
target_compile_definitions(skyshim_le PRIVATE SKYSHIM_LE=1 _CRT_SECURE_NO_WARNINGS)
# 成果物は build-le 直下に置く(SE 版の build-se / build-ae と同じ。ローダーは同じフォルダの skyshim_le.dll を読む)。
set_target_properties(skyshim_le skyshim_loader_le PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
	LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# プラグインの読み込みを確かめるための、最小の SKSE プラグイン。ゲームには入れない。
# 環境変数 SKYSHIM_PLUGIN_DIR に build-le\test_plugins を指定して起動すると、読み込まれる(docs/BUILD.md の 10 章)。
add_library(skyshim_le_test_plugin SHARED ../tests/le_plugin/test_plugin.cpp)
target_compile_definitions(skyshim_le_test_plugin PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(skyshim_le_test_plugin PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/test_plugins
	LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/test_plugins)
