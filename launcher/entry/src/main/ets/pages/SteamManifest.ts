export interface SteamInstall {
  appId: string;
  directory: string;
}

// Read just the identity fields from Steam's line-oriented AppState block.
// Never persist or log the rest of a player's manifest.
export function parseInstall(filename: string, text: string): SteamInstall | undefined {
  const match = /^appmanifest_([1-9][0-9]{0,9})\.acf$/.exec(filename);
  if (!match || Number(match[1]) > 4294967295) return undefined;
  const lines = text.trim().split(/\r?\n/);
  if (lines.length < 6 || lines[0].trim().toLowerCase() !== '"appstate"' || lines[1].trim() !== '{') {
    return undefined;
  }
  let depth = 1;
  let id = '';
  let dir = '';
  let flags = '';
  for (let i = 2; i < lines.length; i++) {
    const line = lines[i].trim();
    if (line === '{') depth++;
    if (line === '}') {
      depth--;
      if (depth === 0 && i !== lines.length - 1) return undefined;
    }
    if (depth !== 1) continue;
    const field = /^"(appid|installdir|stateflags)"\s+"([^"]+)"$/i.exec(line);
    if (!field) continue;
    switch (field[1].toLowerCase()) {
      case 'appid':
        if (id) return undefined;
        id = field[2];
        break;
      case 'installdir':
        if (dir) return undefined;
        dir = field[2];
        break;
      case 'stateflags':
        if (flags) return undefined;
        flags = field[2];
        break;
    }
  }
  if (depth !== 0 || id !== match[1] || !/^[0-9]+$/.test(flags) || (Number(flags) & 4) === 0 ||
      (Number(flags) & (2 | 256 | 512 | 1024)) !== 0 || !dir || dir === '.' || dir === '..' ||
      /[\\/\x00-\x1f:]/.test(dir)) return undefined;
  return { appId: id, directory: dir };
}
