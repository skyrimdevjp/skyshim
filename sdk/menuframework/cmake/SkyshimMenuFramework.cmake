# Skyshim のメニューの SDK を、プラグインの CMake から使う。
#   include("<このフォルダ>/cmake/SkyshimMenuFramework.cmake")
#   addMenuFramework(<ターゲット>)
# 元の SDK の書き方 addMenuFramework(<MOD のフォルダ> <ImGui のフォルダ>) もそのまま使える(フォルダは使わず、${PROJECT_NAME} に付ける)。
get_filename_component(SKYSHIM_MENU_FRAMEWORK_SDK "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

if(NOT TARGET SkyshimMenuFramework)
	add_library(SkyshimMenuFramework INTERFACE IMPORTED GLOBAL)
	set_target_properties(SkyshimMenuFramework PROPERTIES
		INTERFACE_INCLUDE_DIRECTORIES "${SKYSHIM_MENU_FRAMEWORK_SDK}/include"
		INTERFACE_COMPILE_DEFINITIONS "IMGUI_API=__declspec(dllimport)"
		INTERFACE_COMPILE_OPTIONS "/utf-8"
		INTERFACE_LINK_LIBRARIES "${SKYSHIM_MENU_FRAMEWORK_SDK}/lib/skyshim_menuframework.lib")
endif()

function(addMenuFramework)
	set(target ${PROJECT_NAME})
	if(ARGC EQUAL 1)
		set(target ${ARGV0})
	endif()
	target_link_libraries(${target} PRIVATE SkyshimMenuFramework)
endfunction()
