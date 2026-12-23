// Run with Node 24. Only synthetic VDF and filenames, no Steam client or user data.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { parseInstall } from '../launcher/entry/src/main/ets/pages/SteamManifest.ts';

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
