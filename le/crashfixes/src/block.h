#pragma once

#include "plugin.h"

// Extra buffer just so we can be thread safe without a lock (Start and End never catch up to each other).
#define MEMORY_QUEUE_BUFFER 32
//#define MEMORY_USE_MUTEX

/*
Mutex is faster in multi-threaded (2 or more threads fighting) but interlocked is faster in single thread.

Tests with single thread vs 2 threads fighting. Lower is better:

malloc:
(1) 155 - 182
(2) 225 - 244

aligned_malloc:
(1) 183 - 218
(2) 218 - 242

custom_interlocked:
(1) 117 - 121
(2) 269 - 285

custom_mutex_recursive:
(1) 173 - 176
(2) 181 - 198

custom_mutex_normal:
(1) 174 - 188
(2) 179 - 187

*/

struct MemoryQueue
{
	MemoryQueue(unsigned int count)
	{
		Count = count + 1 + MEMORY_QUEUE_BUFFER;
		OriginalCount = count;
		Data = (unsigned int*)malloc(sizeof(unsigned int) * Count);
		Start = 0;
		End = 0;
		Counter = 0;
	}

	~MemoryQueue()
	{
		free((void*)Data);
	}

	__inline void Enqueue(unsigned int index)
	{
#ifdef MEMORY_USE_MUTEX
		Mutex.lock();
		Data[End % Count] = index;
		End++;
		Counter++;
		Mutex.unlock();
#else
		Data[(InterlockedIncrement(&End) - 1) % Count] = index;
		InterlockedIncrement(&Counter);
#endif
	}

	__inline unsigned int Dequeue()
	{
#ifdef MEMORY_USE_MUTEX
		unsigned int result = 0xFFFFFFFF;
		Mutex.lock();
		if (Counter > 0)
		{
			result = Data[Start % Count];
			Start++;
			Counter--;
		}
		Mutex.unlock();
		return result;
#else
		int counter = InterlockedDecrement(&Counter);
		if (counter < 0)
		{
			InterlockedIncrement(&Counter);
			return 0xFFFFFFFF;
		}

		return Data[(InterlockedIncrement(&Start) - 1) % Count];
#endif
	}

	float GetFullPercent()
	{
#ifdef MEMORY_USE_MUTEX
		long free = 0;
		Mutex.lock();
		free = Counter;
		Mutex.unlock();
#else
		long free = InterlockedCompareExchange(&Counter, 0, 0);
#endif
		if (free <= 0)
			return 100.0f;
		if (free >= OriginalCount)
			return 0.0f;

		free = (long)OriginalCount - free;
		return (float)((double)free / (double)OriginalCount) * 100.0f;
	}

private:
	unsigned int * Data;
	unsigned int Count;
	unsigned int OriginalCount;
	long Start;
	long End;
	long Counter;
#ifdef MEMORY_USE_MUTEX
	std::mutex Mutex;
#endif
};

//#define _DEBUG_MEM

struct MemoryBlock
{
	MemoryBlock(unsigned int objSize, unsigned int blockSize)
	{
		ObjectSize = objSize;
		BlockSize = blockSize;
		Count = BlockSize / ObjectSize;
		Data = (unsigned int)_aligned_malloc(BlockSize, 32);
		End = Data + BlockSize;
		Queue = new MemoryQueue(Count);
		MaxFull = 0.0f;
#ifdef _DEBUG_MEM
		Debug = (unsigned int*)malloc(Count * 4);
		memset(Debug, 0, Count * 4);
#endif

		Initialize();
	}

	~MemoryBlock()
	{
		_aligned_free((void*)Data);
		delete Queue;
#ifdef _DEBUG_MEM
		free(Debug);
#endif
	}

	unsigned int ObjectSize;
	float MaxFull;

	unsigned int Allocate()
	{
		unsigned int index = Queue->Dequeue();
		if (index == 0xFFFFFFFF)
			return 0;

#ifdef _DEBUG_MEM
		{
			unsigned int res = index * ObjectSize + Data;
			if (res < Data || res >= End)
			{
				ShowMessageBoxN("Debug_120");
				Crash(120);
			}

			unsigned int next = (index + 1) * ObjectSize + Data;
			if(next != res + ObjectSize)
			{
				ShowMessageBoxN("Debug_121");
				Crash(121);
			}

			memset((void*)res, 0, ObjectSize);
		}
		AddTaken(index);
#endif

		return index * ObjectSize + Data;
	}

	bool Free(unsigned int pMem, void * pBuf = NULL)
	{
		if (pMem < Data || pMem >= End)
			return false;

		if (pBuf)
			memcpy(pBuf, (void*)pMem, ObjectSize);

#ifdef _DEBUG_MEM
		RemoveTaken((pMem - Data) / ObjectSize);
#endif

		Queue->Enqueue((pMem - Data) / ObjectSize);
		return true;
	}

	__inline bool Ok(int size, int align)
	{
		if (align > 4)
		{
			if (align == 16)
			{
				if ((ObjectSize % 16) != 0)
					return false;
			}
			else if (align == 8)
			{
				if ((ObjectSize % 8) != 0)
					return false;
			}
			else if (align == 32)
			{
				return ObjectSize == 32;
			}
			else
				return false;

			if (align > size)
				size = align;
		}

		return size <= ObjectSize;
	}

	float GetFullPercent()
	{
		return Queue->GetFullPercent();
	}

private:
	void Initialize()
	{
#ifdef _DEBUG_MEM
		{
			for (unsigned int i = 0; i < Count; i++)
				Queue->Enqueue(i);

			for (unsigned int i = 0; i < Count; i++)
			{
				unsigned int j = Queue->Dequeue();
				if (j != i)
				{
					ShowMessageBox("i = %u and j = %u !", i, j);
					Crash(1283);
				}
			}

			if (Queue->Dequeue() != 0xFFFFFFFF)
			{
				ShowMessageBoxN("Queue->Dequeue() is not 0xFFFFFFFF!");
				Crash(1284);
			}
		}
#endif

		// Add all indices to queue.
		{
			for (unsigned int i = 0; i < Count; i++)
				Queue->Enqueue(i);
		}
	}

	unsigned int BlockSize;
	unsigned int Data;
	unsigned int End;
	unsigned int Count;
	MemoryQueue * Queue;
#ifdef _DEBUG_MEM
	unsigned int * Debug;

	void AddTaken(unsigned int p)
	{
		if (InterlockedExchange(&Debug[p], 1) != 0)
		{
			ShowMessageBoxN("Debug_124");
			Crash(124);
		}
	}

	void RemoveTaken(unsigned int p)
	{
		if (InterlockedExchange(&Debug[p], 0) != 1)
		{
			ShowMessageBoxN("Debug_125");
			Crash(125);
		}
	}
#endif
};
