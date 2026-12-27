#pragma once
// プラグインと skyshim_menuframework.dll が、同じ形の ImGui でビルドされたかを確かめるための値(Skyshim。自作)。imgui.h を読み込んだ後に使う。
// 版の番号が同じでも、docking の有無や imconfig.h の設定が違えば、構造体の配置や番号がずれる。ここに並べたものが 1 つでも違えば、画面の側は登録を断る。
#include <cstddef>
#include <cstdint>
#include <type_traits>

struct SkyshimMenuAbi
{
	std::uint32_t size;     // sizeof(SkyshimMenuAbi)
	std::uint32_t version;  // IMGUI_VERSION_NUM
	std::uint64_t layout;   // 下の値を順に混ぜたもの(FNV-1a)
};

// プラグインの DLL が公開する値の名前(SKSEMenuFramework.h が置く)。
inline constexpr const char* kSkyshimMenuAbiExport = "SkyshimMenuPluginAbi";

constexpr SkyshimMenuAbi MakeSkyshimMenuAbi()
{
	const std::uint64_t values[] = {
		// 構造体の大きさ
		sizeof(ImVec2), sizeof(ImVec4), sizeof(ImColor), sizeof(ImVector<int>), sizeof(ImTextureID), sizeof(ImTextureRef), sizeof(ImTextureData), sizeof(ImWchar), sizeof(ImDrawIdx), sizeof(ImDrawVert),
		sizeof(ImDrawCmd), sizeof(ImDrawList), sizeof(ImDrawListSplitter), sizeof(ImDrawData), sizeof(ImFont), sizeof(ImFontBaked), sizeof(ImFontGlyph), sizeof(ImFontConfig), sizeof(ImFontAtlas),
		sizeof(ImGuiIO), sizeof(ImGuiPlatformIO), sizeof(ImGuiStyle), sizeof(ImGuiViewport), sizeof(ImGuiInputTextCallbackData), sizeof(ImGuiSizeCallbackData), sizeof(ImGuiPayload), sizeof(ImGuiListClipper),
		sizeof(ImGuiTextFilter), sizeof(ImGuiTextBuffer), sizeof(ImGuiStorage), sizeof(ImGuiTableSortSpecs), sizeof(ImGuiTableColumnSortSpecs), sizeof(ImGuiMultiSelectIO), sizeof(ImGuiSelectionBasicStorage),
		// 中の位置
		offsetof(ImGuiIO, DisplaySize), offsetof(ImGuiIO, Fonts), offsetof(ImGuiIO, DeltaTime), offsetof(ImGuiIO, WantCaptureMouse), offsetof(ImGuiIO, MousePos), offsetof(ImGuiIO, KeysData),
		offsetof(ImGuiStyle, WindowPadding), offsetof(ImGuiStyle, Colors), offsetof(ImDrawVert, pos), offsetof(ImDrawVert, uv), offsetof(ImDrawVert, col), offsetof(ImDrawList, VtxBuffer), offsetof(ImDrawList, Flags),
		// 番号
		ImGuiCol_COUNT, ImGuiStyleVar_COUNT, ImGuiMouseCursor_COUNT, ImGuiDataType_COUNT, ImGuiKey_Tab, ImGuiKey_A, ImGuiKey_GamepadStart, ImGuiKey_NamedKey_END, ImGuiMod_Mask_,
		// 設定
		IM_COL32_R_SHIFT, IM_COL32_B_SHIFT, std::is_same_v<ImDrawCallback, void (*)(const ImDrawList*, const ImDrawCmd*)>,
#ifdef IMGUI_HAS_DOCK
		sizeof(ImGuiWindowClass), 1,
#else
		0, 0,
#endif
#ifdef IMGUI_HAS_VIEWPORT
		1,
#else
		0,
#endif
	};
	std::uint64_t hash = 14695981039346656037ull;
	for (const std::uint64_t v : values) hash = (hash ^ v) * 1099511628211ull;
	return { static_cast<std::uint32_t>(sizeof(SkyshimMenuAbi)), IMGUI_VERSION_NUM, hash };
}
