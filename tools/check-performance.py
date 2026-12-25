"""Independently check an exported native recording and optional [render] batches."""
import argparse
import json
import math
import re
from pathlib import Path


def check(path, render_log, slow_ms):
    with path.open() as stream:
        header = json.loads(next(stream))
        if header['event'] != 'start' or header['schema'] != 1:
            raise ValueError('不支持的文件头')
        events = [json.loads(line) for line in stream]
    if not events or events[-1]['event'] != 'end':
        raise ValueError('缺少结束记录')
    report = events.pop()['summary']
    rows = [row for event in events for row in event['rows']]
    if any(len(r) != len(header['columns']) or not 0 <= r[2] <= r[1] or not r[1] for r in rows):
        raise ValueError('帧样本错误')
    times = sorted(r[1] for r in rows)
    n = len(times)
    slow = times[-math.ceil(n / 100):]
    expected = dict(count=n, fps=1e6 * n / sum(times) if n else 0,
                    low=1e6 * len(slow) / sum(slow) if n else 0,
                    p95=times[math.ceil(n * .95) - 1] / 1000 if n else 0,
                    p99=times[math.ceil(n * .99) - 1] / 1000 if n else 0,
                    max=times[-1] / 1000 if n else 0,
                    above25=sum(t > 25000 for t in times),
                    above33=sum(t > 33300 for t in times),
                    above50=sum(t > 50000 for t in times),
                    cpu=sum(r[3] for r in rows) / (n or 1) / 1000,
                    swap=sum(r[2] for r in rows) / (n or 1) / 1000,
                    dropped=sum(e['dropped'] for e in events), errors=sum(e['errors'] for e in events),
                    peakKiB=max((e['rssKiB'] for e in events), default=-1))
    for key, value in expected.items():
        if not math.isclose(report[key], value, abs_tol=1e-9):
            raise ValueError(f'{key} 应为 {value}，实际为 {report[key]}')
    if report['worst'] != max(rows, key=lambda r: r[1], default=[]):
        raise ValueError('最慢帧不一致')
    print(f"{path.name}  {n} 个间隔  {report['fps']:.2f} FPS  "
          f"丢样 {report['dropped']}  交换失败 {report['errors']}  摘要吻合")
    if slow_ms is not None:
        print('结束时间(单调秒)   间隔ms    交换ms  线程CPUms   着色器ms   纹理ms     GCms  资源调用ms')
        for row in rows:
            if row[1] > slow_ms * 1000:
                values = [f'{x / 1000:8.3f}' if x >= 0 else '       —' for x in row[1:]]
                if len(row) == 7:
                    values.append('       —')
                print(f'{row[0] / 1e6:16.6f} ' + ' '.join(values))
    if not render_log:
        return
    ends = {r[0] // 1000: i for i, r in enumerate(rows, 1)}
    pattern = r'frames=300 end_ms=(\d+) before_ms=([\d.]+) swap_ms=([\d.]+) cpu_ms=([\d.]+)'
    differences = []
    for ts, before, swap, cpu in re.findall(pattern, render_log.read_text()):
        end = ends.get(int(ts), 0)
        if end < 300:
            continue
        group = rows[end - 300:end]
        delta = [sum(r[k] for r in group) / 300000 for k in (1, 2, 3)]
        differences.append(max(abs(delta[0] - delta[1] - float(before)),
                               abs(delta[1] - float(swap)), abs(delta[2] - float(cpu))))
    if not differences or max(differences) > .002:
        raise ValueError(f'无法对齐 300 帧日志，或误差大于 0.002 ms，匹配结果 {differences}')
    print(f'匹配 {len(differences)} 组 300 帧日志，最大平均耗时差 {max(differences):.6f} ms')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('files', type=Path, nargs='+')
    parser.add_argument('--slow-ms', type=float, help='列出超过给定毫秒数的帧，GC 与资源调用可能跨线程、跨帧')
    parser.add_argument('--render-log', type=Path, help='同一次游戏的 [render] 日志')
    args = parser.parse_args()
    for recording in args.files:
        check(recording, args.render_log, args.slow_ms)
