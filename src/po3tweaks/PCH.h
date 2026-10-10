#pragma once
// powerofthree's Tweaks 1.16.0(powerofthree、MIT。src/po3tweaks/LICENSE)を Skyshim に取り込んだもの。このファイルは、元の src/PCH.h に当たる。
// 元との違い:
// - ログ(logger::)は、Engine Fixes と共有の spdlog の既定のロガーではなく、po3 Tweaks 専用のロガー(po3_Tweaks.log)に書く(po3tweaks.cpp)。
// - 中継メモリ(Trampoline)は、CommonLib の共有のもの(SKSE::GetTrampoline。取り込んだ Engine Fixes が使う)ではなく、専用のもの(po3tweaks::GetTrampoline)を使う。
//   共有のものに create をもう一度呼ぶと、Engine Fixes が確保した領域が解放されるため。
// - ClibUtil(powerof3、MIT)の ini と string の関数は、使う分だけ clib.h に持つ。SimpleIni は vcpkg のもの。

#define WIN32_LEAN_AND_MEAN
#define NOMMNOSOUND

#include "RE/Skyrim.h"
#include "REX/REX/Singleton.h"
#include "SKSE/SKSE.h"

#include <boost/unordered/unordered_flat_map.hpp>
#include <boost/unordered/unordered_flat_set.hpp>
#include <spdlog/spdlog.h>
#include <xbyak/xbyak.h>

#include "clib.h"

namespace po3tweaks
{
	// po3 Tweaks 専用のロガー(po3tweaks.cpp で作る。作る前は、何も書かない)。
	spdlog::logger* Logger();

	// po3 Tweaks 専用の中継メモリ(元の SKSE::AllocTrampoline(450) に当たる)。
	SKSE::Trampoline& GetTrampoline();

	// Papyrus の関数の登録(元の SKSE::GetPapyrusInterface()->Register に当たる)。
	void RegisterPapyrus(bool (*a_fn)(RE::BSScript::Internal::VirtualMachine*));
}

// powerof3 版の CommonLibSSE の RE::DebugNotification は、CommonLibSSE-NG では RE::SendHUDMessage::ShowHUDMessage(同じ ID 52050 の関数)。
namespace RE
{
	inline void DebugNotification(const char* a_notification, const char* a_soundToPlay = nullptr, bool a_cancelIfAlreadyQueued = true)
	{
		SendHUDMessage::ShowHUDMessage(a_notification, a_soundToPlay, a_cancelIfAlreadyQueued);
	}
}

namespace logger
{
#define PO3TWEAKS_LOG_FN(a_name)                                                         \
	template <class... Args>                                                             \
	void a_name(spdlog::format_string_t<Args...> a_fmt, Args&&... a_args)                \
	{                                                                                    \
		if (auto* log = po3tweaks::Logger()) log->a_name(a_fmt, std::forward<Args>(a_args)...); \
	}
	PO3TWEAKS_LOG_FN(trace)
	PO3TWEAKS_LOG_FN(debug)
	PO3TWEAKS_LOG_FN(info)
	PO3TWEAKS_LOG_FN(warn)
	PO3TWEAKS_LOG_FN(error)
	PO3TWEAKS_LOG_FN(critical)
#undef PO3TWEAKS_LOG_FN
}

namespace string = clib_util::string;
namespace ini = clib_util::ini;

using namespace std::literals;

template <class K, class D, class H = boost::hash<K>, class KEqual = std::equal_to<K>>
using FlatMap = boost::unordered_flat_map<K, D, H, KEqual>;

template <class K, class H = boost::hash<K>, class KEqual = std::equal_to<K>>
using FlatSet = boost::unordered_flat_set<K, H, KEqual>;

struct string_hash
{
	using is_transparent = void;

	std::size_t operator()(const char* str) const
	{
		return boost::hash<std::string_view>{}(str);
	}

	std::size_t operator()(std::string_view str) const
	{
		return boost::hash<std::string_view>{}(str);
	}

	std::size_t operator()(const std::string& str) const
	{
		return boost::hash<std::string>{}(str);
	}
};

template <class D>
using StringMap = FlatMap<std::string, D, string_hash, std::equal_to<>>;

namespace stl
{
	using namespace SKSE::stl;

	void asm_replace(std::uintptr_t a_from, std::size_t a_size, std::uintptr_t a_to);

	template <class T>
	void asm_replace(std::uintptr_t a_from)
	{
		asm_replace(a_from, T::size, reinterpret_cast<std::uintptr_t>(T::func));
	}

	template <class T, std::size_t N = 5>
	void write_thunk_call(std::uintptr_t a_src)
	{
		auto& trampoline = po3tweaks::GetTrampoline();  // Skyshim: 元は SKSE::GetTrampoline()
		T::func = trampoline.write_call<N>(a_src, T::thunk);
	}

	template <class F, std::size_t offset, class T>
	void write_vfunc()
	{
		REL::Relocation<std::uintptr_t> vtbl{ F::VTABLE[offset] };
		T::func = vtbl.write_vfunc(T::idx, T::thunk);
	}

	template <class F, class T>
	void write_vfunc()
	{
		write_vfunc<F, 0, T>();
	}
}

// Skyshim: SE 用のビルド(1.5.97)だけに入れる(CMakeLists.txt)。AE 側の ID は 1.6 用で、1.7.104 では確かめていない。
#ifdef SKYRIM_AE
#	define RELOCATION_ID(se, ae) REL::ID(ae)
#	define OFFSET(se, ae) ae
#	define OFFSET_3(se, ae, vr) ae
#elif SKYRIMVR
#	define RELOCATION_ID(se, ae) REL::ID(se)
#	define OFFSET(se, ae) se
#	define OFFSET_3(se, ae, vr) vr
#else
#	define RELOCATION_ID(se, ae) REL::ID(se)
#	define OFFSET(se, ae) se
#	define OFFSET_3(se, ae, vr) se
#endif

#define DLLEXPORT __declspec(dllexport)

#include "Version.h"
