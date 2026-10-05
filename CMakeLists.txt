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

add_subdirectory(third_party/CommonLibSSE-NG-MIT CommonLibSSE EXCLUDE_FROM_ALL)

# Engine-independent smoke test (runs without Skyrim).
add_executable(registry_test tests/smoke/registry_test.cpp)

# Early bootstrap (no CommonLib dependency).
add_executable(skyshim_loader src/bootstrap/loader_main.cpp)

# Runtime DLL: bootstrap hook + engine access (CommonLib).
add_library(skyshim SHARED src/runtime.cpp src/engine.cpp src/papyrus/register.cpp src/translation.cpp src/events/events.cpp src/mainthread.cpp src/scaleform/inject.cpp src/scaleform/extend_data.cpp src/papyrus/ui_api.cpp src/papyrus/equip_api.cpp src/item_id.cpp src/plugins/plugin_host.cpp src/plugins/plugin_win.cpp src/plugins/serialization.cpp src/crash/crash_log.cpp)
target_link_libraries(skyshim PRIVATE CommonLibSSE::CommonLibSSE)
target_compile_options(skyshim PRIVATE /utf-8 /permissive- /Zc:preprocessor)
target_compile_definitions(skyshim PRIVATE $<$<BOOL:${SKYRIM_SUPPORT_AE}>:SKYRIM_SUPPORT_AE=1>)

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
