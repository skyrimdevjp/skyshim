// アイテム ID(itemId)の計算(Skyrim LE)。SKSE の HashUtil::CRC32、PapyrusActor.cpp の CalcItemId、favMenuDataHook と同じ式。
#include "item_id.h"

namespace skyshim::le::itemid
{
	using namespace skyshim::le::game;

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
		std::uint32_t Crc32(const char* a_str, std::uint32_t a_start)
		{
			static const Table table;
			std::uint32_t result = ~a_start;
			for (const auto* c = reinterpret_cast<const unsigned char*>(a_str); *c; ++c)
				result = (result >> 8) ^ table.v[(result & 0xFF) ^ *c];
			return ~result;
		}
	}

	std::int32_t OfName(const char* a_name, std::uint32_t a_formID)
	{
		if (!a_name || !*a_name) return 0;
		return static_cast<std::int32_t>(Crc32(a_name, a_formID & 0x00FFFFFF));
	}

	std::int32_t OfEntry(TESForm* a_form, InventoryEntryData* a_entry)
	{
		if (!a_form) return 0;
		const char* name = (a_entry && a_entry->type == a_form) ? a_entry->GenerateName() : nullptr;
		if (!name || !*name) name = FormFullName(a_form);
		return OfName(name, a_form->formID);
	}

	std::int32_t OfExtra(TESForm* a_form, const BaseExtraList* a_extra)
	{
		if (!a_form) return 0;
		const char* name = a_extra ? a_extra->GetDisplayName(a_form) : nullptr;
		if (!name || !*name) name = FormFullName(a_form);
		return OfName(name, a_form->formID);
	}

	std::int32_t OfForm(TESForm* a_form)
	{
		return a_form ? OfName(FormFullName(a_form), a_form->formID) : 0;
	}
}
