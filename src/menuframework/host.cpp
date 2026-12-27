// SKSE Menu Framework の SDK(Thiago Kaique、MIT)と同じ働きのメニュー。SDK には本体のソースが無いので、本体は自作した(出所は docs/PROVENANCE.md)。
// ImGui は amateras のもの(1.92.9、third_party/imgui-amateras)。この DLL が ImGui の関数も公開し、プラグインは同じ ImGui を使って描く。
#include "host_api.h"

#include "d3d11_saved_state.h"

#include <imgui.h>
#include <SkyshimMenuAbi.h>
#include <imgui_impl_dx11.h>
#include <imgui_internal.h>

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// imgui_impl_win32.cpp にある(ヘッダーには宣言が無い)。Windows のキーの番号を ImGui のものに直す。
ImGuiKey ImGui_ImplWin32_KeyEventToImGuiKey(WPARAM wParam, LPARAM lParam);

namespace skyshim::menuframework
{
	namespace
	{
		using RenderFunction = void(__stdcall*)();

		// SDK の Model::WindowInterface と同じ配置。
		struct WindowInterface
		{
			std::atomic<bool> IsOpen{ false };
		};
		static_assert(sizeof(WindowInterface) == 1);

		struct Item
		{
			std::string                        name;
			RenderFunction                     render{ nullptr };
			std::vector<std::unique_ptr<Item>> children;
		};

		struct Window
		{
			RenderFunction  render{ nullptr };  // 登録を断ったものは nullptr(IsOpen は見ない)
			WindowInterface handle;
		};

		struct Input
		{
			enum Kind { kKey, kText, kMouseMove, kMouseButton, kWheel } kind;
			int   code{ 0 };
			bool  down{ false };
			float x{ 0.0f }, y{ 0.0f };
		};

		// 登録と入力(g_lock で守る)。プラグインの関数を呼ぶ間は、鍵を持たない(中から AddWindow などを呼べる)。
		std::mutex         g_lock;
		Item               g_root;
		std::deque<Window> g_windows;  // 要素のアドレスは変わらない。消すことは無い
		std::vector<Input> g_inputs;
		bool               g_inputsLost = false;  // 描画が止まっていて、入力を捨てた
		bool               g_keys[256]{};         // 押しているキー(Windows の番号)

		std::atomic<bool> g_menuOpen{ false };
		std::atomic<bool> g_editing{ false };  // 文字の入力欄を使っている
		std::atomic<bool> g_blocked{ false };  // 描けないので、開かない(入力も取らない)

		// 設定(Configure の後は変わらない)
		Style                 g_style = Style::kSkyrim;
		std::uint32_t         g_toggleKey = 0;
		float                 g_fontSize = 20.0f;
		std::filesystem::path g_fontDir;
		std::string           g_layoutFile;
		LogFn                 g_log = [](const char*, ...) {};

		// 描画(Render の中だけで使う。呼ぶスレッドは替わるが、ゲームの描画の鍵の中なので重ならない)
		ID3D11Device* g_device = nullptr;    // ImGui の裏方を準備した装置(裏方が参照を持つ)
		bool          g_wasActive = false;
		double        g_last = 0.0;
		float         g_width = 0.0f, g_height = 0.0f;
		float         g_mouseX = 0.0f, g_mouseY = 0.0f;
		Item*         g_selected = nullptr;
		ImFont *      g_solid = nullptr, *g_regular = nullptr, *g_brands = nullptr;

		std::string Utf8(const std::filesystem::path& a_path)
		{
			const auto text = a_path.u8string();
			return { text.begin(), text.end() };
		}

		// ---- 登録 ----

		bool HasItems()
		{
			std::lock_guard l(g_lock);
			return !g_root.children.empty();
		}

		bool IsActive()
		{
			if (g_blocked.load()) return false;
			if (g_menuOpen.load()) return true;
			std::lock_guard l(g_lock);
			return std::any_of(g_windows.begin(), g_windows.end(), [](const Window& w) { return w.render && w.handle.IsOpen.load(); });
		}

		void CloseAll()
		{
			g_menuOpen.store(false);
			std::lock_guard l(g_lock);
			for (auto& w : g_windows) w.handle.IsOpen.store(false);
		}

