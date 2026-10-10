#include "PCH.h"

#include "Fixes/MorphLimit.h"
#include "Fixes/MoverLimit.h"
#include "Fixes/ReplaceStaticArray.h"
#include "Settings.h"
#include "Shared/Relocation/Module.h"
#include "Shared/SKSE/Interfaces.h"
#include "Shared/Utility/Log.h"
#include "Shared/Utility/Trampoline.h"



// Skyshim: 元は static なし。Skyshim では、取り込んだ KernalsEgg のプラグイン(Scrambled Bugs、Actor Limit Fix)が同じ名前の関数を持つので、ファイルの中だけの関数にする。
static void Settings()
{
	auto& settings = ActorLimitFix::Settings::GetSingleton();

	Utility::Log::Information("Initializing...\n{}", settings.Serialize().dump(1, '\t'));

	if (settings.fixes.replaceStaticArray)
	{
		ActorLimitFix::Fixes::ReplaceStaticArray::Fix(settings.fixes.replaceStaticArray);
	}

	ActorLimitFix::Fixes::MorphLimit::Fix(settings.fixes.morphLimit, settings.fixes.replaceStaticArray);
	ActorLimitFix::Fixes::MoverLimit::Fix(settings.fixes.moverLimit);

	Utility::Log::Information("Initialized.\n{}", settings.Serialize().dump(1, '\t'));

	Utility::Trampoline::GetSingleton().Commit();
}

// Skyshim: 元は SKSE プラグインの公開関数 SKSEPlugin_Query。skyshim.dll から公開しないように名前を変え、Skyshim の内蔵のプラグインとして呼ぶ(actorlimitfix.cpp)。
extern "C" bool __cdecl ActorLimitFix_SKSEPlugin_Query(SKSE::Interface* queryInterface, SKSE::PluginInfo* pluginInfo)
{
	static std::string name = Relocation::Plugin::GetSingleton().GetPath().stem().string();

	pluginInfo->infoVersion = SKSE::PluginInfo::kVersion;
	pluginInfo->name        = name.c_str();
	pluginInfo->version     = 5;

	if (queryInterface->IsEditor())
	{
		Utility::Log::Critical("Loading in editor.");

		return false;
	}

	auto runtimeVersion = queryInterface->RuntimeVersion();

	if (runtimeVersion < Relocation::Version(1, 5, 39, 0))
	{
		Utility::Log::Critical(
			"Unsupported runtime version, {}.{}.{}.{}.",
			runtimeVersion.major,
			runtimeVersion.minor,
			runtimeVersion.revision,
			runtimeVersion.build);

		return false;
	}

	return true;
}

// Skyshim: 元は SKSEPlugin_Load(同上)。
extern "C" bool __cdecl ActorLimitFix_SKSEPlugin_Load(SKSE::Interface* loadInterface)
{
	SKSE::Cache::GetSingleton().Initialize(loadInterface);

	Settings();

	return true;
}
