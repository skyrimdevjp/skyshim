// アイテム ID(itemId)の計算。SKSE の HashUtil::CRC32 と PapyrusActor.cpp の CalcItemId、Hooks_Scaleform.cpp の
// favMenuDataHook(お気に入り)と同じ式にしてある。SKSE で作ったグループの保存値とも一致する。
#include "item_id.h"

namespace skyshim::itemid
{
	namespace
	{
		// 標準の CRC-32 の表(多項式 0xEDB88320、反転形)。SKSE の s_crc32Lookup と同じ。
		struct Table
		{
			std::uint32_t v[256];
			Table()
			{
				for (std::uint32_t i = 0; i < 256; ++i) {
					std::uint32_t c = i;
					for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
					v[i] = c;
				}
			}
		};

		// SKSE の HashUtil::CRC32(str, start): 開始値を反転して回し、最後にもう一度反転する。
		std::uint32_t Crc32(const char* a_str, std::uint32_t a_start)
		{
			static const Table table;
			std::uint32_t result = ~a_start;
			for (const auto* c = reinterpret_cast<const unsigned char*>(a_str); *c; ++c)
				result = (result >> 8) ^ table.v[(result & 0xFF) ^ *c];
			return ~result;
		}
	}

	std::int32_t OfName(const char* a_name, RE::FormID a_formID)
	{
		if (!a_name || !*a_name) return 0;
		return static_cast<std::int32_t>(Crc32(a_name, a_formID & 0x00FFFFFF));
	}

	std::int32_t OfEntry(RE::TESForm* a_form, RE::InventoryEntryData* a_entry)
	{
		if (!a_form) return 0;
		const char* name = a_entry ? a_entry->GetDisplayName() : nullptr;
		if (!name || !*name) name = a_form->GetName();
		return OfName(name, a_form->GetFormID());
	}

	std::int32_t OfExtra(RE::TESForm* a_form, RE::ExtraDataList* a_extra)
	{
		if (!a_form) return 0;
		auto*       object = a_form->As<RE::TESBoundObject>();
		const char* name = (a_extra && object) ? a_extra->GetDisplayName(object) : nullptr;
		if (!name || !*name) name = a_form->GetName();
		return OfName(name, a_form->GetFormID());
	}

	std::int32_t OfForm(RE::TESForm* a_form)
	{
		return a_form ? OfName(a_form->GetName(), a_form->GetFormID()) : 0;
	}
}
