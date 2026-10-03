#pragma once
// Skyrim LE のメニュー、入力、設定、イベント、ファイル読み込みの型(Skyshim が使う最小限)。
// 参照元は SKSE 1.7.3 の GameMenus.h / GameInput.h / GameSettings.h / GameEvents.h / GameStreams.h / GameTypes.h / GameData.h。
#include "types.h"
#include "scaleform.h"

#include <cstring>

namespace skyshim::le::game
{
	// ---- 配列(ゲームの tArray: 要素の並び、容量、個数)----
	template <class T>
	struct tArray
	{
		T*     entries;   // 00
		UInt32 capacity;  // 04
		UInt32 count;     // 08
	};

	// ---- イベントの配信(ゲームの EventDispatcher)と受け口(BSTEventSink)----
	enum EventResult : UInt32 { kEvent_Continue = 0, kEvent_Abort };

	template <class Event, class Arg = Event>
	class EventDispatcher
	{
	public:
		class Sink
		{
		public:
			virtual ~Sink() {}
			virtual EventResult ReceiveEvent(Arg* a_event, EventDispatcher* a_dispatcher) = 0;
		};

		// 配信側のメンバー関数は、型が違っても同じ実体(SKSE も同じ 1 つのアドレスを使う)。
		void AddEventSink(Sink* a_sink) { (this->*MemberFn<void (EventDispatcher::*)(Sink*)>(0x006E3E30))(a_sink); }
		void RemoveEventSink(Sink* a_sink) { (this->*MemberFn<void (EventDispatcher::*)(Sink*)>(0x008CE0C0))(a_sink); }
		void SendEvent(Arg* a_event) { (this->*MemberFn<void (EventDispatcher::*)(Arg*)>(0x006EBC10))(a_event); }

		UInt8 raw[0x30];  // 00: lock(8)、受け口の配列(0x0C ×3)、状態(1)
	};

	// ---- メニュー ----
	struct MenuOpenCloseEvent
	{
		BSFixedString menuName;  // 00
		bool          opening;   // 04
	};

	// メニュー 1 つ(FxDelegateHandler : GRefCountBase を継承。vtable、参照カウント、view の順)。
	class IMenu
	{
	public:
		void**        vtbl;      // 00
		SInt32        refCount;  // 04
		GFxMovieView* view;      // 08
		UInt8         unk0C;     // 0C
		UInt8         pad0D[3];
		UInt32        flags;     // 10
	};

	// メニューの登録簿(tHashSet<MenuTableItem, BSFixedString>)。項目の鍵は名前の共有文字列のポインタ。
	struct MenuTableItem
	{
		BSFixedString name;             // 00
		IMenu*        menuInstance;     // 04(開いていなければ 0)
		void*         menuConstructor;  // 08
	};
	struct MenuTableEntry
	{
		MenuTableItem   item;  // 00
		MenuTableEntry* next;  // 0C(0 なら空き。鎖の終わりは eolPtr)
	};
	struct MenuTable
	{
		UInt32          unk000;      // 00
		UInt32          size;        // 04(2 のべき乗)
		UInt32          freeCount;   // 08
		UInt32          freeOffset;  // 0C
		MenuTableEntry* eolPtr;      // 10
		UInt32          unk014;      // 14
		MenuTableEntry* entries;     // 18
	};

	inline void CRC32_Calc4(UInt32* a_out, UInt32 a_data) { FuncAt<void(__cdecl*)(UInt32*, UInt32)>(0x00A4A570)(a_out, a_data); }

	class MenuManager
	{
	public:
		UInt32                                  unk000;                        // 000
		EventDispatcher<MenuOpenCloseEvent>     menuOpenCloseEventDispatcher;  // 004
		UInt8                                   pad034[0x094 - 0x034];         // 034(モード変更などの配信、メニューの積み重ね)
		tArray<IMenu*>                          menuStack;                     // 094
		UInt32                                  unk0A0;                        // 0A0
		MenuTable                               menuTable;                     // 0A4

		static MenuManager* GetSingleton() { return *reinterpret_cast<MenuManager**>(0x012E3548); }

