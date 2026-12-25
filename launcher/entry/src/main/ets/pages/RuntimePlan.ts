// Only scan facts belong in games.json. Recompute capabilities for the installed HAP.
export interface Plugin {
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
  sourceUri: string;
  hasAddressables?: boolean; // Older libraries acquire these facts on the next source check.
  hasAssetBundles?: boolean;
}

export interface Player {
  version: string;
  folder: string;
  files: string[];
  bcl: string[];
}

// A signed module is specific to the original PC inputs. The build ID already
// includes the game assembly and metadata digests, version data and plugins.
export interface PcInput {
  source: string;
  name: string;
}

export function pcManifest(game: Game): string {
  return 'pc-v1-' + game.id + '.json';
}

export function pcInputs(text: string): PcInput[] {
  const inputs = JSON.parse(text) as PcInput[];
  if (!Array.isArray(inputs) || !inputs.length) throw new Error('重编译模块缺少输入清单。');
  const names: string[] = [];
  for (const file of inputs) {
    const parts = file.source.split('/');
    if (parts.some((s: string) => !s || s === '..' || s === '.' || /[\\:\x00-\x1f]/.test(s)) ||
      !/^[a-zA-Z0-9_][a-zA-Z0-9_.-]*$/.test(file.name) || names.includes(file.name)) {
      throw new Error('重编译模块的输入路径无效。');
    }
    names.push(file.name);
  }
  return inputs;
}

export type RuntimeAction = 'recompiled' | 'mono' | 'bridge' | 'player' | 'assets' | 'native' | 'offline' | 'nativeSteam';

export function launchesGame(mode?: RuntimeAction): boolean {
  return mode === 'recompiled' || mode === 'native' || mode === 'offline' || mode === 'nativeSteam';
}

// Scan facts are independent of the installed player and available launch actions.
export interface SteamPlugins {
  present: boolean;
  api64: boolean;
}

export function detectSteamPlugins(plugins: Plugin[]): SteamPlugins {
  let present = false;
  let api64 = false;
  for (const plugin of plugins) {
    const name = plugin.file.replace(/\\/g, '/').split('/').pop()?.toLowerCase();
    if (name === 'steam_api.dll' || name === 'csteamworks.dll' || name === 'steam_api64.dll') present = true;
    if (name === 'steam_api64.dll' && plugin.arch === 'x86_64') api64 = true;
  }
  return { present, api64 };
}

// The read-only API and callback layout have only been validated for this build.
export function steamAppId(game: Game, plugins: SteamPlugins): string | undefined {
  if (game.build === 'e26e9ca110a74a58b056bb5e0441be91' && game.unity === '6000.0.83f1' &&
    game.platform === 'Windows' && game.backend === 'mono' && game.arch === 'x86_64' && plugins.api64) {
    return '1868140';
  }
  return undefined;
}

export interface RuntimePlan {
  game: Game;
  steamPlugins: SteamPlugins;
  player?: Player;
  assetLayout: 'pc' | 'archives' | 'desktop' | 'pending';
  graphicsApi: 'GLES3' | 'Vulkan';
  missingFeatures: string[];
  actions: RuntimeAction[];
  executionMode?: RuntimeAction;
}

// Enumerate only filenames, once per app launch. Never guess a nearby patch version.
export function readPlayers(list: (path: string) => string[]): Player[] {
  const players: Player[] = [];
  for (const version of list('players')) {
    const folder = 'players/' + version;
    const files = list(folder);
    const bcl = files.includes('Bcl') ? list(folder + '/Bcl') : [];
    players.push({ version, folder, files, bcl });
  }
  return players;
}

// 2017.4.9 predates Android arm64. Only this pair uses same-line data migration.
function playerVersion(game: Game): string {
  return game.backend === 'mono' && game.unity === '2017.4.9f1' ? '2017.4.40f1' : game.unity;
}

function nativeRequirements(game: Game, player: Player | undefined, actions: RuntimeAction[]): string[] {
  if (game.backend === 'il2cpp') {
    // The signed player can initialize without loading any desktop code.
    // A working player alone cannot execute the game's native assembly.
    if (player && player.files.includes('libunity.so')) actions.push('player');
    if (player && player.files.includes(pcManifest(game))) {
      actions.push('recompiled');
      return [];
    }
    return ['游戏逻辑已编译为 Windows ' + game.arch + ' 版 GameAssembly.dll，缺少鸿蒙 ARM64 可加载的 IL2CPP 游戏库'];
  }
  if (game.backend !== 'mono') return ['未识别的脚本后端'];
  const target = playerVersion(game);
  const migrate = target !== game.unity;
  if (!migrate && !/^(2019\.4|2021\.3|2022\.3|6000\.0)\.\d+f\d+$/.test(game.unity)) {
    return ['当前尚未适配 Unity ' + game.unity + ' 的 Mono 运行环境'];
  }

  // Legacy mscorlib requires the 4.x profile installed during conversion.
  const directProfile = !migrate && !game.unity.startsWith('2019.4.');
  if (directProfile) actions.push('mono');
  if (!player) return ['安装包缺少 Unity ' + target + ' ARM64 播放器'];
  const missing: string[] = [];
  if (!player.files.includes('UnityEngine.CoreModule.dll')) missing.push('UnityEngine.CoreModule.dll');
  else if (directProfile) actions.push('bridge');
  if (!player.files.includes('unity default resources')) missing.push('unity default resources');
  if (!player.bcl.includes('mscorlib.dll')) missing.push('Bcl/mscorlib.dll');
  if (!missing.length) actions.push('assets');
  if (player.files.includes('libunity.so')) actions.push('player');
  else missing.push('libunity.so');
  if (!missing.length) actions.push('native');
  return missing;
}