		// 描く関数を受け取ってよいか。よければ、その DLL を終わりまで解放させない(登録した後にプラグインの読み込みが失敗しても、関数を呼べる)。
		// 鍵を持たずに呼ぶ(DLL の読み込みの鍵を待つことがある)。
		bool Accept(RenderFunction a_render)
		{
			const auto  address = reinterpret_cast<LPCWSTR>(a_render);
			HMODULE     module = nullptr;
			const char* problem = nullptr;
			if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, address, &module)) {
				problem = "its function is not in a DLL";
			} else if (const auto* const abi = reinterpret_cast<const SkyshimMenuAbi*>(GetProcAddress(module, kSkyshimMenuAbiExport)); !abi) {
				problem = "it was not built with the headers of the Skyshim menu framework SDK";
			} else {
				static constexpr SkyshimMenuAbi own = MakeSkyshimMenuAbi();
				if (abi->size != own.size || std::memcmp(abi, &own, sizeof(own)) != 0) problem = "it was built with another version or configuration of ImGui";
				else if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, address, &module)) problem = "its DLL cannot be kept loaded";
			}
			if (!problem) return true;
			{
				static std::vector<HMODULE> told;  // DLL ごとに 1 回だけ記録する
				std::lock_guard             l(g_lock);
				if (std::find(told.begin(), told.end(), module) != told.end()) return false;
				told.push_back(module);
			}
			wchar_t path[MAX_PATH]{};
			if (module) GetModuleFileNameW(module, path, MAX_PATH);
			g_log("MENU_FRAMEWORK warning: the menu of %s is not shown (%s)", module ? Utf8(std::filesystem::path(path).filename()).c_str() : "a plugin", problem);
			return false;
		}

		// 「節/項目」。/ で何段でも分けられる。同じ名前がもうあれば、描く関数だけを替える。
		void AddItem(std::string_view a_path, RenderFunction a_render)
		{
			std::lock_guard l(g_lock);
			Item*           at = &g_root;
			while (!a_path.empty()) {
				const auto             end = a_path.find('/');
				const std::string_view name = a_path.substr(0, end);
				a_path.remove_prefix(end == std::string_view::npos ? a_path.size() : end + 1);
				if (name.empty()) continue;
				const auto found = std::find_if(at->children.begin(), at->children.end(), [&](const auto& c) { return c->name == name; });
				if (found != at->children.end()) { at = found->get(); continue; }
				at->children.push_back(std::make_unique<Item>());
				at = at->children.back().get();
				at->name = name;
			}
			if (at != &g_root) at->render = a_render;
		}

		// ---- 入力 ----

		void Queue(const Input& a_input)
		{
			constexpr std::size_t kMax = 4096;  // 描画が止まっている間に、際限なくためない
			std::lock_guard       l(g_lock);
			if (g_inputs.size() >= kMax) {
				g_inputs.clear();
				g_inputsLost = true;
			}
			g_inputs.push_back(a_input);
		}

		struct Translated { UINT vk{ 0 }; LPARAM flags{ 0 }; };

		// DirectInput の番号 → Windows の番号と、WM_KEYDOWN の lParam と同じ形の印。
		Translated Translate(std::uint32_t a_key)
		{
			if (a_key == 0xC5) return { VK_PAUSE, 0 };
			if (a_key == 0x45) return { VK_NUMLOCK, 0 };
			const std::uint32_t scan = a_key & 0x7F;
			const bool          extended = (a_key & 0x80) != 0;
			const LPARAM        flags = static_cast<LPARAM>(scan) << 16 | (extended ? LPARAM{ KF_EXTENDED } << 16 : 0);
			if (!extended && scan >= 0x47 && scan <= 0x53 && (GetKeyState(VK_NUMLOCK) & 1)) {
				constexpr UINT pad[] = { VK_NUMPAD7, VK_NUMPAD8, VK_NUMPAD9, VK_SUBTRACT, VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, VK_ADD, VK_NUMPAD1, VK_NUMPAD2, VK_NUMPAD3, VK_NUMPAD0, VK_DECIMAL };
				return { pad[scan - 0x47], flags };
			}
			return { MapVirtualKeyExW(extended ? 0xE000 | scan : scan, MAPVK_VSC_TO_VK_EX, GetKeyboardLayout(0)), flags };
		}

		// 押したキーの文字。文字にならないキーなら空。a_state は、押しているキー。
		std::wstring TextOf(const Translated& a_key, std::uint32_t a_scan, BYTE (&a_state)[256])
		{
			a_state[VK_SHIFT] = a_state[VK_LSHIFT] | a_state[VK_RSHIFT];
			a_state[VK_CONTROL] = a_state[VK_LCONTROL] | a_state[VK_RCONTROL];
			a_state[VK_MENU] = a_state[VK_LMENU] | a_state[VK_RMENU];
			a_state[VK_CAPITAL] = static_cast<BYTE>(GetKeyState(VK_CAPITAL) & 1);
			// a_key.vk は、左右を分けた番号のことがあるが、それらは文字にならない。0x4 = Windows のキーボードの状態を変えない。
			wchar_t   text[8]{};
			const int n = ToUnicodeEx(a_key.vk, a_scan & 0x7F, a_state, text, static_cast<int>(std::size(text)), 0x4, GetKeyboardLayout(0));
			std::wstring out(text, n > 0 ? static_cast<std::size_t>(n) : 0);
			std::erase_if(out, [](wchar_t c) { return c < 0x20 || c == 0x7F; });
			return out;
		}

		bool Key(std::uint32_t a_key, bool a_down)
		{
			const bool active = IsActive();
			const auto key = Translate(a_key);
			const bool known = key.vk > 0 && key.vk < 256;
			std::wstring text;
			if (known) {
				BYTE state[256];
				{
					std::lock_guard l(g_lock);
					g_keys[key.vk] = a_down && active;
					for (int i = 0; i < 256; ++i) state[i] = g_keys[i] ? 0x80 : 0;
				}
				if (a_down && active) text = TextOf(key, a_key, state);  // Windows を呼ぶ間は、鍵を持たない
			}
			// 切り替えのキー。文字の入力中は、文字になるキーなら文字として扱う。
			if (a_key == g_toggleKey && a_down && !(g_editing.load() && !text.empty())) {
				if (g_menuOpen.load()) { g_menuOpen.store(false); return true; }
				if (g_blocked.load() || (!active && !HasItems())) return false;  // 描けない、または、使うプラグインが無い
				g_menuOpen.store(true);
				return true;
			}
			if (!active) return false;
			if (!known) return true;
			const auto code = ImGui_ImplWin32_KeyEventToImGuiKey(key.vk, key.flags);
			if (code != ImGuiKey_None) Queue({ .kind = Input::kKey, .code = code, .down = a_down });
			for (const wchar_t c : text) Queue({ .kind = Input::kText, .code = c });
			return true;
		}

		void MouseMove(float a_dx, float a_dy) { Queue({ .kind = Input::kMouseMove, .x = a_dx, .y = a_dy }); }
		void MouseButton(int a_button, bool a_down) { if (a_button >= 0 && a_button < ImGuiMouseButton_COUNT) Queue({ .kind = Input::kMouseButton, .code = a_button, .down = a_down }); }
		void MouseWheel(float a_amount) { Queue({ .kind = Input::kWheel, .y = a_amount }); }

		void Pad(std::uint32_t a_button, bool a_down)
		{
			constexpr struct { std::uint32_t button; ImGuiKey key; } table[] = {
				{ 0x0001, ImGuiKey_GamepadDpadUp }, { 0x0002, ImGuiKey_GamepadDpadDown }, { 0x0004, ImGuiKey_GamepadDpadLeft }, { 0x0008, ImGuiKey_GamepadDpadRight },
				{ 0x0010, ImGuiKey_GamepadStart }, { 0x0020, ImGuiKey_GamepadBack }, { 0x0040, ImGuiKey_GamepadL3 }, { 0x0080, ImGuiKey_GamepadR3 },
				{ 0x0100, ImGuiKey_GamepadL1 }, { 0x0200, ImGuiKey_GamepadR1 }, { kPadLeftTrigger, ImGuiKey_GamepadL2 }, { kPadRightTrigger, ImGuiKey_GamepadR2 },
				{ 0x1000, ImGuiKey_GamepadFaceDown }, { 0x2000, ImGuiKey_GamepadFaceRight }, { 0x4000, ImGuiKey_GamepadFaceLeft }, { 0x8000, ImGuiKey_GamepadFaceUp },
			};
			for (const auto& t : table) if (t.button == a_button) Queue({ .kind = Input::kKey, .code = t.key, .down = a_down });
		}

		void FeedInput(ImGuiIO& a_io)
		{
			static std::vector<Input> inputs;  // g_inputs と入れ替えて、確保した場所を使い回す
			bool                      lost = false;
			inputs.clear();
			{
				std::lock_guard l(g_lock);
				inputs.swap(g_inputs);
				lost = std::exchange(g_inputsLost, false);
			}
			if (lost) {
				a_io.ClearInputKeys();
				a_io.ClearInputMouse();
			}
			for (const auto& i : inputs) {
				switch (i.kind) {
				case Input::kKey: {
					const auto key = static_cast<ImGuiKey>(i.code);
					if (key == ImGuiKey_LeftCtrl || key == ImGuiKey_RightCtrl) a_io.AddKeyEvent(ImGuiMod_Ctrl, i.down);
					if (key == ImGuiKey_LeftShift || key == ImGuiKey_RightShift) a_io.AddKeyEvent(ImGuiMod_Shift, i.down);
					if (key == ImGuiKey_LeftAlt || key == ImGuiKey_RightAlt) a_io.AddKeyEvent(ImGuiMod_Alt, i.down);
					a_io.AddKeyEvent(key, i.down);
					break;
				}
				case Input::kText: a_io.AddInputCharacterUTF16(static_cast<ImWchar16>(i.code)); break;
				case Input::kMouseMove:
					g_mouseX = std::clamp(g_mouseX + i.x, 0.0f, (std::max)(g_width - 1.0f, 0.0f));
					g_mouseY = std::clamp(g_mouseY + i.y, 0.0f, (std::max)(g_height - 1.0f, 0.0f));
					a_io.AddMousePosEvent(g_mouseX, g_mouseY);
					break;
				case Input::kMouseButton: a_io.AddMouseButtonEvent(i.code, i.down); break;
				case Input::kWheel: a_io.AddMouseWheelEvent(0.0f, i.y); break;
				}
			}
		}

		// ---- 文字 ----

		// ファイルは 1 回だけ読み、終わりまで持つ(ImGui 1.92 は、使う文字をその都度ファイルの中身から作る)。無ければ空。
		const std::vector<char>& FontFile(const std::filesystem::path& a_path)
		{
			static std::map<std::filesystem::path, std::vector<char>> files;
			const auto [it, fresh] = files.try_emplace(a_path);
			if (fresh) {
				std::ifstream file(a_path, std::ios::binary);
				if (file) it->second.assign(std::istreambuf_iterator<char>(file), {});
			}
			return it->second;
		}

		ImFont* AddFile(ImFontAtlas* a_atlas, const std::filesystem::path& a_path, ImFontConfig a_config)
		{
			const auto& data = FontFile(a_path);
			if (data.empty()) return nullptr;
			a_config.FontDataOwnedByAtlas = false;
			return a_atlas->AddFontFromMemoryTTF(const_cast<char*>(data.data()), static_cast<int>(data.size()), g_fontSize, &a_config);
		}

		// 本文の文字。元の配布物の SkyrimMenuFont.ttf があれば使い、無ければ Windows のもの、それも無ければ ImGui の組み込み。
		// 日本語は Windows のフォントを足す(ImGui 1.92 では、文字の範囲を先に決めなくてよい)。
		ImFont* AddText(ImFontAtlas* a_atlas, const std::filesystem::path& a_windowsFonts, const ImWchar* a_exclude)
		{
			ImFontConfig config;
			config.SizePixels = g_fontSize;
			config.GlyphExcludeRanges = a_exclude;
			ImFont* font = AddFile(a_atlas, g_fontDir / L"SkyrimMenuFont.ttf", config);
			if (!font) font = AddFile(a_atlas, a_windowsFonts / L"segoeui.ttf", config);
			if (!font) font = a_atlas->AddFontDefaultVector(&config);
			config.MergeMode = true;
			for (const auto* name : { L"meiryo.ttc", L"YuGothM.ttc", L"msgothic.ttc" })
				if (AddFile(a_atlas, a_windowsFonts / name, config)) break;
			return font;
		}

		// アイコン用。本文の文字と一緒に使えるように、1 つのフォントにまとめる(アイコンの範囲は、本文のフォントより優先)。無ければ nullptr。
		ImFont* AddIcons(ImFontAtlas* a_atlas, const std::filesystem::path& a_windowsFonts, const wchar_t* a_file)
		{
			static constexpr ImWchar kPrivateUse[] = { 0xE000, 0xF8FF, 0 };
			if (FontFile(g_fontDir / a_file).empty()) {
				g_log("MENU_FRAMEWORK warning: %s not found; its icons are not shown", Utf8(g_fontDir / a_file).c_str());
				return nullptr;
			}
			ImFont* const font = AddText(a_atlas, a_windowsFonts, kPrivateUse);
			ImFontConfig  config;
			config.MergeMode = true;
			AddFile(a_atlas, g_fontDir / a_file, config);
			return font;
		}

		// 名前(PushSolid など)で選んだフォントにする。無くても、Pop と数が合うように、今のフォントを積む。大きさは変えない。
		void PushIcons(ImFont* a_font) { ImGui::PushFont(a_font, 0.0f); }

		// ---- 見た目 ----

		void ApplyStyle(float a_height)
		{
			ImGuiStyle s;
			auto&      c = s.Colors;
			ImGui::StyleColorsDark(&s);
			const auto accent = [&](const ImVec4& a_color) {
				const auto with = [&](float a_alpha) { return ImVec4(a_color.x, a_color.y, a_color.z, a_alpha); };
				c[ImGuiCol_FrameBg] = with(0.10f);
				c[ImGuiCol_FrameBgHovered] = with(0.20f);
				c[ImGuiCol_FrameBgActive] = with(0.30f);
				c[ImGuiCol_Button] = with(0.12f);
				c[ImGuiCol_ButtonHovered] = with(0.28f);
				c[ImGuiCol_ButtonActive] = with(0.42f);
				c[ImGuiCol_Header] = with(0.18f);
				c[ImGuiCol_HeaderHovered] = with(0.28f);
				c[ImGuiCol_HeaderActive] = with(0.38f);
				c[ImGuiCol_CheckboxSelectedBg] = with(0.20f);
				c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrabActive] = with(1.0f);
				c[ImGuiCol_SliderGrab] = with(0.70f);
				c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = with(0.10f);
				c[ImGuiCol_TabHovered] = with(0.34f);
				c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] = with(0.24f);
				c[ImGuiCol_TabSelectedOverline] = with(0.80f);
				c[ImGuiCol_SeparatorHovered] = c[ImGuiCol_ResizeGripHovered] = with(0.50f);
				c[ImGuiCol_SeparatorActive] = c[ImGuiCol_ResizeGripActive] = with(0.80f);
				c[ImGuiCol_ResizeGrip] = with(0.15f);
				c[ImGuiCol_TextSelectedBg] = with(0.35f);
				c[ImGuiCol_NavCursor] = with(0.80f);
				c[ImGuiCol_TableHeaderBg] = with(0.14f);
			};
			if (g_style == Style::kSkyrim) {
				// 黒の半透明と、細い明るい線。角は丸めない。
				accent({ 0.86f, 0.84f, 0.78f, 1.0f });
				c[ImGuiCol_Text] = { 0.93f, 0.92f, 0.88f, 1.0f };
				c[ImGuiCol_WindowBg] = { 0.02f, 0.02f, 0.02f, 0.86f };
				c[ImGuiCol_ChildBg] = { 0.0f, 0.0f, 0.0f, 0.20f };
				c[ImGuiCol_PopupBg] = { 0.04f, 0.04f, 0.04f, 0.96f };
				c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgCollapsed] = { 0.0f, 0.0f, 0.0f, 0.90f };
				c[ImGuiCol_TitleBgActive] = { 0.10f, 0.10f, 0.09f, 0.95f };
				c[ImGuiCol_Border] = c[ImGuiCol_Separator] = { 0.62f, 0.60f, 0.55f, 0.55f };
				s.FrameBorderSize = 1.0f;
				s.WindowTitleAlign = { 0.5f, 0.5f };
			} else if (g_style == Style::kModern) {
				accent({ 0.45f, 0.68f, 0.98f, 1.0f });
				c[ImGuiCol_WindowBg] = { 0.09f, 0.10f, 0.12f, 0.96f };
				c[ImGuiCol_PopupBg] = { 0.11f, 0.12f, 0.15f, 0.98f };
				c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgCollapsed] = c[ImGuiCol_TitleBgActive] = { 0.12f, 0.13f, 0.16f, 1.0f };
				c[ImGuiCol_Border] = c[ImGuiCol_Separator] = { 1.0f, 1.0f, 1.0f, 0.10f };
				s.WindowRounding = s.PopupRounding = 8.0f;
				s.ChildRounding = 6.0f;
				s.FrameRounding = s.GrabRounding = s.TabRounding = 5.0f;
				s.ScrollbarRounding = 8.0f;
			}
			const float scale = (std::max)(a_height / 1080.0f, 0.5f);
			const auto line = [scale](float& a_size) { if (a_size > 0.0f) a_size = (std::max)(std::round(a_size * scale), 1.0f); };
			ImGuiStyle borders = s;
			s.ScaleAllSizes(scale);
			// 線とカーソルの太さは、縮めると 0 に切り捨てられて消えるので、1 より細くしない。
			for (const auto size : { &ImGuiStyle::WindowBorderSize, &ImGuiStyle::ChildBorderSize, &ImGuiStyle::PopupBorderSize, &ImGuiStyle::FrameBorderSize, &ImGuiStyle::TabBarBorderSize,
					 &ImGuiStyle::TabBarOverlineSize, &ImGuiStyle::SeparatorSize, &ImGuiStyle::SeparatorTextBorderSize, &ImGuiStyle::DragDropTargetBorderSize, &ImGuiStyle::InputTextCursorSize }) {
				line(borders.*size);
				s.*size = borders.*size;
			}
			s.MouseCursorScale = (std::max)(scale, 1.0f);
			s.FontSizeBase = g_fontSize;
			s.FontScaleMain = scale;
			ImGui::GetStyle() = s;
		}

		// ---- 描画 ----

		RenderFunction g_calling = nullptr;  // 呼んでいるプラグインの関数と、その名前
		const char*    g_callingName = "";

		// ImGui の使い方の誤り(Begin と End の数が合わないなど)。毎フレーム起きるので、関数ごとに最初の 1 つだけ記録する。
		void OnPluginError(ImGuiContext*, void*, const char* a_message)
		{
			static std::set<RenderFunction> logged;
			if (logged.insert(g_calling).second) g_log("MENU_FRAMEWORK warning: %s: %s (fixed up; logged once)", g_callingName, a_message);
		}

		void CreateContext()
		{
			ImGui::CreateContext();
			auto& io = ImGui::GetIO();
			io.IniFilename = g_layoutFile.empty() ? nullptr : g_layoutFile.c_str();
			io.LogFilename = nullptr;
			io.BackendPlatformName = "skyshim_menuframework";
			io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
			io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
			io.MouseDrawCursor = true;
			// プラグインの Begin と End の数が合わないときは、止めずに直す(Call)。
			io.ConfigErrorRecoveryEnableAssert = io.ConfigErrorRecoveryEnableDebugLog = io.ConfigErrorRecoveryEnableTooltip = false;
			ImGui::GetCurrentContext()->ErrorCallback = &OnPluginError;
			wchar_t windows[MAX_PATH]{};
			GetWindowsDirectoryW(windows, MAX_PATH);
			const auto fonts = std::filesystem::path(windows) / L"Fonts";
			io.FontDefault = AddText(io.Fonts, fonts, nullptr);
			g_solid = AddIcons(io.Fonts, fonts, L"fa-solid-900.ttf");
			g_regular = AddIcons(io.Fonts, fonts, L"fa-regular-400.ttf");
			g_brands = AddIcons(io.Fonts, fonts, L"fa-brands-400.ttf");
			g_log("MENU_FRAMEWORK ImGui %s ready", IMGUI_VERSION);
		}

		// ImGui の裏方は、テクスチャを作れなくても成功したことにして、後始末(DestroyTexture)で落ちる。作れなかったものを、作る前に戻す。無ければ true。
		// 裏方の記録は、本体とビューの 2 つのポインター(imgui_impl_dx11.cpp の ImGui_ImplDX11_Texture)。
		bool DropBrokenTextures()
		{
			bool ok = true;
			for (ImTextureData* const t : ImGui::GetPlatformIO().Textures) {
				auto** const parts = static_cast<IUnknown**>(t->BackendUserData);
				if (!parts || parts[1]) continue;
				if (parts[0]) parts[0]->Release();
				ImGui::MemFree(parts);
				t->BackendUserData = nullptr;
				t->SetTexID(ImTextureID_Invalid);
				t->SetStatus(ImTextureStatus_Destroyed);  // 次のフレームで、作り直しの対象になる
				ok = false;
			}
			return ok;
		}

		// 装置に作ったものを捨てる。文字、ウィンドウの位置などは残る。
		void ReleaseDevice()
		{
			if (!g_device) return;
			DropBrokenTextures();
			ImGui_ImplDX11_Shutdown();
			g_device = nullptr;
		}

		bool Prepare(ID3D11Device* a_device, ID3D11DeviceContext* a_context)
		{
			if (g_device == a_device) return true;
			ReleaseDevice();
			if (!ImGui::GetCurrentContext()) CreateContext();
			// 裏方は、作れたかどうかを NewFrame では知らせないので、先に作って確かめる。
			if (!ImGui_ImplDX11_Init(a_device, a_context)) return false;
			g_device = a_device;
			if (ImGui_ImplDX11_CreateDeviceObjects() && SUCCEEDED(a_device->GetDeviceRemovedReason())) return true;
			ReleaseDevice();
			return false;
		}

		// プラグインの関数を呼ぶ。中で Begin / Push したまま戻っても、呼ぶ前の状態に戻す。
		void Call(RenderFunction a_render, const char* a_name)
		{
			g_calling = a_render;
			g_callingName = a_name;
			ImGuiErrorRecoveryState state;
			ImGui::ErrorRecoveryStoreState(&state);
			a_render();
			ImGui::ErrorRecoveryTryToRecoverState(&state);
		}

		bool Matches(const Item& a_item, const ImGuiTextFilter& a_filter)
		{
			return a_filter.PassFilter(a_item.name.c_str()) || std::any_of(a_item.children.begin(), a_item.children.end(), [&](const auto& c) { return Matches(*c, a_filter); });
		}

		// a_all: 親の名前が検索に合ったので、中身を全部出す。
		void DrawItems(const Item& a_parent, const ImGuiTextFilter& a_filter, bool a_all)
		{
			for (const auto& child : a_parent.children) {
				if (!a_all && !Matches(*child, a_filter)) continue;
				const bool         leaf = child->children.empty();
				ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | (leaf ? ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen : ImGuiTreeNodeFlags_OpenOnArrow);
				if (child.get() == g_selected) flags |= ImGuiTreeNodeFlags_Selected;
				if (!child->render) flags = flags & ~ImGuiTreeNodeFlags_OpenOnArrow;  // 節だけの行は、どこを押しても開く
				if (a_filter.IsActive()) ImGui::SetNextItemOpen(true);
				const bool open = ImGui::TreeNodeEx(child.get(), flags, "%s", child->name.c_str());
				if (child->render && (ImGui::IsItemActivated() || ImGui::IsItemClicked())) g_selected = child.get();
				if (leaf || !open) continue;
				DrawItems(*child, a_filter, a_all || a_filter.PassFilter(child->name.c_str()));
				ImGui::TreePop();
			}
		}

		void DrawMenu()
		{
			static ImGuiTextFilter filter;
			ImGui::SetNextWindowPos({ g_width * 0.5f, g_height * 0.5f }, ImGuiCond_FirstUseEver, { 0.5f, 0.5f });
			ImGui::SetNextWindowSize({ g_width * 0.6f, g_height * 0.7f }, ImGuiCond_FirstUseEver);
			bool open = true;
			if (ImGui::Begin("Mod Control Panel##Skyshim", &open, ImGuiWindowFlags_NoCollapse)) {
				// NavFlattened: キーボードとゲームパッドで、枠に入る操作をせずに、一覧とページの間を動ける。
				if (ImGui::BeginChild("##items", { ImGui::GetContentRegionAvail().x * 0.28f, 0.0f }, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX | ImGuiChildFlags_NavFlattened)) {
					ImGui::SetNextItemWidth(-FLT_MIN);
					if (ImGui::InputTextWithHint("##filter", "Search", filter.InputBuf, std::size(filter.InputBuf))) filter.Build();
					std::lock_guard l(g_lock);
					DrawItems(g_root, filter, !filter.IsActive());
				}
				ImGui::EndChild();
				ImGui::SameLine();
				if (ImGui::BeginChild("##page", { 0.0f, 0.0f }, ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened)) {
					RenderFunction render = nullptr;
					{
						std::lock_guard l(g_lock);
						if (g_selected) render = g_selected->render;
					}
					if (render) {
						ImGui::SeparatorText(g_selected->name.c_str());
						ImGui::PushID(g_selected);
						Call(render, g_selected->name.c_str());
						ImGui::PopID();
					} else {
						ImGui::TextDisabled("Select an item on the left.");
					}
				}
				ImGui::EndChild();
			}
			ImGui::End();
			if (!open) g_menuOpen.store(false);
		}

		// 描く先の大きさ。画面を作り直すと、同じアドレスで大きさが変わり得るので、毎回聞く。
		bool Measure(ID3D11RenderTargetView* a_target, float& a_width, float& a_height)
		{
			ID3D11Resource*  resource = nullptr;
			ID3D11Texture2D* texture = nullptr;
			a_target->GetResource(&resource);
			if (!resource) return false;
			const bool ok = SUCCEEDED(resource->QueryInterface(IID_PPV_ARGS(&texture)));
			resource->Release();
			if (!ok) return false;
			D3D11_TEXTURE2D_DESC desc;
			texture->GetDesc(&desc);
			texture->Release();
			a_width = static_cast<float>(desc.Width);
			a_height = static_cast<float>(desc.Height);
			return desc.Width > 0 && desc.Height > 0;
		}

		// 1 フレーム描く。描けたら nullptr、描けなければ理由。a_wait: 少し待てば描けるかもしれない(画面の作り直しの途中など)。
		const char* Draw(ID3D11Device* a_device, ID3D11DeviceContext* a_context, ID3D11RenderTargetView* a_target, double a_seconds, bool& a_wait)
		{
			float width, height;
			a_wait = true;
			if (!a_device || !a_context || !a_target || !Measure(a_target, width, height)) return "there is no render target";
			if (!Prepare(a_device, a_context)) {
				a_wait = false;
				return "the drawing cannot be prepared";
			}
			auto& io = ImGui::GetIO();
			if (height != g_height) {
				ApplyStyle(height);
				if (g_height > 0.0f) ImGui::ScaleWindowsInViewport(static_cast<ImGuiViewportP*>(ImGui::GetMainViewport()), height / g_height);  // 開いたことのあるウィンドウも、同じ割合で変える
			}
			g_width = width;
			g_height = height;
			io.DisplaySize = { width, height };
			io.DeltaTime = g_wasActive ? std::clamp(static_cast<float>(a_seconds - g_last), 0.0001f, 0.1f) : 1.0f / 60.0f;
			g_last = a_seconds;
			if (!g_wasActive) {
				g_wasActive = true;
				g_mouseX = width * 0.5f;
				g_mouseY = height * 0.5f;
				io.AddMousePosEvent(g_mouseX, g_mouseY);
			}
			FeedInput(io);

			ImGui_ImplDX11_NewFrame();
			// Esc: 入力欄の取り消しや、開いた一覧を閉じるのに使われるときは、何もしない(前のフレームの状態で見る)。
			const bool busy = io.WantTextInput || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
			ImGui::NewFrame();
			if (!busy && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
				if (!g_menuOpen.exchange(false)) CloseAll();
			}
			if (g_menuOpen.load()) DrawMenu();
			static std::vector<RenderFunction> windows;
			windows.clear();
			{
				std::lock_guard l(g_lock);
				for (const auto& w : g_windows) if (w.render && w.handle.IsOpen.load()) windows.push_back(w.render);
			}
			for (const auto render : windows) Call(render, "a plugin window");
			// 裏方は、描けなくても知らせずに戻る。最後の命令(手前の描画の後の呼び出し)まで進んだかを見る。
			static bool drawn;
			drawn = false;
			ImGui::GetForegroundDrawList()->AddCallback([](const ImDrawList*, const ImDrawCmd*) { drawn = true; }, nullptr);
			ImGui::Render();
			g_editing.store(io.WantTextInput);
			{
				const SavedStateForImGui saved(a_context);
				a_context->OMSetRenderTargets(1, &a_target, nullptr);
				ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
			}
			if (!DropBrokenTextures()) return "a texture cannot be created";
			if (drawn) return nullptr;
			a_wait = SUCCEEDED(a_device->GetDeviceRemovedReason());
			return a_wait ? "the drawing buffers cannot be written" : "the display device was lost";
		}

		// 閉じた。押したままのキーや、残った入力を、次に開いたときに持ち越さない。
		void EndSession()
		{
			if (!std::exchange(g_wasActive, false)) return;
			g_editing.store(false);
			{
				std::lock_guard l(g_lock);
				g_inputs.clear();
				g_inputsLost = false;
				std::fill(std::begin(g_keys), std::end(g_keys), false);
			}
			auto& io = ImGui::GetIO();
			io.ClearEventsQueue();
			io.ClearInputKeys();
			io.ClearInputMouse();
			if (io.IniFilename) ImGui::SaveIniSettingsToDisk(io.IniFilename);
		}

		// 描けないのに入力と時間を取り続けると、操作できなくなる。描けないときは、メニューを閉じて装置のものを捨て、間を置く。次に開いたときに作り直す。
		// 同じ装置で kMaxFailures 回閉じたら、装置が作り直されるまで開かない(記録も、その回数で終わる)。閉じてから kRecovered 秒を過ぎても描けていれば、直ったとみなして数え直す。
		void Render(ID3D11Device* a_device, ID3D11DeviceContext* a_context, ID3D11RenderTargetView* a_target, double a_seconds)
		{
			constexpr int        kMaxFailures = 5;
			constexpr double     kPatience = 1.0;  // 描けないフレームが続いても、待つ秒数
			constexpr double     kRecovered = 60.0;
			static int           failures = 0;
			static double        retryAt = 0.0, stuckSince = -1.0;
			// 失敗した装置。参照を持つので、覚えている間は解放されず、作り直された装置が同じアドレスになることは無い。放すのは、別の装置が来たときか、直ったとき。
			// ComPtr にすると、ゲームの終了時に、D3D11 が片付いた後で解放してしまう。
			static ID3D11Device* failedDevice = nullptr;
			const auto           remember = [](ID3D11Device* a_failed) {
				if (a_failed) a_failed->AddRef();
				if (auto* const before = std::exchange(failedDevice, a_failed)) before->Release();
			};
			if (g_device && a_device && a_device != g_device) ReleaseDevice();  // 装置が作り直された。閉じていても、前の装置を持ち続けない
			if (failures && a_device && a_device != failedDevice) {
				failures = 0;
				remember(nullptr);
				g_blocked.store(false);
			} else if (g_blocked.load() && failures < kMaxFailures && a_seconds >= retryAt) {
				g_blocked.store(false);
			}
			if (!IsActive()) {
				stuckSince = -1.0;
				return EndSession();
			}
			bool              wait = false;
			const char* const problem = Draw(a_device, a_context, a_target, a_seconds, wait);
			if (!problem) {
				stuckSince = -1.0;
				if (failures && a_seconds >= retryAt + kRecovered) {
					failures = 0;
					remember(nullptr);
				}
				return;
			}
			if (stuckSince < 0.0) stuckSince = a_seconds;
			if (wait && a_seconds - stuckSince < kPatience) return;
			stuckSince = -1.0;
			remember(a_device);
			retryAt = a_seconds + ++failures;
			g_blocked.store(true);  // 先に止める(閉じる間に、プラグインが開き直しても、入力を取らない)
			CloseAll();
			ReleaseDevice();
			EndSession();
			g_log("MENU_FRAMEWORK warning: the menu was closed (%s; %d of %d%s)", problem, failures, kMaxFailures, failures < kMaxFailures ? "" : ", it stays off until the display device is created again");
		}

		void Configure(const HostSettings& a_settings)
		{
			g_style = a_settings.style;
			g_toggleKey = a_settings.toggleKey;
			g_fontSize = a_settings.fontSize;
			g_fontDir = a_settings.fontDir;
			g_layoutFile = Utf8(a_settings.layoutFile);
			if (a_settings.log) g_log = a_settings.log;
		}

		constexpr HostApi kApi{ kHostApiVersion, &Configure, &IsActive, &Key, &MouseMove, &MouseButton, &MouseWheel, &Pad, &Render };
	}
}

