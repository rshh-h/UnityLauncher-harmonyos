import { fileIo as fs, fileShare, fileUri, picker } from '@kit.CoreFileKit';
import { taskpool } from '@kit.ArkTS';
import { common } from '@kit.AbilityKit';
import launcher from 'liblauncher.so';
import { BusinessError } from '@kit.BasicServicesKit';
import { conversionParams, Game, matchesPackage, PackageInfo, pcInputs, pcManifest, Player, readPlayers, RuntimePlan } from './RuntimePlan';

export interface Scan {
  games: Game[];
  errors: string[];
}

export function installedPlayers(context: common.UIAbilityContext): Player[] {
  return readPlayers((path: string): string[] => {
    try {
      return context.resourceManager.getRawFileListSync(path);
    } catch (error) {
      // ResourceManager also throws for missing/empty rawfile directories.
      if ((error as BusinessError).code === 9001005) return [];
      throw error as Error;
    }
  });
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

export async function verifyBuild(game: Game, dir: string): Promise<Game> {
  const raw = await taskpool.execute(readLibrary, dir) as string;
  const scan = JSON.parse(raw) as Scan;
  const match = scan.games.find((item: Game) => item.id === game.id && item.dir === dir && item.exe === game.exe);
  if (!match) {
    throw new Error(scan.errors.join(' · ') || '发行文件已变化，请重新选择目录。');
  }
  return match;
}

export async function verifySource(game: Game): Promise<Game> {
  const policy: fileShare.PolicyInfo = { uri: game.sourceUri, operationMode: fileShare.OperationMode.READ_MODE };
  const persistent = await fileShare.checkPersistentPermission([policy]);
  if (persistent[0]) {
    await fileShare.activatePermission([policy]);
  }
  const current = await verifyBuild(game, game.dir);
  current.sourceUri = game.sourceUri;
  return current;
}

// The child gets an app-owned snapshot, never a writable path to a game installation.
export async function prepareManaged(context: common.UIAbilityContext, plan: RuntimePlan): Promise<string> {
  const game = plan.game;
  const player = plan.executionMode === 'bridge' ? plan.player : undefined;
  const managed = game.data + '/Managed';
  const dst = context.cacheDir + '/' + game.id + (player ? '/Player/Managed' : '/Managed');
  if (await fs.access(dst)) {
    await fs.rmdir(dst);
  }
  await fs.mkdir(dst, true);
  const modules: string[] = player ? player.files.filter((name: string) => name.endsWith('.dll')) : [];
  const files = await fs.listFile(managed);
  for (const name of files) {
    if (name.toLowerCase().endsWith('.dll') && !modules.includes(name)) {
      await fs.copyFile(managed + '/' + name, dst + '/' + name);
    }
  }
  if (player) {
    for (const name of modules) {
      await copyModule(context, player.folder, dst, name);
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

// Load the input list exclusively from the installed HAP. Only data is copied
// from the selected game. The native module verifies each input before use.
export async function preparePc(context: common.UIAbilityContext, plan: RuntimePlan,
  progress: (line: string) => void): Promise<string> {
  const game = plan.game;
  const dir = context.cacheDir + '/' + game.id + '/Player';
  const scratch = dir + '/PC';
  if (await fs.access(scratch)) await fs.rmdir(scratch);
  await fs.mkdir(scratch, true);
  const manifest = pcManifest(game);
  try {
    await copyModule(context, plan.player!.folder, scratch, manifest);
    const inputs = pcInputs(fs.readTextSync(scratch + '/' + manifest));
    await fs.unlink(scratch + '/' + manifest);
    let done = 0;
    for (const file of inputs) {
      if (done % 20 === 0) progress('正在准备重编译输入 · ' + done + '/' + inputs.length);
      await fs.copyFile(game.dir + '/' + file.source, scratch + '/' + file.name);
      done++;
    }
  } catch (error) {
    await fs.rmdir(scratch);
    throw error as Error;
  }
  return dir;
}

export async function prepareEngine(context: common.UIAbilityContext, plan: RuntimePlan): Promise<string> {
  const dir = context.cacheDir + '/' + plan.game.id + '/Player';
  if (!(await fs.access(dir))) {
    await fs.mkdir(dir, true);
  }
  await copyModule(context, plan.player!.folder, dir, 'libunity.so');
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

export function readPackage(root: string): PackageInfo {
  return JSON.parse(fs.readTextSync(root + '/Package/android_package.json')) as PackageInfo;
}

export async function stageAssets(context: common.UIAbilityContext, plan: RuntimePlan): Promise<string> {
  const game = plan.game;
  const root = context.filesDir + '/builds/' + game.id;
  const selected = plan.player!;
  const folder = selected.folder;
  const player = root + '/AndroidPlayer';
  const bcl = player + '/Bcl';
  const stamp = selected.bcl.find((name: string) => name.startsWith('core-'));
  if (!(await fs.access(bcl + '/mscorlib.dll')) || (stamp && !(await fs.access(bcl + '/' + stamp)))) {
    if (await fs.access(bcl)) await fs.rmdir(bcl);
    await fs.mkdir(bcl, true);
    const profile = folder + '/Bcl';
    for (const name of selected.bcl) {
      if (name.endsWith('.dll') && name !== 'mscorlib.dll') {
        await copyModule(context, profile, bcl, name);
      }
    }
    await copyModule(context, profile, bcl, 'mscorlib.dll');
    if (stamp) await copyModule(context, profile, bcl, stamp);
  }
  const active = root + '/Package';
  const previous = root + '/Package.previous';
  if (await fs.access(previous) && !(await fs.access(active))) {
    await fs.rename(previous, active);
  }
  if (await fs.access(active + '/ready-4.json') && matchesPackage(plan, readPackage(root))) {
    return conversionParams(plan, root, true);
  }
  const managed = player + '/Variations/il2cpp/Managed';
  if (!(await fs.access(managed))) {
    await fs.mkdir(managed, true);
  }
  for (const name of selected.files) {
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
    await fs.write(meta.fd, JSON.stringify({ version: selected.version }));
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
  return conversionParams(plan, root, false);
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