export function createRuntimePlan(game: Game, players: Player[], executionMode?: RuntimeAction): RuntimePlan {
  const actions: RuntimeAction[] = [];
  const steamPlugins = detectSteamPlugins(game.plugins);
  let missing: string[];
  let player: Player | undefined;
  if (!/^[\da-f]{64}$/.test(game.id)) {
    missing = ['构建标识无效，请重新导入'];
  } else if (game.platform !== 'Windows') {
    missing = ['当前仅支持 Windows 发行目录'];
  } else {
    player = players.find((p: Player) => p.version === playerVersion(game));
    missing = nativeRequirements(game, player, actions);
    if (!missing.length && game.backend === 'mono' && steamPlugins.present) {
      actions.push('offline');
      if (steamAppId(game, steamPlugins)) actions.push('nativeSteam');
    }
  }
  const pc = actions.includes('recompiled');
  const plan: RuntimePlan = {
    game, player, steamPlugins, actions, executionMode, missingFeatures: missing, graphicsApi: pc ? 'Vulkan' : 'GLES3',
    assetLayout: pc ? 'pc' : game.hasAddressables || game.hasAssetBundles ? 'desktop' :
      game.hasAddressables === false && game.hasAssetBundles === false ? 'archives' : 'pending'
  };
  if (executionMode && !actions.includes(executionMode)) {
    if (executionMode === 'nativeSteam' && !missing.length) throw new Error('当前发行版本未适配原生 Steam 只读会话。');
    if (executionMode === 'offline' && !missing.length) throw new Error('原生离线启动需要可用的播放器和 Steam 插件。');
    if (pc) throw new Error('此构建只支持 IL2CPP 重编译实验。');
    throw new Error(describePlan(plan));
  }
  if ((launchesGame(executionMode) || executionMode === 'assets') &&
    plan.assetLayout === 'pending') {
    throw new Error('未核对游戏资源布局，请重新扫描。');
  }
  return plan;
}

export function describePlan(plan: RuntimePlan): string {
  if (plan.missingFeatures.length) {
    return '原生启动不可用 · ' + (plan.player && plan.game.backend === 'mono' ? 'Unity ' + plan.player.version + ' 缺少 ' : '') +
      plan.missingFeatures.join('、');
  }
  if (plan.assetLayout === 'pc') return 'IL2CPP 重编译实验 · ARM64 / Vulkan · 尚未验证可玩性';
  const layout = plan.assetLayout === 'pending' ? '启动时核对资源布局' :
    plan.assetLayout === 'desktop' ? '桌面资源目录' : '归档资源';
  const match = plan.player && plan.player.version !== plan.game.unity ?
    '跨补丁转换到 Unity ' + plan.player.version + ' ARM64 播放器（实验）' : '已匹配 ARM64 播放器';
  return match + ' · Mono JIT · ' + plan.graphicsApi + ' · ' + layout +
    (plan.game.plugins.length ? ' · 插件兼容性待验证' : '');
}

export interface PackageInfo {
  build_id: string;
  unity_version: string;
  player_version?: string;
  abi: string;
  scripting: string;
  streaming_assets?: { mode: string };
}

function streamingMode(plan: RuntimePlan): string {
  if (plan.assetLayout === 'pc') throw new Error('重编译模块直接读取 PC 资源。');
  if (plan.assetLayout === 'pending') throw new Error('未核对游戏资源布局，请重新扫描。');
  return plan.assetLayout === 'desktop' ? 'loose' : 'obb';
}

export function matchesPackage(plan: RuntimePlan, pack: PackageInfo): boolean {
  // PortMaster omits streaming_assets for its default OBB layout.
  const mode = pack.streaming_assets ? pack.streaming_assets.mode : 'obb';
  return !!pack.build_id && pack.unity_version === plan.game.unity &&
    (pack.player_version ?? pack.unity_version) === plan.player?.version && pack.abi === 'arm64-v8a' &&
    pack.scripting === plan.game.backend && mode === streamingMode(plan);
}

export function conversionParams(plan: RuntimePlan, root: string, reuse: boolean): string {
  return JSON.stringify({ root, reuse, unityVersion: plan.game.unity, playerVersion: plan.player!.version,
    graphicsApi: plan.graphicsApi,
    streamingAssets: streamingMode(plan) });
}

// Only a successful converter response can open a game window, regardless of the display text.
export function conversionResult(reply: string): string {
  if (reply.startsWith('OK ')) return reply.substring(3);
  if (reply.startsWith('ERROR ')) throw new Error(reply.substring(6));
  throw new Error('转换进程未返回有效结果。');
}
