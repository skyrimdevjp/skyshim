#pragma once

#include "plugin.h"

#ifdef PROFILING_ENABLED

#define PROFILE_TYPES_PAPYRUS 0

#include <vector>
#include <chrono>

typedef std::chrono::high_resolution_clock::time_point tpoint;

struct profile_sample
{
	tpoint Time;
	long long Duration;
	long long Frame;
};

struct profile_entry
{
	profile_entry(int type, const char * name, int flags = 0)
	{
		Type = type;
		Name = name;
		Flags = flags;
		Current = NULL;
	}

	~profile_entry()
	{
		if (Current)
			delete Current;

		while (!Samples.empty())
		{
			profile_sample * s = *Samples.begin();
			Samples.erase(Samples.begin());
			delete s;
		}
	}

	int Type;
	const char * Name;
	int Flags;
	std::list<profile_sample*> Samples;
	profile_sample * Current;

	float calc_SampleAverage()
	{
		if (Samples.empty())
			return 0.0f;

		auto sum = _total();
		sum /= (long long)Samples.size();

		double dsum = (double)sum;
		dsum *= 0.001;

		return (float)dsum;
	}

	float calc_FrameAverage()
	{
		if (Samples.empty())
			return 0.0f;

		std::list<long long> nl;
		std::list<long long> nf;
		long long lf = -1;

		for (auto x : Samples)
		{
			if (x->Frame == lf)
			{
				nf.push_back(x->Duration);
				continue;
			}

			if (!nf.empty())
			{
				long long totalr = 0;
				for (auto y : nf)
					totalr += y;
				totalr /= (long long)nf.size();
				nf.clear();
				nl.push_back(totalr);
			}

			lf = x->Frame;
			nf.push_back(x->Duration);
		}

		if (!nf.empty())
		{
			long long totalr = 0;
			for (auto y : nf)
				totalr += y;
			totalr /= (long long)nf.size();
			nf.clear();
			nl.push_back(totalr);
		}

		if(!nl.empty())
		{
			long long totalr = 0;
			for (auto y : nl)
				totalr += y;
			totalr /= (long long)nl.size();

			double dsum = totalr;
			dsum *= 0.001;

			return (float)dsum;
		}

		return 0.0f;
	}

	float calc_Max()
	{
		if (Samples.empty())
			return 0.0f;

		long long max1 = 0;
		for (auto x : Samples)
		{
			if (x->Duration > max1)
				max1 = x->Duration;
		}

		double dmax = (double)max1;
		dmax *= 0.001;

		return (float)dmax;
	}

	long long calc_Total()
	{
		auto t = _total();

		t /= 1000;
		return t;
	}

	int calc_Samples()
	{
		return (int)Samples.size();
	}

private:
	long long _total()
	{
		long long result = 0;
		for (auto x : Samples)
		{
			result += x->Duration;
		}
		return result;
	}
};

std::recursive_mutex __mtx;
int _p_enabled = 0;
tpoint _p_start;
long long _frame_counter = 0;
#define P_LOCK std::lock_guard<std::recursive_mutex> _g(__mtx)

struct profile
{
	static void reset()
	{
		P_LOCK;

		auto en = get();

		while (!en->empty())
		{
			profile_entry * e = *en->begin();
			en->erase(en->begin());
			delete e;
		}

		en->push_back(new profile_entry(PROFILE_TYPES_PAPYRUS, "Papyrus", 0));
	}

	static void initialize()
	{
		if (_p_enabled == 0)
		{
			reset();

			_p_start = std::chrono::high_resolution_clock::now();
			_p_enabled = 1;
		}
	}

	static void shutdown()
	{
		if (_p_enabled != 0)
		{
			_p_enabled = 0;
			write();
		}
	}

	static void begin(int type)
	{
		if (!_p_enabled)
			return;

		P_LOCK;

		auto en = get();

		if (type < 0 || type >= (int)en->size())
			return;

		auto entry = en->at(type);
		if (!entry->Current)
			entry->Current = new profile_sample();

		entry->Current->Time = std::chrono::high_resolution_clock::now();
		entry->Current->Frame = InterlockedCompareExchange64(&_frame_counter, 0, 0);
		entry->Current->Duration = 0;
	}

	static void end(int type)
	{
		if (!_p_enabled)
			return;

		P_LOCK;

		auto en = get();

		if (type < 0 || type >= (int)en->size())
			return;

		auto entry = en->at(type);
		if (!entry->Current)
			return;

		auto after = std::chrono::high_resolution_clock::now();
		entry->Current->Duration = std::chrono::duration_cast<std::chrono::microseconds>(after - entry->Current->Time).count();
		entry->Samples.push_back(entry->Current);
		entry->Current = NULL;
	}

	static void install()
	{
		InstallUpdater();

		// Shutdown.
		{
			static int _addr1 = 0x69E047;
			static int _addr2 = 0x69E04C;
			static int _addrf = 0x42F910;

			START_ASM(PF2)

				pushad
				pushfd
				call profile::shutdown
				popfd
				popad
				call _addrf

				jmp _addr2

				END_ASM(PF2, _addr1, _addr2)
		}

		// Papyrus.
		{
			static int _addr1 = 0x8C8900;
			static int _addr2 = 0x8C8905;

			START_ASM(PF1)

				push ecx
				push ebx
				push esi
				mov esi, ecx

				pushad
				pushfd

				push PROFILE_TYPES_PAPYRUS
				call profile::begin
				add esp, 4

				popfd
				popad

				jmp _addr2

				END_ASM(PF1, _addr1, _addr2)
		}
		{
			static int _addr1 = 0x8C89B7;
			static int _addr2 = 0x8C89B7 + 5;

			START_ASM(PF3)

				pop edi
				pop esi
				pop ebx
				pop ecx
				pushad
				pushfd
				push PROFILE_TYPES_PAPYRUS
				call profile::end
				add esp, 4
				popfd
				popad
				retn 4

				END_ASM(PF3, _addr1, _addr2)
		}
	}

	static void frame()
	{
		InterlockedIncrement64(&_frame_counter);
	}

private:
	static void write()
	{
		P_LOCK;

		std::ofstream fs = std::ofstream("ProfileResults.txt");
		if (!fs.good())
			return;

		{
			auto p_now = std::chrono::high_resolution_clock::now();
			fs << "Profiling results over " << std::chrono::duration_cast<std::chrono::seconds>(p_now - _p_start).count() << " seconds:\n";
		}

		auto _en = get();
		for (auto itr = _en->begin(); itr != _en->end(); itr++)
		{
			auto en = *itr;

			fs << "> " << en->Name << ":\n";
			fs << ">    Average per sample: " << en->calc_SampleAverage() << " ms\n";
			fs << ">    Average (up to one sample per frame): " << en->calc_FrameAverage() << " ms\n";
			fs << ">    Total: " << en->calc_Total() << " ms\n";
			fs << ">    Highest: " << en->calc_Max() << " ms\n";
			fs << ">    Samples: " << en->calc_Samples() << "\n";
		}

		fs.close();
	}

	static std::vector<profile_entry*> * get()
	{
		static std::vector<profile_entry*> entries;
		return &entries;
	}
};

void _enableProfiling()
{
	profile::install();
	profile::initialize();
}

#endif
