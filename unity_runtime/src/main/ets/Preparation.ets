import { fileIo as fs, fileUri } from '@kit.CoreFileKit';

export interface RuntimeProgress {
  phase: 'copy' | 'convert' | 'verify';
  completed?: number;
  total?: number;
  unit?: 'bytes';
}

// All cancellation handles belong to this one preparation, never to a PID.
export class Preparation {
  stopped: boolean = false;
  private signal?: fs.TaskSignal;
  private control?: fs.File;
  private notify: (event: RuntimeProgress) => void;

  constructor(notify: (event: RuntimeProgress) => void) {
    this.notify = notify;
  }

  check(): void {
    if (this.stopped) throw new Error('已取消准备');
  }

  cancel(): void {
    if (this.stopped) return;
    this.stopped = true;
    if (this.control) fs.writeSync(this.control.fd, 'C');
    this.signal?.cancel();
  }

  async copy(src: string, dst: string): Promise<void> {
    this.check();
    const signal = new fs.TaskSignal();
    this.signal = signal;
    this.notify({ phase: 'copy' });
    try {
      await fs.copy(fileUri.getUriFromPath(src), fileUri.getUriFromPath(dst), {
        copySignal: signal,
        progressListener: (p: fs.Progress): void => {
          if (!this.stopped && this.signal === signal && p.totalSize > 0) {
            this.notify({ phase: 'copy', completed: p.processedSize, total: p.totalSize, unit: 'bytes' });
          }
        }
      });
    } finally {
      this.signal = undefined;
    }
    this.check();
  }

  converter(path: string, reuse: boolean): number {
    this.check();
    this.notify({ phase: reuse ? 'verify' : 'convert' });
    this.control = fs.openSync(path, fs.OpenMode.CREATE | fs.OpenMode.TRUNC | fs.OpenMode.READ_WRITE);
    // The child observes only this inode. A retry always gets a new one.
    fs.unlinkSync(path);
    return this.control.fd;
  }

  close(): void {
    if (this.control) fs.closeSync(this.control);
    this.control = undefined;
  }
}
