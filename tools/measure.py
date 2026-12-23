"""Capture per-second SmartPerf samples from a foreground game via hdc."""
import argparse
import json
import math
import re
import statistics
import subprocess
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def parse(text):
    samples = []
    current = {}
    for key, value in re.findall(r'^order:\d+ (\w+)=(.*)$', text, re.M):
        if key == 'fpsJitters':
            current['intervals_ns'] = [int(x) for x in value.split(';;') if x.strip()]
        elif key == 'childPss':
            if 'NA' in value:
                current['incomplete_child_pss'] = True
            current['children_pss_kib'] = {
                pid: int(kib) for pid, kib in re.findall(r'(\d+):(\d+)', value)
            }
        elif key == 'pss' and value.strip() == 'NA':
            current[key] = None
        elif key in ('fps', 'refreshrate', 'pss', 'timestamp'):
            current[key] = int(value)
            if key == 'timestamp':
                if not {'fps', 'intervals_ns', 'refreshrate'} <= current.keys():
                    raise ValueError('SmartPerf 采样缺少帧率、帧间隔或刷新率')
                samples.append(current)
                current = {}
    return samples


def summary(samples):
    if not samples:
        raise ValueError('没有 SmartPerf 数据')
    frames = sorted(n for row in samples for n in row['intervals_ns'])
    if not frames or frames[0] <= 0:
        raise ValueError('没有有效的帧间隔')

    def percentile(q):
        return round(frames[math.ceil(len(frames) * q) - 1] / 1e6, 3)

    result = {
        'samples': len(samples),
        'fps_mean': round(statistics.mean(s['fps'] for s in samples), 2),
        'intervals': len(frames),
        'p95_ms': percentile(.95),
        'p99_ms': percentile(.99),
        'above_33_3_ms': sum(n > 33_300_000 for n in frames),
        'above_50_ms': sum(n > 50_000_000 for n in frames),
    }
    if any('pss' in row or 'children_pss_kib' in row for row in samples):
        missing = sum(row.get('pss') is None for row in samples)
        incomplete = sum(bool(row.get('incomplete_child_pss')) for row in samples)
        if missing or incomplete:
            result.update(missing_pss_samples=missing, incomplete_child_pss_samples=incomplete)
        else:
            result['peak_pss_mib'] = round(max(row['pss'] + sum(row.get('children_pss_kib', {}).values())
                                               for row in samples) / 1024, 1)
    if any(row['fps'] == 0 for row in samples):
        result['zero_fps_samples'] = sum(row['fps'] == 0 for row in samples)
    return result


def process_memory(bundle):
    # The player belongs to appspawn, so following only the UI process's children misses it.
    cmd = f'''ps -A -o PID,NAME | while read -r pid name; do
        case "$name" in {bundle}|{bundle}:*)
            echo "$pid $name"
            hidumper --mem "$pid" | grep -E '^ *(GL|Total) +[0-9]+' | head -2
        ;; esac
    done'''
    raw = subprocess.check_output(['hdc', 'shell', cmd], text=True, timeout=15)
    rows = {}
    for line in raw.splitlines():
        parts = line.split()
        if len(parts) < 2:
            continue
        if parts[0].isdigit():
            pid = parts[0]
            rows[pid] = {'name': parts[1]}
        elif parts[0] in ('GL', 'Total'):
            rows[pid]['gl_kib' if parts[0] == 'GL' else 'pss_kib'] = int(parts[1])
    if not rows or any('pss_kib' not in row for row in rows.values()):
        raise ValueError('无法取得完整的应用进程内存')
    return rows


def collect(bundle, seconds):
    cmd = f'SP_daemon -N {seconds} -PKG {bundle} -f'
    memory = []
    with ThreadPoolExecutor(max_workers=1) as worker:
        start = time.monotonic()
        frames = worker.submit(subprocess.check_output, ['hdc', 'shell', cmd], text=True)
        for offset in range(0, seconds, 6):
            time.sleep(max(0, start + offset - time.monotonic()))
            if frames.done():
                break
            elapsed = round(time.monotonic() - start, 3)
            memory.append({'seconds': elapsed, 'processes': process_memory(bundle)})
        return frames.result(), memory


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bundle')
    parser.add_argument('output', type=Path)
    parser.add_argument('--label', required=True, help='场景、版本和显示条件')
    parser.add_argument('--seconds', type=int, default=120)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--fps-only', action='store_true', help='不采集进程内存')
    mode.add_argument('--process-memory', action='store_true', help='每六秒按包名匹配进程，分别读取 hidumper PSS')
    parser.add_argument('--from-log', type=Path, help='读取已保存的 SP_daemon 输出')
    args = parser.parse_args()
    if not re.fullmatch(r'[a-zA-Z0-9_.]+', args.bundle) or args.seconds < 1:
        parser.error('请提供有效的包名和采样时长')
    memory = []
    if args.process_memory:
        if args.from_log:
            parser.error('按进程采样需要实时连接设备')
        text, memory = collect(args.bundle, args.seconds)
    elif args.from_log:
        text = args.from_log.read_text()
    else:
        cmd = f'SP_daemon -N {args.seconds} -PKG {args.bundle} -f'
        if not args.fps_only:
            cmd += ' -r'
        text = subprocess.check_output(['hdc', 'shell', cmd], text=True)
    samples = parse(text)
    if len(samples) != args.seconds:
        parser.error(f'期望 {args.seconds} 次采样，实际 {len(samples)} 次')
    result = dict(bundle=args.bundle, label=args.label, summary=summary(samples), samples=samples)
    if memory:
        result['memory'] = memory
        totals = [sum(p['pss_kib'] for p in r['processes'].values()) for r in memory]
        result['summary']['process_pss_peak_mib'] = round(max(totals) / 1024, 1)
    with args.output.open('x') as out:
        json.dump(result, out, ensure_ascii=False, separators=(',', ':'))
        out.write('\n')
    print(result['summary'])


if __name__ == '__main__':
    main()
