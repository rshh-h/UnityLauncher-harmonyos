"""Build the upstream hot set, which includes both profiled OHOS texture chunks."""
from engine import build, work
from translate import llvm
import hot_unity

nm = build.BIN/'llvm-nm.exe'
if not nm.exists():
    nm.symlink_to(llvm/'llvm-nm')
assert {283, 286} <= set(hot_unity.hot)
assert hot_unity.source == work/'coverage/unity'
# Additional Unity units sampled on the OHOS title and game menus.
hot_unity.hot = sorted(set(hot_unity.hot) | {306, 310, 429})
hot_unity.run()