		bool IsMenuOpen(BSFixedString* a_name) { return (this->*MemberFn<bool (MenuManager::*)(BSFixedString*)>(0x00A5CE90))(a_name); }

		// 名前からメニューを探す(SKSE の tHashSet::Find と同じ手順)。
		IMenu* GetMenu(BSFixedString* a_name)
		{
			if (!a_name->data || !menuTable.entries || !menuTable.size) return nullptr;
			UInt32 hash = 0;
			CRC32_Calc4(&hash, reinterpret_cast<UInt32>(a_name->data));
			auto* entry = &menuTable.entries[hash & (menuTable.size - 1)];
			if (!entry->next) return nullptr;
			while (entry->item.name.data != a_name->data) {
				entry = entry->next;
				if (!entry || entry == menuTable.eolPtr) return nullptr;
			}
			return entry->item.menuInstance;
		}
		GFxMovieView* GetMovieView(BSFixedString* a_name) { auto* m = GetMenu(a_name); return m ? m->view : nullptr; }
	};
	static_assert(offsetof(MenuManager, menuTable) == 0x0A4);

	// メニューへのメッセージ(開く、閉じる、更新)。
	enum UIMessageType : UInt32 { kMessage_Refresh = 0, kMessage_Open = 1, kMessage_Close = 3 };
	class UIManager
	{
	public:
		static UIManager* GetSingleton() { return *reinterpret_cast<UIManager**>(0x012E35E4); }
		void AddMessage(BSFixedString* a_menuName, UInt32 a_msgID, void* a_objData)
		{
			(this->*MemberFn<void (UIManager::*)(BSFixedString*, UInt32, void*)>(0x00431B00))(a_menuName, a_msgID, a_objData);
		}
	};

	// ---- 入力 ----
	enum DeviceType : UInt32 { kDeviceType_Keyboard = 0, kDeviceType_Mouse = 1, kDeviceType_Gamepad = 2 };

	class InputEventDispatcher;
	// 入力イベント(ボタン、マウス移動、文字など)。ButtonEvent は、この後ろに操作名(0x10)、keyMask(0x14)、flags(0x18)、timer(0x1C)が続く。
	class InputEvent
	{
	public:
		enum : UInt32 { kEventType_Button = 0, kEventType_MouseMove, kEventType_Char, kEventType_Thumbstick, kEventType_DeviceConnect, kEventType_Kinect };

		virtual ~InputEvent();
		virtual bool           IsIDEvent();
		virtual BSFixedString* GetControlID();

		UInt32      deviceType;  // 04
		UInt32      eventType;   // 08
		InputEvent* next;        // 0C
	};
	struct ButtonEvent : InputEvent
	{
		BSFixedString controlID;  // 10
		UInt32        keyMask;    // 14
		UInt32        flags;      // 18(押している間は 0 以外)
		float         timer;      // 1C(押し続けた秒数)

		bool IsDown() const { return flags != 0 && timer == 0.0f; }
		bool IsUp() const { return flags == 0 && timer != 0.0f; }
	};
	static_assert(sizeof(ButtonEvent) == 0x20);

	class BSInputDevice
	{
	public:
		virtual UInt32 Unk_01();
		virtual void   Unk_02(float);
		virtual void   Unk_03();
		virtual bool   IsEnabled();
	};
	class InputEventDispatcher : public EventDispatcher<InputEvent, InputEvent*>
	{
	public:
		UInt32         unk030;    // 030
		BSInputDevice* keyboard;  // 034
		BSInputDevice* mouse;     // 038
		BSInputDevice* gamepad;   // 03C

		bool IsGamepadEnabled() { return gamepad && gamepad->IsEnabled(); }
	};
	inline InputEventDispatcher* TheInputEventDispatcher() { return *reinterpret_cast<InputEventDispatcher**>(0x01B2E724); }

	// 操作名とキーの対応表(場面ごと)。
	class InputManager
	{
	public:
		enum : UInt32 { kContext_Gameplay = 0, kContext_MenuMode = 1, kContextCount = 17 };
		struct Mapping
		{
			BSFixedString name;       // 00
			UInt32        buttonID;   // 04
			UInt32        sortIndex;  // 08
			UInt32        unk0C;      // 0C
		};
		struct InputContext
		{
			tArray<Mapping> keyboardMap;  // 00
			tArray<Mapping> mouseMap;     // 0C
			tArray<Mapping> gamepadMap;   // 18
		};

