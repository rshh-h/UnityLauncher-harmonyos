import { childProcessManager, common } from '@kit.AbilityKit';
import { fileIo as fs } from '@kit.CoreFileKit';
import { Game, prepareManaged } from './Library';

export async function checkRuntime(game: Game, context: common.UIAbilityContext, bridge: boolean): Promise<string> {
  if (game.backend !== 'mono' || !game.unity.startsWith('6000.0.')) {
    return '当前可用的 Mono 运行库仅匹配 Unity 6000.0 系列。';
  }
  const managed = await prepareManaged(game, context.cacheDir, bridge ? context : undefined);
  const path = context.cacheDir + (bridge ? '/bridge-' : '/mono-') + game.id + '.log';
  const report = fs.openSync(path, fs.OpenMode.CREATE | fs.OpenMode.TRUNC | fs.OpenMode.WRITE_ONLY);
  try {
    await childProcessManager.startNativeChildProcess('libsession.so:TestRuntime', {
      entryParams: bridge ? game.unity + '\n' + managed : managed, fds: { report: report.fd }
    });
  } finally {
    fs.closeSync(report);
  }
  let last = '子进程未返回结果';
  for (let i = 0; i < 80; i++) {
    await new Promise<void>((done: () => void) => { setTimeout(done, 150); });
    const lines = fs.readTextSync(path).trim().split('\n');
    last = lines[lines.length - 1] || last;
    if (last.startsWith('END ')) {
      return last.substring(4);
    }
  }
  return '等待超时 · ' + last;
}
