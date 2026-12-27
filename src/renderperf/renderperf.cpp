#include "renderperf.h"

#include "engine.h"
#include "gpu_timer.h"
#include "hooks/patchset.h"
#include "mainthread.h"
#include "pass_scope.h"

#include "RE/Skyrim.h"
#include "REL/Relocation.h"

#include <Windows.h>

#include <dxgi.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace skyshim::renderperf
{
#if defined(SKYRIM_SUPPORT_AE)
	bool Install(LogFn a_log)
	{
		if (std::getenv("SKYSHIM_RENDERPERF_BENCH")) a_log("RENDERPERF=off (1.5.97 only)");
		return true;
	}
	void OnDataLoaded() {}
#else
	namespace
	{
		enum Mode : std::uint32_t { kMeasure = 1, kCap = 2, kCensus = 4, kRule = 8, kRuleSmall = 16 };

		// 影に追加される物の内訳(仕様書 5.2 の条件)。最初に当てはまった種類に数える。
		enum Class : std::uint32_t { kAlpha, kSkinned, kMoving, kFlagged, kBadBound, kOpaque, kClassCount };
		constexpr std::uint32_t kSizeCount = 6;  // 不透明の静的な物の、影の地図での直径。4、8、16、32、64 テクセル未満と、それ以上
		enum GpuKind : std::uint32_t { kGpuFrame = 0, kGpuShadow = 1 };

		// 1 フレーム分の記録。段階 B と描画は、フレームの区切り(メインスレッド)と同じスレッドで動くときだけ書く。違うときは g_foreignThread で数える。
		struct Row
		{
			std::uint32_t scene, segment;
			char          arm;
			std::int64_t  interval, collect, shadow, render;
			std::uint64_t cycles;  // 前のフレームの区切りから、メインスレッドが使った CPU の周期(待ちの間の空回りも含む)
			std::uint32_t collectCalls;
			std::uint32_t added[4];
			std::uint32_t skipped, mismatched;
			float         gpuRender, gpuShadow;  // 負の値は、結果が無い
			std::int64_t  display;               // 入力を読む前のフレームの区切りから、そのフレームが画面に出るまで(TrackDisplay)。0 は、結果が無い
			std::uint32_t classes[kClassCount], sizes[kSizeCount];  // 範囲 1 以降だけ
			float         unitsPerTexel;                            // 範囲 1
		};

		struct Scene { std::string cell, hour, angle; };

		LogFn                      g_log = nullptr;
		hooks::PatchSet            g_patches{ "renderperf" };
		std::uintptr_t             g_collect = 0, g_append = 0, g_shadow = 0, g_render = 0;
		std::uintptr_t             g_cullingProcess = 0;  // 段階 B の静的な BSCullingProcess
		std::atomic<std::uint32_t> g_mode{ 0 };
		std::atomic<std::uint64_t> g_frame{ 1 };
		std::atomic<bool>          g_start{ false };
		DWORD                      g_mainThread = 0;
		std::atomic<std::uint32_t> g_foreignThread{ 0 };
		GpuTimer                   g_gpu;
		std::vector<Row>           g_rows;  // 始める前に、大きさを決めて確保する。足りなくなったら区間を終える
		std::size_t                g_rowCount = 0;
		Row                        g_now{};

		// 段階 B の間だけ使う、スレッドごとの記録。
		struct Collect
		{
			PassScope::Slot slot;
			std::uint32_t   mode{ 0 };
			std::uint32_t   added{ 0 }, skipped{ 0 }, mismatched{ 0 };
			float           unitsPerTexel{ 0 };
		};
		thread_local Collect t_collect;

		float g_shadowMapSize = 4096.0f, g_ruleTexels = 16.0f;

		Class Classify(const RE::BSGeometry& a_geometry)
		{
			using Type = RE::BSGeometry::Type;
			using Flag = RE::BSShaderProperty::EShaderPropertyFlag;
			const auto* const shader = a_geometry.shaderProperty.get();
			if (a_geometry.alphaProperty) return kAlpha;
			if (a_geometry.skinInstance) return kSkinned;
			const auto type = a_geometry.type.get();
			if (!shader || shader->flags.any(Flag::kTreeAnim, Flag::kSkinned) ||
				(type != Type::kTriShape && type != Type::kMeshLODTriShape && type != Type::kLODMultiIndexTriShape && type != Type::kMultiIndexTriShape && type != Type::kSubIndexTriShape)) return kMoving;
			if (a_geometry.flags.any(RE::NiAVObject::Flag::kAlwaysDraw, RE::NiAVObject::Flag::kIgnoreFade, RE::NiAVObject::Flag::kFixedBound)) return kFlagged;
			const auto& b = a_geometry.worldBound;
			if (!(b.radius > 0.0f) || !std::isfinite(b.radius) || !std::isfinite(b.center.x + b.center.y + b.center.z)) return kBadBound;
			return kOpaque;
		}

		std::uint64_t g_cycles = 0, g_lastCycles = 0, g_firstTsc = 0;
		std::int64_t  g_firstTick = 0;

		std::int64_t Ticks()
		{
			LARGE_INTEGER t;
			QueryPerformanceCounter(&t);
			return t.QuadPart;
		}

		// 101494 +0xB2 の呼び出し(100818)。a_job = 範囲の番号 + 0xB。
		std::uint64_t HookCollect(void* a_light, void* a_data, std::uint32_t* a_mask, void* a_cull, std::uint64_t a_job)
		{
			const auto original = reinterpret_cast<std::uint64_t (*)(void*, void*, std::uint32_t*, void*, std::uint64_t)>(g_collect);
			const auto mode = g_mode.load(std::memory_order_relaxed);
			if (!mode) return original(a_light, a_data, a_mask, a_cull, a_job);

			auto&         c = t_collect;
			const auto    cascade = static_cast<std::uint32_t>(a_job) - 0xB;
			const void*   camera = *reinterpret_cast<void* const*>(static_cast<const std::byte*>(a_data) + 0x40);
			const auto    frame = g_frame.load(std::memory_order_relaxed);
			std::uint64_t result;
			std::int64_t  start = 0, stop = 0;
			c.mode = mode;
			c.added = c.skipped = c.mismatched = 0;
			c.unitsPerTexel = 0.0f;
			if ((mode & (kCensus | kRuleSmall)) && camera) {
				const auto& f = static_cast<const RE::NiCamera*>(camera)->viewFrustum;
				if (f.bOrtho) c.unitsPerTexel = std::abs(f.fRight - f.fLeft) / g_shadowMapSize;
			}
			{
				PassScope scope(c.slot, frame, { .camera = camera, .cascade = cascade });
				if (mode & kMeasure) start = Ticks();
				result = original(a_light, a_data, a_mask, a_cull, a_job);
				if (mode & kMeasure) stop = Ticks();
			}
			if (mode & kMeasure) {
				if (GetCurrentThreadId() == g_mainThread) {
					g_now.collect += stop - start;
					++g_now.collectCalls;
					g_now.added[(std::min)(cascade, 3u)] += c.added;
					g_now.skipped += c.skipped;
					g_now.mismatched += c.mismatched;
					if (cascade == 1) g_now.unitsPerTexel = c.unitsPerTexel;
				} else {
					g_foreignThread.fetch_add(1, std::memory_order_relaxed);
				}
			}
			return result;
		}

		// BSCullingProcess の仮想関数 0x18(74807)。太陽の影だと確かめられないときは、そのまま元へ渡す。
		void HookAppend(RE::BSCullingProcess* a_process, RE::BSGeometry* a_geometry, std::int32_t a_group)
		{
			auto& c = t_collect;
			if (c.slot.active) {
				if (const auto* pass = PassScope::Current(c.slot, g_frame.load(std::memory_order_relaxed))) {
					const auto* p = reinterpret_cast<const std::byte*>(a_process);
					if (reinterpret_cast<std::uintptr_t>(a_process) == g_cullingProcess && *reinterpret_cast<void* const*>(p + 0x18) == pass->camera && p[0x121] == std::byte{ 1 }) {
						if ((c.mode & kCap) && pass->cascade > 0) { ++c.skipped; return; }
						if ((c.mode & (kCensus | kRule | kRuleSmall)) && pass->cascade > 0 && a_geometry) {
							const auto  kind = Classify(*a_geometry);
							const float texels = c.unitsPerTexel > 0.0f ? a_geometry->worldBound.radius * 2.0f / c.unitsPerTexel : 1e9f;
							if (kind == kOpaque && ((c.mode & kRule) || ((c.mode & kRuleSmall) && texels < g_ruleTexels))) { ++c.skipped; return; }
							if ((c.mode & kCensus) && GetCurrentThreadId() == g_mainThread) {
								++g_now.classes[kind];
								if (kind == kOpaque) ++g_now.sizes[texels < 4 ? 0 : texels < 8 ? 1 : texels < 16 ? 2 : texels < 32 ? 3 : texels < 64 ? 4 : 5];
							}
						}
						++c.added;
					} else {
						++c.mismatched;
					}
				}
			}
			reinterpret_cast<void (*)(RE::BSCullingProcess*, RE::BSGeometry*, std::int32_t)>(g_append)(a_process, a_geometry, a_group);
		}

		template <class F>
		std::uint64_t Measured(F&& a_call, std::int64_t& a_ticks, GpuKind a_kind)
		{
			if (!(g_mode.load(std::memory_order_relaxed) & kMeasure)) return a_call();
			if (GetCurrentThreadId() != g_mainThread) { g_foreignThread.fetch_add(1, std::memory_order_relaxed); return a_call(); }
			const auto span = g_gpu.Begin(a_kind);
			const auto start = Ticks();
			const auto result = a_call();
			a_ticks += Ticks() - start;
			g_gpu.End(span);
			return result;
		}

		// 太陽の影の描画(101495)。
		std::uint64_t HookShadow(void* a_light, std::uint32_t* a_index)
		{
			return Measured([&] { return reinterpret_cast<std::uint64_t (*)(void*, std::uint32_t*)>(g_shadow)(a_light, a_index); }, g_now.shadow, kGpuShadow);
		}

		// 画面全体の描画(35559)。Present は含まない。
		std::uint64_t HookRender(void* a_main, std::uint32_t a_arg)
		{
			return Measured([&] { return reinterpret_cast<std::uint64_t (*)(void*, std::uint32_t)>(g_render)(a_main, a_arg); }, g_now.render, kGpuFrame);
		}

		// ---- 自動の計測。全部、メインスレッドのフレームの区切りで進める ----

		enum class Step { kIdle, kMenu, kLoading, kSettling, kRunning, kDone };

		std::vector<Scene> g_scenes;
		std::string        g_pattern = "NCCN", g_out = "renderperf.csv";
		double             g_seconds = 10.0;
		std::uint32_t      g_frames = 1000;
		Step               g_step = Step::kIdle;
		std::size_t        g_scene = 0, g_segment = 0;
		std::int64_t       g_stepStart = 0, g_lastTick = 0, g_segmentStart = 0, g_frequency = 1;
		std::uint32_t      g_segmentFrames = 0;
		bool               g_aiOff = false, g_recording = false;
		constexpr std::uint32_t kDiscard = 60;      // 切り替えのあとに捨てるフレーム
		double                  g_settle = 25.0;    // 場面に入ってから計測までの秒数(読み込みと LOD が落ち着くまで)

		void Go(Step a_step) { g_step = a_step; g_stepStart = Ticks(); }
		double Elapsed(std::int64_t a_from) { return static_cast<double>(Ticks() - a_from) / static_cast<double>(g_frequency); }

		void WriteResults()
		{
			FILE* f = fopen(g_out.c_str(), "w");
			if (!f) { g_log("RENDERPERF_BENCH=FAIL (cannot write %s)", g_out.c_str()); return; }
			fprintf(f, "scene,cell,segment,arm,interval_ms,collect_ms,shadow_ms,render_ms,collect_calls,added0,added1,added2,added3,skipped,mismatched,gpu_render_ms,gpu_shadow_ms,alpha,skinned,moving,flagged,badbound,opaque,lt4,lt8,lt16,lt32,lt64,ge64,units_per_texel,main_cpu_ms,display_ms\n");
			const double ms = 1000.0 / static_cast<double>(g_frequency);
			const double cycleMs = static_cast<double>(Ticks() - g_firstTick) * ms / static_cast<double>(__rdtsc() - g_firstTsc);
			for (std::size_t i = 0; i < g_rowCount; ++i) {
				const auto& r = g_rows[i];
				fprintf(f, "%u,%s,%u,%c,%.4f,%.4f,%.4f,%.4f,%u,%u,%u,%u,%u,%u,%u,%.4f,%.4f", r.scene, g_scenes[r.scene].cell.c_str(), r.segment, r.arm, r.interval * ms, r.collect * ms, r.shadow * ms, r.render * ms,
					r.collectCalls, r.added[0], r.added[1], r.added[2], r.added[3], r.skipped, r.mismatched, r.gpuRender, r.gpuShadow);
				for (const auto n : r.classes) fprintf(f, ",%u", n);
				for (const auto n : r.sizes) fprintf(f, ",%u", n);
				fprintf(f, ",%.4f,%.4f,%.4f\n", r.unitsPerTexel, r.cycles * cycleMs, r.display > 0 ? r.display * ms : -1.0);
			}
			fclose(f);
			g_log("RENDERPERF_BENCH=PASS (%zu rows, %u GPU frames dropped, %u calls on another thread, %s)", g_rowCount, g_gpu.Dropped(), g_foreignThread.load(), g_out.c_str());
		}

		void StartSegment()
		{
			const char arm = g_pattern[g_segment];
			g_mode.store(arm == 'A' ? kMeasure : arm == 'B' ? kMeasure | kCap : arm == 'C' ? kCap : arm == 'R' ? kMeasure | kCensus : arm == 'D' ? kRule : arm == 'E' ? kRuleSmall : 0, std::memory_order_relaxed);
			g_segmentFrames = 0;
			g_recording = false;
		}

		// 直前のフレームを記録する。区間が終わったら true。
		bool Record(std::int64_t a_interval)
		{
			if (++g_segmentFrames <= kDiscard) { g_segmentStart = Ticks(); return false; }
			g_recording = true;
			g_now.scene = static_cast<std::uint32_t>(g_scene);
			g_now.segment = static_cast<std::uint32_t>(g_segment);
			g_now.arm = g_pattern[g_segment];
			g_now.interval = a_interval;
			g_now.cycles = g_cycles - g_lastCycles;
			g_now.gpuRender = g_now.gpuShadow = -1.0f;
			g_rows[g_rowCount++] = g_now;
			if (g_rowCount == g_rows.size()) return true;
			return g_segmentFrames - kDiscard >= g_frames && Elapsed(g_segmentStart) >= g_seconds;
		}

		void Advance(std::int64_t a_interval)
		{
			auto* const ui = RE::UI::GetSingleton();
			const bool  loading = !ui || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME);
			switch (g_step) {
			case Step::kIdle:
				if (g_start.load()) Go(Step::kMenu);
				break;
			case Step::kMenu:
				if (g_scene == 0 && Elapsed(g_stepStart) < 8.0) break;
				g_log("RENDERPERF_BENCH scene=%s", g_scenes[g_scene].cell.c_str());
				engine::RunConsole(("coc " + g_scenes[g_scene].cell).c_str());
				Go(Step::kLoading);
				break;
			case Step::kLoading: {
				const auto* player = RE::PlayerCharacter::GetSingleton();
				if (Elapsed(g_stepStart) > 120.0) { g_log("RENDERPERF_BENCH=FAIL (the scene did not load)"); Go(Step::kDone); break; }
				if (Elapsed(g_stepStart) < 3.0 || loading || ui->IsMenuOpen(RE::MainMenu::MENU_NAME) || !player || !player->Is3DLoaded()) break;
				if (!g_aiOff) { engine::RunConsole("tai"); engine::RunConsole("set timescale to 0"); g_aiOff = true; }
				engine::RunConsole(("set gamehour to " + g_scenes[g_scene].hour).c_str());
				engine::RunConsole("fw 81a");
				engine::RunConsole(("player.setangle z " + g_scenes[g_scene].angle).c_str());
				Go(Step::kSettling);
				break;
			}
			case Step::kSettling:
				if (Elapsed(g_stepStart) < g_settle) break;
				{
					const auto* player = RE::PlayerCharacter::GetSingleton();
					const auto* sky = RE::Sky::GetSingleton();
					const auto  p = player->GetPosition();
					g_log("RENDERPERF_BENCH start scene=%s pos=%.0f,%.0f,%.0f angle=%.3f hour=%.2f weather=%08X foreground=%d", g_scenes[g_scene].cell.c_str(), p.x, p.y, p.z, player->GetAngleZ(),
						sky ? sky->currentGameHour : -1.0f, sky && sky->currentWeather ? sky->currentWeather->GetFormID() : 0, engine::GameInForeground() ? 1 : 0);
				}
				g_segment = 0;
				StartSegment();
				Go(Step::kRunning);
				break;
			case Step::kRunning:
				if (loading || ui->GameIsPaused()) { g_log("RENDERPERF_BENCH=FAIL (interrupted by a menu)"); Go(Step::kDone); break; }
				if (!Record(a_interval)) break;
				if (g_rowCount == g_rows.size()) { g_log("RENDERPERF_BENCH=FAIL (out of rows)"); Go(Step::kDone); break; }
				if (++g_segment < g_pattern.size()) { StartSegment(); break; }
				g_mode.store(0);
				Go(++g_scene < g_scenes.size() ? Step::kMenu : Step::kDone);
				break;
			case Step::kDone:
				if (g_mode.exchange(0) == 0 && Elapsed(g_stepStart) < 1.0) break;  // GPU の結果が出そろうまで
				if (g_recording) g_recording = false;
				g_patches.StillOurs(g_log);
				WriteResults();
				g_step = Step::kIdle;
				g_start.store(false);
				engine::RunConsole("qqq");
				break;
			}
		}

		// 表示の回数ごとに、そのフレームが始まった時刻を覚えておき、Windows が知らせる「最後に画面に出た表示」と突き合わせる。
		// ゲームは、フレームの区切りの直後に入力を読むので、入力から表示までの時間の近似になる(マウスと画面の遅れは含まない)。
		// 値は、結果が届いたフレームの行に入る。待たないので、結果が無いフレームもある。
		IDXGISwapChain* g_swapChain = nullptr;
		std::int64_t    g_presentStart[64]{};
		UINT            g_lastShown = 0;

		std::int64_t TrackDisplay()
		{
			UINT count = 0;
			if (!g_swapChain || FAILED(g_swapChain->GetLastPresentCount(&count))) return 0;
			g_presentStart[count % 64] = g_lastTick;
			DXGI_FRAME_STATISTICS s{};
			const HRESULT hr = g_swapChain->GetFrameStatistics(&s);
			if (static HRESULT logged = E_PENDING; hr != logged) {
				logged = hr;  // 作成の形式によっては、時刻が得られない
				g_log("RENDERPERF frame statistics 0x%08lX presents=%u shown=%u", static_cast<unsigned long>(hr), count, s.PresentCount);
			}
			if (FAILED(hr) || s.PresentCount == g_lastShown || count - s.PresentCount >= 64) return 0;
			g_lastShown = s.PresentCount;
			const auto latency = s.SyncQPCTime.QuadPart - g_presentStart[s.PresentCount % 64];
			return g_presentStart[s.PresentCount % 64] && latency > 0 && latency < g_frequency ? latency : 0;
		}

		void OnFrame()
		{
			if (!g_start.load(std::memory_order_relaxed)) return;
			if (!g_firstTsc) { g_firstTsc = __rdtsc(); g_firstTick = Ticks(); }
			g_lastCycles = g_cycles;
			QueryThreadCycleTime(GetCurrentThread(), &g_cycles);
			const auto now = Ticks();
			if (!g_mainThread) {
				g_mainThread = GetCurrentThreadId();
				const auto* r = RE::BSGraphics::Renderer::GetRendererData();
				if (r) g_swapChain = reinterpret_cast<IDXGISwapChain*>(r->renderWindows[0].swapChain);
				if (!r || !g_gpu.Create(r->forwarder, r->context)) g_log("RENDERPERF GPU timer=FAIL (CPU only)");
				// Present の待ちを外す。ゲームは iVSyncPresentInterval=0 を 1 に直すので、Present が毎回読む値(75461 +0x34)を直接替える。
				if (auto* const renderer = *reinterpret_cast<std::byte**>(REL::ID(524728).address())) {
					auto* const interval = reinterpret_cast<std::uint32_t*>(renderer + 0x30);
					g_log("RENDERPERF present interval %u -> 0", *interval);
					*interval = 0;
				}
			}
			g_gpu.EndFrame();
			GpuTimer::Result result;
			while (g_gpu.Poll(result)) {
				if (result.tag == ~0ull || result.tag >= g_rowCount) continue;
				g_rows[result.tag].gpuRender = result.ms[kGpuFrame];
				g_rows[result.tag].gpuShadow = result.ms[kGpuShadow];
			}
			g_now.display = TrackDisplay();
			Advance(now - g_lastTick);
			g_lastTick = now;
			g_now = {};
			g_frame.fetch_add(1, std::memory_order_relaxed);
			// これから始まるフレームは、(捨てる分でなければ)次の行になる。
			if (g_mode.load(std::memory_order_relaxed) & kMeasure) g_gpu.BeginFrame(g_segmentFrames >= kDiscard ? g_rowCount : ~0ull);
		}

		const char* Env(const char* a_name, const char* a_default)
		{
			const char* v = std::getenv(a_name);
			return v && *v ? v : a_default;
		}

		bool ReadSettings()
		{
			std::string list = Env("SKYSHIM_RENDERPERF_BENCH", "");
			for (std::size_t at = 0; at < list.size();) {
				const auto  end = (std::min)(list.find(';', at), list.size());
				std::string item = list.substr(at, end - at);
				at = end + 1;
				Scene      s{ item, "14", "0" };
				const auto a = item.find(',');
				if (a != std::string::npos) {
					s.cell = item.substr(0, a);
					const auto b = item.find(',', a + 1);
					s.hour = item.substr(a + 1, b == std::string::npos ? b : b - a - 1);
					if (b != std::string::npos) s.angle = item.substr(b + 1);
				}
				if (!s.cell.empty()) g_scenes.push_back(s);
			}
			g_pattern = Env("SKYSHIM_RENDERPERF_PATTERN", "NCCN");
			g_out = Env("SKYSHIM_RENDERPERF_OUT", "renderperf.csv");
			g_ruleTexels = static_cast<float>(std::atof(Env("SKYSHIM_RENDERPERF_TEXELS", "16")));
			g_shadowMapSize = static_cast<float>((std::max)(1, std::atoi(Env("SKYSHIM_RENDERPERF_SHADOWMAP", "4096"))));
			g_seconds = std::atof(Env("SKYSHIM_RENDERPERF_SECONDS", "10"));
			g_frames = static_cast<std::uint32_t>(std::atoi(Env("SKYSHIM_RENDERPERF_FRAMES", "1000")));
			g_settle = std::atof(Env("SKYSHIM_RENDERPERF_SETTLE", "25"));
			return !g_scenes.empty() && g_pattern.find_first_not_of("NABCDER") == std::string::npos;
		}
	}

	bool Install(LogFn a_log)
	{
		if (!std::getenv("SKYSHIM_RENDERPERF_BENCH")) return true;
		g_log = a_log;
		if (!ReadSettings()) { a_log("RENDERPERF=off (bad SKYSHIM_RENDERPERF_* settings)"); return true; }
		LARGE_INTEGER frequency;
		QueryPerformanceFrequency(&frequency);
		g_frequency = frequency.QuadPart;

		const auto at = [](std::uint64_t a_id, std::size_t a_offset = 0) { return REL::ID(a_id).address() + a_offset; };
		g_cullingProcess = at(527895);
		g_patches.AddCall("sun shadow collect", at(101494, 0xB2), at(100818), &HookCollect, &g_collect);
		g_patches.AddPointer("culling append", at(288074, 0x18 * 8), at(74807), &HookAppend, &g_append);
		g_patches.AddPointer("sun shadow render", at(305885, 0x0A * 8), at(101495), &HookShadow, &g_shadow);
		g_patches.AddCall("render", at(35556, 0x2DC), at(35559), &HookRender, &g_render);
		if (!g_patches.Prepare(a_log)) return true;
		// 使う側の準備は、書く前に全部済ませる。1 区間は、秒数とフレーム数の両方を満たすまで。1 秒に 400 フレームまでを見込む。
		g_rows.resize(g_scenes.size() * g_pattern.size() * (std::max)(static_cast<std::size_t>(g_seconds * 400.0), static_cast<std::size_t>(g_frames) + 1) + 1);
		const auto state = g_patches.Commit(a_log);
		if (state == hooks::State::kApplied) mainthread::AddFrameCallback(&OnFrame);
		return state != hooks::State::kCorrupted;
	}

	void OnDataLoaded()
	{
		if (g_patches.state() == hooks::State::kApplied) g_start.store(true);
	}
#endif
}