		UInt8         pad00[0x34];               // 00
		InputContext* context[kContextCount];    // 34
		UInt8         pad78[0x20];               // 78
		UInt8         allowTextInput;            // 98(文字入力を許している数)
		UInt8         pad99[3];

		static InputManager* GetSingleton() { return *reinterpret_cast<InputManager**>(0x012E7458); }

		// 操作名に割り当てられたボタン。無ければ 0xFF。
		UInt32 GetMappedKey(const char* a_name, UInt32 a_device, UInt32 a_context)
		{
			if (a_context >= kContextCount || !context[a_context] || !a_name) return 0xFF;
			const auto& map = a_device == kDeviceType_Mouse ? context[a_context]->mouseMap : a_device == kDeviceType_Gamepad ? context[a_context]->gamepadMap : context[a_context]->keyboardMap;
			for (UInt32 i = 0; i < map.count; ++i)
				if (map.entries[i].name.data && _stricmp(map.entries[i].name.data, a_name) == 0) return map.entries[i].buttonID;
			return 0xFF;
		}
		// ボタンに割り当てられた操作名。無ければ空。
		const char* GetMappedControl(UInt32 a_buttonID, UInt32 a_device, UInt32 a_context)
		{
			if (a_buttonID == 0xFF || a_context >= kContextCount || !context[a_context]) return nullptr;
			const auto& map = a_device == kDeviceType_Mouse ? context[a_context]->mouseMap : a_device == kDeviceType_Gamepad ? context[a_context]->gamepadMap : context[a_context]->keyboardMap;
			for (UInt32 i = 0; i < map.count; ++i)
				if (map.entries[i].buttonID == a_buttonID) return map.entries[i].name.data;
			return nullptr;
		}
	};
	static_assert(sizeof(InputManager) == 0x9C);

	// 割り当て変更の最中かの印(ゲームが、その間は操作をメニューに渡さない)。
	inline bool* PlayerControlsRemapMode() { auto* p = *reinterpret_cast<UInt8**>(0x012E7454); return p ? reinterpret_cast<bool*>(p + 0x40) : nullptr; }
	inline bool* MenuControlsRemapMode() { auto* p = *reinterpret_cast<UInt8**>(0x01B10D5C); return p ? reinterpret_cast<bool*>(p + 0x42) : nullptr; }

	// ---- INI 設定 ----
	class Setting
	{
	public:
		enum : UInt32 { kType_Unknown = 0, kType_Integer, kType_Float, kType_String, kType_Bool, kType_ID6, kType_ID };

		void** vtbl;  // 00
		union { UInt32 u32; SInt32 s32; float f32; UInt8 u8; char* s; } data;  // 04
		char* name;   // 08

		UInt32 GetType() const
		{
			if (!name) return kType_Unknown;
			switch (name[0]) {
			case 'b': return kType_Bool;
			case 'i': return kType_Integer;
			case 'f': return kType_Float;
			case 'S': case 's': return kType_String;
			case 'r': return kType_ID6;
			case 'a': return kType_ID;
			default: return kType_Unknown;
			}
		}
		bool GetDouble(double* a_out) const
		{
			switch (GetType()) {
			case kType_Integer: *a_out = data.s32; return true;
			case kType_Float: *a_out = data.f32; return true;
			case kType_Bool: *a_out = data.u8 ? 1 : 0; return true;
			case kType_ID6: *a_out = data.u32 >> 8; return true;
			case kType_ID: *a_out = data.u32; return true;
			default: return false;
			}
		}
		bool SetDouble(double a_value)
		{
			switch (GetType()) {
			case kType_Integer: data.s32 = static_cast<SInt32>(a_value); return true;
			case kType_Float: data.f32 = static_cast<float>(a_value); return true;
			case kType_Bool: data.u8 = a_value != 0 ? 1 : 0; return true;
			case kType_ID6: data.u32 = static_cast<UInt32>(a_value) << 8; return true;
			case kType_ID: data.u32 = static_cast<UInt32>(a_value); return true;
			default: return false;
			}
		}
	};
	class SettingCollectionList
	{
	public:
		Setting* Get(const char* a_name)
		{
			Setting* out = nullptr;
			return (this->*MemberFn<bool (SettingCollectionList::*)(const char*, Setting**)>(0x005263E0))(a_name, &out) ? out : nullptr;
		}
	};
	// Skyrim.ini、SkyrimPrefs.ini の順に探す(SKSE の GetINISetting)。
	inline Setting* GetINISetting(const char* a_name)
	{
		auto* ini = *reinterpret_cast<SettingCollectionList**>(0x01B97F14);
		auto* prefs = *reinterpret_cast<SettingCollectionList**>(0x01B8FAF8);
		Setting* s = ini ? ini->Get(a_name) : nullptr;
		if (!s && prefs) s = prefs->Get(a_name);
		return s;
	}

