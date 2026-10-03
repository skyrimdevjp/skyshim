#pragma once
// 拡張データ(skse.ExtendData)の付与(Skyrim LE)。所持品、魔法、お気に入り、クラフトの各一覧の項目に、SkyUI が読む値(formType、itemId、武器の種類など)を足す。
// SKSE 1.7.3 と同じ場所(ゲームが項目を作る関数)に割り込む。
namespace skyshim::le::scaleform
{
	bool InstallExtendData(void (*a_log)(const char*, ...));

	// skse.ForceContainerCategorization / EnableMapMenuMouseWheel の状態(SKSE の Hooks_Gameplay と同じ割り込みで使う)。
	void SetForceContainerCategorization(bool a_on);
	void SetMapMenuMouseWheel(bool a_on);
}
