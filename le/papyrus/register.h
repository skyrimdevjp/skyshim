#pragma once
// Papyrus のネイティブ関数の登録(Skyrim LE)。WinMain の前に Install を呼ぶ。
namespace skyshim::le::game { class VMClassRegistry; }

namespace skyshim::le::papyrus
{
	bool Install(void (*a_log)(const char*, ...));

	// UI.*(ui_api.cpp)と、装備まわり(equip_api.cpp)。RegisterAll から呼ぶ。
	void RegisterUI(game::VMClassRegistry* a_registry);
	void RegisterEquip(game::VMClassRegistry* a_registry);
}
