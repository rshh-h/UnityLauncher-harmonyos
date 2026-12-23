import { fileIo as fs, fileShare, fileUri, picker } from '@kit.CoreFileKit';
import { taskpool } from '@kit.ArkTS';
import { common } from '@kit.AbilityKit';
import launcher from 'liblauncher.so';

interface Plugin {
  file: string;
  arch: string;
}

export interface Game {
  id: string;
  title: string;
  platform: string;
  unity: string;
  backend: string;
  arch: string;
  build: string;
  exe: string;
  dir: string;
  data: string;
  managed: number;
  plugins: Plugin[];
  plan: string;
  sourceUri: string;
}

export interface Scan {
  games: Game[];
  errors: string[];
}

export function hasSteamPlugin(game: Game): boolean {
  return game.plugins.some((p: Plugin) => /(^|[/\\])steam_api(64)?\.dll$/i.test(p.file));
}

@Concurrent
function readLibrary(path: string): string {
  return launcher.scanLibrary(path);
}

export function loadLibrary(filesDir: string): Game[] {
  const path = filesDir + '/games.json';
  if (!fs.accessSync(path)) {
    return [];
  }
  return JSON.parse(fs.readTextSync(path)) as Game[];
}

export async function verifyBuild(game: Game, dir: string): Promise<void> {
  const raw = await taskpool.execute(readLibrary, dir) as string;
  const scan = JSON.parse(raw) as Scan;
  if (!scan.games.some((item: Game) => item.id === game.id && item.dir === dir && item.exe === game.exe)) {
    throw new Error(scan.errors.join(' · ') || '发行文件已变化，请重新选择目录。');
  }
}

export async function verifySource(game: Game): Promise<void> {
  const policy: fileShare.PolicyInfo = { uri: game.sourceUri, operationMode: fileShare.OperationMode.READ_MODE };
  const persistent = await fileShare.checkPersistentPermission([policy]);
  if (persistent[0]) {
    await fileShare.activatePermission([policy]);
  }
  await verifyBuild(game, game.dir);
}

// The child gets an app-owned snapshot, never a writable path to a game installation.
export async function prepareManaged(game: Game, cacheDir: string,
  player?: common.UIAbilityContext): Promise<string> {
  const managed = game.data + '/Managed';
  await verifySource(game);
  const dst = cacheDir + '/' + game.id + (player ? '/Player/Managed' : '/Managed');
  if (await fs.access(dst)) {
    await fs.rmdir(dst);
  }
  await fs.mkdir(dst, true);
  const folder = 'players/' + game.unity;
  const modules: string[] = player ? (await player.resourceManager.getRawFileList(folder))
    .filter((name: string) => name.endsWith('.dll')) : [];
  if (player && !modules.includes('UnityEngine.CoreModule.dll')) {
    throw new Error('缺少 Unity ' + game.unity + ' 的 Android 播放器模块。');
  }
  const files = await fs.listFile(managed);
  for (const name of files) {
    if (name.toLowerCase().endsWith('.dll') && !modules.includes(name)) {
      await fs.copyFile(managed + '/' + name, dst + '/' + name);
    }
  }
  if (player) {
    for (const name of modules) {
      await copyModule(player, folder, dst, name);
    }
  }
  return dst;
}

async function copyModule(context: common.UIAbilityContext, folder: string, dst: string, name: string): Promise<void> {
  const bytes = await context.resourceManager.getRawFileContent(folder + '/' + name);
  const file = await fs.open(dst + '/' + name, fs.OpenMode.CREATE | fs.OpenMode.WRITE_ONLY | fs.OpenMode.TRUNC);
  try {
    if (await fs.write(file.fd, bytes.buffer) !== bytes.byteLength) {
      throw new Error('未完整写入 ' + name);
    }
  } finally {
    await fs.close(file);
  }
}

