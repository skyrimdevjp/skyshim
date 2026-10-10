#include "Shared/PCH.h"

#include "Shared/Utility/Log.h"

#include "Shared/Relocation/Module.h"



// Skyshim: ログのファイルの場所を返す関数。名前 KERNALSEGG_LOG_PATH_FN は、取り込んだプラグインごとに CMakeLists.txt で決める
// (例: ScrambledBugsLogPath。scrambledbugs.cpp が定義する)。
std::filesystem::path KERNALSEGG_LOG_PATH_FN();

namespace Utility::Log
{
	Logger& Logger::GetSingleton()
	{
		// Skyshim: 元は DLL と同じ場所(Data\SKSE\Plugins\<名前>.log)。Skyshim のログのフォルダに書く。
		static Logger singleton(KERNALSEGG_LOG_PATH_FN());

		return singleton;
	}

	Logger::Logger(const std::filesystem::path& path) :
		outputFileStream_(std::ofstream(path, std::ios::out | std::ios::trunc))
	{
	}
}
