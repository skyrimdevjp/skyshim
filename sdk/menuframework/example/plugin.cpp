// Skyshim のメニューの SDK の例(SKSE プラグイン、Skyrim SE 1.5.97)。
// 元の SDK の README の例のうち、ゲームの中身に触らないものを、同じ書き方で書いてある。CommonLib は使わない。
#include "SKSEMenuFramework.h"

#include <cstdint>

namespace UI
{
	MENU_WINDOW window = nullptr;

	namespace Widgets
	{
		bool  enabled = true;
		int   number = 5;
		float amount = 0.5f;
		char  name[64] = "Dragonborn";
		int   clicks = 0;

		void __stdcall Render()
		{
			ImGui::Checkbox("Enabled", &enabled);
			ImGui::SliderInt("Number", &number, 1, 100);
			ImGui::SliderFloat("Amount", &amount, 0.0f, 1.0f, "%.2f");
			ImGui::InputText("Name", name, sizeof(name));
			if (ImGui::Button("Click me")) ++clicks;
			ImGui::SameLine();
			ImGui::Text("clicked %d times", clicks);
			ImGui::TextWrapped("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x82\x82\xE8\xA1\xA8\xE7\xA4\xBA\xE3\x81\xA7\xE3\x81\x8D\xE3\x81\xBE\xE3\x81\x99\xE3\x80\x82");  // 日本語も表示できます。
		}
	}

	namespace Table
	{
		void __stdcall Render()
		{
			if (!ImGui::BeginTable("values", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) return;
			ImGui::TableSetupColumn("Name");
			ImGui::TableSetupColumn("Weight");
			ImGui::TableSetupColumn("Value");
			ImGui::TableHeadersRow();
			constexpr struct { const char* name; float weight; int value; } rows[] = { { "Iron Sword", 9.0f, 25 }, { "Steel Dagger", 2.5f, 18 }, { "Elven Bow", 12.0f, 470 } };
			for (const auto& row : rows) {
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(row.name);
				ImGui::TableNextColumn();
				ImGui::Text("%.1f", row.weight);
				ImGui::TableNextColumn();
				ImGui::Text("%d", row.value);
			}
			ImGui::EndTable();
		}
	}

	namespace Icons
	{
		void __stdcall Render()
		{
			static const std::string title = "This is an " + FontAwesome::UnicodeToUtf8(0xf2b4) + " Font Awesome usage example";
			static const std::string umbrella = FontAwesome::UnicodeToUtf8(0xf0e9) + " Umbrella";
			static const std::string eye = FontAwesome::UnicodeToUtf8(0xf06e) + " Eye";
			FontAwesome::PushBrands();
			ImGui::TextUnformatted(title.c_str());
			FontAwesome::Pop();
			FontAwesome::PushSolid();
			ImGui::Button(umbrella.c_str());
			FontAwesome::Pop();
			ImGui::SameLine();
			FontAwesome::PushRegular();
			ImGui::Button(eye.c_str());
			FontAwesome::Pop();
		}
	}

	namespace Window
	{
		// 独立したウィンドウの中身。閉じるボタンの状態は、IsOpen に自分で書く。
		void __stdcall RenderWindow()
		{
			bool open = true;
			ImGui::SetNextWindowSize({ ImGui::GetIO().DisplaySize.x * 0.25f, ImGui::GetIO().DisplaySize.y * 0.2f }, ImGuiCond_FirstUseEver);
			if (ImGui::Begin("Example window", &open)) {
				ImGui::TextWrapped("This window is drawn by the plugin.");
				if (ImGui::Button("Close")) open = false;
			}
			ImGui::End();
			if (!open) window->IsOpen = false;
		}

		void __stdcall Render()
		{
			if (ImGui::Button("Open the window")) window->IsOpen = true;
		}
	}

	void Register()
	{
		SKSEMenuFramework::SetSection("Skyshim Example");
		SKSEMenuFramework::AddSectionItem("Widgets", Widgets::Render);
		SKSEMenuFramework::AddSectionItem("Table", Table::Render);
		SKSEMenuFramework::AddSectionItem("More/Font Awesome", Icons::Render);
		SKSEMenuFramework::AddSectionItem("More/Window", Window::Render);
		window = SKSEMenuFramework::AddWindow(Window::RenderWindow);
	}
}

// ---- SKSE プラグインの入口(1.5.97 の形)----

struct PluginInfo
{
	std::uint32_t infoVersion;
	const char*   name;
	std::uint32_t version;
};

extern "C"
{
	__declspec(dllexport) bool SKSEPlugin_Query(const void*, PluginInfo* a_info)
	{
		a_info->infoVersion = 1;
		a_info->name = "SkyshimMenuExample";
		a_info->version = 1;
		return true;
	}

	__declspec(dllexport) bool SKSEPlugin_Load(const void*)
	{
		UI::Register();
		return true;
	}
}
