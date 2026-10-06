#pragma once

#define BM_SETUP_THREAD long long time[2]; \
QueryPerformanceCounter((LARGE_INTEGER*)&time[0]); \
while (true) { \
int next = InterlockedIncrement(curIndex); if (next >= maxCount) break;

#define BM_FINISH_THREAD } QueryPerformanceCounter((LARGE_INTEGER*)&time[1]); *result = time[1] - time[0]; InterlockedDecrement(threadCount);

#define BM_SETUP_TEST void** pointerMap = (void**)malloc(count * sizeof(void*)); long long * results = (long long*)malloc(threads * sizeof(long long)); volatile long * curIndex = (volatile long*)malloc(sizeof(volatile long)); long long totalAlloc = 0; long long totalFree = 0; for (int j = 0; j < times; j++)
#define BM_SETUP_ALLOC { *curIndex = -1; volatile long running = threads; std::list<std::thread*> _th; for(int i = 0; i < threads; i++) {
#define BM_FINISH_ALLOC } for(auto _t : _th) { _t->join(); delete _t; } for (int i = 0; i < threads; i++) totalAlloc += results[i]; }
#define BM_SETUP_FREE { *curIndex = -1; volatile long running = threads; std::list<std::thread*> _th; for(int i = 0; i < threads; i++) {
#define BM_FINISH_FREE } for(auto _t : _th) { _t->join(); delete _t; } for (int i = 0; i < threads; i++) totalFree += results[i]; }
#define BM_FINISH_TEST totalAlloc /= threads; totalFree /= threads; long long freq = 0; QueryPerformanceFrequency((LARGE_INTEGER*)&freq); freq /= 1000; resultsAlloc = (double)totalAlloc / (double)freq; resultsFree = (double)totalFree / (double)freq; free(pointerMap); free((void*)results); free((void*)curIndex);

void Alloc_Benchmark_Malloc(int size, void ** pointerMap, int threadIndex, long long * result, volatile long * curIndex, int maxCount, volatile long * threadCount)
{
	BM_SETUP_THREAD
	
		pointerMap[next] = malloc(size);
	
	BM_FINISH_THREAD
}

void Free_Benchmark_Malloc(void ** pointerMap, int threadIndex, long long * result, volatile long * curIndex, int maxCount, volatile long * threadCount)
{
	BM_SETUP_THREAD

		free(pointerMap[next]);
	
	BM_FINISH_THREAD
}

void Benchmark_Malloc(int size, int count, int times, int threads, double& resultsAlloc, double& resultsFree)
{
	BM_SETUP_TEST
	{
		// Perform allocate.
		BM_SETUP_ALLOC
			_th.push_back(new std::thread(Alloc_Benchmark_Malloc, size, pointerMap, i, &results[i], curIndex, count, &running));
		BM_FINISH_ALLOC

		// Perform free.
		BM_SETUP_FREE
			_th.push_back(new std::thread(Free_Benchmark_Malloc, pointerMap, i, &results[i], curIndex, count, &running));
		BM_FINISH_FREE
	}

	BM_FINISH_TEST
}

void Alloc_Benchmark_AlignedMalloc(int size, void ** pointerMap, int threadIndex, long long * result, volatile long * curIndex, int maxCount, volatile long * threadCount)
{
	BM_SETUP_THREAD

		pointerMap[next] = _aligned_malloc(size, 16);

	BM_FINISH_THREAD
}

void Free_Benchmark_AlignedMalloc(void ** pointerMap, int threadIndex, long long * result, volatile long * curIndex, int maxCount, volatile long * threadCount)
{
	BM_SETUP_THREAD

		_aligned_free(pointerMap[next]);

	BM_FINISH_THREAD
}

void Benchmark_AlignedMalloc(int size, int count, int times, int threads, double& resultsAlloc, double& resultsFree)
{
	BM_SETUP_TEST
	{
		// Perform allocate.
		BM_SETUP_ALLOC
		_th.push_back(new std::thread(Alloc_Benchmark_AlignedMalloc, size, pointerMap, i, &results[i], curIndex, count, &running));
	BM_FINISH_ALLOC

		// Perform free.
		BM_SETUP_FREE
		_th.push_back(new std::thread(Free_Benchmark_AlignedMalloc, pointerMap, i, &results[i], curIndex, count, &running));
	BM_FINISH_FREE
	}

		BM_FINISH_TEST
}

void Alloc_Benchmark_Vanilla(int size, void ** pointerMap, int threadIndex, long long * result, volatile long * curIndex, int maxCount, volatile long * threadCount)
{
	BM_SETUP_THREAD

		pointerMap[next] = (void*)_alloc_skyrim(size, 0, 0);

	BM_FINISH_THREAD
}

void Free_Benchmark_Vanilla(void ** pointerMap, int threadIndex, long long * result, volatile long * curIndex, int maxCount, volatile long * threadCount)
{
	BM_SETUP_THREAD

		_free_skyrim((int)pointerMap[next], 0);

	BM_FINISH_THREAD
}

void Benchmark_Vanilla(int size, int count, int times, int threads, double& resultsAlloc, double& resultsFree)
{
	BM_SETUP_TEST
	{
		// Perform allocate.
		BM_SETUP_ALLOC
		_th.push_back(new std::thread(Alloc_Benchmark_Vanilla, size, pointerMap, i, &results[i], curIndex, count, &running));
	BM_FINISH_ALLOC

		// Perform free.
		BM_SETUP_FREE
		_th.push_back(new std::thread(Free_Benchmark_Vanilla, pointerMap, i, &results[i], curIndex, count, &running));
	BM_FINISH_FREE
	}

		//BM_FINISH_TEST

	totalAlloc /= threads;
	totalFree /= threads;
	long long freq = 0;
	QueryPerformanceFrequency((LARGE_INTEGER*)&freq);
	freq /= 1000;
	resultsAlloc = (double)totalAlloc / (double)freq;
	resultsFree = (double)totalFree / (double)freq;
	free(pointerMap);
	free((void*)results);
	free((void*)curIndex);
}

void Alloc_Benchmark_VanillaAligned(int size, void ** pointerMap, int threadIndex, long long * result, volatile long * curIndex, int maxCount, volatile long * threadCount)
{
	BM_SETUP_THREAD

		pointerMap[next] = (void*)_alloc_skyrim(size, 16, 1);

	BM_FINISH_THREAD
}

void Free_Benchmark_VanillaAligned(void ** pointerMap, int threadIndex, long long * result, volatile long * curIndex, int maxCount, volatile long * threadCount)
{
	BM_SETUP_THREAD

		_free_skyrim((int)pointerMap[next], 1);

	BM_FINISH_THREAD
}

void Benchmark_VanillaAligned(int size, int count, int times, int threads, double& resultsAlloc, double& resultsFree)
{
	BM_SETUP_TEST
	{
		// Perform allocate.
		BM_SETUP_ALLOC
		_th.push_back(new std::thread(Alloc_Benchmark_VanillaAligned, size, pointerMap, i, &results[i], curIndex, count, &running));
	BM_FINISH_ALLOC

		// Perform free.
		BM_SETUP_FREE
		_th.push_back(new std::thread(Free_Benchmark_VanillaAligned, pointerMap, i, &results[i], curIndex, count, &running));
	BM_FINISH_FREE
	}

		BM_FINISH_TEST
}

void Alloc_Benchmark_Custom(int size, void ** pointerMap, int threadIndex, long long * result, volatile long * curIndex, int maxCount, volatile long * threadCount, MemoryBlock * cb)
{
	BM_SETUP_THREAD

		pointerMap[next] = (void*)cb->Allocate();

	BM_FINISH_THREAD
}

void Free_Benchmark_Custom(void ** pointerMap, int threadIndex, long long * result, volatile long * curIndex, int maxCount, volatile long * threadCount, MemoryBlock * cb)
{
	BM_SETUP_THREAD

		cb->Free((unsigned int)pointerMap[next]);

	BM_FINISH_THREAD
}

void Benchmark_Custom(int size, int count, int times, int threads, double& resultsAlloc, double& resultsFree)
{
	MemoryBlock * cb = new MemoryBlock(size, count * size);
	BM_SETUP_TEST
	{
		// Perform allocate.
		BM_SETUP_ALLOC
		_th.push_back(new std::thread(Alloc_Benchmark_Custom, size, pointerMap, i, &results[i], curIndex, count, &running, cb));
	BM_FINISH_ALLOC

		// Perform free.
		BM_SETUP_FREE
		_th.push_back(new std::thread(Free_Benchmark_Custom, pointerMap, i, &results[i], curIndex, count, &running, cb));
	BM_FINISH_FREE
	}

		BM_FINISH_TEST

		delete cb;
}

void RunTest(int index, int size, int count, int times, int threads, std::ofstream& fs)
{
	fs << "\n== Test: ( ";
	fs.flush();
	const char * alloc_name = NULL;
	const char * free_name = NULL;
	double allocTime = 0.0;
	double freeTime = 0.0;
	double totalTime = 0.0;
	switch (index)
	{
	case 0:
		alloc_name = "Vanilla Heap::Allocate";
		free_name = "Vanilla Heap::Free";
		Benchmark_Vanilla(size, count, times, threads, allocTime, freeTime);
		break;

	case 1:
		alloc_name = "Vanilla aligned Heap::Allocate";
		free_name = "Vanilla aligned Heap::Free";
		Benchmark_VanillaAligned(size, count, times, threads, allocTime, freeTime);
		break;

	case 2:
		alloc_name = "malloc";
		free_name = "free";
		Benchmark_Malloc(size, count, times, threads, allocTime, freeTime);
		break;

	case 3:
		alloc_name = "_aligned_malloc";
		free_name = "_aligned_free";
		Benchmark_AlignedMalloc(size, count, times, threads, allocTime, freeTime);
		break;

	case 4:
		alloc_name = "Custom MemoryBlock::Allocate";
		free_name = "Custom MemoryBlock::Free";
		Benchmark_Custom(size, count, times, threads, allocTime, freeTime);
		break;
	}

	if (!alloc_name || !free_name)
		return;

	totalTime = allocTime + freeTime;

	fs << alloc_name << "(" << size << ") * " << count << " + " << free_name << "() * " << count;
	fs << " ) x " << times << " concurrently on " << threads << " threads\n";

	fs << "Allocation average: " << allocTime << "\n";
	fs << "Free average: " << freeTime << "\n";
	fs << "Total average: " << totalTime << "\n";

	fs.flush();
}

void _DoActualBenchmark()
{
	int count = ini::Get("CountAllocatorBenchmark");
	int times = ini::Get("TimesAllocatorBenchmark");
	int threads = ini::Get("ThreadsAllocatorBenchmark");

	std::ofstream fs = std::ofstream("AllocatorBenchmark.txt");
	fs << "Running allocator tests...\n";
	fs << "Lower times (results) are better.\n";
	fs.flush();

	for (int i = 0; i < 5; i++)
	{
		RunTest(i, 8, count, times, threads, fs);
		RunTest(i, 12, count, times, threads, fs);
		RunTest(i, 16, count, times, threads, fs);
		RunTest(i, 24, count, times, threads, fs);
		RunTest(i, 32, count, times, threads, fs);
	}

	fs.close();

	ShowMessageBoxN("Wrote allocator benchmark test to \"AllocatorBenchmark.txt\" in Skyrim directory.\nIMPORTANT: UseOSAllocators and AlignHeapAllocate were automatically disabled because of this option!\nYou should not play normally with RunAllocatorBenchmark set at 1. Please exit game and disable it before continuing.");
}

extern int DoAllocatorBenchmark;

void _RunAllocatorBenchmark()
{
	InstallUpdater();

	DoAllocatorBenchmark = 10;
}
