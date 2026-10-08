#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace skyshim
{
	// Engine-independent ModEvent registry. Dispatch to the Papyrus VM is injected.
	struct Registration
	{
		std::uint64_t handle;  // Papyrus object handle
		std::string   callback;
		bool operator==(const Registration& o) const { return handle == o.handle && callback == o.callback; }
	};

	class ModEventRegistry
	{
	public:
		// 新しく登録したら true(同じ (イベント, オブジェクト) の登録の置き換えなら false)。呼び出し側が、ハンドルの保持の数を合わせるのに使う。
		bool Register(std::string a_event, std::uint64_t a_handle, std::string a_callback)
		{
			std::lock_guard l(_m);
			auto& v = _map[std::move(a_event)];
			Registration r{ a_handle, std::move(a_callback) };
			for (auto& e : v) {
				if (e.handle == r.handle) { e = r; return false; }  // one callback per (event, object)
			}
			v.push_back(std::move(r));
			return true;
		}

		// 消したら true。
		bool Unregister(const std::string& a_event, std::uint64_t a_handle)
		{
			std::lock_guard l(_m);
			auto it = _map.find(a_event);
			if (it == _map.end()) return false;
			return std::erase_if(it->second, [&](auto& e) { return e.handle == a_handle; }) != 0;
		}

		// このオブジェクトの登録を、すべてのイベントから消す。消した数を返す。
		std::size_t UnregisterAll(std::uint64_t a_handle)
		{
			std::lock_guard l(_m);
			std::size_t n = 0;
			for (auto& [name, v] : _map) n += std::erase_if(v, [&](auto& e) { return e.handle == a_handle; });
			return n;
		}

		std::vector<Registration> Snapshot(const std::string& a_event) const
		{
			std::lock_guard l(_m);
			auto it = _map.find(a_event);
			return it == _map.end() ? std::vector<Registration>{} : it->second;
		}

		// セーブへの保存と復元(events.cpp の co-save の処理)、ロードの前の消去に使う。
		std::unordered_map<std::string, std::vector<Registration>> All() const
		{
			std::lock_guard l(_m);
			return _map;
		}

		void Clear()
		{
			std::lock_guard l(_m);
			_map.clear();
		}

	private:
		mutable std::mutex _m;
		std::unordered_map<std::string, std::vector<Registration>> _map;
	};

	// skse.StoreIndices / LoadIndices backing store (session only).
	class IndexStore
	{
	public:
		void Store(const std::string& k, std::vector<std::int32_t> v) { std::lock_guard l(_m); _map[k] = std::move(v); }
		std::vector<std::int32_t> Load(const std::string& k) const
		{
			std::lock_guard l(_m);
			auto it = _map.find(k);
			return it == _map.end() ? std::vector<std::int32_t>{} : it->second;
		}

	private:
		mutable std::mutex _m;
		std::unordered_map<std::string, std::vector<std::int32_t>> _map;
	};
}
