# 《奥日与精灵意志》ARM64 只读实验

[真机结论与测试边界](../../docs/03-windows.md#真机验证-奥日端侧重编译) · [实测摘要](../../docs/results/ori-arm64-20261225.txt)

这是构建 5845748 的独立实验。常规启动器不编译这里的代码。实验只对经过 SHA-256 核对的两份特定输入解析文件布局，不能放宽校验后用于其他游戏。游戏文件、派生代码、签名包和完整设备日志留在本机。

## 调试构建

在仓库根目录，先按[启动器说明](../../launcher/README.md)准备常规调试构建、签名和 2018.4.24f1 播放器。保留实验前的签名包以便恢复。确保构建期间没有其他任务改动相同源文件。下面的命令只构建，不安装。依赖源码和静态库位于忽略目录 `.local/ori/device`，版本和 SHA-256 见 [build-deps.sh](build-deps.sh)。

```bash
set -e
bash tools/il2cpp-probe/build-deps.sh
export DEVECO_SDK_HOME=/Applications/DevEco-Studio.app/Contents/sdk
build_hap() (
  cd launcher
  /Applications/DevEco-Studio.app/Contents/tools/node/bin/node \
    /Applications/DevEco-Studio.app/Contents/tools/hvigor/bin/hvigorw.js \
    --mode module -p module=entry@default -p product=default -p buildMode=debug assembleHap --no-daemon
)
(
  patch=tools/il2cpp-probe/trial.patch
  git apply --check "$patch"
  git apply "$patch"
  trap 'git apply -R "$patch"' EXIT
  build_hap
  cp launcher/entry/build/default/outputs/default/entry-default-signed.hap .local/ori/device/trial.hap
)
build_hap
```

## 复测

1. 在没有游戏会话时，用同签名测试包覆盖安装。只在目标游戏卡片上点「加载播放器」。子进程核对两份输入，用 [translate.h](translate.h) 和 [methods.h](methods.h) 提取可测方法，由 [probe.cpp](probe.cpp) 生成、加载和调用。界面不会启动游戏。
2. 每次结束后分别保存私有缓存 `player-<构建 ID>.log`，第二次点击会覆盖首次日志。两次的 `MODE` 依次为 `compile` 和 `reload`，第二次结束应见 `CLEAN rmdir=0`。首次只保留派生库和摘要，第二次重读输入并核对生成的 C 和库摘要。记录中的 `GENERATE getters` 只指 IL2CPP 导出，游戏方法数另见 `METHODS compiled`。
3. 用原签名包覆盖恢复，再点一次「加载播放器」，确认只显示原有播放器检查结果。核对游戏库、原件和存档目录。
4. 开发机使用 Python 3.9、LIEF 0.16.6 和 Unicorn 2.1.4。将两份原件的临时副本放在同一目录，文件名保持 `GameAssembly.dll` 和 `global-metadata.dat`。以下的 `$INPUT` 指向该目录，`$LOGS` 指向两份完整日志所在目录。实测摘要省略了方法清单，不能替代原始日志。

```bash
python3 tools/il2cpp-probe/reference.py "$INPUT/GameAssembly.dll" "$LOGS/compile.log" "$LOGS/reload.log"
python3 tools/il2cpp-probe/init_check.py "$INPUT/GameAssembly.dll"
```

第一条检查两个进程、入口清单、库摘要、三批结果与模拟执行的原始 x64 返回值。第二条独立探测 DLL 入口和初始化函数首次读取的 Windows 导入项。测试结束后清除临时游戏副本，保留校验记录。
