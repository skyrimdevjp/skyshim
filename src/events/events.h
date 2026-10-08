#pragma once
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace RE { class TESForm; class GFxValue; class BGSBaseAlias; class ActiveEffect; }

// Phase 6: Papyrus event registrations (ModEvent / Menu / Key) and their dispatch to the Papyrus VM.
namespace skyshim::events
{
	void RegisterModEvent(RE::TESForm* a_form, const std::string& a_event, const std::string& a_callback);
	void UnregisterModEvent(RE::TESForm* a_form, const std::string& a_event);
	void SendModEvent(RE::TESForm* a_sender, const std::string& a_event, const std::string& a_str, float a_num);

	void RegisterMenu(RE::TESForm* a_form, const std::string& a_menu);
	void UnregisterMenu(RE::TESForm* a_form, const std::string& a_menu);

	void RegisterKey(RE::TESForm* a_form, std::int32_t a_key);
	void UnregisterKey(RE::TESForm* a_form, std::int32_t a_key);

	// 登録先のオブジェクトの Papyrus のハンドル(0 は無効)。Alias と ActiveMagicEffect のスクリプトからの登録に使う。
	std::uint64_t HandleOf(RE::TESForm* a_form);
	std::uint64_t HandleOf(RE::BGSBaseAlias* a_alias);
	std::uint64_t HandleOf(RE::ActiveEffect* a_effect);

	// ハンドルでの登録と解除(Form 用の関数と同じ登録表を使う)。
	void RegisterModEvent(std::uint64_t a_handle, const std::string& a_event, const std::string& a_callback);
	void UnregisterModEvent(std::uint64_t a_handle, const std::string& a_event);
	void UnregisterAllModEvents(std::uint64_t a_handle);
	void RegisterMenu(std::uint64_t a_handle, const std::string& a_menu);
	void UnregisterMenu(std::uint64_t a_handle, const std::string& a_menu);
	void UnregisterAllMenus(std::uint64_t a_handle);
	void RegisterKey(std::uint64_t a_handle, std::int32_t a_key);
	void UnregisterKey(std::uint64_t a_handle, std::int32_t a_key);
	void UnregisterAllKeys(std::uint64_t a_handle);
	// 照準の対象が変わったときの OnCrosshairRefChange(ObjectReference)。対象は毎フレーム調べる(1.5.97 だけ)。
	void RegisterCrosshairRef(std::uint64_t a_handle);
	void UnregisterCrosshairRef(std::uint64_t a_handle);

	// ModEvent.Create / Push* / Send で作るイベント。積んだ値だけを、そのまま引数にして送る(イベント名は渡さない)。
	using ModEventArg = std::variant<bool, std::int32_t, float, std::string, RE::TESForm*>;
	void SendCustomModEvent(const std::string& a_event, const std::vector<ModEventArg>& a_args);

	// キーがいま押されているか(SKSE のキー番号)と、押されているキーの一覧(番号の順)。
	bool IsKeyPressed(std::int32_t a_key);
	std::vector<std::int32_t> PressedKeys();

	// Remap mode (MCM key mapping): the next key press is delivered to a_target.EndRemapMode(keyCode) on the main thread.
	void StartRemap(const RE::GFxValue& a_target);

	// 最後に押した(a_isDown が真)、または離したキーの番号(SKSE のキー番号。無ければ 0)。
	std::int32_t LastKeycode(bool a_isDown);
	// 最後に押した、または離したキーの操作名。
	std::string LastControl(bool a_isDown);
	// 操作名に割り当てられたキーの番号(割り当てが無ければ -1)。a_device: 0 = キーボード、1 = マウス、2 = ゲームパッド。
	std::int32_t MappedKey(const std::string& a_control, std::int32_t a_device, std::int32_t a_context);
	// キー番号に割り当てられた操作名(ゲームプレイ時)。割り当てが無ければ空。
	std::string MappedControl(std::int32_t a_keycode);

	// Adds the menu-open/close and input event sinks. Call once, when the main menu is open.
	void InstallSinks();
	// メニュー・キー・MOD イベントの登録を、セーブに保存し、ロードで戻す(co-save の SKSE 本体の領域)。プラグインの読み込みの前に呼ぶ。
	void InstallSerialization();
	// 確認用: いまの登録の一覧(「menu:名前=数 key:番号=数 modevent:名前=数」)。
	std::string DescribeRegistrations();

	// 診断用のログ出力先(skyshim.log)。
	void SetLog(void (*a_log)(const char*, ...));
}
