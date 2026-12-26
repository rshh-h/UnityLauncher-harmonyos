# 重编译 Windows 引擎和游戏逻辑

目标是在鸿蒙原生子进程里使用这一版 Windows 引擎自己的场景读取代码。只在本地处理玩家已有的文件。生成的 ARM64 代码、签名包、工程副本、游戏和第三方引擎都留在忽略目录，禁止发布。正常打包不会生成或安装此模块。

## 准备

1. 按[游戏库重编译](../ori-reuse/README.md)准备本机依赖、原版输入、固定版本源码、DevEco 签名和设备备份。依次执行 `bash tools/ori-reuse/build.sh attach` 和 `bash tools/ori-reuse/build.sh full`。保留这两套输出。再从同一版 Recomp-Framework 准备 [runtime/cxxeh.c](https://github.com/MathiasKowoll/Recomp-Framework/blob/8b677007b1b1f351e726f93c30b4506c3eff7a66/runtime/cxxeh.c)。构建时会验证文件摘要。
2. 在 `.local/ori/windows/input/` 放入同一版 PC 发行文件，保留相对路径。需要根目录的 oriwotw.exe、UnityPlayer.dll 和 GameAssembly.dll。另需 oriwotw_Data 下的 app.info、boot.config、globalgamemanagers、globalgamemanagers.assets、level0、sharedassets0.assets、Resources/unity default resources、Resources/unity_builtin_extra、il2cpp_data/Metadata/global-metadata.dat。其余场景在设备上从已导入的原件读取。
3. 使用本机 glslangValidator。将 DXVK Native 的指定提交单独检出到实验目录。Poco 的跨平台调整会写入这份依赖副本。上游两个参考工程保持只读。

```bash
git clone --depth 1 --branch native-1.9.2b https://github.com/Joshua-Ashton/dxvk-native.git .local/ori/windows/dxvk-native
.local/ori/recomp-check/.venv/bin/python -B tools/ori-windows/graphics.py
bash tools/ori-windows/build.sh translate
bash tools/ori-reuse/package.sh windows
```

- [图形库](graphics.py)核查 DXVK 提交，复用 Poco 的 D3D11 分派器和编译清单。将 Android 窗口接口改接 OHNativeWindow 和 VK_OHOS_surface。使用上游的移动 GPU 能力选择，不能据此声称 D3D11 全功能兼容。
- [引擎](engine.py)通过 Recomp-Framework 生成入口和完整调用表。[输入表](prepare.py)从 Poco 的固定版本场景清单和校验值生成。优化时复用上游在真机采样的引擎和游戏编译单元，逐份比较导出符号。另包含一次鸿蒙 PC 菜单采样定位的 306、310、429 号 Unity 编译单元。已有翻译产物后运行 `bash tools/ori-windows/build.sh` 可单独重编译宿主和重新链接。修改版本后需重新生成全部代码。
- [签名校验](verify.py)核对清单、模块入口、现有播放器的 libunity.so 和两个 ARM64 库的 ELF 节。Windows 实验版随包保留启动器现有的所有播放器。成品位于 `.local/ori/windows/test.hap`。本次开发机实验含调试副本约 40 GiB，单个模块约 1.94 至 2.07 GB。设备另需为输入副本、签名包和安装临时文件预留空间。

## 可选的原版 Wwise 插件实验

在 .local/ori/windows/input/oriwotw_Data 下提供同版本 Plugins/AkSoundEngine.dll 和 StreamingAssets/wwise_guid_map.bin。先完成上面的 translate。指定 plugin 后会生成插件函数表，把插件和索引写入清单，总计 421 项，再连接进同一 ARM64 模块。重新生成插件时先执行下列第一条命令。生成脚本只接受固定摘要和 PE 布局。插件初始化、函数查询、游戏调用成功和扬声器有声需要逐项验证。没有启用 Poco 的 AK_OFFLINE 选项。

```bash
.local/ori/recomp-check/.venv/bin/python -B tools/ori-windows/plugin.py
bash tools/ori-windows/build.sh plugin
bash tools/ori-reuse/package.sh windows
```

插件版按真机在线处理器数报告一个最多 31 核的客体处理器组。沿用单宿主线程协作调度。Wwise 请求绑核时，取请求和宿主线程原有可用核心的交集，用 sched_setaffinity 设置、sched_getaffinity 回读。切换到下一个工作线程时应用它的限制或恢复原集合。没有可用核心时返回失败。仅处理 Wwise 实际涉及的整块页释放和无限等待任一事件，不支持任意 Windows 异步回调。421 项输入中没有 GeneratedSoundBanks 下的声音库。插件加载和游戏逻辑可用时仍会报告声音库路径失败，尚未接入实际声音输出。

两种模式都按需映射 8 GiB 客体堆。GlobalMemoryStatusEx 根据系统内存和客体堆余量报告可用值。memory queries 记录查询次数，unloads 记录进入已定位的 Unity 清理函数的次数。日志中的 reserved 为预留地址空间，used 为累计扩展到的位置，free_large 仅统计待复用的大块。这三项都不等同于进程常驻物理内存。大块分配优先使用大小完全匹配的空闲块。找不到时选择能容纳请求的最小块，切分后将余量送回原分配器，释放时合并相邻大块。运行 `python3 -B tools/ori-windows/test-heap.py` 对比上游和调整后的分配逻辑，需要本机 Clang 和两个内存检查器 ASan、UBSan，无需游戏文件。level input 表示首次读取该场景文件，仍需要观察游戏实际切换。

## 真机复测

确认无正在运行的游戏会话。用同签名调试包覆盖安装，在已经导入的目标构建点击「重编译启动实验」。输入来自玩家自己的原件，临时目录为应用缓存中的 `<构建 ID>/Player/PC`。引擎日志写入同级的 game.log。日志可能含本机信息，不直接入库。退出后确认临时目录清理，检查游戏库、原件和存档目录。需要恢复主线时，用原签名包覆盖安装。保留实验入口时，继续使用已签名的实验包。

检查 Windows 初始化、IL2CPP 初始化、Vulkan 交换链、场景读取、成功提交、实际画面、操作和存档。每项分开记录。没有画面时先检查引擎日志和 worker 等待记录。Poco 会在连续 16,384 次调度无资源读取、着色器创建和帧提交变化时停止。


```bash
python3 tools/ori-windows/check.py game.log
python3 tools/ori-windows/check.py game.log --keyboard
python3 tools/ori-windows/check.py game.log --plugin
python3 tools/ori-windows/check.py game.log --plugin --keyboard --forest
```

基础检查包括原版输入、函数表加载和首次绘制。--keyboard 额外检查至少两次按键按下事件的消费。--plugin 额外要求插件入口返回成功且至少查到一个导出。--forest 用于复测下面的跨场景路线，要求六个场景文件按顺序读取，最后一次读取后还有帧提交、按键消费和启动器正常退出。菜单、游戏画面和操作仍需真机观察。指针按实际窗口和等比缩放映射，实验模块只接左键拖动、字母、方向键、回车、空格、Tab、Shift、Ctrl 和 Esc。与上游一样，虚拟显示为 1280 × 720，启动器的目标宽高不代表实际的 3D 分辨率。

[通过真机验证的路线](../../docs/03-windows.md#原版插件下的角色操作与跨场景验证)使用 421 项输入的 plugin 版本。确认窗口有焦点，并使用实验环境的空槽。按提示进入主菜单，开始新游戏，选普通难度。等镜头停住，按住左键走出岩石，配合空格越过树桩。用 Esc 暂停并恢复，检查方向变化。再通过暂停菜单的“跳过序章”检查场景切换。黑屏后需等蓝色森林过场结束，生命和能量栏出现，再检查左右移动、跳跃和落地。最后点启动器的退出按钮。保留原包备份。实验结束且不需要复用时再清理私有工程、签名实验包、原件副本和派生代码。

## 保留缓存与复测

- 开发机上保留忽略目录 `.local/ori/reuse/` 和 `.local/ori/windows/`，前者存放游戏逻辑的翻译和编译产物，后者存放引擎、插件、图形库和最终模块。相同输入下，只修改运行时可复用这些文件运行 `bash tools/ori-windows/build.sh plugin`。只修改启动器时可直接运行 `bash tools/ori-reuse/package.sh windows` 重新签名。复装已验证的签名包可直接使用 `.local/ori/windows/test.hap`。
- 真机的 ARM64 模块位于已安装的签名包中。DXVK 状态缓存写入应用缓存下的 `<构建 ID>/Player/`。退出只清理 `Player/PC/` 下的本次输入副本。第二次启动从新进程日志检查 `valid state cache entries` 的数值是否大于零。清除应用缓存可能移除 DXVK 状态，仍能从原件重新准备输入。
