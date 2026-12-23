import { childProcessManager, common } from '@kit.AbilityKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import launcher from 'liblauncher.so';
import { Game, prepareEngine, prepareManaged, stageAssets, stageDesktopData } from './Library';

interface PackageInfo {
  build_id: string;
  unity_version: string;
}

export async function launchParams(game: Game, context: common.UIAbilityContext): Promise<string> {
  const root = context.filesDir + '/builds/' + game.id;
  const pack = JSON.parse(fs.readTextSync(root + '/Package/android_package.json')) as PackageInfo;
  if (game.unity !== pack.unity_version || !pack.build_id) {
    throw new Error('播放器与资源包版本不符');
  }
  // Keep Unity's normal archive layout unless desktop Addressables needs a filesystem.
  const desktop = await fs.access(game.data + '/StreamingAssets/aa/settings.json');
  if (desktop) await stageDesktopData(root, game);
  const dir = await prepareEngine(context, game);
  const log = fs.openSync(dir + '/game.log', fs.OpenMode.CREATE | fs.OpenMode.TRUNC | fs.OpenMode.WRITE_ONLY);
  fs.closeSync(log);
  return [dir, root, game.unity, pack.build_id, desktop ? 'desktop' : 'archives'].join('\n');
}

export function sessionResult(params: string): string {
  const path = params.split('\n')[0] + '/game.log';
  const lines = fs.readTextSync(path).trim().split('\n');
  if (lines.some((s: string) => /DllNotFoundException: (lib)?steam_api(64)?\b/i.test(s))) {
    return '原生启动中止 · 此次运行需要 Windows 版 Steam 接口。可点「Steam 启动」，' +
      '通过 HMDeck 运行已安装的版本。两个环境的存档分开保存。';
  }
  const last = lines[lines.length - 1];
  return last.startsWith('END ') ? last.substring(4) : '游戏进程已结束 · ' + last.slice(0, 110);
}

export async function checkRuntime(game: Game, context: common.UIAbilityContext,
  mode: 'mono' | 'bridge' | 'player' | 'assets', progress: (line: string) => void): Promise<string> {
  if (game.backend !== 'mono' || !game.unity.startsWith('6000.0.')) {
    return '当前可用的 Mono 运行库仅匹配 Unity 6000.0 系列。';
  }
  const location = mode === 'assets' ? await stageAssets(context, game) :
    mode === 'player' ? await prepareEngine(context, game) :
    await prepareManaged(game, context.cacheDir, mode === 'bridge' ? context : undefined);
  const path = context.cacheDir + '/' + mode + '-' + game.id + '.log';
  const entry = mode === 'assets' ? 'libconverter.so:PrepareGame' :
    mode === 'player' ? 'libplayer.so:CheckPlayer' : 'libsession.so:TestRuntime';
  const report = fs.openSync(path, fs.OpenMode.CREATE | fs.OpenMode.TRUNC | fs.OpenMode.WRITE_ONLY);
  let pid = 0;
  try {
    pid = await childProcessManager.startNativeChildProcess(entry, {
      entryParams: mode === 'bridge' ? game.unity + '\n' + location : location, fds: { report: report.fd }
    });
  } finally {
    fs.closeSync(report);
  }
  let last = '子进程未返回结果';
  const longJob = mode === 'assets';
  for (let i = 0; i < (longJob ? 1800 : 80); i++) {
    await new Promise<void>((done: () => void) => { setTimeout(done, longJob ? 1000 : 150); });
    const running = launcher.isRunning(pid);
    const lines = fs.readTextSync(path).trim().split('\n');
    last = lines[lines.length - 1] || last;
    if (last.startsWith('END ')) {
      return last.substring(4);
    }
    if (!running) {
      return '子进程意外退出 · ' + last.slice(0, 120);
    }
    if (longJob) {
      progress('正在准备资源  ' + (i + 1) + ' 秒 · ' + last.slice(0, 120));
    }
  }
  return '等待超时 · ' + last;
}
