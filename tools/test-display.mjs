import assert from 'node:assert/strict';
import { test } from 'node:test';
import { displayChoices, dimensions, displayPlan, customSize, requestedHz } from '../launcher/entry/src/main/ets/pages/DisplayPlan.ts';

const screen = { width: 3120, height: 2080 };
const surface = { width: 2090, height: 1210 };
const choices = displayChoices(screen);
test('自动模式保留窗口初始尺寸和全屏半宽高，显式选择不受窗口状态影响', () => {
  assert.deepEqual(displayPlan(choices, 'auto', undefined, surface, false).initial, surface);
  assert.equal(dimensions(displayPlan(choices, 'auto', undefined, surface, true).initial), '1560x1040');
  for (const full of [true, false]) {
    for (const c of choices.filter(c => c.size)) {
      const plan = displayPlan(choices, c.key, undefined, surface, full);
      assert.deepEqual(plan.initial, c.size);
      assert.equal(plan.modes.filter(m => dimensions(m) === dimensions(c.size)).length, 1);
    }
  }
});

test('菜单共用屏幕比例和桌面档位，排序去重，外接屏按本次像素重新计算', () => {
  const hd = { width: 1920, height: 1080 };
  const menu = displayChoices(hd);
  const plan = displayPlan(menu, '75%', undefined, hd, false);
  assert.equal(dimensions(plan.initial), '1440x810');
  assert.equal(new Set(plan.modes.map(dimensions)).size, plan.modes.length);
  assert.deepEqual(plan.modes, [...plan.modes].sort((a,b) => a.width-b.width || a.height-b.height));
  assert.ok(plan.modes.every(m => m.width <= hd.width && m.height <= hd.height));
  assert.ok(plan.modes.map(dimensions).includes('1280x720'));
  assert.equal(dimensions(displayPlan(choices, '40%', undefined, surface, true).initial), '1248x832');
});

test('自定义模式同时出现在 Unity 列表，拒绝非法尺寸', () => {
  const size = customSize('1440', '960');
  const plan = displayPlan(choices, 'custom', size, surface, true);
  assert.deepEqual(plan.initial, size);
  assert.ok(plan.modes.map(dimensions).includes('1440x960'));
  for (const value of ['0', '', '99999', 'NaN', '800.5', '-600', '1e3']) {
    assert.equal(customSize(value, '600'), undefined);
    assert.equal(customSize('800', value), undefined);
  }
  assert.throws(() => displayPlan(choices, 'custom', undefined, surface, true));
});

test('只在前台全屏申请高刷，按所在屏幕最高档选择', () => {
  const modes = [90, 144, 60, 120];
  assert.equal(requestedHz(true, false, modes, 60), 0);
  assert.equal(requestedHz(true, true, modes, 60), 144);
  assert.equal(requestedHz(false, true, modes, 144), 0);
  assert.equal(requestedHz(true, true, modes, 144), 144);
  assert.equal(requestedHz(true, true, [30, 60], 60), 0);
  assert.equal(requestedHz(true, true, [], 90), 90);
  assert.equal(requestedHz(true, true, [], 0), 0);
});
