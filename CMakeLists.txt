cmake_minimum_required(VERSION 3.24)
project(skyshim LANGUAGES CXX)
if(NOT SKYSHIM_LE)
	enable_language(RC)  # src/skyshim.rc(OSD のフォント)
endif()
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
add_library(skyshim SHARED src/runtime.cpp src/engine.cpp src/papyrus/register.cpp src/translation.cpp src/events/events.cpp src/mainthread.cpp src/scaleform/inject.cpp src/scaleform/extend_data.cpp src/papyrus/ui_api.cpp src/papyrus/equip_api.cpp src/papyrus/skse_api.cpp src/papyrus/form_api.cpp src/scaleform/custom_menu.cpp src/selftest_papyrus.cpp src/item_id.cpp src/plugins/plugin_host.cpp src/plugins/plugin_win.cpp src/plugins/serialization.cpp src/crash/crash_log.cpp src/bugfixes/bugfixes.cpp src/animqueuefix/animqueuefix.cpp src/diag/memory_dump.cpp src/diag/playtest.cpp)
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

# Papyrus VM 向けの自作調整(src/papyrusvm。PapyrusTweaks のソースは使わない。GPL 版はブランチ integrate/papyrustweaks-gpl のみ)。
find_path(SIMPLEINI_INCLUDE_DIRS "SimpleIni.h" REQUIRED)
add_library(skyshim_papyrusvm STATIC
	src/papyrusvm/papyrusvm.cpp src/papyrusvm/patch_report.cpp src/papyrusvm/patch_util.cpp src/papyrusvm/settings.cpp
	src/papyrusvm/max_ops_codegen.cpp src/papyrusvm/stack_dump_codegen.cpp src/papyrusvm/patch_memory_win.cpp
	src/papyrusvm/install_post_commit.cpp src/papyrusvm/max_ops.cpp src/papyrusvm/unrecoverable_state.cpp src/papyrusvm/patch_halt.cpp
	src/papyrusvm/recursion.cpp src/papyrusvm/toggle_script.cpp src/papyrusvm/stack_dump_timeout.cpp)
target_include_directories(skyshim_papyrusvm PRIVATE src ${SIMPLEINI_INCLUDE_DIRS})
target_compile_options(skyshim_papyrusvm PRIVATE /utf-8 /permissive- /Zc:preprocessor /Zi)
target_compile_definitions(skyshim_papyrusvm PRIVATE _UNICODE UNICODE SKSE_SUPPORT_XBYAK=1 $<$<BOOL:${SKYRIM_SUPPORT_AE}>:SKYRIM_SUPPORT_AE=1>)
target_link_libraries(skyshim_papyrusvm PRIVATE CommonLibSSE::CommonLibSSE xbyak::xbyak)
target_link_libraries(skyshim PRIVATE skyshim_papyrusvm)
target_compile_definitions(skyshim PRIVATE SKYSHIM_PAPYRUS_VM=1)

add_executable(papyrusvm_codegen_test tests/papyrusvm_codegen_test.cpp src/papyrusvm/max_ops_codegen.cpp src/papyrusvm/stack_dump_codegen.cpp)
target_include_directories(papyrusvm_codegen_test PRIVATE src)
target_compile_options(papyrusvm_codegen_test PRIVATE /utf-8)

add_executable(papyrusvm_post_commit_test tests/papyrusvm_post_commit_test.cpp src/papyrusvm/patch_report.cpp src/papyrusvm/install_post_commit.cpp)
target_include_directories(papyrusvm_post_commit_test PRIVATE src)
target_compile_options(papyrusvm_post_commit_test PRIVATE /utf-8)

add_executable(papyrusvm_patch_memory_test tests/papyrusvm_patch_memory_test.cpp src/papyrusvm/patch_memory_win.cpp)
target_include_directories(papyrusvm_patch_memory_test PRIVATE src)
target_compile_options(papyrusvm_patch_memory_test PRIVATE /utf-8)

add_executable(papyrusvm_patch_memory_fault_test tests/papyrusvm_patch_memory_fault_test.cpp src/papyrusvm/patch_memory_win.cpp)
target_include_directories(papyrusvm_patch_memory_fault_test PRIVATE src)
target_compile_options(papyrusvm_patch_memory_fault_test PRIVATE /utf-8)

add_executable(papyrusvm_halt_path_test tests/papyrusvm_halt_path_test.cpp src/papyrusvm/patch_halt.cpp src/papyrusvm/unrecoverable_state.cpp)
target_include_directories(papyrusvm_halt_path_test PRIVATE src)
target_compile_options(papyrusvm_halt_path_test PRIVATE /utf-8)

