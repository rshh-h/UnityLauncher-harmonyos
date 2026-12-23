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
