#pragma once
// Skyshim 用の SKSEMenuFramework.h。
//
// 元のファイル: SKSE Menu Framework SDK(https://github.com/Thiago099/SKSE-Menu-Framework-SDK、コミット b09894e)
//   Copyright (c) Thiago Kaique。MIT ライセンス(licenses/SKSE-Menu-Framework-SDK-LICENSE.txt)
// 元からの変更点(関数の名前と使い方は同じ):
//   - 画面を描くのは skyshim_menuframework.dll。ImGui の関数も、この DLL から取り込む(imgui.dll は使わない)。
//   - ImGui は 1.92.9。同梱の include/imgui のヘッダーと設定でビルドしたかを、画面の側が確かめる(SkyshimMenuAbi.h)。違うときは登録を断る(ゲームは止めない)。
//   - UnicodeToUtf8 は、C++17 で非推奨になった <codecvt> を使わない。足りなかった <atomic> を足した。
#ifndef IMGUI_API
#define IMGUI_API __declspec(dllimport)
#endif
#include <imgui/imgui.h>

#include "SkyshimMenuAbi.h"

#include <atomic>
#include <string>

static_assert(IMGUI_VERSION_NUM == 19290, "Use the ImGui headers shipped with the Skyshim menu framework SDK (include/imgui).");

// このプラグインをビルドした ImGui の形。画面の側が、登録した関数のある DLL から読む。無い DLL の登録は断る。
// inline の定数は、使われないと書き出されない。dllexport と selectany は 1 つの宣言に並べられない(MSVC)。だから 2 つに分ける。
extern "C"
{
	extern __declspec(dllexport) const SkyshimMenuAbi SkyshimMenuPluginAbi;
	extern __declspec(selectany) const SkyshimMenuAbi SkyshimMenuPluginAbi = MakeSkyshimMenuAbi();
}

#define FUNCTION_PREFIX extern "C" __declspec(dllimport)
#define MENU_WINDOW SKSEMenuFramework::Model::WindowInterface*

namespace SKSEMenuFramework
{
	namespace Model
	{
		class WindowInterface
		{
		public:
			std::atomic<bool> IsOpen{ false };
		};
		typedef void(__stdcall* RenderFunction)();
	}

	namespace Internal
	{
		inline std::string key;

		FUNCTION_PREFIX void AddSectionItem(const char* path, Model::RenderFunction rendererFunction);
		FUNCTION_PREFIX Model::WindowInterface* AddWindow(Model::RenderFunction rendererFunction);
	}

	// この後の AddSectionItem で使う節の名前。MOD の名前にする。
	inline void SetSection(std::string key) { Internal::key = key; }

	// 「Mod Control Panel」に項目を足す。menu は「/」で段を分けられる。
	inline void AddSectionItem(std::string menu, Model::RenderFunction rendererFunction)
	{
		Internal::AddSectionItem((Internal::key + "/" + menu).c_str(), rendererFunction);
	}

	// 独立したウィンドウを足す。戻り値の IsOpen が true の間、毎フレーム rendererFunction を呼ぶ(中で ImGui::Begin と End を呼ぶ)。
	// 登録を断られたときも、戻り値は使える(IsOpen を true にしても、何も出ない)。
	inline Model::WindowInterface* AddWindow(Model::RenderFunction rendererFunction)
	{
		return Internal::AddWindow(rendererFunction);
	}
}

namespace FontAwesome
{
	// Push の後の文字は、Font Awesome のアイコンも出せる。使い終わったら Pop を呼ぶ。
	FUNCTION_PREFIX void PushSolid();
	FUNCTION_PREFIX void PushRegular();
	FUNCTION_PREFIX void PushBrands();
	FUNCTION_PREFIX void Pop();

	inline std::string UnicodeToUtf8(unsigned int codepoint)
	{
		const auto  tail = [&](int shift) { return static_cast<char>(0x80 | ((codepoint >> shift) & 0x3F)); };
		std::string out;
		if (codepoint < 0x80) {
			out += static_cast<char>(codepoint);
		} else if (codepoint < 0x800) {
			out += static_cast<char>(0xC0 | (codepoint >> 6));
			out += tail(0);
		} else if (codepoint < 0x10000) {
			out += static_cast<char>(0xE0 | (codepoint >> 12));
			out += tail(6);
			out += tail(0);
		} else if (codepoint < 0x110000) {
			out += static_cast<char>(0xF0 | (codepoint >> 18));
			out += tail(12);
			out += tail(6);
			out += tail(0);
		}
		return out;
	}
}
