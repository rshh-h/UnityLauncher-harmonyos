// Run with Node 24. Only synthetic VDF and filenames, no Steam client or user data.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { parseInstall } from '../launcher/entry/src/main/ets/pages/SteamManifest.ts';
import { SteamSession } from '../launcher/entry/src/main/ets/pages/SteamSession.ts';

const file = 'appmanifest_123.acf';
const manifest = '"AppState"\n{\n  "appid" "123"\n  "StateFlags" "4"\n  "installdir" "A game"\n' +
  '  "UserConfig"\n  {\n    "appid" "456"\n    "installdir" "other"\n  }\n}\n';

test('match the top-level installed game and ignore nested settings', () => {
  assert.deepEqual(parseInstall(file, manifest.replaceAll('\n', '\r\n')), { appId: '123', directory: 'A game' });
});
test('require an exact unsigned AppID and a complete unambiguous record', () => {
  for (const id of ['0', '0123', '12x', '4294967296']) {
    assert.equal(parseInstall('appmanifest_' + id + '.acf', manifest.replace('123', id)), undefined);
  }
  for (const bad of [manifest.replace('123', '234'), manifest.slice(0, -2),
    manifest.replace('"123"', '"123"\n"appId" "123"'), manifest.replace('"appid" "123"', '')]) {
    assert.equal(parseInstall(file, bad), undefined);
  }
});
test('skip incomplete or updating games', () => {
  for (const flags of ['0', '6', '260', '516', '1028', 'wrong']) {
    assert.equal(parseInstall(file, manifest.replace('"4"', '"' + flags + '"')), undefined);
  }
});
test('local folder must be a single component', () => {
  for (const dir of ['', '.', '..', '../game', '/game', 'C:\\game', 'a/b', 'sub\\folder', 'bad\0name']) {
    assert.equal(parseInstall(file, manifest.replace('A game', dir)), undefined);
  }
});

const caller = {
  'ohos.aafwk.param.callerBundleName': 'com.hmdeck.app',
  'ohos.aafwk.param.callerAppIdentifier': '6918749251854583424',
  'ohos.aafwk.param.callerUid': 20002,
  'unity.app': '123',
  'unity.ready': 'first'
};

test('只接受配套客户端对当前游戏、当前请求的一次回应', async () => {
  const session = new SteamSession();
  assert.equal(session.accept(caller, 8), false);
  const pending = session.request('123', 'first', async () => {});
  await assert.rejects(session.request('123', 'second', async () => {}), /等待授权/);
  for (const key of Object.keys(caller)) {
    assert.equal(session.accept({ ...caller, [key]: 'invalid' }, 8), false);
  }
  assert.equal(session.accept(caller, 8), true);
  assert.equal(session.accept(caller, 9), false);
  assert.deepEqual(await pending, { appId: 123, fd: 8 });
});

test('取消、客户端不可用、缺少连接后允许重新请求，旧回调不能串入新会话', async () => {
  const session = new SteamSession();
  await assert.rejects(session.request('123', 'failed', async () => { throw new Error('未安装'); }), /未安装/);
  const missing = session.request('123', 'first', async () => {});
  assert.equal(session.accept(caller, -1), false);
  await assert.rejects(missing, /未传递/);
  const cancelled = session.request('123', 'first', async () => {});
  session.cancel('关闭窗口');
  const retry = session.request('123', 'second', async () => {});
  await assert.rejects(cancelled, /关闭窗口/);
  assert.equal(session.accept(caller, 5), false);
  assert.equal(session.accept({ ...caller, 'unity.ready': 'second' }, 6), true);
  assert.deepEqual(await retry, { appId: 123, fd: 6 });
});