	// ---- フォームの検索 ----
	inline TESForm* LookupFormByID(UInt32 a_formID) { return FuncAt<TESForm*(__cdecl*)(UInt32)>(0x00451A30)(a_formID); }

	// ---- ファイルの読み込み(BSA の中も含む。BSResourceNiBinaryStream)----
	class BSResourceNiBinaryStream
	{
	public:
		explicit BSResourceNiBinaryStream(const char* a_path) { (this->*MemberFn<BSResourceNiBinaryStream* (BSResourceNiBinaryStream::*)(const char*, UInt32, UInt32)>(0x00AC6790))(a_path, 0, 0); }
		~BSResourceNiBinaryStream() { (this->*MemberFn<void (BSResourceNiBinaryStream::*)()>(0x00AC69B0))(); }
		bool   IsValid() { return (this->*MemberFn<bool (BSResourceNiBinaryStream::*)()>(0x00AC6400))(); }
		UInt32 Read(void* a_dst, UInt32 a_len) { return (this->*MemberFn<UInt32 (BSResourceNiBinaryStream::*)(void*, UInt32)>(0x00AC6410))(a_dst, a_len); }

		UInt8 raw[0x40];  // 本体は 0x20(vtable、readFn/writeFn、unk10/14、offset)。余裕を持たせる
	};

	// ---- Scaleform の翻訳表(BSScaleformTranslator の tHashSet<TranslationTableItem, const wchar_t*>)----
	struct TranslationTableItem
	{
		wchar_t* key;          // 00
		wchar_t* translation;  // 04
	};
	struct TranslationEntry
	{
		TranslationTableItem item;  // 00
		TranslationEntry*    next;  // 08
	};
	struct TranslationTable
	{
		UInt32            unk000;      // 00
		UInt32            size;        // 04
		UInt32            freeCount;   // 08
		UInt32            freeOffset;  // 0C
		TranslationEntry* eolPtr;      // 10
		UInt32            unk014;      // 14
		TranslationEntry* entries;     // 18
	};
	class BSScaleformTranslator
	{
	public:
		UInt8            pad000[0x14];  // 00
		TranslationTable translations;  // 14
	};
	// 大文字と小文字を区別したまま、共有の文字列にする(翻訳表の鍵と値は、このポインタで比べられる)。
	inline void GetCachedString(wchar_t** a_out, wchar_t* a_in) { FuncAt<void(__cdecl*)(wchar_t**, wchar_t*)>(0x00A51800)(a_out, a_in); }

	class GFxStateBag
	{
	public:
		virtual GFxStateBag* GetStateBagImpl();
		virtual ~GFxStateBag();
		virtual void  SetState(UInt32 a_type, void* a_ptr);
		virtual void* GetStateAddRef(UInt32 a_type);  // 03

		enum : UInt32 { kInterface_Translator = 3 };
		BSScaleformTranslator* GetTranslator() { return static_cast<BSScaleformTranslator*>(GetStateAddRef(kInterface_Translator)); }
	};
	class GFxLoader
	{
	public:
		UInt32       unk00;     // 00
		GFxStateBag* stateBag;  // 04

		static GFxLoader* GetSingleton() { return *reinterpret_cast<GFxLoader**>(0x01B2E9B0); }
	};
}
