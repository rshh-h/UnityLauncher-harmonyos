import { common } from '@kit.AbilityKit';
import { fileIo as fs, fileShare, fileUri, hash, picker } from '@kit.CoreFileKit';
import { Game, verifyBuild, verifySource } from './Library';

const WINE_GAMES = 'file://docs/storage/Users/currentUser/Download/app.hackeris.winehua/games';

async function authorizeCopies(context: common.UIAbilityContext): Promise<string> {
  const policy: fileShare.PolicyInfo = {
    uri: WINE_GAMES,
    operationMode: fileShare.OperationMode.READ_MODE | fileShare.OperationMode.WRITE_MODE
  };
  if ((await fileShare.checkPersistentPermission([policy]))[0]) {
    await fileShare.activatePermission([policy]);
  } else {
    const options = new picker.DocumentSelectOptions();
    options.selectMode = picker.DocumentSelectMode.FOLDER;
    options.defaultFilePathUri = WINE_GAMES;
    options.authMode = true;
    options.maxSelectNumber = 1;
    const result = await new picker.DocumentViewPicker(context).select(options);
    if (!result.length || new fileUri.FileUri(result[0]).path !== new fileUri.FileUri(WINE_GAMES).path) {
      throw new Error('需要单独授权 WineHua 的 games 目录。');
    }
    await fileShare.persistPermission([policy]);
  }
  return new fileUri.FileUri(WINE_GAMES).path;
}

async function checkCopy(game: Game, path: string): Promise<void> {
  await verifyBuild(game, path);
  const exe = '/' + game.exe;
  if (await hash.hash(path + exe, 'sha256') !== await hash.hash(game.dir + exe, 'sha256')) {
    throw new Error('副本主程序与原件不同，已取消启动。');
  }
}

// Only stage the distribution. Exclude saves, registry files and driver caches in the install root.
async function stage(game: Game, path: string): Promise<void> {
  if (await fs.access(path)) {
    await checkCopy(game, path);
    return;
  }
  const tmp = path + '.tmp-' + Date.now().toString();
  await fs.mkdir(tmp);
  try {
    const dataName = game.data.substring(game.dir.length + 1);
    for (const name of await fs.listFile(game.dir)) {
      const src = game.dir + '/' + name;
      if (name === dataName || ['D3D12', 'MonoBleedingEdge', 'DLC', 'EmptySteamDepot'].includes(name)) {
        if ((await fs.lstat(src)).isDirectory()) {
          await fs.copyDir(src, tmp);
        }
      } else if (/\.(exe|dll|ini|config|manifest)$/i.test(name) && (await fs.lstat(src)).isFile()) {
        await fs.copyFile(src, tmp + '/' + name);
      }
    }
    await checkCopy(game, tmp);
    await fs.rename(tmp, path);
  } catch (e) {
    await fs.rmdir(tmp);
    throw e as Error;
  }
}

export async function runComparison(context: common.UIAbilityContext, game: Game): Promise<string> {
  if (game.platform !== 'Windows' || game.arch !== 'x86_64' || /[\\/|]/.test(game.exe)) {
    throw new Error('对照运行当前支持 Windows x64 游戏。');
  }
  await verifySource(game);
  const root = await authorizeCopies(context);
  // The store can replace the executable without rebuilding the Unity data.
  const exeHash = await hash.hash(game.dir + '/' + game.exe, 'sha256');
  const folder = 'UnityLauncher-' + game.id.substring(0, 12) + '-' + exeHash.substring(0, 8).toLowerCase();
  const path = root + '/' + folder;
  if (game.dir === path || path.startsWith(game.dir + '/')) {
    throw new Error('请选择 WineHua 副本之外的游戏原件。');
  }
  await stage(game, path);
  await context.startAbility({
    bundleName: 'app.hackeris.winehua',
    abilityName: 'EntryAbility',
    parameters: { 'winehua.autoStart': '1', 'winehua.program': 'Z:/games/' + folder + '/' + game.exe }
  });
  return '已向 WineHua 发送启动请求 · 游戏运行状态请查看其窗口。';
}
