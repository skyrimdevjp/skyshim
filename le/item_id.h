#pragma once
// SKSE と同じ「アイテム ID」(itemId)の計算(Skyrim LE)。SE 版の src/item_id.h と同じ定義。
// itemId = CRC32(表示名, formID & 0x00FFFFFF)。表示名が無ければ 0(SkyUI は 0 を空きとして扱う)。
#include "game/forms.h"

#include <cstdint>

namespace skyshim::le::itemid
{
	std::int32_t OfName(const char* a_name, std::uint32_t a_formID);
	// 所持品のエントリ。表示名(付けた名前があればそれ、無ければ基本の名前)で区別する。
	std::int32_t OfEntry(game::TESForm* a_form, game::InventoryEntryData* a_entry);
	// 所持品の 1 山(extra list)。無ければ基本の名前。
	std::int32_t OfExtra(game::TESForm* a_form, const game::BaseExtraList* a_extra);
	// 呪文やシャウトなど、所持品でないもの(基本の名前)。
	std::int32_t OfForm(game::TESForm* a_form);
}
