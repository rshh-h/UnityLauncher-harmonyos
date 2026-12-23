"""USB test only. Select an installed game in the visible HMDeck library."""
import argparse
import json
import re
import subprocess
import time


def shell(command):
    return subprocess.check_output(['hdc', 'shell', command], text=True, timeout=12)


def controls():
    path = '/data/local/tmp/unity-launcher-hmdeck-test.json'
    raw = shell(f'uitest dumpLayout -b com.hmdeck.app -p {path} >/dev/null && cat {path}')
    root = json.loads(raw[raw.index('{'):])
    windows = [root] if root['attributes'].get('bundleName') else root['children']
    selected = [n for n in windows if n['attributes'].get('bundleName') == 'com.hmdeck.app'
                and n['attributes'].get('abilityName') == 'EntryAbility'
                and n['attributes'].get('focused') == 'true']
    if len(selected) != 1:
        raise SystemExit('请先从启动器打开 HMDeck，保持窗口在前台')
    result = {}
    stack = selected
    while stack:
        node = stack.pop()
        a = node['attributes']
        if a.get('visible') == 'true':
            for key in [a.get('id'), a.get('text')]:
                if key:
                    result[key] = a['bounds']
        stack.extend(node.get('children', []))
    return result


def click(items, key):
    if key not in items:
        raise SystemExit(f'控件 {key} 未显示，请在 HMDeck 游戏库找到对应卡片')
    left, top, right, bottom = map(int, re.findall(r'-?\d+', items[key]))
    if left >= right or top >= bottom:
        raise SystemExit('目标不可见')
    if 'No Error' not in shell(f'uitest uiInput click {(left + right)//2} {(top + bottom)//2}'):
        raise SystemExit('点击未成功')
    time.sleep(0.6)


def play(app_id):
    items = controls()
    if 'deck-library-page' not in items:
        click(items, 'deck-nav-library')
        items = controls()
    detail = f'deck-art-detail-linux-{app_id}'
    if detail not in items:
        click(items, f'deck-library-game-linux-{app_id}')
        items = controls()
    if detail not in items or '开始游戏' not in items:
        raise SystemExit('未选中指定的 Steam 游戏，或该游戏当前无法启动')
    click(items, 'deck-library-play')
    print(f'已在 HMDeck 点击「开始游戏」，Steam AppID {app_id}。请单独核实实际画面。')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('appid', type=int)
    play(parser.parse_args().appid)
