import { fileIo as fs, picker } from '@kit.CoreFileKit';
import { common } from '@kit.AbilityKit';
import { util } from '@kit.ArkTS';
import { FrameBatch, FrameStats, FrameReport, RecordHeader, RecordEnd, HistoryItem,
  readRecord, frameLimit, reportLine, evidence, LiveMetrics, memory } from './Performance';

const folder = '/performance-records';

function recordNames(dir: string): string[] {
  if (!fs.accessSync(dir)) return [];
  return fs.listFileSync(dir).filter((name: string) => /^perf-[0-9]+-[0-9]+\.jsonl$/.test(name)).sort().reverse();
}

function history(dir: string): HistoryItem[] {
  return recordNames(dir).map((name: string): HistoryItem => {
    const path = dir + '/' + name;
    const size = fs.statSync(path).size;
    if (!size) return { name };
    const head = fs.readTextSync(path, { length: Math.min(size, 4096) });
    const tail = size > 4096 ? fs.readTextSync(path, { offset: size - 4096, length: 4096 }) : head;
    return readRecord(name, head, tail);
  });
}

interface SampleEvent {
  event: string;
  time: number;
  width: number;
  height: number;
  displayHz: number;
  rssKiB: number;
  dropped: number;
  errors: number;
  rows: number[][];
}

export class PerformanceRecord {
  private file: fs.File;
  private stats: FrameStats = new FrameStats();
  private pending: Promise<void> = Promise.resolve();
  private queued: number = 0;
  private encoder: util.TextEncoder = new util.TextEncoder();
  failure: string = '';
  started: number;

  constructor(filesDir: string, header: RecordHeader) {
    this.started = header.started;
    const dir = filesDir + folder;
    if (!fs.accessSync(dir)) fs.mkdirSync(dir);
    const previous = recordNames(dir);
    let serial = 0;
    let path: string;
    do {
      path = dir + '/perf-' + this.started + '-' + serial++ + '.jsonl';
    } while (fs.accessSync(path));
    this.file = fs.openSync(path, fs.OpenMode.WRITE_ONLY | fs.OpenMode.CREATE);
    this.enqueue(JSON.stringify(header));
    for (const old of previous.slice(7)) fs.unlink(dir + '/' + old).catch(() => {});
  }

  private enqueue(line: string): void {
    if (this.queued >= 16) {
      this.failure = '存储写入过慢，录制已中断';
      return;
    }
    this.queued++;
    this.pending = this.pending.then(async () => {
      if (!this.failure) {
        const bytes = this.encoder.encodeInto(line + '\n');
        const written = await fs.write(this.file.fd, bytes.buffer);
        if (written !== bytes.byteLength) throw new Error('写入不完整');
      }
    }).catch((e: Error) => {
      this.failure = '录制写入失败 · ' + e.message;
    }).finally(() => { this.queued--; });
  }

  append(batch: FrameBatch, rows: number[][]): boolean {
    const kept = rows.slice(0, frameLimit - this.stats.count);
    this.stats.add(batch, kept);
    const event: SampleEvent = { event: 'frames', time: Date.now(), width: batch.width,
      height: batch.height, displayHz: batch.displayHz, rssKiB: batch.rssKiB,
      dropped: batch.dropped, errors: batch.errors, rows: kept };
    this.enqueue(JSON.stringify(event));
    return this.stats.count >= frameLimit || Date.now() - this.started >= 3600000 || !!this.failure;
  }

  async stop(reason: string): Promise<FrameReport> {
    const summary = this.stats.report();
    const end: RecordEnd = { event: 'end', ended: Date.now(), reason, summary };
    this.enqueue(JSON.stringify(end));
    await this.pending;
    await fs.close(this.file);
    if (this.failure) throw new Error(this.failure);
    return summary;
  }
}

@Component
export struct PerformanceOverlay {
  @Prop metrics: LiveMetrics;

