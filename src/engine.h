#pragma once

namespace RE::BSScript { class IVirtualMachine; }
namespace skyshim::papyrus { bool RegisterAll(RE::BSScript::IVirtualMachine*); bool RegisterUI(RE::BSScript::IVirtualMachine*); bool RegisterEquip(RE::BSScript::IVirtualMachine*); bool RegisterSKSE(RE::BSScript::IVirtualMachine*); bool RegisterForm(RE::BSScript::IVirtualMachine*); }

namespace skyshim::engine
{
	using LogFn = void (*)(const char*, ...);

	void LogCall(const char* a_name);      // logs "PAPYRUS_CALL <name>" via the runtime logger
	// ゲームのウィンドウが最前面にあるか(runtime.cpp)。背面の間、ゲームはメインループの更新を止める。自動の確認が、止まった理由を記録するのに使う。
	bool GameInForeground();
	// 診断行(DIAG_*、UI_INVOKE、CM_DIAG など)を出すか。普段は出さない。runtime.cpp が、ログのフォルダの diag.txt か、
	// 環境変数 SKYSHIM_DIAG で決める(問題の調査のとき、同じ行を再び出せるように残してある)。
	void SetDiag(bool a_on);
	bool Diag();
	bool ImportModTranslations(LogFn a_log);  // true once the GFx translator exists (call until true)
	void DumpTranslations(LogFn a_log);        // diagnostic: log selected translation table entries
	bool Phase3Init(LogFn a_log);        // REL + Address Library + known ID
	void WaitForSingletons(LogFn a_log);  // blocks (run on a worker thread)
	void RunConsole(const char* a_command);  // コンソールの命令を 1 つ実行する(メインスレッドで呼ぶ)
	// クラッシュの記録(src/crash)に、ゲームの中身の説明(フォームの ID や名前、esp の一覧)を渡す。crash::Install のあとに呼ぶ。
	void InstallCrashDescribers();
}
