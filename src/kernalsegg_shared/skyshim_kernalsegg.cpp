// skyshim_kernalsegg.dll: 取り込んだ KernalsEgg のプラグイン(Scrambled Bugs、Actor Limit Fix)を入れる DLL。skyshim.dll と同じフォルダに置き、
// Skyshim がプラグインの読み込みの時点で読み込む(scrambledbugs.cpp、actorlimitfix.cpp)。SKSE プラグインではない(SKSEPlugin_* を持たない)。
//
// skyshim.dll に直接入れない理由: 取り込んだソースは、アドレスを名前空間の変数(Addresses.h の inline const std::uintptr_t)で持ち、
// DLL の静的な初期化の時点で Address Library を開く。skyshim.dll はローダーがゲームを止めたまま入れるので、その時点では MO2 の仮想フォルダ(usvfs)が
// まだ働いておらず、MOD の中の Address Library が見えない(問題 61)。元の DLL と同じく、プラグインを読み込む時点で読み込めば、仮想フォルダが働いている。
//
// 公開する関数は skyshim_kernalsegg.def。取り込んだソースの入口(<名前>_SKSEPlugin_Query、<名前>_SKSEPlugin_Load)を、そのまま公開する。
#include <windows.h>
#include <shlobj.h>

#include <filesystem>

#include "../user_dir.h"

#pragma comment(lib, "shell32.lib")

namespace
{
	// Skyshim のログのフォルダ(<ドキュメント>\My Games\Skyrim Special Edition\Skyshim。runtime.cpp の OpenLog と同じ)。
	std::filesystem::path LogDir()
	{
		if (const auto test = skyshim::TestUserDir(L"Documents"); !test.empty()) return test / L"My Games" / L"Skyrim Special Edition" / L"Skyshim";
		wchar_t docs[MAX_PATH]{};
		if (FAILED(SHGetFolderPathW(nullptr, CSIDL_MYDOCUMENTS, nullptr, 0, docs))) return {};
		return std::filesystem::path(docs) / L"My Games" / L"Skyrim Special Edition" / L"Skyshim";
	}
}

// 取り込んだ Shared の Log.cpp が、ログのファイルの場所として使う(KERNALSEGG_LOG_PATH_FN。CMakeLists.txt でプラグインごとに決める)。
std::filesystem::path ScrambledBugsLogPath()
{
	return LogDir() / L"ScrambledBugs.log";
}

std::filesystem::path ActorLimitFixLogPath()
{
	return LogDir() / L"ActorLimitFix.log";
}