# 割り込みの共通の土台(src/hooks。ゲームにも CommonLib にも依存しない)と、描画の計測(src/renderperf。docs/RENDER_PERF_SPEC.md)。
add_library(skyshim_hooks STATIC src/hooks/patchset.cpp)
target_compile_options(skyshim_hooks PRIVATE /utf-8 /permissive- /W4)
add_library(skyshim_renderperf STATIC src/renderperf/renderperf.cpp src/renderperf/gpu_timer.cpp)
target_include_directories(skyshim_renderperf PRIVATE src)
target_compile_options(skyshim_renderperf PRIVATE /utf-8 /permissive- /Zc:preprocessor /Zi)
target_compile_definitions(skyshim_renderperf PRIVATE $<$<BOOL:${SKYRIM_SUPPORT_AE}>:SKYRIM_SUPPORT_AE=1>)
target_link_libraries(skyshim_renderperf PRIVATE CommonLibSSE::CommonLibSSE skyshim_hooks)
target_link_libraries(skyshim PRIVATE skyshim_renderperf)

# SSE Display Tweaks の内蔵版(SlavicPotato、MIT。src/displaytweaks。原本は third_party/SSEDisplayTweaks-MIT)。
find_package(directxtk CONFIG REQUIRED)
add_library(skyshim_displaytweaks STATIC src/displaytweaks/displaytweaks.cpp src/displaytweaks/settings.cpp src/displaytweaks/frame_limiter.cpp
	src/displaytweaks/window_hook.cpp src/displaytweaks/stubs.cpp src/displaytweaks/tweaks.cpp src/displaytweaks/osd.cpp)
target_include_directories(skyshim_displaytweaks PRIVATE src)
target_compile_options(skyshim_displaytweaks PRIVATE /utf-8 /permissive- /Zc:preprocessor /Zi)
target_compile_definitions(skyshim_displaytweaks PRIVATE $<$<BOOL:${SKYRIM_SUPPORT_AE}>:SKYRIM_SUPPORT_AE=1>)
target_link_libraries(skyshim_displaytweaks PRIVATE CommonLibSSE::CommonLibSSE skyshim_hooks xbyak::xbyak Microsoft::DirectXTK)
target_link_libraries(skyshim PRIVATE skyshim_displaytweaks)
target_sources(skyshim PRIVATE src/skyshim.rc)

add_executable(osd_test tests/osd_test.cpp src/displaytweaks/osd.cpp)
target_include_directories(osd_test PRIVATE src)
target_compile_options(osd_test PRIVATE /utf-8 /permissive-)
target_link_libraries(osd_test PRIVATE Microsoft::DirectXTK d3d11 dxgi d3dcompiler)

