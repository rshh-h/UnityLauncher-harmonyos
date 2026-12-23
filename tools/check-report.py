"""核对真机导出的游戏库和两份样本报告。只用于回归测试，不参与启动。"""
import json
import sys
from pathlib import Path

expected = json.loads((Path(__file__).parent.parent / "docs" / "windows-reports.json").read_text())
games = json.loads(Path(sys.argv[1]).read_text())
ids = [game["id"] for game in games]
assert len(ids) == len(set(ids)), "重复的游戏构建记录"
for ref in expected:
    game = next(g for g in games if g["build"] == ref["build"])
    for key in ("id", "title", "platform", "arch", "exe", "unity", "backend", "managed", "engineHash", "plugins"):
        assert game[key] == ref[key], (ref["title"], key)
    scripts = {s["name"]: s["sha256"] for s in game["scripts"]}
    assert scripts["Assembly-CSharp.dll"] == ref["assembly"]["sha256"]
    print(game["title"], game["unity"], game["managed"], "OK")
