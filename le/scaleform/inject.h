#pragma once
// _global.skse の注入(Skyrim LE)。SWF の読み込み時にゲーム本体が呼ぶ処理に割り込み、SKSE と同じ場所・同じタイミングで skse オブジェクトを作る。
namespace skyshim::le::scaleform
{
	bool Install(void (*a_log)(const char*, ...));

	// SWF が skse.ExtendData(true) / ExtendAlchemyCategories(true) を呼んだか(拡張データの付与で見る)。
	bool ExtendDataRequested();
	bool ExtendAlchemyCategoriesRequested();
}
