import { fileIo as fs, fileShare, fileUri, picker } from '@kit.CoreFileKit';
import { common } from '@kit.AbilityKit';
import { Game, Scan, probe, verifyBuild } from 'unity_runtime';

export function loadLibrary(filesDir: string): Game[] {
  const path = filesDir + '/games.json';
  if (!fs.accessSync(path)) {
    return [];
  }
  return JSON.parse(fs.readTextSync(path)) as Game[];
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
  const scan = await probe(path);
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