  build() {
    Column({ space: 5 }) {
      if (this.metrics.summary.count) {
        Row() {
          Text('提交 ' + this.metrics.summary.fps.toFixed(1) + ' FPS').fontSize(17).fontWeight(FontWeight.Bold).fontColor('#50E3C2')
          Blank()
          Text('1% Low  ' + this.metrics.summary.low.toFixed(1)).fontSize(13).fontColor('#EDF5FF')
        }.width('100%')
        Stack() {
          Divider().color('#526F88').margin({ top: 14 })
          if (this.metrics.points.length > 1) {
            Polyline().width(240).height(44).points(this.metrics.points).stroke('#50E3C2').strokeWidth(1.4)
              .fill(Color.Transparent)
          }
        }.width(240).height(44)
        Text('提交间隔 0–50 ms    P99 ' + this.metrics.summary.p99.toFixed(1) + ' ms')
          .fontSize(12).fontColor('#A8BDD2')
        Text('线程 CPU ' + this.metrics.summary.cpu.toFixed(2) + ' ms    交换 ' +
          this.metrics.summary.swap.toFixed(2) + ' ms').fontSize(13).fontColor('#EDF5FF')
        Text('屏幕 ' + (this.metrics.displayHz > 0 ? this.metrics.displayHz + ' Hz' : '—') +
          '    游戏 RSS ' + memory(this.metrics.rss)).fontSize(13).fontColor('#EDF5FF')
      } else {
        Text('等待画面提交…').fontSize(14).fontColor('#EDF5FF')
      }
    }.alignItems(HorizontalAlign.Start).width(264).padding(12).borderRadius(12)
      .backgroundColor('#DB0C1521').hitTestBehavior(HitTestMode.None)
  }
}

@Component
export struct PerformanceHistory {
  private context: common.UIAbilityContext = this.getUIContext().getHostContext() as common.UIAbilityContext;
  @State private items: HistoryItem[] = [];
  @State private hint: string = '';
  @State private busy: boolean = false;

  aboutToAppear(): void {
    try {
      this.items = history(this.context.filesDir + folder);
    } catch (e) {
      this.hint = '读取历史失败 · ' + (e as Error).message;
    }
  }

  private async save(name: string): Promise<void> {
    this.busy = true;
    this.hint = '';
    try {
      const options = new picker.DocumentSaveOptions();
      options.newFileNames = [name];
      const uris = await new picker.DocumentViewPicker(this.context).save(options);
      if (!uris.length) return;
      const path = this.context.filesDir + folder + '/' + name;
      const dest = await fs.open(uris[0], fs.OpenMode.CREATE | fs.OpenMode.WRITE_ONLY | fs.OpenMode.TRUNC);
      try {
        await fs.copyFile(path, dest.fd);
      } finally {
        await fs.close(dest);
      }
      this.hint = '已导出 ' + name;
    } catch (e) {
      this.hint = '未导出 · ' + (e as Error).message;
    } finally {
      this.busy = false;
    }
  }

  @Builder
  details(r: FrameReport) {
    Text(reportLine(r)).fontColor('#50E3C2').fontSize(15)
    if (r.count) {
      Text(r.count + ' 个间隔    P95 ' + r.p95.toFixed(1) + ' ms    超过 25 / 33.3 / 50 ms    ' +
        r.above25 + ' / ' + r.above33 + ' / ' + r.above50).fontColor('#EDF5FF').fontSize(14)
      Text(evidence(r.worst)).fontColor('#A8BDD2').fontSize(13).lineHeight(19)
    }
    if (r.errors || r.dropped) {
      Text('丢失采样 ' + r.dropped + '    交换失败 ' + r.errors).fontSize(13).fontColor('#FFAB8E')
    }
  }

  build() {
    Column({ space: 12 }) {
      Text('统计游戏提交的画面，屏幕实际显示的帧数可能更少。最近 8 份保存在本机。').fontColor('#A8BDD2').fontSize(14)
      if (this.hint) {
        Text(this.hint).fontColor('#EDF5FF').fontSize(14).id('perf-export-result')
      }
      if (!this.items.length) {
        Text('进入原生游戏，点「开始录制」即可保存性能记录。').fontColor('#EDF5FF').fontSize(15)
      }
      ForEach(this.items, (item: HistoryItem) => {
        Divider().color('#2A4057')
        Row() {
          Column({ space: 4 }) {
            Text(item.header?.game ?? item.name).fontSize(17).fontColor('#EDF5FF').fontWeight(FontWeight.Medium)
            if (item.header) {
              Text(new Date(item.header.started).toLocaleString() + '  ·  Unity ' + item.header.player +
                '  ·  ' + item.header.size + (item.end ? '  ·  ' +
                Math.round((item.end.ended - item.header.started) / 1000) + ' 秒  ·  ' + item.end.reason : ''))
                .fontSize(13).fontColor('#A8BDD2')
            }
          }.alignItems(HorizontalAlign.Start).layoutWeight(1)
          Button('导出 JSONL').fontSize(14).enabled(!this.busy).backgroundColor('#26455E')
            .onClick(() => this.save(item.name))
        }.width('100%')
        if (item.end) {
          this.details(item.end.summary)
        } else {
          Text('记录未完成，可导出已保存的样本。').fontSize(14).fontColor('#FFAB8E')
        }
      }, (item: HistoryItem) => item.name)
    }.alignItems(HorizontalAlign.Start).width('100%').padding(20).borderRadius(18).backgroundColor('#132336')
  }
}
