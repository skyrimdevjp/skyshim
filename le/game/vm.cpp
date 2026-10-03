// VMIdentifier のロックと参照カウント(SKSE 1.7.3 の PapyrusVM.cpp と同じ手順)。
#include "vm.h"

#include <windows.h>
#include <intrin.h>

namespace skyshim::le::game
{
	SInt32 VMIdentifier::Lock()
	{
		UInt32 spin = 0;
		while (true) {
			const SInt32 lockValue = m_lock;
			if (lockValue & kLockBit) {
				if (spin <= kFastSpinThreshold) { Sleep(0); ++spin; } else { Sleep(1); }
				continue;
			}
			if (_InterlockedCompareExchange(reinterpret_cast<volatile long*>(&m_lock), lockValue | kLockBit, lockValue) == lockValue)
				return lockValue;
		}
	}

	UInt64 VMIdentifier::GetHandle()
	{
		const SInt32 old = Lock();
		const UInt64 result = m_handle;
		Unlock(old);
		return result;
	}

	void VMIdentifier::IncrementLock()
	{
		UInt32 spin = 0;
		while (true) {
			const SInt32 lockValue = m_lock;
			if (lockValue & kLockBit) {
				if (spin <= kFastSpinThreshold) { Sleep(0); ++spin; } else { Sleep(1); }
				continue;
			}
			if (_InterlockedCompareExchange(reinterpret_cast<volatile long*>(&m_lock), lockValue + 1, lockValue) == lockValue) {
				// 1 → 2 のとき、SKSE は IObjectHandlePolicy::Unk_09(AddRef) をロックを持ったまま呼ぶ
				if (lockValue == 1) ObjectHandlePolicy()->AddRef(m_handle);
				return;
			}
		}
	}

	SInt32 VMIdentifier::DecrementLock()
	{
		UInt32 spin = 0;
		while (true) {
			const SInt32 lockValue = m_lock;
			if (lockValue & kLockBit) {
				if (spin <= kFastSpinThreshold) { Sleep(0); ++spin; } else { Sleep(1); }
				continue;
			}
			if (_InterlockedCompareExchange(reinterpret_cast<volatile long*>(&m_lock), lockValue - 1, lockValue) == lockValue)
				return lockValue - 1;
		}
	}
}
