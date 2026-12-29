import { childProcessManager, common } from '@kit.AbilityKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import launcher, { GameWindowState, NativeSystemInfo } from 'liblauncher.so';
import { prepareEngine, prepareManaged, preparePc, readPackage, stageAssets, stageDesktopData, verifyBuild } from './Resources';
import { Preparation, RuntimeProgress } from './Preparation';
import { conversionResult, launchesGame, matchesPackage, RuntimePlan } from './RuntimePlan';

export interface RunResult {
  message: string;
  session?: string;
}

async function prepareLaunch(plan: RuntimePlan, context: common.UIAbilityContext, message: string,
  root: string, save: string): Promise<RunResult> {
  const game = plan.game;
  const pack = readPackage(root);
  // Conversion may take minutes. Do not mix newly changed source files with this plan.
  const current = await verifyBuild(game, game.dir);
  if (current.hasAddressables !== game.hasAddressables || current.hasAssetBundles !== game.hasAssetBundles ||
    !matchesPackage(plan, pack)) {
    throw new Error('资源包或发行目录与运行计划不符，请重新准备。');
  }
  if (plan.assetLayout === 'desktop') await stageDesktopData(root, game);
  const dir = await prepareEngine(context, plan);
  const log = fs.openSync(dir + '/game.log', fs.OpenMode.CREATE | fs.OpenMode.TRUNC | fs.OpenMode.WRITE_ONLY);
  fs.closeSync(log);
  const session = [dir, root, plan.player!.version, pack.build_id, plan.assetLayout, 'native',
    context.applicationInfo.name, save].join('\n');
  return { message, session };
}

export function sessionResult(params: string): string {
  const parts = params.split('\n');
  const path = parts[0] + '/game.log';
  if (parts[5] === 'recompiled' && parts[1] === parts[0] + '/PC' && fs.accessSync(parts[1])) {
    fs.rmdirSync(parts[1]);
  }
  // A broken per-frame script can produce hundreds of MB. Inspect startup and
  // shutdown without materializing an entire session on the UI thread.
  const size = fs.statSync(path).size;
  const limit = 64 * 1024;
  const report = size <= 2 * limit ? fs.readTextSync(path) :
    fs.readTextSync(path, { length: limit }) + '\n' + fs.readTextSync(path, { offset: size - limit, length: limit });
  const lines = report.trim().split('\n');
  if (lines.some((s: string) => /DllNotFoundException: (lib)?CSteamworks\b/i.test(s))) {
    return '游戏需要旧版 CSteamworks 接口。可尝试「原生离线启动」。';
  }
  if (lines.some((s: string) => /DllNotFoundException: (lib)?steam_api(64)?\b/i.test(s))) {
    return '游戏需要 Steam 接口。请查看本游戏可用的原生启动选项。';
  }
  const last = lines[lines.length - 1];
  return last.startsWith('END ') ? last.substring(4) : '游戏进程已结束 · ' + last.slice(0, 110);
}

async function runPlan(plan: RuntimePlan, context: common.UIAbilityContext,
  progress: (line: string) => void, root: string, save: string, task: Preparation): Promise<RunResult> {
  const game = plan.game;
  if (plan.executionMode === 'recompiled') {
    const dir = await preparePc(context, plan, progress);
    const log = fs.openSync(dir + '/game.log', fs.OpenMode.CREATE | fs.OpenMode.TRUNC | fs.OpenMode.WRITE_ONLY);
    fs.closeSync(log);
    const session = [dir, dir + '/PC', game.unity, game.id, plan.assetLayout, plan.executionMode, context.applicationInfo.name, save].join('\n');
    return { message: '已准备重编译模块的输入文件', session };
  }
  const launch = launchesGame(plan.executionMode);
  const mode = launch ? 'assets' : plan.executionMode;
  if (!mode) throw new Error('未选择运行方式。');
  const location = mode === 'assets' ? await stageAssets(context, plan, root, task) :
    mode === 'player' ? await prepareEngine(context, plan) : await prepareManaged(context, plan);
  task.check();
  const path = context.cacheDir + '/' + mode + '-' + game.id + '.log';
  const entry = mode === 'assets' ? 'libconverter.so:PrepareGame' :
    mode === 'player' ? 'libplayer.so:CheckPlayer' : 'libsession.so:TestRuntime';
  const report = fs.openSync(path, fs.OpenMode.CREATE | fs.OpenMode.TRUNC | fs.OpenMode.WRITE_ONLY);
  let pid = 0;
  try {
    const fds: Record<string, number> = { 'report': report.fd };
    if (mode === 'assets') {
      const params = JSON.parse(location) as Record<string, boolean>;
      fds['control'] = task.converter(path + '.control', params['reuse']);
    }
    pid = await childProcessManager.startNativeChildProcess(entry, {
      entryParams: mode === 'bridge' ? game.unity + '\n' + location :
        mode === 'player' ? location + '\n' + context.applicationInfo.name : location, fds: fds
    });
  } finally {
    fs.closeSync(report);
  }
  let last = '子进程未返回结果';
  const longJob = mode === 'assets';
  for (let i = 0; i < (longJob ? 1800 : 80); i++) {
    await new Promise<void>((done: () => void) => { setTimeout(done, longJob ? 1000 : 150); });
    const running = launcher.isRunning(pid);
    if (task.stopped) {
      if (!running) throw new Error('已取消准备');
      continue;
    }
    const length = fs.statSync(path).size;
    const lines = (length > 16384 ? fs.readTextSync(path, { offset: length - 16384, length: 16384 }) :
      fs.readTextSync(path)).trim().split('\n');
    last = lines[lines.length - 1] || last;
    if (last.startsWith('END ')) {
      const reply = last.substring(4);
      const message = mode === 'assets' ? conversionResult(reply) : reply;
      task.check();
      if (launch) return prepareLaunch(plan, context, message, root, save);
      return { message };
    }
    if (!running) {
      throw new Error('子进程意外退出 · ' + last.slice(0, 120));
    }
    if (longJob) {
      progress('正在准备资源  ' + (i + 1) + ' 秒 · ' + last.slice(0, 120));
    }
  }
  task.cancel();
  throw new Error('等待超时 · ' + last);
}

