import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { test } from 'node:test';

const sdk = process.env.DEVECO_SDK_HOME || '/Applications/DevEco-Studio.app/Contents/sdk';
const ts = createRequire(import.meta.url)(process.env.TYPESCRIPT_PATH ||
  sdk + '/default/openharmony/ets/build-tools/ets-loader/node_modules/typescript/lib/typescript.js');
function load(file, dependencies) {
  const source = readFileSync(new URL('../unity_runtime/src/main/ets/' + file, import.meta.url), 'utf8');
  const code = ts.transpileModule(source, { compilerOptions: {
    target: ts.ScriptTarget.ES2020, module: ts.ModuleKind.CommonJS
  }}).outputText;
  const exports = {};
  new Function('exports', 'require', code)(exports, name => {
    assert.ok(name in dependencies, 'unexpected dependency ' + name);
    return dependencies[name];
  });
  return exports;
}

function mock() {
  const calls = [];
  const fs = {
    TaskSignal: class { cancel() { calls.push('cancel-copy'); } },
    OpenMode: { CREATE: 1, TRUNC: 2, READ_WRITE: 4, WRITE_ONLY: 8 },
    openSync: () => ({ fd: 23 }), unlinkSync: name => calls.push(name),
    writeSync: (fd, value) => calls.push([fd, value]), closeSync: file => calls.push(file.fd)
  };
  const deps = { '@kit.CoreFileKit': { fileIo: fs, fileUri: { getUriFromPath: p => p } } };
  const { Preparation } = load('Preparation.ets', deps);
  const native = {
    openWindow(...args) { calls.push(args); return 0; },
    closeWindow() { calls.push('stop'); },
    windowState() { return { status: 0 }; }
  };
  const resources = { preparePc: async () => '/private/runtime' };
  const { UnityRuntime } = load('Runtime.ets', {
    ...deps, './Preparation': { Preparation }, './Resources': resources,
    './RuntimePlan': {}, 'liblauncher.so': { default: native }, '@kit.AbilityKit': {}
  });
  return { Preparation, UnityRuntime, fs, resources, calls };
}

test('copy reports bytes and rejects late updates from a cancelled task', async () => {
  const { Preparation, fs, calls } = mock();
  let listener, done;
  fs.copy = (src, dst, opts) => new Promise(resolve => { listener = opts.progressListener; done = resolve; });
  const task = new Preparation(event => calls.push(event));
  const copy = task.copy('a', 'b');
  listener({ processedSize: 1, totalSize: 2 });
  task.cancel();
  task.cancel();
  listener({ processedSize: 2, totalSize: 2 });
  done();
  await assert.rejects(copy, /取消/);
  assert.deepEqual(calls, [{ phase: 'copy' }, { phase: 'copy', completed: 1, total: 2, unit: 'bytes' }, 'cancel-copy']);
});

test('converter control is one-shot and never targets a reused descriptor', () => {
  const { Preparation, calls } = mock();
  const task = new Preparation(event => calls.push(event.phase));
  assert.equal(task.converter('control', true), 23);
  task.cancel();
  task.close();
  task.cancel();
  assert.deepEqual(calls, ['verify', 'control', [23, 'C'], 23]);
});

const plan = { game: { id: 'f'.repeat(64), unity: 'test' }, assetLayout: 'desktop', executionMode: 'recompiled' };
const context = { filesDir: '/private', applicationInfo: { name: 'test.host' } };
const noop = () => {};

test('a cancelled preparation cannot publish a session or unlock a different running owner', async () => {
  const { UnityRuntime, resources, calls } = mock();
  const a = new UnityRuntime(), b = new UnityRuntime();
  let done;
  resources.preparePc = () => new Promise(resolve => { done = resolve; });
  const pending = a.prepare(plan, context, noop);
  a.stop();
  await assert.rejects(b.prepare(plan, context, noop), /先结束/);
  done('/private/tmp');
  await assert.rejects(pending, /取消/);
  assert.equal(a.start('old', 'old'), -1);
  resources.preparePc = async () => '/private/runtime';
  const { session } = await b.prepare(plan, context, noop, '/private/cache', '/private/saves');
  assert.ok(session.endsWith('\ntest.host\n/private/saves'));
  const config = session + '\n1280';
  assert.equal(b.start('10', 'wrong'), -1);
  assert.equal(b.start('10', config, -1), -1);
  assert.equal(b.start('10', config, 42), 0);
  assert.equal(b.start('10', config), -1);
  a.stop();
  assert.equal(a.windowState(0, 0, 0).status, 0);
  await assert.rejects(a.prepare(plan, context, noop), /先结束/);
  assert.deepEqual(calls.at(-1), ['10', config, 42]);
  b.stop();
  b.stop();
  assert.equal(calls.filter(x => x === 'stop').length, 1);
  b.windowState(0, 0, 0);
  await a.prepare(plan, context, noop);
  a.stop();
  await assert.rejects(a.prepare(plan, context, noop, '/private/../other'), /私有/);
});
