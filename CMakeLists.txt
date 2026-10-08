cmake_minimum_required(VERSION 3.24)
project(skyshim LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Runtime flavour. CommonLib (MIT snapshot) selects the Address Library format at compile time:
#   OFF -> Skyrim SE 1.5.97 (version-*.bin)      ON -> AE-style (versionlib-*.bin)
option(SKYRIM_SUPPORT_AE "Build for AE-style runtimes (1.6+/1.7.x)" OFF)
set(REX_OPTION_INI OFF CACHE BOOL "" FORCE)

# Skyrim LE(1.9.32、32 ビットの TESV.exe)用の実行環境。CommonLib は 64 ビットの SE/AE 専用なので、LE は le/ 以下の独自のコードだけで作る。
# vcvars32.bat(または vcvarsamd64_x86.bat)の環境で、-DSKYSHIM_LE=ON を付けて設定する(プリセット le-1-9-32)。
option(SKYSHIM_LE "Build the 32-bit Skyrim LE (1.9.32) runtime only" OFF)
if(SKYSHIM_LE)
	add_subdirectory(le)
	return()
endif()

# CommonLib 本体は、Xbyak なしでビルドする(SE 用と AE 用で、同じ設定のまま使う)。取り込んだ SSE Engine Fixes(src/enginefixes)だけが
# Xbyak を使い、Xbyak のコードを中継メモリ(Trampoline)に置く関数の本体は、そちらの側で持つ(enginefixes.cpp)。
set(SKSE_SUPPORT_XBYAK OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/CommonLibSSE-NG-MIT CommonLibSSE EXCLUDE_FROM_ALL)

# Engine-independent smoke test (runs without Skyrim).
add_executable(registry_test tests/smoke/registry_test.cpp)
# mod_event.h のコメントは日本語なので、UTF-8 として読ませる(無いと、行末のバイトで次の行が消えてコンパイルできない)。
target_compile_options(registry_test PRIVATE /utf-8)

# Early bootstrap (no CommonLib dependency).
add_executable(skyshim_loader src/bootstrap/loader_main.cpp)

# Runtime DLL: bootstrap hook + engine access (CommonLib).
add_library(skyshim SHARED src/runtime.cpp src/engine.cpp src/papyrus/register.cpp src/translation.cpp src/events/events.cpp src/mainthread.cpp src/scaleform/inject.cpp src/scaleform/extend_data.cpp src/papyrus/ui_api.cpp src/papyrus/equip_api.cpp src/papyrus/skse_api.cpp src/selftest_papyrus.cpp src/item_id.cpp src/plugins/plugin_host.cpp src/plugins/plugin_win.cpp src/plugins/serialization.cpp src/crash/crash_log.cpp src/bugfixes/bugfixes.cpp src/animqueuefix/animqueuefix.cpp)
target_link_libraries(skyshim PRIVATE CommonLibSSE::CommonLibSSE)
target_compile_options(skyshim PRIVATE /utf-8 /permissive- /Zc:preprocessor /Zi)
# skyshim.pdb を作る(最適化はそのまま)。DLL の隣に置くと、クラッシュの記録の skyshim.dll の行に、関数名と行番号が付く。
target_link_options(skyshim PRIVATE /DEBUG /OPT:REF /OPT:ICF)
target_compile_definitions(skyshim PRIVATE $<$<BOOL:${SKYRIM_SUPPORT_AE}>:SKYRIM_SUPPORT_AE=1>)

# SSE Engine Fixes 7.0.20(aers、MIT)を取り込んだもの(src/enginefixes。出所は docs/PROVENANCE.md)。
# SE 用のビルドは 1.5.97、AE 用のビルドは 1.7.104 が対象(AE 側の ID とオフセットは、1.7.104 の実行ファイルで確かめて直してある。docs/BUILD.md の 10.13)。
find_package(xbyak CONFIG REQUIRED)
find_package(safetyhook CONFIG REQUIRED)
find_package(TBB CONFIG REQUIRED)
add_library(skyshim_enginefixes STATIC
	src/enginefixes/enginefixes.cpp src/enginefixes/settings.cpp src/enginefixes/clean_cosaves.cpp
	src/enginefixes/fixes/fixes.cpp
	src/enginefixes/memory/allocator.cpp src/enginefixes/memory/memory.cpp
	src/enginefixes/patches/patches.cpp src/enginefixes/patches/save_added_sound_categories.cpp
	src/enginefixes/patches/tree_lod_reference_caching.cpp src/enginefixes/patches/waterflow_animation.cpp
	src/enginefixes/warnings/warnings.cpp)
target_include_directories(skyshim_enginefixes PRIVATE src/enginefixes src)
target_precompile_headers(skyshim_enginefixes PRIVATE src/enginefixes/PCH.h)
target_compile_options(skyshim_enginefixes PRIVATE /utf-8 /permissive- /Zc:preprocessor /Zi)
target_compile_definitions(skyshim_enginefixes PRIVATE _UNICODE SKSE_SUPPORT_XBYAK=1 $<$<BOOL:${SKYRIM_SUPPORT_AE}>:SKYRIM_SUPPORT_AE=1>)
target_link_libraries(skyshim_enginefixes PRIVATE CommonLibSSE::CommonLibSSE xbyak::xbyak safetyhook::safetyhook TBB::tbb TBB::tbbmalloc)
target_link_libraries(skyshim PRIVATE skyshim_enginefixes)
target_compile_definitions(skyshim PRIVATE SKYSHIM_ENGINE_FIXES=1)

# プラグインの読み込みとプリロードを確かめるための、最小の SKSE プラグイン。ゲームには入れない。
# 環境変数 SKYSHIM_PLUGIN_DIR に <ビルドのフォルダ>\test_plugins を指定して起動すると、読み込まれる(docs/BUILD.md の 10.7)。
add_library(skyshim_test_plugin SHARED tests/se_plugin/test_plugin.cpp)
target_compile_options(skyshim_test_plugin PRIVATE /utf-8)
target_compile_definitions(skyshim_test_plugin PRIVATE _CRT_SECURE_NO_WARNINGS)
set_target_properties(skyshim_test_plugin PROPERTIES
	RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/test_plugins
	LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/test_plugins)
# プリロードの目印(中身は空)。
add_custom_command(TARGET skyshim_test_plugin POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/test_plugins/skyshim_test_plugin_preload.txt)
