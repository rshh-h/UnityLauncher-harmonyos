import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import {
  conversionParams, conversionResult, createRuntimePlan, describePlan, matchesPackage, readPlayers
} from '../launcher/entry/src/main/ets/pages/RuntimePlan.ts';

// The recorded reports predate hasAddressables. Supply the two observed directory layouts.
const reports = JSON.parse(readFileSync(new URL('../docs/windows-reports.json', import.meta.url)));
const a = { ...reports[0], hasAddressables: false, hasAssetBundles: false };
const b = { ...reports[1], hasAddressables: true };
const files = ['libunity.so', 'UnityEngine.CoreModule.dll', 'unity default resources', 'Bcl'];
const players = readPlayers(path => {
  if (path === 'players') return [b.unity, a.unity];
  return path.endsWith('/Bcl') ? ['mscorlib.dll'] : files;
});

test('转换结果以状态码为准，失败、缺少标记和中文提示都不能直接开启窗口', () => {
  assert.equal(conversionResult('OK 资源已准备'), '资源已准备');
  assert.throws(() => conversionResult('ERROR 无法读取'), /无法读取/);
  assert.throws(() => conversionResult('通过 · 旧版进程'), /未返回有效结果/);
});

test('同包 A → B → A 按完整版本匹配，检测到 Steam 不阻断原生启动', () => {
  for (const game of [a, b, a]) {
    const preview = createRuntimePlan(game, players);
    const selected = createRuntimePlan(game, players, 'native');
    assert.equal(preview.executionMode, undefined);
    assert.deepEqual(preview.actions, selected.actions);
    assert.equal(selected.player.folder, 'players/' + game.unity);
    assert.equal(selected.executionMode, 'native');
    assert.deepEqual(selected.missingFeatures, []);
    assert.ok(selected.actions.includes('steam') && selected.actions.includes('wine'));
    assert.match(describePlan(preview), /插件兼容性待验证/);
  }
});

test('不按游戏名决定兼容性，旧记录不沿用过时的计划或猜测资源布局', () => {
  const old = { ...reports[0], title: '第三款游戏', plan: '旧提示' };
  const preview = createRuntimePlan(old, players);
  assert.equal(preview.assetLayout, 'pending');
  assert.equal(createRuntimePlan({ ...old, hasAddressables: false }, players).assetLayout, 'pending');
  assert.doesNotMatch(describePlan(preview), /旧提示/);
  assert.throws(() => createRuntimePlan(old, players, 'assets'), /布局/);
  assert.equal(createRuntimePlan({ ...old, hasAddressables: true }, players, 'native').assetLayout, 'desktop');
});

test('缺精确播放器时仍可单测 Mono 或明确选择外部环境，不会自动改用相邻版本', () => {
  const other = { ...a, unity: '6000.0.62f1' };
  const plan = createRuntimePlan(other, players);
  assert.equal(plan.player, undefined);
  assert.match(describePlan(plan), /6000\.0\.62f1/);
  assert.throws(() => createRuntimePlan(other, players, 'native'), /缺少/);
  for (const mode of ['mono', 'steam', 'wine']) {
    assert.equal(createRuntimePlan(other, players, mode).executionMode, mode);
  }
});

test('旧版 Mono 无构建 GUID 时，可用扫描指纹启动外部环境，不能套用 Unity 6 播放器', () => {
  const game = { ...a, unity: '2017.4.9f1', build: '', plugins: [{ file: 'steam_api64.dll', arch: 'x86_64' }] };
  const plan = createRuntimePlan(game, players);
  assert.deepEqual(plan.actions, ['steam', 'wine']);
  assert.match(describePlan(plan), /2017\.4\.40f1/);
  assert.throws(() => createRuntimePlan(game, players, 'native'), /不可用/);
});

