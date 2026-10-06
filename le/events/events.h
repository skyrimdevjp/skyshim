#pragma once
// Papyrus のイベント(ModEvent、メニューの開閉、キー)の登録と配信、キー番号の変換(Skyrim LE)。SE 版の src/events/events.h と同じ構成。
#include <cstdint>
#include <string>

namespace skyshim::le::game { class TESForm; class GFxValue; }

namespace skyshim::le::events
{
	using game::TESForm;

	void RegisterModEvent(TESForm* a_form, const std::string& a_event, const std::string& a_callback);
	void UnregisterModEvent(TESForm* a_form, const std::string& a_event);
	void UnregisterAllModEvents(TESForm* a_form);
	void SendModEvent(TESForm* a_sender, const std::string& a_event, const std::string& a_str, float a_num);

	void RegisterMenu(TESForm* a_form, const std::string& a_menu);
	void UnregisterMenu(TESForm* a_form, const std::string& a_menu);
	void UnregisterAllMenus(TESForm* a_form);

	void RegisterKey(TESForm* a_form, std::int32_t a_key);
	void UnregisterKey(TESForm* a_form, std::int32_t a_key);
	void UnregisterAllKeys(TESForm* a_form);

	// 割り当て変更(MCM のキー設定): 次に押されたキーを a_target.EndRemapMode(keyCode) に渡す。
	void StartRemap(game::GFxValue& a_target);

	// 最後に押した(a_isDown が真)、または離したキーの番号(SKSE のキー番号)と操作名。
	std::int32_t LastKeycode(bool a_isDown);
	std::string  LastControl(bool a_isDown);
	// 操作名に割り当てられたキーの番号(無ければ -1)。a_device: 0 = キーボード、1 = マウス、2 = ゲームパッド。
	std::int32_t MappedKey(const std::string& a_control, std::int32_t a_device, std::int32_t a_context);
	// キー番号に割り当てられた操作名(ゲームプレイ時)。無ければ空。
	std::string MappedControl(std::int32_t a_keycode);

	// Skyshim の中の機能が、メニューの開閉を受け取る(メインスレッドで呼ばれる)。Install の前に登録する。
	using MenuListener = void (*)(const char* a_menu, bool a_opening);
	void AddMenuListener(MenuListener a_listener);

	// メニューの開閉と入力の受け口を登録する(SKSE と同じく PlayerControls の構築の直後)。
	bool Install(void (*a_log)(const char*, ...));
}
