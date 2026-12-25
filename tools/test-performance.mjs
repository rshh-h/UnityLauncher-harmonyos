import assert from 'node:assert/strict';
import { test } from 'node:test';
import { FrameStats, RecentFrames, readRecord, rowsOf, evidence } from '../launcher/entry/src/main/ets/pages/Performance.ts';

const batch = { width: 800, height: 600, displayHz: 60, rssKiB: -1, dropped: 0, errors: 0 };
const frame = (dt, end = dt) => [end, dt, 2000, 4000, 3000, 1000, -1, 5000];
test('全段使用累计时间，1% Low 使用最慢 1% 的平均间隔', () => {
  const s = new FrameStats();
  assert.equal(s.report().count, 0);
  s.add({ ...batch, dropped: 2, rssKiB: 1024 }, Array.from({ length: 99 }, () => frame(10000)));
  s.add({ ...batch, errors: 1 }, [frame(30000), frame(50000)]);
  const r = s.report();
  assert.equal(r.count, 101);
  assert.ok(Math.abs(r.fps - 101 / 1.07) < 1e-6);
  assert.deepEqual([r.low, r.p95, r.p99, r.max, r.cpu, r.swap], [25, 10, 30, 50, 4, 2]);
  assert.deepEqual([r.peakKiB, r.dropped, r.errors], [1024, 2, 1]);
  assert.match(evidence(r.worst), /未覆盖 44.00\n同期完成的资源调用 5.00.*GC —/);
});
test('严格阈值和单帧下限', () => {
  const s = new FrameStats();
  const rows = rowsOf({ ...batch, samples: Float64Array.from([25000,33300,50000,50001].flatMap(t => frame(t))) });
  s.add(batch, rows);
  const r = s.report();
  assert.deepEqual([r.above25, r.above33, r.above50], [3, 2, 1]);
  assert.equal(r.low, 1e6/50001);
});
test('滚动五秒，停更后清空过期帧与 RSS', () => {
  const live = new RecentFrames();
  live.update({ ...batch, rssKiB: 123 }, [frame(10000)], 1);
  const m = live.update(batch, [frame(50000, 5020000)], 251);
  assert.equal(m.summary.fps, 20);
  assert.equal(m.rss, 123);
  assert.deepEqual(m.points, [[0, 0]]);
  assert.equal(live.update(batch, [], 1500).summary.count, 0);
  assert.equal(live.update(batch, [], 2600).rss, -1);
});
test('历史只读首尾，残缺行不能生成完整报告', () => {
  const head = '{"event":"start","schema":1,"game":"测试"}\n';
  assert.equal(readRecord('a', head, '...\n{"event":"end","reason":"stop"}\n').end.reason, 'stop');
  for (const tail of ['...\n{"event":','{"event":"frames"}\n','']) {
    const item = readRecord('a', head, tail);
    assert.equal(item.header.game, '测试');
    assert.equal(item.end, undefined);
  }
});

test('面板独立报告系统刷新率和提交速率，读取失败不沿用旧值', () => {
  const live = new RecentFrames();
  const m = live.update(batch, [frame(8400)], 100);
  assert.equal(m.displayHz, 60);
  assert.ok(m.summary.fps > 119);
  assert.equal(live.update({ ...batch, displayHz: 120 }, [], 350).displayHz, 120);
  assert.equal(live.update({ ...batch, displayHz: 0 }, [], 600).displayHz, 0);
});