test('只为指定旧版本组合迁移桌面资源，复用时同时核对源和播放器版本', () => {
  const source = { ...a, unity: '2017.4.9f1', hasAssetBundles: true };
  const target = { ...players[0], version: '2017.4.40f1' };
  const list = [...players, target];
  const plan = createRuntimePlan(source, list, 'native');
  assert.equal(plan.player, target);
  assert.equal(plan.assetLayout, 'desktop');
  assert.match(describePlan(plan), /2017\.4\.40f1/);
  assert.deepEqual(plan.actions, ['steam', 'wine', 'assets', 'player', 'native', 'offline']);
  const params = JSON.parse(conversionParams(plan, '/example', false));
  assert.equal(params.unityVersion, source.unity);
  assert.equal(params.playerVersion, target.version);
  const data = { build_id: 'example', unity_version: source.unity, player_version: target.version,
    abi: 'arm64-v8a', scripting: 'mono', streaming_assets: { mode: 'loose' } };
  assert.equal(matchesPackage(plan, data), true);
  for (const patch of [{ player_version: undefined }, { player_version: '2017.4.39f1' }, { unity_version: target.version }]) {
    assert.equal(matchesPackage(plan, { ...data, ...patch }), false);
  }
  assert.throws(() => createRuntimePlan({ ...source, unity: '2017.4.8f1' }, list, 'native'), /不可用/);
});

test('离线会话只在显式选择时启用，兼容旧版 CSteamworks 和两种 Steam API', () => {
  const source = { ...a, plugins: [{ file: 'x86_64\\CSteamworks.dll', arch: 'x86_64' }] };
  assert.equal(createRuntimePlan(source, players).executionMode, undefined);
  for (const mode of ['native', 'offline', 'native']) {
    assert.equal(createRuntimePlan(source, players, mode).executionMode, mode);
  }
  assert.equal(createRuntimePlan(a, players, 'offline').executionMode, 'offline');
  assert.throws(() => createRuntimePlan(source, [], 'offline'), /播放器/);
  assert.throws(() => createRuntimePlan({ ...source, plugins: [{ file: 'NotCSteamworks.dll' }] },
    players, 'offline'), /Steam/);
  assert.throws(() => createRuntimePlan({ ...source, hasAssetBundles: undefined }, players, 'offline'), /布局/);
});

test('四条 Mono 分支按完整版本匹配，32 位桌面入口也可用 ARM64 播放器', () => {
  const versions = ['2019.4.29f1', '2021.3.5f1', '2022.3.4f1', '6000.0.85f2'];
  const installed = versions.map(version => ({ ...players[0], version, folder: 'players/' + version }));
  for (const unity of versions) {
    const game = { ...a, unity, arch: 'x86', plugins: [{ file: 'x86/steam_api.dll', arch: 'x86' }] };
    const plan = createRuntimePlan(game, installed, 'offline');
    assert.equal(plan.player.version, unity);
    for (const action of ['mono', 'bridge']) {
      assert.equal(plan.actions.includes(action), !unity.startsWith('2019.4.'));
    }
    assert.ok(plan.actions.includes('native') && !plan.actions.includes('wine'));
    assert.throws(() => createRuntimePlan(game, players, 'native'), /缺少/);
    assert.throws(() => createRuntimePlan({ ...game, backend: 'il2cpp' }, installed, 'native'), /IL2CPP/);
  }
});

test('IL2CPP 只可独立检查同版本引擎，不能用播放器代替游戏逻辑', () => {
  const game = { ...a, backend: 'il2cpp', unity: '2018.4.24f1', managed: 0, plugins: [] };
  const engine = { version: game.unity, folder: 'players/' + game.unity, files: ['libunity.so'], bcl: [] };
  const plan = createRuntimePlan(game, [engine], 'player');
  assert.deepEqual(plan.actions, ['wine', 'player']);
  assert.match(describePlan(plan), /GameAssembly\.dll/);
  for (const action of ['native', 'offline', 'assets', 'mono', 'bridge']) {
    assert.throws(() => createRuntimePlan(game, [engine], action), /GameAssembly\.dll/);
  }
  assert.throws(() => createRuntimePlan(game, [{ ...engine, files: [] }], 'player'), /不可用/);
  assert.throws(() => createRuntimePlan({ ...game, unity: '2017.4.9f1' },
    [{ ...engine, version: '2017.4.40f1' }], 'player'), /不可用/);
});

