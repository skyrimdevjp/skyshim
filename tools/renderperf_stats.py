"""renderperf の計測(SKYSHIM_RENDERPERF_BENCH)の CSV を集計する。標準ライブラリだけを使う。

使い方: python renderperf_stats.py <CSV> [<CSV> ...]
場面ごとに、区間(同じ設定が続いた一まとまり)の平均を 1 つの標本として扱い、N(何もしない)との差を出す。
組は、同じ起動の同じ場面で、並びの中の近いもの同士(N C C N なら 2 組)。組が 3 つ以上あれば、95% 信頼区間も出す。
"""
import csv
import math
import statistics as st
import sys

T95 = [0, 12.71, 4.30, 3.18, 2.78, 2.57, 2.45, 2.36, 2.31, 2.26, 2.23, 2.20, 2.18, 2.16, 2.14, 2.13, 2.12, 2.11, 2.10, 2.09, 2.09]


def pct(values, p):
    v = sorted(values)
    return v[min(len(v) - 1, int(p * len(v)))]


def mean(rows, key):
    v = [float(r[key]) for r in rows]
    v = [x for x in v if x >= 0]
    return st.fmean(v) if v else float('nan')


cells = {}
for run, path in enumerate(sys.argv[1:]):
    for r in csv.DictReader(open(path)):
        cells.setdefault(r['cell'], {}).setdefault((run, int(r['segment'])), []).append(r)

for cell, segments in cells.items():
    print(f'\n== {cell}')
    print('run seg arm frames  mean_ms   p95    p99 | collect shadow render(CPU) | gpu_render gpu_shadow | added per cascade, skipped, mismatched')
    for (run, seg), rows in segments.items():
        t = [float(r['interval_ms']) for r in rows]
        line = f'{run:3} {seg:3}  {rows[0]["arm"]}  {len(rows):6} {st.fmean(t):8.3f} {pct(t, .95):6.2f} {pct(t, .99):6.2f}'
        if rows[0]['arm'] in 'ABR':
            line += f' | {mean(rows, "collect_ms"):6.3f} {mean(rows, "shadow_ms"):6.3f} {mean(rows, "render_ms"):7.3f}     | {mean(rows, "gpu_render_ms"):7.3f} {mean(rows, "gpu_shadow_ms"):8.3f}   |'
            line += ' '.join(f' {mean(rows, k):.0f}' for k in ('added0', 'added1', 'added2', 'added3', 'skipped', 'mismatched'))
        print(line)
    # A/A: 隣り合う N どうしの差。測り方そのものの揺れで、これより小さい差は信用できない。
    free = [st.fmean(float(r['interval_ms']) for r in rows) for _, rows in sorted(segments.items()) if rows[0]['arm'] == 'N']
    keys = [k for k, rows in sorted(segments.items()) if rows[0]['arm'] == 'N']
    noise = [(b / a - 1) * 100 for a, b, k, m in zip(free, free[1:], keys, keys[1:]) if k[0] == m[0] and m[1] == k[1] + 1]
    if noise:
        text = 'N vs N (noise): ' + ', '.join(f'{d:+.2f}%' for d in noise)
        if len(noise) > 2:
            half = T95[min(len(noise) - 1, 20)] * st.stdev(noise) / math.sqrt(len(noise))
            text += f'  mean {st.fmean(noise):+.2f}%  95% CI [{st.fmean(noise) - half:+.2f}, {st.fmean(noise) + half:+.2f}]'
        print(text)
    census = [r for rows in segments.values() if rows[0]['arm'] == 'R' for r in rows]
    if census:
        print('census (far cascades, per frame): ' + ', '.join(f'{k} {mean(census, k):.0f}' for k in ('alpha', 'skinned', 'moving', 'flagged', 'badbound', 'opaque')))
        print('  opaque by size in texels: ' + ', '.join(f'{k} {mean(census, k):.0f}' for k in ('lt4', 'lt8', 'lt16', 'lt32', 'lt64', 'ge64')) + f'  (units per texel {mean(census, "units_per_texel"):.3f})')
    for arm in 'ABCDE':
        diffs, stats = [], {k: [] for k in ('mean', 'p95', 'p99')}
        for run in {k[0] for k in segments}:
            order = [(seg, rows) for (r, seg), rows in sorted(segments.items()) if r == run]
            free = [x for x in order if x[1][0]['arm'] == 'N']
            for seg, rows in order:
                if rows[0]['arm'] != arm or not free:
                    continue
                base = min(free, key=lambda x: (abs(x[0] - seg), x[0]))
                if len(free) > 1:
                    free.remove(base)
                a, b = ([float(r['interval_ms']) for r in x] for x in (base[1], rows))
                diffs.append((st.fmean(b) / st.fmean(a) - 1) * 100)
                stats['p95'].append((pct(b, .95) / pct(a, .95) - 1) * 100)
                stats['p99'].append((pct(b, .99) / pct(a, .99) - 1) * 100)
        if diffs:
            text = f'{arm} vs N: frame time {st.fmean(diffs):+.2f}% (pairs: ' + ', '.join(f'{d:+.2f}' for d in diffs) + ')'
            if len(diffs) > 2:
                half = T95[min(len(diffs) - 1, 20)] * st.stdev(diffs) / math.sqrt(len(diffs))
                text += f'  95% CI [{st.fmean(diffs) - half:+.2f}, {st.fmean(diffs) + half:+.2f}]'
            print(text + f'  p95 {st.fmean(stats["p95"]):+.2f}%  p99 {st.fmean(stats["p99"]):+.2f}%')
