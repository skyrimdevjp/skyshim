#pragma once
// Papyrus のイベント(ModEvent、メニューの開閉、キー、照準の対象、カメラ)の登録と配信、キー番号の変換(Skyrim LE)。SE 版の src/events/events.h と同じ構成。
// 登録の相手は、ハンドル(IObjectHandlePolicy::Create の値)で表す。フォームは HandleOf(form)、Alias と ActiveMagicEffect は
// HandleOf(ポインター, 型 ID)で作る(SKSE 1.7.3 と同じく、Alias は 0x88、ActiveMagicEffect は 0x8B)。
#include <cstdint>
#include <string>
#include <vector>

namespace skyshim::le::game { class TESForm; class GFxValue; }

namespace skyshim::le::events
{
	using game::TESForm;
	using Handle = std::uint64_t;

	Handle HandleOf(TESForm* a_form);
	Handle HandleOf(void* a_object, std::uint32_t a_typeID);

	void RegisterModEvent(Handle a_handle, const std::string& a_event, const std::string& a_callback);
	void UnregisterModEvent(Handle a_handle, const std::string& a_event);
	void UnregisterAllModEvents(Handle a_handle);
	// a_sender は、受け取る関数の最後の引数(送信元の Form)。Alias から送るとそのクエスト、ActiveMagicEffect から送ると None(SKSE と同じ)。
	void SendModEvent(TESForm* a_sender, const std::string& a_event, const std::string& a_str, float a_num);

	void RegisterMenu(Handle a_handle, const std::string& a_menu);
	void UnregisterMenu(Handle a_handle, const std::string& a_menu);
	void UnregisterAllMenus(Handle a_handle);

	void RegisterKey(Handle a_handle, std::int32_t a_key);
	void UnregisterKey(Handle a_handle, std::int32_t a_key);
	void UnregisterAllKeys(Handle a_handle);

	// 照準の対象が変わると OnCrosshairRefChange(ObjectReference ref)、カメラの状態が変わると OnPlayerCameraState(int old, int new)。
	void RegisterCrosshairRef(Handle a_handle);
	void UnregisterCrosshairRef(Handle a_handle);
	void RegisterCameraState(Handle a_handle);
	void UnregisterCameraState(Handle a_handle);

	// ModEvent.Create〜Send(引数を自由に並べる ModEvent)。a_args の並びのまま、登録した関数に渡す。
	struct ModEventArg
	{
		enum Kind { kInt, kFloat, kBool, kString, kForm } kind = kInt;
		std::int32_t i = 0;
		float        f = 0;
		bool         b = false;
		std::string  s;
		TESForm*     form = nullptr;
	};
	void SendCustomModEvent(const std::string& a_event, const std::vector<ModEventArg>& a_args);

	// 照準の対象(無ければ nullptr)と、カメラの状態の番号(SKSE と同じ。0 = 一人称、9 = 三人称、無ければ -1)。
	TESForm*     CrosshairRef();
	std::int32_t CameraState();

	// 割り当て変更(MCM のキー設定): 次に押されたキーを a_target.EndRemapMode(keyCode) に渡す。
	void StartRemap(game::GFxValue& a_target);

	// 最後に押した(a_isDown が真)、または離したキーの番号(SKSE のキー番号)と操作名。
	std::int32_t LastKeycode(bool a_isDown);
	std::string  LastControl(bool a_isDown);
	// 操作名に割り当てられたキーの番号(無ければ -1)。a_device: 0 = キーボード、1 = マウス、2 = ゲームパッド。
	std::int32_t MappedKey(const std::string& a_control, std::int32_t a_device, std::int32_t a_context);
	// キー番号に割り当てられた操作名(ゲームプレイ時)。無ければ空。
	std::string MappedControl(std::int32_t a_keycode);
	// いま押されているキー(SKSE のキー番号。押した順)。
	std::vector<std::int32_t> PressedKeys();

	// Skyshim の中の機能が、メニューの開閉を受け取る(メインスレッドで呼ばれる)。Install の前に登録する。
	using MenuListener = void (*)(const char* a_menu, bool a_opening);
	void AddMenuListener(MenuListener a_listener);

	// メニューの開閉と入力の受け口を登録する(SKSE と同じく PlayerControls の構築の直後)。照準の対象の割り込みも設置する。
	bool Install(void (*a_log)(const char*, ...));
}
