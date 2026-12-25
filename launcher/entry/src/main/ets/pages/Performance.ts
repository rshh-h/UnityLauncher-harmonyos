// Keep the raw order in sync with native/player/performance.c. All times in µs.
export const columns: string[] = ['end_us', 'interval_us', 'swap_us', 'thread_cpu_us',
  'shader_us', 'texture_us', 'gc_completed_us', 'asset_completed_us'];
export const frameLimit: number = 120000;

export interface FrameBatch {
  width: number;
  height: number;
  displayHz: number;
  rssKiB: number;
  dropped: number;
  errors: number;
  samples?: Float64Array;
}

export interface FrameReport {
  count: number;
  fps: number;
  low: number;
  p95: number;
  p99: number;
  max: number;
  above25: number;
  above33: number;
  above50: number;
  cpu: number;
  swap: number;
  peakKiB: number;
  dropped: number;
  errors: number;
  worst: number[];
}

function average(values: Float64Array, start: number): number {
  let sum = 0;
  for (let i = start; i < values.length; i++) sum += values[i];
  return sum / (values.length - start);
}

export class FrameStats {
  private times: number[] = [];
  private cpu: number = 0;
  private swap: number = 0;
  private peak: number = -1;
  private dropped: number = 0;
  private errors: number = 0;
  private worst: number[] = [];

  get count(): number { return this.times.length; }

  add(batch: FrameBatch, rows: number[][]): void {
    this.peak = Math.max(this.peak, batch.rssKiB);
    this.dropped += batch.dropped;
    this.errors += batch.errors;
    for (const r of rows) {
      this.times.push(r[1]);
      this.swap += r[2];
      this.cpu += r[3];
      if (!this.worst.length || r[1] > this.worst[1]) this.worst = r;
    }
  }

  report(): FrameReport {
    const sorted = new Float64Array(this.times).sort();
    const n = sorted.length;
    return {
      count: n, fps: n ? 1000000 / average(sorted, 0) : 0,
      low: n ? 1000000 / average(sorted, n - Math.ceil(n / 100)) : 0,
      p95: n ? sorted[Math.ceil(n * 0.95) - 1] / 1000 : 0,
      p99: n ? sorted[Math.ceil(n * 0.99) - 1] / 1000 : 0,
      max: n ? sorted[n - 1] / 1000 : 0,
      above25: sorted.filter((t: number) => t > 25000).length,
      above33: sorted.filter((t: number) => t > 33300).length,
      above50: sorted.filter((t: number) => t > 50000).length,
      cpu: n ? this.cpu / n / 1000 : 0, swap: n ? this.swap / n / 1000 : 0,
      peakKiB: this.peak, dropped: this.dropped, errors: this.errors, worst: this.worst
    };
  }
}

export function rowsOf(batch: FrameBatch): number[][] {
  const data = batch.samples;
  const rows: number[][] = [];
  if (data) {
    for (let i = 0; i < data.length; i += columns.length) {
      const row: number[] = [];
      for (let k = 0; k < columns.length; k++) row.push(data[i + k]);
      if (row[1] > 0) rows.push(row);
    }
  }
  return rows;
}

export interface LiveMetrics {
  summary: FrameReport;
  displayHz: number;
  rss: number;
  points: number[][];
}

export class RecentFrames {
  private rows: number[][] = [];
  private latest: number = 0;
  private rss: number = -1;
  private lastRss: number = 0;

  update(batch: FrameBatch, rows: number[][], now: number): LiveMetrics {
    if (batch.rssKiB >= 0) {
      this.rss = batch.rssKiB;
      this.lastRss = now;
    }
    if (rows.length) {
      this.latest = now;
      const cutoff = rows[rows.length - 1][0] - 5000000;
      this.rows = this.rows.concat(rows).filter((r: number[]) => r[0] > cutoff);
    } else if (now - this.latest > 1000) {
      this.rows = [];
    }
    const stats = new FrameStats();
    stats.add(batch, this.rows);
    // Show the last 150 intervals, with a fixed 0–50 ms vertical scale.
    const points: number[][] = [];
    const start = Math.max(this.rows.length - 150, 0);
    for (let i = start; i < this.rows.length; i++) {
      points.push([(i - start) * 1.6, 44 - Math.min(1, this.rows[i][1] / 50000) * 44]);
    }
    return { summary: stats.report(), displayHz: batch.displayHz, rss: now - this.lastRss > 2500 ? -1 : this.rss, points };
  }
}

export function memory(kib: number): string {
  return kib < 0 ? '—' : (kib / 1024).toFixed(0) + ' MiB';
}

export function reportLine(r: FrameReport): string {
  if (!r.count) return '未采到完整帧间隔';
  return '提交 ' + r.fps.toFixed(1) + ' FPS   ·   1% Low ' + r.low.toFixed(1) + '   ·   P99 ' + r.p99.toFixed(1) +
    ' ms   ·   峰值 RSS ' + memory(r.peakKiB);
}

export function evidence(row: number[]): string {
  if (!row.length) return '';
  const asset = row.length > 7 ? (row[7] / 1000).toFixed(2) : '—';
  return '最慢帧 ' + (row[1] / 1000).toFixed(2) + ' ms    交换 ' + (row[2] / 1000).toFixed(2) +
    '    着色器 ' + (row[4] / 1000).toFixed(2) + '    纹理 ' + (row[5] / 1000).toFixed(2) +
    '    未覆盖 ' + (Math.max(0, row[1] - row[2] - row[4] - row[5]) / 1000).toFixed(2) +
    '\n同期完成的资源调用 ' + asset + '    GC ' + (row[6] < 0 ? '—' : (row[6] / 1000).toFixed(2)) + '（毫秒）';
}

export interface RecordHeader {
  event: string;
  schema: number;
  measurement: string;
  started: number;
  game: string;
  build: string;
  player: string;
  mode: string;
  system: string;
  device: string;
  size: string;
  columns: string[];
}

export interface RecordEnd {
  event: string;
  reason: string;
  ended: number;
  summary: FrameReport;
}

export interface HistoryItem {
  name: string;
  header?: RecordHeader;
  end?: RecordEnd;
}

export function readRecord(name: string, head: string, tail: string): HistoryItem {
  const item: HistoryItem = { name };
  try {
    const header = JSON.parse(head.split('\n')[0]) as RecordHeader;
    if (header.event === 'start' && header.schema === 1) item.header = header;
    const lines = tail.trimEnd().split('\n');
    const end = JSON.parse(lines[lines.length - 1]) as RecordEnd;
    if (item.header && end.event === 'end') item.end = end;
  } catch {
    // An interrupted recording can have a partial final line. Keep it exportable.
  }
  return item;
}
