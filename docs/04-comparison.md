# 真机兼容层对照

2026-12-23，MOR-M2，OpenHarmony 7.0.0.130，API 26。使用[这两份 Windows x64 成品](03-windows.md)。本次应用签名包 SHA-256 为 `03350f48890cf9c55e255e76717df7c572a8cb20ed2a6093c675ba68f633c209`。兼容层与 D09 原生路径分别验收。

## 启动器的对照入口

[Comparison.ets](../launcher/entry/src/main/ets/pages/Comparison.ets)采用 WineHua 的[显式启动参数](https://github.com/winehua/WineHua/blob/master/entry/src/main/ets/entryability/EntryAbility.ets)，实测安装版本 1.0.31。游戏原始目录保持只读，另行授权下载目录下 `app.hackeris.winehua/games` 读写。

- 重新检查来源、构建指纹和主程序。每个副本的目录名包含构建指纹及 EXE 哈希的前缀，游戏名不参与选择运行方案。
- 仅复制数据目录、Mono 运行库、D3D12、DLC 和常规程序文件。根目录的注册表、存档和图形缓存不复制。自定义资源目录仍需另行识别。
- 从临时目录验证构建指纹及主程序完整 SHA-256，再改名供运行。再次打开时校验已有副本，有差异会中止。此检查不涵盖每个资源包的每个字节。
- 使用 `Z:/games/<副本>/<主程序>` 请求启动。调用成功只说明系统已受理。WineHua 负责管理兼容环境、运行窗口和该环境的存档。同一 Wine 前缀下不同副本可能共用同一个游戏存档。

## 空洞骑士

1. 18:28 从单独的对照副本启动。WineHua 通过 Box64 加载 x64 程序，日志显示 Venus 交换链 1560 × 1040。进入简体中文标题页，版本 1.5.12620。初始四个槽均为空，使用第 1 槽。片头文字后曾长时间黑屏，未确认视频播放正常。
2. 国王山道内完成右移、跳跃、挥刀、击破障碍。通过暂停菜单保存退出，18:38 确认游戏进程及呈现窗口关闭。尚无跨房间证据。
3. 19:00 使用启动器从原始目录创建 4.8 GB 副本。核对 EXE、UnityPlayer.dll、Assembly-CSharp.dll、globalgamemanagers 均与原件一致。主程序在 WineHua 子进程 21389 中启动。再次看到中文设置和第 1 槽国王山道 2M，读档后再次右移、跳跃。
4. 19:02 尝试保存退出后画面黑屏，数分钟内没有回到标题。关闭窗口后进程仍在，从 WineHua 结束本次进程。此时 HMDeck 的另一款游戏也在运行。没有证据证明第二次保存已完成。
5. 同一安装包发起 B 后收到退出码 53。19:06 从启动器重开 A，进程 30542 使用原有副本，再次从第 1 槽进入国王山道。此轮验证了失败后重开 A，未实现 B 的同路径游玩。
6. 此轮保存退出再次黑屏，最后从 WineHua 结束测试进程。暂不能把保存退出判为稳定通过。
7. 22:33 从启动器再次载入第 1 槽，显示 3M。见[全屏帧时间对照](05-performance.md#统一全屏渲染尺寸)。测试期间停在起点，未推进游戏。确认退出到菜单后黑屏约 1 分钟。Alt + F4 后 WineHua 仍显示本次游戏和崩溃报告程序。核对路径后从 WineHua 结束本次 hollow_knight.exe，确认只剩 explorer.exe。未确认本次存档是否写完。

## 空洞骑士对照复测

2026-12-24，启动器签名包 `ec5ce5f6f42fd3d56f68aaa3711ad26376e9e74ac647ef58fe4f81960f4a4ac8`。经 WineHua 1.0.31 再次启动相同对照副本。上次退出前第 1 槽显示 3M，这次能读到国王山道 8M，生命 5 格、0 枚吉欧。完成[两轮静止和一轮连续动作](05-performance.md#国王山道同尺寸对照)。确认角色能移动、跳跃和挥刀。

02:06 在暂停菜单选择「退出到菜单」并确认保存。随后黑屏。02:07 查看日志，最后可见的 WL_EGL 周期报告是 02:06:44 的第 57360 帧，同一生产进程 30258 在 02:07:31 仍存在。Alt + F4 没有完成退出。WineHua 的运行列表仍显示该对照副本和 UnityCrashHandler64.exe。取消了结束进程的提示，02:09 返回游戏窗口仍黑屏。无法核实本次存档，不能从进程仍在或日志中有信号推断是存档损坏或游戏崩溃。原生运行和存档单独验收。

## 潜水员戴夫

- 19:04 同一启动器准备 5.4 GB 副本并通过 WineHua 发起运行，日志中的路径包含本作构建前缀 b67825d84911 和 EXE 前缀 131d11bb。子进程 28937 于 19:04:03.619 建立，19:04:04.798 报告退出码 53。使用 dxvk_legacy 和 venus_broker_present。该错误在应用内外均可复现。
- 对上述副本重新核对 EXE、UnityPlayer.dll、Assembly-CSharp.dll、globalgamemanagers，四个文件与原始目录一致。
- WineHua 直接运行副本时，18:42 子进程 35620 启动后约 0.8 秒退出，返回 53。进程退出码无法单独确定根因。两个原始 EXE 的导入表均只列 UnityPlayer.dll 和 KERNEL32.dll。仅本作还包含 .bind 节。按 [Steamworks 的说明](https://partner.steamgames.com/doc/features/drm)保留商店启动和所有权检查。
- 另在本机 HMDeck 1.5.206 已登录的 Steam 客户端看到 AppID 1868140，构建 27054572。商店安装目录中的 EXE、UnityPlayer.dll、Assembly-CSharp.dll、globalgamemanagers 与下载目录逐字节相同。由 Steam 客户端启动，子进程 44600，游戏版本 v1.0.6.2144.steam。此项未通过我们的启动器发起。
- 进入序幕，空格推进对话，D 移动到船尾，长按空格进入潜水教学。使用 S 和 D 游至目标，深度从 2.9 米变化到约 8 米，出现完成对话并切到水下刀教学。鸿蒙窗口收到鼠标按下和抬起，水下刀计数仍为 0/3。适配层一条 unknown action 出现在移动阶段，未证实与按键失败的因果关系。捕获和返航待验证。

测试 B 期间游戏显示过自动保存。关闭窗口后从 Steam 停止测试进程，看到 Steam 同步提示。未手动覆盖存档，未核实自动存档和云端进度的变化。

## 从启动器打开 Steam 游戏库

2026-12-23，签名调试包 SHA-256 为 `ebe72f989faeea7b7d66f62ab9212641fe6fb8d85e8498d2f6ce64949498a8cb`。有 Windows Steam 插件的游戏显示「打开 HMDeck」。运行时如果报告 steam_api 加载失败，启动器显示接口缺失和分开存档的提示。已在 B 上验证此提示和 HMDeck 1.5.206 的 EntryAbility 入口。

1. 启动器负责打开 HMDeck。系统公开入口没有登记 steam URI，本次没有验证可直接指定某款游戏的应用间接口。
2. 在 HMDeck 的游戏库中选中已安装游戏，点击「开始游戏」。USB 调试时可用 [hmdeck-play.py](../tools/hmdeck-play.py) 做这一操作。它要求 HMDeck 主窗口在前台，核对 AppID 详情后点击真实按钮。工具不安装在 HAP 内，不处理登录，点击成功不等同于运行成功。
3. 初次从库里启动时，先前的客户端窗口黑屏，未见游戏进程。确认无运行中的游戏，重启 HMDeck，未清除数据。第二次通过游戏库点击 AppID 1868140，客户端载入后，21:02 确认 DaveTheDiver 进程 30589 和 v1.0.6.2144.steam 加载画面。
4. 这轮从船上再次进入水下，S、D 游动，从 2.9 米到 6.5、7.7、8.7 米，空格推进对话，进入水下刀教学。W 游回水面时提示需要先完成教学。模拟鼠标单击、长按、双击、拖动和触屏均未推进 0/3。相同模拟鼠标可以关闭 HMDeck 自身的浮层，不能据此断定 Windows 游戏收到了点击。未改键，未验证物理鼠标。
5. Alt + F4 关闭游戏窗口后，Steam 窗口黑屏，进程 30589 仍在运行。确认只有本次测试游戏和 Steam 后，21:43 从系统停止 HMDeck 并检查进程已退出。未清除应用数据，无法确认游戏是否完成保存和云同步。

HMDeck 使用 Steam 库中的发行版和存档，原生播放器用启动器私有目录。两边没有同步存档。该路径属于兼容运行。

## 跨运行环境切换

12 月 23 日至 24 日，启动器调试包 `29469a5020c61b196a9d57feb1605d3e39dd57ba98370f17174958d9a09d5be0`，期间没有重装。顺序如下。

1. [A 的原生进程 34658](03-windows.md#真机验证-跨场景存档和失败隔离)完成遗忘十字路动作测试，回到德特茅斯并保存退出。00:00:11 确认结束，共 47840 帧。
2. 使用先前由启动器打开的 HMDeck，手动在已登录的 Steam 库选择 B。遇到其他设备仍在使用游戏库的提醒时取消，等客户端显示空闲后再正常启动。00:02 出现进程 64023。游戏版本 v1.0.6.2144.steam，选「继续」进入船上对话。未新建存档。
3. 检查游戏键位页，近战和发射为左键，瞄准为右键。直接关闭设置，未改键。移动至船尾，长按空格潜水。用 D、S 从 5.6 米游至 7.3 米，抵达 8.7 米目标点后出现成功对话。空格推进到水下刀教学，完成[两分钟采样](05-performance.md#戴夫水下教学)。
4. 指定显示器 0 发送鼠标移动、按下、抬起和单击，另用键盘事件发送 BUTTON_B 和 BUTTON_X 键码。切回游戏再试左键，仍为 0/3。相同的模拟鼠标能操作 Steam、HMDeck 的画面设置和原生 A。没有验证实体鼠标或手柄。上浮时提示先完成教学，氧气耗尽后看到角色回到水面附近，氧气恢复，教学目标未变。
5. 游戏和客户端切换时出现黑屏。任务栏关闭游戏窗口后，Steam 窗口仍然黑屏，进程 64023 仍在。核对本轮 HMDeck 会话无其他游戏，00:19:54 从系统停止 HMDeck，00:19:58 确认对应应用进程清空。未清除数据，未确认 B 保存及云同步。
6. 返回同一启动器，选择 A 的「全屏启动 · 50%」。子进程 47403 显示德特茅斯 32M，读取第 1 槽回到长椅，5 格生命、7 枚吉欧。离开长椅向右走并跳起，随后保存回到标题，00:23:28 正常退出，共 12474 帧。第 2 槽仍显示国王山道 14M，前后文件均为 64538 字节，修改时间仍为 12 月 23 日 22:32。

此版已验证切换前后 A 的读档和 B 的重复潜水，当时仍需手动选择 B。

## 按 AppID 启动

2026-12-24，签名调试包 SHA-256 为 `b79f631004b02a30158abdf3b086cd8344b9a5fc83a5f26c20ab484d76ca602e`。HMDeck 1.5.206 的 EntryAbility 能接收 `winehua.mode=app` 和字符串 `winehua.app_id`。这是该版本的应用间接口，其他版本待测。

1. 启动器只读核对导入来源、Steam 安装清单的顶层标识与安装状态、发行指纹、EXE 和 UnityPlayer.dll 的 SHA-256。仅把匹配的 AppID 交给 HMDeck，不传路径或账号信息。缺少安装或匹配有歧义时不发启动请求。两个样本的名称和 AppID 都未写入启动器。
2. 00:47:26 点击 B 的「Steam 启动」，首次确认 steamapps 目录。之后未操作游戏库。00:48:54 观察到 DaveTheDiver 进程 6171，00:51:15 确认主菜单版本 v1.0.6.2144.steam。返回启动器看到请求的 AppID 为 1868140。
3. 主菜单用 S 选中「退出」，按空格。00:55:06 游戏进程已结束，Steam 窗口仍在。未强制停止，也未测试这次的游玩存档。启动器消息只表示已发出请求，客户端负责授权和实际启动。

此路径依赖 HMDeck 已安装的同版游戏，单独一份下载目录不足以完成 B 的兼容启动。原生进程仍然缺少 Steam 平台接口。

## 同包直接切换和退出

2026-12-24，沿用[按 AppID 启动](#按-appid-启动)的同一安装包和 HMDeck 实例。整个过程无须回游戏库点选、强制停止或重新安装。

1. 在 A 卡片点「全屏启动 · 50%」。子进程 33182 读第 1 槽，德特茅斯长椅，5 格生命、7 枚吉欧。向右移动、跳跃，保存并回到标题。00:57:48 退出，UnityMain 8470 帧。
2. 在 B 卡片点「Steam 启动」。未再次弹目录选择器。00:58:26 确认进程 43679，01:00:40 左右看到主菜单。使用 HMDeck 默认的 Ctrl + Alt + G 和两次模拟左键未触发「继续」，按空格成功。推进对话，走到船尾，出现「潜水」提示。
3. 在船上按 Esc，用 W 向上循环到「保存并前往主画面」，空格确认。序幕提示当前不能保存、下次会从最后保存点开始。确认后返回标题，选择「退出」。01:03:36 确认游戏和本次 Wine 服务均已结束，HMDeck 仍在。没有改键、手动覆盖存档或核实 Steam 云同步。
4. 从启动器重新全屏启动 A，子进程 10195。第 1 槽德特茅斯 34M，回到长椅，生命和吉欧未变。再次右移、跳跃，保存回到标题，01:06:49 退出，UnityMain 12362 帧。第 2 槽国王山道 14M，文件前后均为 64538 字节、修改时间 12 月 23 日 22:32。
5. 复核下载目录中 A 的 20 项和 B 的 107 项原始文件摘要，全部匹配。此前[水下游动](#跨运行环境切换)仍是另一轮的结果。此轮验证的是船上操作和正常退出，未验证捕获、返航或在允许保存的位置读档。

## 戴夫鼠标输入定位

2026-12-24，HMDeck 1.5.206。只检查了本轮 B 的两个 Unity 日志中的引擎与输入字段。两次都是 6000.0.83f1，都记录 `EnableMouseInPointer failed with the following error: Call not implemented.`，也都记录了输入系统结束。日志最后时间分别为 00:54:57 和 01:03:28。前者是从主菜单退出，后者是从船上返回标题后退出。

用[独立 Windows 测试窗口](../tools/pointer.c)区分普通鼠标消息、原始鼠标数据和指针消息。它仅处理本窗口的事件，不写文件，Esc 或 180 秒超时退出。可在开发机用 MinGW-w64 构建。

```sh
x86_64-w64-mingw32-gcc -Os -s -Wall -Wextra -Werror -mwindows tools/pointer.c -o .local/pointer.exe -lgdi32
```

在同一客户端中启动测试程序，不加载游戏。HMDeck 的 game 测试入口会保存图形后端。先核对当前值，传回相同的模式。本轮保留 dxvk_1_10。程序放在下载共享区的一个子目录。该版若从盘符根目录直接启动，传给 start.exe 的工作目录为 `Z:`，实际报目录无效。使用子目录后，启动进程 50721，测试窗口进程 52501。先单击三次，再按下左键、拖动后松开。

| 消息 | 单击三次后按下 / 抬起 | 再拖动一次后的累计按下 / 抬起 |
| --- | --- | --- |
| WM_LBUTTON | 3 / 3 | 4 / 4 |
| WM_INPUT | 3 / 3 | 4 / 4 |
| WM_POINTER | 0 / 0 | 0 / 0 |

窗口报告原始输入注册成功，`EnableMouseInPointer(TRUE)` 失败，错误 120。按 [Windows 接口说明](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-enablemouseinpointer)，该调用负责启用鼠标指针消息。测试结束后按 Esc，确认两进程都已退出，图形设置未变，临时文件已移除。

普通点击能进入兼容环境的独立窗口。指针接口的错误已经复现，尚未证明该错误是 B 无法攻击的唯一原因。后续应复测指针按下和抬起、[GetPointerInfo](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getpointerinfo) 返回的鼠标类型和按住拖动状态，再回 B 观察水下刀计数。未改动 HMDeck、游戏文件或按键绑定。

### 输入链路复查

对照本地 HMDeck 源码 `b999bf80f2fe`。这里只读了实现，未确认设备上的 1.5.206 与该提交完全一致。

- `EntryAbility.runAppLaunch` 可以把数字 AppID 交给 Linux Steam 客户端。`HmosPcRuntime.ets` 中的 `enabled` 固定为真，`LinuxSteamGameLaunch.ets` 在该条件下走鸿蒙 Wine 路径。客户端内还含有 GNU Proton 资源，单看资源存在容易选错待查的代码。
- `thirdparty/wine10-hmos/dlls/win32u/input.c` 的 `NtUserEnableMouseInPointer` 直接返回失败和 `ERROR_CALL_NOT_IMPLEMENTED`，与游戏日志和独立窗口的错误 120 相符。`dlls/user32/misc.c` 的 `GetPointerInfo` 也直接返回失败。只让第一处返回成功仍然没有指针数据。
- 前台窗口由 `dlls/wineohos.drv/device.c` 处理键盘消息。手柄启用时单独识别摇杆来源，物理手柄通过 Game Controller Kit 进入 Controller Hub，见 `entry/src/main/cpp/input/game_controller_bridge.cpp`。用键盘命令发送手柄键码没有覆盖这条链路。先前的 0/3 不能推断实体手柄失败。
- 验收时先在相同环境重跑独立窗口，核对真实指针消息、类型和拖动，再检查游戏的攻击、捕获和返回。键鼠和手柄分开记录。修改和替换客户端会影响启动器之外的游戏，需先确认范围。

## Wine 鼠标指针候选补丁

2026-12-24。针对上面的错误 120，在本仓保留 [Wine 10.12 OHOS 补丁](../native/wine/mouse-pointer.patch)。对照源码为 HMDeck `b999bf80f2fe` 下的 `thirdparty/wine10-hmos`。修改部分沿用 Wine 的 LGPL-2.1-or-later。参考 Wine 的[进程级开关](https://github.com/wine-mirror/wine/commit/71b686ce9fdce65416080c834a9103a743dc095c)、[组合按键与拖动](https://github.com/wine-mirror/wine/commit/b94237cd34864bd8f920b44532f7827a73784563)、[鼠标指针记录](https://github.com/wine-mirror/wine/commit/2448865d5b84a00fa7a9c99a40afa628d153851a)及[读取指针信息](https://github.com/wine-mirror/wine/commit/564cae8afa391f8906d70a893aaf5c2bc247a708)。没有更换任何客户端文件。

- 只有进程主动启用才发指针消息。第一次设置锁定开关，重复相同选择成功，反向选择报拒绝访问。已有鼠标和 raw input 分发保留。
- 从已取出、通过窗口与消息过滤、未被拦截的客户区事件生成指针消息。排除触控或笔已转出的鼠标事件。第一键按下发 DOWN，最后一键抬起发 UP，中间增减按键或移动发 UPDATE。用当前按键组合保留拖动状态。
- 每个输入线程单独记录鼠标指针 1，嵌套窗口调用后恢复外层数据。GetPointerInfo 返回 PT_MOUSE、屏幕坐标、时间、按钮变化与目标窗口。覆盖当前 64 位鼠标记录。滚轮仍走原鼠标路径，未扩展触笔、触摸历史或 WoW64 的 32 位布局。

### 如何复测

[检查脚本](../native/wine/check.py)只在临时目录应用补丁。WINE_SRC 指向上述 Wine 源码根，WINE_HEADERS 指向已生成的同版 Wine build/include，OH_SDK_NATIVE 指向 DevEco SDK 的 openharmony/native。开发机为 Apple Silicon，使用 Clang 21 和 SDK 里的 OHOS Clang。需要支持 ARM64EC 的 Clang。

```sh
python3 -B native/wine/check.py "$WINE_SRC" "$WINE_HEADERS" --sdk "$OH_SDK_NATIVE"
```

该命令用真实源码编译完整的 win32u/input.c 和 message.c 两个 ARM64 OHOS 目标文件，以及 user32/misc.c 的 Windows x64、ARM64 和 ARM64EC 三个目标文件。它没有链接完整的 Wine。随后做集成时要同步重建并验证客户端实际使用的 Unix 端、PE 端和依赖头文件的其他目标，不能只替换一个 DLL。

[单独的测试](../native/wine/test.c)从应用补丁后的源码提取开关、process_mouse_message、发送与查询函数。窗口选择、系统调用和接收端由测试代码模拟，无真实输入、商店或游戏逻辑。覆盖重复开关、无效 ID、五键、拖动捕获、按住右键时点击左键、负坐标、过滤、只查看未取出、并发线程隔离及嵌套回调。未验证无效内存访问的异常处理、系统窗口调度和真实游戏回调。

在鸿蒙 PC 上直接执行临时 ELF 返回权限不足，已移除临时文件。使用签名调试包验证时，先在仓库根目录执行以下命令，保持 `.local/wine26/pointer-test.o` 为新输出文件。仅[测试包改动](../native/wine/test-hap.patch)会把验证入口链接到启动器的检查子进程。

```sh
mkdir -p .local/wine26
python3 -B native/wine/check.py "$WINE_SRC" "$WINE_HEADERS" --sdk "$OH_SDK_NATIVE" --device-test .local/wine26/pointer-test.o
git apply native/wine/test-hap.patch
```

按[工程调试方式](../launcher/README.md)构建安装。依次点 B 的「检查 Mono」「检查 Unity 接口」，查看应用缓存中对应的 mono 和 bridge 日志。记录结束后执行 `git apply -R native/wine/test-hap.patch`，恢复常规签名包。该测试不会自动修改 HMDeck。

### 实机记录

签名测试包 SHA-256 为 `1ae43e01d7bdb2318a47455b8ccfbe9b84832a755e199cbdd259284569f6c8c0`。两个模式分别使用新的原生子进程，测试通过后才执行原有的 Mono 或 Unity 检查。

| 时间 | 开关与结果 | 后续检查 |
| --- | --- | --- |
| 02:21:09 | off，普通鼠标事件仍可用，指针事件为 0 | ARM64 JIT，主程序集 140468 个方法，Abs(-37) 为 37 |
| 02:21:40 | on，16 条指针消息，拖动、组合键、过滤、线程隔离、嵌套检查通过 | Unity 6000.0.83f1，289 个程序集，Vector3.Dot 为 32 |

已撤掉测试入口，重建包与原包解包后 403 项摘要逐项一致。设备恢复原签名包 `ec5ce5f6f42fd3d56f68aaa3711ad26376e9e74ac647ef58fe4f81960f4a4ac8`，两款游戏记录、A 的两份原生存档与 127 项原件摘要复查通过。

**待验收**　需在允许更新的客户端上重跑[独立窗口](#戴夫鼠标输入定位)，确认指针按下、抬起、拖动与查询均通过，且单次操作没有重复。再从 Steam 正常启动 B，验证 3/3、捕获、返航、保存与重开。当前实机客户端仍为原版，B 的游戏内记录仍是 0/3。

## 性能证据范围

HMDeck 画面显示输出为 3120 × 1955。船上多次可见约 15 FPS，水下教学约 24–30 FPS。这些是屏幕上的瞬时值。12 月 24 日单独采集了[水下教学 120 秒的帧时间](05-performance.md#戴夫水下教学)，平均 29.98 FPS。WineHua 未能启动 B，原生路径未能进入同一场景。不能据此比较两个兼容环境或原生路径的性能。多窗口同时运行期间不做性能验收。