export async function prepareEngine(context: common.UIAbilityContext, game: Game): Promise<string> {
  await verifySource(game);
  if (!/^6000\.0\.\d+f\d+$/.test(game.unity)) {
    throw new Error('当前播放器检查只支持 Unity 6000.0 正式版。');
  }
  const dir = context.cacheDir + '/' + game.id + '/Player';
  if (!(await fs.access(dir))) {
    await fs.mkdir(dir, true);
  }
  await copyModule(context, 'players/' + game.unity, dir, 'libunity.so');
  return dir;
}

// Desktop scripts use System.IO on StreamingAssets and side files beside Managed.
// Keep the entire tree in the sandbox. Never hand the engine a live installation path.
export async function stageDesktopData(root: string, game: Game): Promise<void> {
  const target = root + '/Package/Game_Data';
  // Some desktop launchers read their own version information from the PE.
  // It stays a regular data file. Only the packaged ARM64 runtime is executed.
  if (!/^[^/]+\.exe$/i.test(game.exe)) throw new Error('无效的启动文件名');
  const exe = root + '/Package/' + game.exe;
  if (!(await fs.access(exe))) {
    await fs.copyFile(game.dir + '/' + game.exe, exe + '.tmp');
    await fs.rename(exe + '.tmp', exe);
  }
  if (!(await fs.access(target + '/StreamingAssets'))) throw new Error('缺少桌面资源目录');
  if (await fs.access(game.data + '/Plugins') && !(await fs.access(target + '/Plugins'))) {
    const temp = root + '/copy-plugins';
    if (await fs.access(temp)) await fs.rmdir(temp);
    await fs.mkdir(temp);
    await fs.copyDir(game.data + '/Plugins', temp);
    await fs.rename(temp + '/Plugins', target + '/Plugins');
    await fs.rmdir(temp);
  }
  if (await fs.access(target + '/Managed')) return;
  for (const name of await fs.listFile(game.data)) {
    if (name.startsWith('.') || ['StreamingAssets', 'Managed', 'Plugins', 'Resources', 'Mono', 'MonoBleedingEdge',
      'il2cpp_data', 'UnitySubsystems', 'GI'].includes(name)) continue;
    // Serialized engine data is already in the verified player archives.
    if (/^(globalgamemanagers|resources|level\d+|sharedassets\d+)(\.(assets|resS|resource))*$/.test(name)) continue;
    const src = game.data + '/' + name;
    const stat = await fs.lstat(src);
    if (stat.isDirectory()) {
      await fs.copyDir(src, target);
    } else if (stat.isFile()) {
      await fs.copyFile(src, target + '/' + name);
    }
  }
  const pending = root + '/install-modules';
  if (await fs.access(pending)) await fs.rmdir(pending);
  await fs.mkdir(pending);
  await fs.copyDir(root + '/Package/Managed', pending);
  await fs.rename(pending + '/Managed', target + '/Managed');
  await fs.rmdir(pending);
}

