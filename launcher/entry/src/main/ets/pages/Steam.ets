import { common, Want } from '@kit.AbilityKit';
import { util } from '@kit.ArkTS';
import { fileIo as fs, fileShare, fileUri, hash, picker } from '@kit.CoreFileKit';
import { verifyBuild } from './Library';
import { detectSteamPlugins, Game, steamAppId } from './RuntimePlan';
import { parseInstall } from './SteamManifest';
import { SteamConnection, steamProvider, SteamSession } from './SteamSession';

const session = new SteamSession();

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

async function verifyInstall(game: Game, root: string, app: string): Promise<string> {
  const filename = 'appmanifest_' + app + '.acf';
  const path = root + '/' + filename;
  const stat = await fs.access(path) ? await fs.lstat(path) : undefined;
  const install = stat?.isFile() && stat.size <= 262144 ? parseInstall(filename, await fs.readText(path)) : undefined;
  if (!install || install.appId !== app) throw new Error('未找到完整的同版 Steam 安装，请检查 HMDeck 游戏库。');
  const target = root + '/common/' + install.directory;
  if (!(await fs.lstat(target)).isDirectory()) throw new Error('Steam 安装目录无效。');
  const installed = await verifyBuild(game, target);
  const files = ['Managed/Assembly-CSharp.dll', 'Managed/com.rlabrecque.steamworks.net.dll',
    'Plugins/x86_64/steam_api64.dll'];
  for (const file of files) {
    await verifyFile(game.data, installed.data, file);
  }
  await verifyFile(game.dir, target, 'UnityPlayer.dll');
  return verifyFile(game.dir, target, game.exe);
}

async function verifyFile(source: string, target: string, name: string): Promise<string> {
  const digest = await hash.hash(source + '/' + name, 'sha256');
  if (digest !== await hash.hash(target + '/' + name, 'sha256')) {
    throw new Error('Steam 安装与导入文件不一致 · ' + name);
  }
  return digest.toLowerCase();
}

export function acceptSteam(want: Want): void {
  const fd = want.fds?.['unity.stream'] ?? -1;
  if (!session.accept(want.parameters, fd) && fd >= 0) fs.closeSync(fd);
}

export function cancelSteam(): void {
  session.cancel('原生 Steam 会话已取消。');
}

export async function requestSteam(context: common.UIAbilityContext, game: Game): Promise<SteamConnection> {
  const app = steamAppId(game, detectSteamPlugins(game.plugins));
  if (!app) throw new Error('当前发行版本未适配原生 Steam 只读会话。');
  const exe = await verifyInstall(game, await steamApps(context), app);
  const channel = util.generateRandomUUID().toLowerCase();
  // HMDeck 1.5.206 uses these two legacy field names for its native session service.
  return session.request(app, channel, () => context.startAbility({
    bundleName: steamProvider,
    abilityName: 'EntryAbility',
    parameters: { 'winehua.mode': 'unity-native', 'winehua.app_id': app,
      'unity.channel': channel, 'unity.hash': exe }
  }));
}
