export const steamProvider = 'com.hmdeck.app';

export interface SteamConnection {
  appId: number;
  fd: number;
}

interface Pending {
  app: string;
  channel: string;
  resolve: (connection: SteamConnection) => void;
  reject: (error: Error) => void;
}

// Only one game can own the launcher window. Register before the provider can reply.
export class SteamSession {
  private pending?: Pending;

  async request(app: string, channel: string, send: () => Promise<void>): Promise<SteamConnection> {
    if (this.pending) throw new Error('另一个 Steam 会话正在等待授权。');
    const timer = setTimeout(() => this.cancel('等待 Steam 会话超时。请检查配套 HMDeck、登录和游戏授权。'), 190000);
    const response = new Promise<SteamConnection>((resolve, reject) => {
      this.pending = { app, channel, resolve, reject };
      send().catch((error: Error) => reject(error));
    });
    return response.finally(() => {
      clearTimeout(timer);
      if (this.pending?.channel === channel) this.pending = undefined;
    });
  }

  // True transfers ownership of the received file descriptor to the game window.
  accept(p: Record<string, Object> | undefined, fd: number): boolean {
    const pending = this.pending;
    if (!pending || !p || p['unity.ready'] !== pending.channel || p['unity.app'] !== pending.app ||
      p['ohos.aafwk.param.callerBundleName'] !== steamProvider ||
      String(p['ohos.aafwk.param.callerAppIdentifier']) !== '6918749251854583424' ||
      !(Number(p['ohos.aafwk.param.callerUid']) > 10000)) return false;
    if (fd < 0) {
      this.cancel('HMDeck 未传递原生会话连接。');
      return false;
    }
    this.pending = undefined;
    pending.resolve({ appId: Number(pending.app), fd });
    return true;
  }

  cancel(message: string): void {
    this.pending?.reject(new Error(message));
    this.pending = undefined;
  }
}
