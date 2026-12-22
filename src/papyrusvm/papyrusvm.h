#pragma once

namespace skyshim::papyrusvm
{
	using LogFn = void (*)(const char* fmt, ...);

	// Papyrus VM 向けの自作調整(PapyrusTweaks とは無関係。コード・ライセンスとも独立)。
	bool Install(LogFn a_log, const wchar_t* a_logDir);
	bool Active();

	// パッチのロールバックが検証できなかった場合 true（起動を中止すべき）。
	bool UnrecoverablePatchState();

	// 復元不能時はプロセスを終了する（通常の install 失敗では呼ばない）。
	void HaltIfUnrecoverablePatchState(LogFn a_log) noexcept;
}