// ---- 公開関数 ----

namespace host = skyshim::menuframework;

extern "C"
{
	__declspec(dllexport) const host::HostApi* SkyshimMenuHost() { return &host::kApi; }

	// SDK の SKSEMenuFramework.h が使うもの(名前と引数は SDK と同じ)。
	__declspec(dllexport) void AddSectionItem(const char* a_path, host::RenderFunction a_render)
	{
		if (!a_path || !a_render) return host::g_log("MENU_FRAMEWORK warning: %s has no function to draw it", a_path ? a_path : "an item");
		if (host::Accept(a_render)) host::AddItem(a_path, a_render);
	}

	// 断ったときも、使えるもの(開かないウィンドウ)を返す。プラグインは、戻り値を確かめずに IsOpen を書く。
	__declspec(dllexport) host::WindowInterface* AddWindow(host::RenderFunction a_render)
	{
		const bool      ok = a_render && host::Accept(a_render);
		std::lock_guard l(host::g_lock);
		auto&           window = host::g_windows.emplace_back();
		window.render = ok ? a_render : nullptr;
		return &window.handle;
	}

	__declspec(dllexport) void PushSolid() { host::PushIcons(host::g_solid); }
	__declspec(dllexport) void PushRegular() { host::PushIcons(host::g_regular); }
	__declspec(dllexport) void PushBrands() { host::PushIcons(host::g_brands); }
	__declspec(dllexport) void Pop() { ImGui::PopFont(); }
}