test('缺组件时仅禁用依赖它的操作', () => {
  const player = players.find(p => p.version === a.unity);
  for (const [file, allowed] of [
    ['libunity.so', ['mono', 'bridge', 'assets']],
    ['UnityEngine.CoreModule.dll', ['mono', 'player']],
    ['unity default resources', ['mono', 'bridge', 'player']],
    ['Bcl/mscorlib.dll', ['mono', 'bridge', 'player']]
  ]) {
    const partial = { ...player, files: files.filter(f => f !== file), bcl: file.startsWith('Bcl/') ? [] : player.bcl };
    const plan = createRuntimePlan(a, [partial]);
    assert.deepEqual(plan.missingFeatures, [file]);
    assert.deepEqual(plan.actions.filter(m => !['wine', 'steam'].includes(m)), allowed);
    assert.throws(() => createRuntimePlan(a, [partial], 'native'), /缺少/);
  }
});

test('非 Mono、非正式版、无效构建或平台无法进入原生路径', () => {
  for (const patch of [{ backend: 'il2cpp' }, { unity: '6000.0.61b1' }, { unity: '2022.2.1f1' },
    { unity: '6000.0.61f1-extra' }, { platform: 'Linux' }, { id: '../User' }]) {
    const game = { ...a, ...patch };
    assert.throws(() => createRuntimePlan(game, players, 'native'), /不可用/);
    assert.ok(!createRuntimePlan(game, players).actions.includes('mono'));
  }
  const il2cpp = createRuntimePlan({ ...a, backend: 'il2cpp' }, players, 'wine');
  assert.match(describePlan(il2cpp), /IL2CPP/);
  assert.equal(il2cpp.executionMode, 'wine');
});

test('Steam 只接受插件文件名，Wine 只接受 Windows x64 有效入口', () => {
  const game = { ...a, plugins: [{ file: 'x86_64\\STEAM_API.DLL' }] };
  assert.ok(createRuntimePlan(game, players).actions.includes('steam'));
  for (const file of ['fake_steam_api.dll', 'steam_api64.dll.old']) {
    assert.throws(() => createRuntimePlan({ ...game, plugins: [{ file }] }, players, 'steam'), /Steam/);
  }
  for (const patch of [{ arch: 'arm64' }, { exe: 'dir/game.exe' }, { exe: 'game|arg' }]) {
    assert.throws(() => createRuntimePlan({ ...game, ...patch }, players, 'wine'), /x64/);
  }
});

test('打包参数和缓存校验使用同一版本、布局和图形配置', () => {
  for (const game of [a, b]) {
    const plan = createRuntimePlan(game, players, 'native');
    const desktop = game === b;
    const manifest = { build_id: 'player-build', unity_version: game.unity, abi: 'arm64-v8a', scripting: 'mono' };
    if (desktop) manifest.streaming_assets = { mode: 'loose' };
    const root = '/files/builds/' + game.id;
    assert.equal(matchesPackage(plan, manifest), true);
    for (const reuse of [true, false]) {
      assert.deepEqual(JSON.parse(conversionParams(plan, root, reuse)), {
        root, reuse, unityVersion: game.unity, playerVersion: game.unity, graphicsApi: 'GLES3',
        streamingAssets: desktop ? 'loose' : 'obb'
      });
    }
    for (const change of [{ build_id: '' }, { unity_version: '6000.0.0f1' }, { abi: 'x86_64' },
      { scripting: 'il2cpp' }, { streaming_assets: desktop ? undefined : { mode: 'loose' } }]) {
      assert.equal(matchesPackage(plan, { ...manifest, ...change }), false);
    }
  }
});
