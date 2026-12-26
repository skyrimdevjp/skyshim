#pragma once
// 描画の計測(docs/RENDER_PERF_SPEC.md の 3 章)。環境変数 SKYSHIM_RENDERPERF_BENCH があるときだけ動く。無ければ、割り込みを 1 つも入れない。
//   SKYSHIM_RENDERPERF_BENCH    場面の並び。「セル,時刻,向き」を ; で区切る(例: Riverwood,14,0;WhiterunExterior01,14,90)
//   SKYSHIM_RENDERPERF_PATTERN  区間の並び(既定 NCCN)。N=フレームの間隔だけ、A=計測、C=上限の実験、B=計測と上限の実験、
//                               R=計測と内訳の集計、D=仕様書 5.2 の条件に合う物だけを大きさを問わず除く、E=そのうち小さい物だけを除く
//   SKYSHIM_RENDERPERF_TEXELS   E で除く大きさ(影の地図での直径、既定 16)   SKYSHIM_RENDERPERF_SHADOWMAP  影の地図の幅(既定 4096)
//   SKYSHIM_RENDERPERF_SECONDS  1 区間の最小の秒数(既定 10)   SKYSHIM_RENDERPERF_FRAMES  1 区間の最小のフレーム数(既定 1000)
//   SKYSHIM_RENDERPERF_OUT      結果の CSV のパス(既定は、ゲームのフォルダの renderperf.csv)
// 上限の実験: 最も近い範囲のほかは、太陽の影に何も追加しない。絵が崩れるので、計測のためだけに使う。
namespace skyshim::renderperf
{
	using LogFn = void (*)(const char*, ...);

	// RuntimeInit の中で呼ぶ。false は、ゲームのコードを元に戻せなかったとき(呼び出し側は、起動を止める)。
	bool Install(LogFn a_log);
	// メインメニューが開いたとき(どのスレッドからでも)。
	void OnDataLoaded();
}
