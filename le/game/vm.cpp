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
			// 1 → 2 のときは、ロックの印を立てて(ほかのスレッドを待たせて)から IObjectHandlePolicy::AddRef を呼び、2 にする(SKSE 1.7.3 と同じ)。
			if (lockValue == 1) {
				if (_InterlockedCompareExchange(reinterpret_cast<volatile long*>(&m_lock), lockValue | kLockBit, lockValue) == lockValue) {
					ObjectHandlePolicy()->AddRef(m_handle);
					m_lock = 2;
					return;
				}
			} else if (_InterlockedCompareExchange(reinterpret_cast<volatile long*>(&m_lock), lockValue + 1, lockValue) == lockValue) {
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
			// 2 → 1 のときは、ロックの印を立ててから IObjectHandlePolicy::Release を呼び、1 にする(SKSE 1.7.3 と同じ。
			// 以前はこれが無く、1 → 2 で増やした参照が戻らなかった。docs/PROBLEMS.md の問題 51)。
			if (lockValue == 2) {
				if (_InterlockedCompareExchange(reinterpret_cast<volatile long*>(&m_lock), lockValue | kLockBit, lockValue) == lockValue) {
					ObjectHandlePolicy()->Release(m_handle);
					m_lock = 1;
					return 1;
				}
			} else if (_InterlockedCompareExchange(reinterpret_cast<volatile long*>(&m_lock), lockValue - 1, lockValue) == lockValue) {
				return lockValue - 1;
			}
		}
	}
}
