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