// A runtime instance owns one preparation and the window opened from it.
// The process API can only hold one child. Never let a stale owner close another game.
export class UnityRuntime {
  private static owner?: UnityRuntime;
  private prepared?: string;
  private task?: Preparation;
  private running: boolean = false;
  private offline: boolean = false;

  getSystemInfo(): NativeSystemInfo {
    return launcher.getSystemInfo();
  }

  async prepare(plan: RuntimePlan, context: common.UIAbilityContext, progress: (line: string) => void,
    cacheRoot?: string, saveRoot?: string, events: (event: RuntimeProgress) => void = () => {}): Promise<RunResult> {
    if (UnityRuntime.owner) throw new Error('请先结束当前 Unity 会话');
    if (!/^[a-f0-9]{64}$/.test(plan.game.id)) throw new Error('构建标识无效');
    const root = cacheRoot ?? context.filesDir + '/builds/' + plan.game.id;
    const save = saveRoot ?? root + '/User';
    if (!root.startsWith(context.filesDir + '/') || !save.startsWith(context.filesDir + '/') ||
      [root, save].some((path: string) => path.split('/').includes('..') || /[\n\r\0]/.test(path))) {
      throw new Error('需要应用私有目录');
    }
    UnityRuntime.owner = this;
    const task = new Preparation(events);
    this.task = task;
    this.offline = plan.executionMode === 'offline';
    try {
      const result = await runPlan(plan, context, progress, root, save, task);
      task.check();
      this.prepared = result.session;
      return result;
    } finally {
      task.close();
      if (!this.prepared) UnityRuntime.owner = undefined;
    }
  }

  start(surface: string, config: string, channel?: number): number {
    if (!surface || (channel !== undefined && (!Number.isInteger(channel) || channel < 0 || this.offline)) ||
      UnityRuntime.owner !== this || this.task?.stopped || !this.prepared ||
      !config.startsWith(this.prepared + '\n')) return -1;
    this.prepared = undefined;
    const rc = this.offline ? launcher.openWindow(surface, config, -1) :
      channel === undefined ? launcher.openWindow(surface, config) : launcher.openWindow(surface, config, channel);
    this.running = rc === 0;
    if (!this.running) UnityRuntime.owner = undefined;
    return rc;
  }

  windowState(capture: number, screen: number, target: number): GameWindowState {
    if (UnityRuntime.owner !== this || !this.running) {
      return { status: 0, presented: 0, width: 0, height: 0, mode: 0, displayHz: 0, rssKiB: -1,
        dropped: 0, errors: 0 };
    }
    const state = launcher.windowState(capture, screen, target);
    if (state.status !== 1) {
      this.running = false;
      UnityRuntime.owner = undefined;
    }
    return state;
  }

  // Use when the owning page disappears and no longer polls windowState.
  dispose(): void {
    this.stop();
    if (!this.running) return;
    const current = this.task;
    const timer = setInterval(() => {
      if (this.task !== current || this.windowState(0, 0, 0).status !== 1) clearInterval(timer);
    }, 250);
  }

  stop(): void {
    if (UnityRuntime.owner !== this || this.task?.stopped) return;
    this.task?.cancel();
    if (this.running) launcher.closeWindow();
    if (this.prepared) {
      this.prepared = undefined;
      UnityRuntime.owner = undefined;
    }
  }
}