# SKSE Menu Framework の SDK(Thiago099、MIT)で作るプラグインの設定画面(src/menuframework。docs/BUILD.md の 10.29)。
#   skyshim_menuframework.dll: 画面を描く側。ImGui(amateras の 1.92.9)の関数も公開し、プラグインと同じ ImGui を使う。skyshim.dll と同じフォルダに置く。
#   menuframework_sdk: プラグインを作る人に渡すフォルダ(<ビルドのフォルダ>\menuframework_sdk)。
set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/third_party/imgui-amateras)
add_library(skyshim_menuframework SHARED src/menuframework/host.cpp
	${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_widgets.cpp ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_demo.cpp
	${IMGUI_DIR}/imgui_impl_dx11.cpp ${IMGUI_DIR}/imgui_impl_win32.cpp)
target_include_directories(skyshim_menuframework PRIVATE src sdk/menuframework/include ${IMGUI_DIR})
target_compile_options(skyshim_menuframework PRIVATE /utf-8 /permissive- /Zc:preprocessor /Zi)
target_compile_definitions(skyshim_menuframework PRIVATE IMGUI_API=__declspec\(dllexport\) IMGUI_IMPL_API=)
target_link_options(skyshim_menuframework PRIVATE /DEBUG /OPT:REF /OPT:ICF)
target_link_libraries(skyshim_menuframework PRIVATE d3d11 d3dcompiler dxgi)
target_sources(skyshim PRIVATE src/menuframework/menuframework.cpp src/menuframework/menu_settings.cpp)
add_dependencies(skyshim skyshim_menuframework)

set(MENU_SDK_SRC ${CMAKE_SOURCE_DIR}/sdk/menuframework)
set(MENU_SDK_OUT ${CMAKE_BINARY_DIR}/menuframework_sdk)
file(GLOB_RECURSE MENU_SDK_FILES CONFIGURE_DEPENDS ${MENU_SDK_SRC}/*)
add_custom_command(OUTPUT ${MENU_SDK_OUT}/stamp.txt
	COMMAND ${CMAKE_COMMAND} -E copy_directory ${MENU_SDK_SRC} ${MENU_SDK_OUT}
	COMMAND ${CMAKE_COMMAND} -E make_directory ${MENU_SDK_OUT}/include/imgui ${MENU_SDK_OUT}/lib ${MENU_SDK_OUT}/licenses
	COMMAND ${CMAKE_COMMAND} -E copy ${IMGUI_DIR}/imgui.h ${IMGUI_DIR}/imconfig.h ${IMGUI_DIR}/imgui_internal.h
		${IMGUI_DIR}/imstb_rectpack.h ${IMGUI_DIR}/imstb_textedit.h ${IMGUI_DIR}/imstb_truetype.h ${MENU_SDK_OUT}/include/imgui
	COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_LINKER_FILE:skyshim_menuframework> ${MENU_SDK_OUT}/lib
	COMMAND ${CMAKE_COMMAND} -E copy ${IMGUI_DIR}/LICENSE.txt ${MENU_SDK_OUT}/licenses/DearImGui-LICENSE.txt
	COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/third_party/SKSE-Menu-Framework-SDK-MIT/LICENSE ${MENU_SDK_OUT}/licenses/SKSE-Menu-Framework-SDK-LICENSE.txt
	COMMAND ${CMAKE_COMMAND} -E touch ${MENU_SDK_OUT}/stamp.txt
	DEPENDS skyshim_menuframework ${MENU_SDK_FILES} ${IMGUI_DIR}/imgui.h ${IMGUI_DIR}/imconfig.h ${IMGUI_DIR}/imgui_internal.h
	VERBATIM)
add_custom_target(menuframework_sdk DEPENDS ${MENU_SDK_OUT}/stamp.txt)

# SDK の例のプラグイン。ゲームでの確認にも使う(SKYSHIM_PLUGIN_DIR に <ビルドのフォルダ>\menuframework_example を指定する)。
add_library(menuframework_example SHARED ${MENU_SDK_SRC}/example/plugin.cpp)
add_dependencies(menuframework_example menuframework_sdk)
target_include_directories(menuframework_example PRIVATE ${MENU_SDK_OUT}/include)
target_compile_options(menuframework_example PRIVATE /utf-8 /permissive- /W4)
target_link_libraries(menuframework_example PRIVATE skyshim_menuframework)
set_target_properties(menuframework_example PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/menuframework_example)

# 試験用: 版は同じで、設定の違う ImGui でビルドしたプラグイン(登録を断ることを確かめる)。
add_library(menuframework_incompatible SHARED ${MENU_SDK_SRC}/example/plugin.cpp)
add_dependencies(menuframework_incompatible menuframework_sdk)
target_include_directories(menuframework_incompatible PRIVATE ${MENU_SDK_OUT}/include)
target_compile_options(menuframework_incompatible PRIVATE /utf-8 /permissive-)
target_compile_definitions(menuframework_incompatible PRIVATE IMGUI_USE_WCHAR32)
target_link_libraries(menuframework_incompatible PRIVATE skyshim_menuframework)
set_target_properties(menuframework_incompatible PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/menuframework_incompatible)

add_executable(menuframework_test tests/menuframework_test.cpp src/menuframework/menu_settings.cpp src/displaytweaks/settings.cpp src/plugins/plugin_win.cpp)
add_dependencies(menuframework_test menuframework_sdk menuframework_example menuframework_incompatible)
target_include_directories(menuframework_test PRIVATE src ${MENU_SDK_OUT}/include)
target_compile_options(menuframework_test PRIVATE /utf-8 /permissive- /Zc:preprocessor)
target_link_libraries(menuframework_test PRIVATE skyshim_menuframework d3d11 dxgi d3dcompiler)

add_executable(displaytweaks_test tests/displaytweaks_test.cpp src/displaytweaks/settings.cpp src/displaytweaks/frame_limiter.cpp
	src/displaytweaks/window_hook.cpp src/displaytweaks/stubs.cpp)
target_link_libraries(displaytweaks_test PRIVATE xbyak::xbyak)
target_include_directories(displaytweaks_test PRIVATE src)
target_compile_options(displaytweaks_test PRIVATE /utf-8 /permissive-)

add_executable(playtest_sync_test tests/playtest_sync_test.cpp)
target_include_directories(playtest_sync_test PRIVATE src)
target_compile_options(playtest_sync_test PRIVATE /utf-8 /permissive- /W4)

add_executable(hooks_patchset_test tests/hooks_patchset_test.cpp)
target_include_directories(hooks_patchset_test PRIVATE src)
target_compile_options(hooks_patchset_test PRIVATE /utf-8)
target_link_libraries(hooks_patchset_test PRIVATE skyshim_hooks)

add_executable(renderperf_pass_scope_test tests/renderperf_pass_scope_test.cpp)
target_include_directories(renderperf_pass_scope_test PRIVATE src)
target_compile_options(renderperf_pass_scope_test PRIVATE /utf-8)

# 中身の無い EngineFixes.dll(src/enginefixes/stub)。Community Shaders などの「EngineFixes.dll があるか」の確認を通すためのもの。Data\SKSE\Plugins に置く。
add_library(enginefixes_stub SHARED src/enginefixes/stub/stub.cpp)
set_target_properties(enginefixes_stub PROPERTIES OUTPUT_NAME EngineFixes)
target_compile_options(enginefixes_stub PRIVATE /utf-8)

# powerofthree's Tweaks 1.16.0(powerofthree、MIT。コミット c53dc8a)を取り込んだもの(src/po3tweaks。出所は docs/PROVENANCE.md)。
# SE 用のビルド(1.5.97)だけ。AE 側の ID は 1.6 用で、1.7.104 では確かめていない(docs/BUILD.md の 10.20)。
# Xbyak のコードを中継メモリに置く関数の本体は、Engine Fixes の側(enginefixes.cpp)にあるものを使う。
if(NOT SKYRIM_SUPPORT_AE)
	find_package(boost_unordered CONFIG REQUIRED)
	find_path(SIMPLEINI_INCLUDE_DIRS "SimpleIni.h" REQUIRED)
	file(GLOB PO3TWEAKS_SOURCES CONFIGURE_DEPENDS src/po3tweaks/*.cpp src/po3tweaks/Experimental/*.cpp src/po3tweaks/Fixes/*.cpp src/po3tweaks/Tweaks/*.cpp)
	add_library(skyshim_po3tweaks STATIC ${PO3TWEAKS_SOURCES})
	target_include_directories(skyshim_po3tweaks PRIVATE src/po3tweaks src ${SIMPLEINI_INCLUDE_DIRS})
	target_precompile_headers(skyshim_po3tweaks PRIVATE src/po3tweaks/PCH.h)
	target_compile_options(skyshim_po3tweaks PRIVATE /utf-8 /permissive- /Zc:preprocessor /Zi /wd4200)
	target_compile_definitions(skyshim_po3tweaks PRIVATE _UNICODE UNICODE SKSE_SUPPORT_XBYAK=1)
	target_link_libraries(skyshim_po3tweaks PRIVATE CommonLibSSE::CommonLibSSE xbyak::xbyak Boost::unordered)
	# GetFormEditorID(Cache.cpp の公開関数)を skyshim.dll から公開する(静的ライブラリの中の dllexport は、参照されないと落ちるため、明示する)。
	target_link_libraries(skyshim PRIVATE skyshim_po3tweaks)
	target_link_options(skyshim PRIVATE /INCLUDE:GetFormEditorID)
	target_compile_definitions(skyshim PRIVATE SKYSHIM_PO3_TWEAKS=1)

	# 中継用の po3_Tweaks.dll(GetFormEditorID を skyshim.dll へ転送するだけ。src/po3tweaks/forwarder)。skyshim.dll と同じフォルダに出す。
	add_library(po3tweaks_forwarder SHARED src/po3tweaks/forwarder/forwarder.cpp src/po3tweaks/forwarder/po3_Tweaks.def)
	set_target_properties(po3tweaks_forwarder PROPERTIES OUTPUT_NAME po3_Tweaks)
	target_compile_options(po3tweaks_forwarder PRIVATE /utf-8)
	target_link_options(po3tweaks_forwarder PRIVATE /NOENTRY)
	# 転送先の関数は、skyshim.dll の取り込み用ライブラリ(skyshim.lib)で解決する(無いと、リンカーが転送の表を作らない)。
	target_link_libraries(po3tweaks_forwarder PRIVATE skyshim)
endif()

# KernalsEgg のプラグイン(作者の許可を得て取り込んだもの。1.5.97 用のコミット 1183d0b。出所は docs/PROVENANCE.md)。SE 用のビルド(1.5.97)だけ。
#   Scrambled Bugs 17(src/scrambledbugs)、Actor Limit Fix 5(src/actorlimitfix)。どちらも作者の共通ライブラリ Shared(src/kernalsegg_shared)を使う。
# 元の DLL は、それぞれが Shared の写しを持つ(プラグインの場所、ログ、中継メモリ、SKSE のインターフェイスの記録は、プラグインごとのシングルトン)。
# 1 つにまとめると、2 つ目のプラグインの中継メモリの確定(Trampoline::Commit)が 1 つ目の書き換えをやり直すなど、混ざるので、Shared はプラグインごとに別にビルドする。
# Shared は SKSE、Skyrim、Relocation、Utility の名前空間を自前で定義していて、CommonLib の SKSE::SerializationInterface などとも名前がぶつかる
# (リンクで同じ名前の関数になる)ので、プラグインごとのライブラリの中だけ、マクロで名前空間の名前を変える(<接頭辞>_SKSE など。Shared の最上位の名前空間 5 つすべて)。CommonLib はこれらのライブラリでは使わない。
#   a_name: ライブラリ名の一部、a_dir: プラグインのソース(<a_dir>/HeaderFiles、SourceFiles)、a_prefix: 名前空間の接頭辞、
#   a_dll: 元の DLL の名前(設定ファイルの場所と、プラグインの名前に使う)、a_logfn: ログの場所を返す関数の名前(skyshim_kernalsegg.cpp が定義する)
# プラグインごとの静的ライブラリは、skyshim.dll ではなく skyshim_kernalsegg.dll(skyshim.dll と同じフォルダ)に入れる。取り込んだソースは、DLL の静的な
# 初期化で Address Library を開くので、Skyshim がプラグインの読み込みの時点で読み込む別の DLL にしないと、MO2 の仮想フォルダが働く前に開いて失敗する(問題 61)。
if(NOT SKYRIM_SUPPORT_AE)
	find_package(fmt CONFIG REQUIRED)
	find_package(nlohmann_json CONFIG REQUIRED)
	file(GLOB_RECURSE KERNALSEGG_SHARED_SOURCES CONFIGURE_DEPENDS src/kernalsegg_shared/Shared/SourceFiles/*.cpp)
	add_library(skyshim_kernalsegg SHARED src/kernalsegg_shared/skyshim_kernalsegg.cpp src/kernalsegg_shared/skyshim_kernalsegg.def)
	target_compile_options(skyshim_kernalsegg PRIVATE /utf-8 /permissive- /Zc:preprocessor /Zi)
	target_link_options(skyshim_kernalsegg PRIVATE /DEBUG /OPT:REF /OPT:ICF)
	add_dependencies(skyshim skyshim_kernalsegg)

	function(skyshim_add_kernalsegg_plugin a_name a_dir a_prefix a_dll a_logfn)
		file(GLOB_RECURSE plugin_sources CONFIGURE_DEPENDS ${a_dir}/SourceFiles/*.cpp)
		add_library(skyshim_${a_name} STATIC ${KERNALSEGG_SHARED_SOURCES} ${plugin_sources})
		target_include_directories(skyshim_${a_name} PRIVATE src/kernalsegg_shared/Shared/HeaderFiles ${a_dir}/HeaderFiles)
		target_compile_options(skyshim_${a_name} PRIVATE /utf-8 /permissive- /Zc:preprocessor /Zi)
		target_compile_definitions(skyshim_${a_name} PRIVATE
			SKSE=${a_prefix}_SKSE Skyrim=${a_prefix}_Skyrim Relocation=${a_prefix}_Relocation Utility=${a_prefix}_Utility Math=${a_prefix}_Math
			KERNALSEGG_PLUGIN_FILE="${a_dll}" KERNALSEGG_LOG_PATH_FN=${a_logfn})
		target_link_libraries(skyshim_${a_name} PRIVATE fmt::fmt nlohmann_json::nlohmann_json version.lib)
		target_link_libraries(skyshim_kernalsegg PRIVATE skyshim_${a_name})
	endfunction()

	skyshim_add_kernalsegg_plugin(scrambledbugs src/scrambledbugs/ScrambledBugs ScrambledBugsShared ScrambledBugs.dll ScrambledBugsLogPath)
	target_sources(skyshim PRIVATE src/scrambledbugs/scrambledbugs.cpp)
	target_compile_definitions(skyshim PRIVATE SKYSHIM_SCRAMBLED_BUGS=1)

	skyshim_add_kernalsegg_plugin(actorlimitfix src/actorlimitfix/ActorLimitFix ActorLimitFixShared ActorLimitFix.dll ActorLimitFixLogPath)
	target_sources(skyshim PRIVATE src/actorlimitfix/actorlimitfix.cpp)
	target_compile_definitions(skyshim PRIVATE SKYSHIM_ACTOR_LIMIT_FIX=1)
endif()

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
