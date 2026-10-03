#pragma once
// SKSE と同じ「アイテム ID」(itemId)の計算。
// SkyUI は、お気に入りのグループなどで、同じ種類のアイテム(改名した付呪品や、強化した武器など)を 1 つずつ区別するために使う。
// SKSE の定義: itemId = CRC32(表示名, formID & 0x00FFFFFF)。保存される番号ではなく、必要なたびにこの式で求める。
// 表示名が無ければ 0(0 は「ID なし」。SkyUI の SWF は 0 を空きとして扱う)。
#include "RE/Skyrim.h"

#include <cstdint>

namespace skyshim::itemid
{
	std::int32_t OfName(const char* a_name, RE::FormID a_formID);
	// 所持品のエントリ。表示名(付けた名前があればそれ、無ければ基本の名前)で区別する。
	std::int32_t OfEntry(RE::TESForm* a_form, RE::InventoryEntryData* a_entry);
	// 所持品の 1 山(extra list)。無ければ基本の名前。
	std::int32_t OfExtra(RE::TESForm* a_form, RE::ExtraDataList* a_extra);
	// 呪文やシャウトなど、所持品でないもの(基本の名前)。
	std::int32_t OfForm(RE::TESForm* a_form);
}
