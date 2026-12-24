import { childProcessManager, common } from '@kit.AbilityKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import launcher from 'liblauncher.so';
import { prepareEngine, prepareManaged, readPackage, stageAssets, stageDesktopData, verifySource } from './Library';
import { conversionResult, matchesPackage, RuntimePlan } from './RuntimePlan';
import { runComparison } from './Comparison';
import { runSteam } from './Steam';

interface RunResult {
  message: string;
  session?: string;
}

async function launchParams(plan: RuntimePlan, context: common.UIAbilityContext): Promise<string> {
  const game = plan.game;
  const root = context.filesDir + '/builds/' + game.id;
  const pack = readPackage(root);
  // Conversion may take minutes. Do not mix newly changed source files with this plan.
  const current = await verifySource(game);
  if (current.hasAddressables !== game.hasAddressables || current.hasAssetBundles !== game.hasAssetBundles ||
    !matchesPackage(plan, pack)) {
    throw new Error('资源包或发行目录与运行计划不符，请重新准备。');
  }
  if (plan.assetLayout === 'desktop') await stageDesktopData(root, game);
  const dir = await prepareEngine(context, plan);
  const log = fs.openSync(dir + '/game.log', fs.OpenMode.CREATE | fs.OpenMode.TRUNC | fs.OpenMode.WRITE_ONLY);
  fs.closeSync(log);
  return [dir, root, plan.player!.version, pack.build_id, plan.assetLayout, plan.executionMode].join('\n');
}

export function sessionResult(params: string): string {
  const path = params.split('\n')[0] + '/game.log';
  // A broken per-frame script can produce hundreds of MB. Inspect startup and
  // shutdown without materializing an entire session on the UI thread.
  const size = fs.statSync(path).size;
  const limit = 64 * 1024;
  const report = size <= 2 * limit ? fs.readTextSync(path) :
    fs.readTextSync(path, { length: limit }) + '\n' + fs.readTextSync(path, { offset: size - limit, length: limit });
  const lines = report.trim().split('\n');
  if (lines.some((s: string) => /DllNotFoundException: (lib)?CSteamworks\b/i.test(s))) {
    return '原生启动中止 · 游戏调用了旧版 Steam 接口 CSteamworks，鸿蒙 ARM64 进程无法加载 Windows 版插件。';
  }
  if (lines.some((s: string) => /DllNotFoundException: (lib)?steam_api(64)?\b/i.test(s))) {
    return '原生启动中止 · 此次运行需要 Windows 版 Steam 接口。可点「Steam 启动」，' +
      '通过 HMDeck 运行已安装的版本。两个环境的存档分开保存。';
  }
  const last = lines[lines.length - 1];
  return last.startsWith('END ') ? last.substring(4) : '游戏进程已结束 · ' + last.slice(0, 110);
}

export async function runPlan(plan: RuntimePlan, context: common.UIAbilityContext,
  progress: (line: string) => void): Promise<RunResult> {
  const game = plan.game;
  const launch = plan.executionMode === 'native' || plan.executionMode === 'offline';
  const mode = launch ? 'assets' : plan.executionMode;
  if (!mode) throw new Error('未选择运行方式。');
  if (mode === 'steam') return { message: await runSteam(context, game) };
  if (mode === 'wine') return { message: await runComparison(context, game) };
  const location = mode === 'assets' ? await stageAssets(context, plan) :
    mode === 'player' ? await prepareEngine(context, plan) : await prepareManaged(context, plan);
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
      const reply = last.substring(4);
      const message = mode === 'assets' ? conversionResult(reply) : reply;
      if (launch) return { message, session: await launchParams(plan, context) };
      return { message };
    }
    if (!running) {
      return { message: '子进程意外退出 · ' + last.slice(0, 120) };
    }
    if (longJob) {
      progress('正在准备资源  ' + (i + 1) + ' 秒 · ' + last.slice(0, 120));
    }
  }
  return { message: '等待超时 · ' + last };
}
