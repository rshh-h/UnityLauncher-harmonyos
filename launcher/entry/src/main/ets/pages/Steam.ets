import { common } from '@kit.AbilityKit';
import { fileIo as fs, fileShare, fileUri, hash, picker } from '@kit.CoreFileKit';
import { Game, verifyBuild, verifySource } from './Library';
import { parseInstall, SteamInstall } from './SteamManifest';

const STEAM_APPS = 'file://docs/storage/Users/currentUser/Download/com.hmdeck.app/SteamLinuxARM64/library/steamapps';

async function steamApps(context: common.UIAbilityContext): Promise<string> {
  const policy: fileShare.PolicyInfo = { uri: STEAM_APPS, operationMode: fileShare.OperationMode.READ_MODE };
  const root = new fileUri.FileUri(STEAM_APPS).path;
  if ((await fileShare.checkPersistentPermission([policy]))[0]) {
    await fileShare.activatePermission([policy]);
  } else {
    const options = new picker.DocumentSelectOptions();
    options.selectMode = picker.DocumentSelectMode.FOLDER;
    options.defaultFilePathUri = STEAM_APPS;
    options.maxSelectNumber = 1;
    const selected = await new picker.DocumentViewPicker(context).select(options);
    if (!selected.length || new fileUri.FileUri(selected[0]).path !== root) {
      throw new Error('请选择 HMDeck 的 SteamLinuxARM64/library/steamapps 文件夹。');
    }
    await fileShare.persistPermission([policy]);
  }
  return root;
}

async function findInstall(game: Game, root: string): Promise<SteamInstall> {
  let install: SteamInstall | undefined = undefined;
  for (const filename of await fs.listFile(root)) {
    if (!/^appmanifest_[1-9][0-9]{0,9}\.acf$/.test(filename)) continue;
    const path = root + '/' + filename;
    const stat = await fs.lstat(path);
    if (!stat.isFile() || stat.size > 262144) continue;
    const item = parseInstall(filename, await fs.readText(path));
    if (!item) continue;
    const target = root + '/common/' + item.directory;
    if (!(await fs.access(target + '/' + game.exe)) || !(await fs.lstat(target)).isDirectory()) continue;
    if (await hash.hash(target + '/' + game.exe, 'sha256') !== await hash.hash(game.dir + '/' + game.exe, 'sha256')) {
      continue;
    }
    if (install) throw new Error('多份 Steam 安装使用同一主程序，请在 HMDeck 中选择游戏。');
    install = item;
  }
  if (!install) throw new Error('未找到匹配的 Steam 安装。请在 HMDeck 中核对游戏和更新状态。');
  const target = root + '/common/' + install.directory;
  await verifyBuild(game, target);
  if (await hash.hash(target + '/UnityPlayer.dll', 'sha256') !==
      await hash.hash(game.dir + '/UnityPlayer.dll', 'sha256')) {
    throw new Error('Steam 安装与所选游戏的播放器不同，请先核对版本。');
  }
  return install;
}

export async function runSteam(context: common.UIAbilityContext, game: Game): Promise<string> {
  await verifySource(game);
  const install = await findInstall(game, await steamApps(context));
  // HMDeck EntryAbility dispatches a numeric app id through its installed library.
  // The Steam client still owns the launch, entitlement checks and saves.
  await context.startAbility({
    bundleName: 'com.hmdeck.app',
    abilityName: 'EntryAbility',
    parameters: { 'winehua.mode': 'app', 'winehua.app_id': install.appId }
  });
  return '已向 HMDeck 请求启动 Steam 游戏 ' + install.appId + '。请在 Steam 窗口确认结果。';
}