export async function stageAssets(context: common.UIAbilityContext, game: Game): Promise<string> {
  await verifySource(game);
  if (!/^6000\.0\.\d+f\d+$/.test(game.unity) || game.backend !== 'mono' || !/^[\da-f]{64}$/.test(game.id)) {
    throw new Error('当前转换只支持 Unity 6000.0 正式版的 Mono 游戏。');
  }
  const root = context.filesDir + '/builds/' + game.id;
  const folder = 'players/' + game.unity;
  const player = root + '/AndroidPlayer';
  const bcl = player + '/Bcl';
  if (!(await fs.access(bcl + '/mscorlib.dll'))) {
    if (!(await fs.access(bcl))) {
      await fs.mkdir(bcl, true);
    }
    const profile = folder + '/Bcl';
    const names = await context.resourceManager.getRawFileList(profile);
    for (const name of names) {
      if (name.endsWith('.dll') && name !== 'mscorlib.dll') {
        await copyModule(context, profile, bcl, name);
      }
    }
    await copyModule(context, profile, bcl, 'mscorlib.dll');
  }
  const active = root + '/Package';
  const previous = root + '/Package.previous';
  if (await fs.access(previous) && !(await fs.access(active))) {
    await fs.rename(previous, active);
  }
  if (await fs.access(active + '/ready-2.json')) {
    return root;
  }
  const managed = player + '/Variations/il2cpp/Managed';
  const modules = await context.resourceManager.getRawFileList(folder);
  if (!modules.includes('unity default resources') || !modules.includes('UnityEngine.CoreModule.dll')) {
    throw new Error('没有匹配的 Unity 播放器资源。');
  }
  if (!(await fs.access(managed))) {
    await fs.mkdir(managed, true);
  }
  for (const name of modules) {
    if (name.endsWith('.dll')) {
      await copyModule(context, folder, managed, name);
    }
  }
  const resources = player + '/Data/Resources';
  if (!(await fs.access(resources))) {
    await fs.mkdir(resources, true);
  }
  await copyModule(context, folder, resources, 'unity default resources');
  const meta = await fs.open(player + '/player.json', fs.OpenMode.CREATE | fs.OpenMode.TRUNC | fs.OpenMode.WRITE_ONLY);
  try {
    await fs.write(meta.fd, JSON.stringify({ version: game.unity }));
  } finally {
    await fs.close(meta);
  }
  const name = game.data.substring(game.dir.length + 1);
  if (!/^[^/]+_Data$/.test(name)) {
    throw new Error('请选择标准的 Windows 游戏目录。');
  }
  // Conversion mutates Source in place. Never feed a partial conversion back into it.
  const source = root + '/Source';
  for (const scratch of [source, root + '/Output', root + '/Package.next', root + '/copying']) {
    if (await fs.access(scratch)) await fs.rmdir(scratch);
  }
  await fs.mkdir(source);
  await fs.copyDir(game.data, source);
  if (name !== 'Game_Data') {
    await fs.rename(source + '/' + name, source + '/Game_Data');
  }
  const etc = game.dir + '/MonoBleedingEdge/etc';
  if (await fs.access(etc)) {
    await fs.mkdir(source + '/MonoBleedingEdge');
    await fs.copyDir(etc, source + '/MonoBleedingEdge');
  }
  return root;
}

function saveLibrary(filesDir: string, games: Game[]): void {
  const target = filesDir + '/games.json';
  const file = fs.openSync(target + '.tmp', fs.OpenMode.CREATE | fs.OpenMode.WRITE_ONLY | fs.OpenMode.TRUNC);
  try {
    fs.writeSync(file.fd, JSON.stringify(games));
    fs.fsyncSync(file.fd);
  } finally {
    fs.closeSync(file);
  }
  fs.renameSync(target + '.tmp', target);
}

export async function importFolder(context: common.UIAbilityContext, current: Game[]): Promise<Scan> {
  const options = new picker.DocumentSelectOptions();
  options.selectMode = picker.DocumentSelectMode.FOLDER;
  options.maxSelectNumber = 1;
  options.defaultFilePathUri = 'file://docs/storage/Users/currentUser/Download';
  const selected = await new picker.DocumentViewPicker(context).select(options);
  if (!selected.length) {
    return { games: current, errors: [] };
  }
  const uri = selected[0];
  const path = new fileUri.FileUri(uri).path;
  const raw = await taskpool.execute(readLibrary, path) as string;
  const scan = JSON.parse(raw) as Scan;
  if (scan.games.length === 0) {
    return { games: current, errors: scan.errors };
  }
  try {
    await fileShare.persistPermission([{ uri: uri, operationMode: fileShare.OperationMode.READ_MODE }]);
  } catch (e) {
    scan.errors.push('目录仅临时可读，重启后可能需要重新选择。');
  }
  const merged = current.slice();
  for (const game of scan.games) {
    game.sourceUri = uri;
    const idx = merged.findIndex((item: Game) => item.id === game.id);
    if (idx === -1) {
      merged.push(game);
    } else {
      merged[idx] = game;
    }
  }
  saveLibrary(context.filesDir, merged);
  return { games: merged, errors: scan.errors };
}
