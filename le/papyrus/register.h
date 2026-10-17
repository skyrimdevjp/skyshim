#pragma once
// Papyrus のネイティブ関数の登録(Skyrim LE)。WinMain の前に Install を呼ぶ。
namespace skyshim::le::game { class VMClassRegistry; }

namespace skyshim::le::papyrus
{
	bool Install(void (*a_log)(const char*, ...));

	// UI.*(ui_api.cpp)と、装備まわり(equip_api.cpp)と、MOD(SOS、ECE、SexLab、XPMSE など)が使う SKSE の関数(skse_api.cpp)。RegisterAll から呼ぶ。
	void RegisterUI(game::VMClassRegistry* a_registry);
	void RegisterEquip(game::VMClassRegistry* a_registry);
	void RegisterSkse(game::VMClassRegistry* a_registry);

	// skse_api.cpp の準備(データの読み込みの通知を受け取る)。Install から、プラグインの読み込みの前に呼ぶ。
	void InstallSkse(void (*a_log)(const char*, ...));
	// 自己確認(skse_api.cpp): データの読み込みのあと、フォームの配置を読む関数を、バニラのフォームで試して結果をログに書く。
	void SelfCheck();
}
