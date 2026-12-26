# Windows 首轮样本记录

2026-12-23。用于[运行架构讨论](02-architecture.md)。两款游戏都有真机导入记录，历史性能记录见[对照归档](04-comparison.md)。

## A · 空洞骑士

从 USB 连接的鸿蒙 PC 上只读查看了 `Download/game/Hollow Knight`。仅以下文件信息经过核对，不能推定商店来源和游戏补丁号。

| 观察 | 对运行方案的影响 |
| --- | --- |
| `hollow_knight_Data/globalgamemanagers` 中的版本为 `6000.0.61f1` | 从这一版 Unity 6 的资源布局和脚本接口开始评估 |
| `hollow_knight.exe`、`UnityPlayer.dll` 和 `MonoBleedingEdge/EmbedRuntime/mono-2.0-bdwgc.dll` 均为 Windows x86-64 | ARM64 路径需要匹配的播放器和运行库 |
| `Managed` 有 134 个 DLL，`Assembly-CSharp.dll` 为 3,652,608 字节。标准位置未见 `GameAssembly.dll` 和 `global-metadata.dat` | 文件组合符合 Mono 发行版。下文另列 IL 方法体检查结果 |
| `InControlNative.dll`、`XInputInterface64.dll`、`steam_api64.dll` 均为 x86-64 | 区分启动时必需依赖、仅手柄需要的接口和商店服务。文件存在本身不证明某个功能可以关闭 |

文件工具把托管 DLL 的外层容器标成 PE32 x86。判断是否能复用还要看 CLR 标志、方法体和原生调用依赖，不能只读容器架构。

[PortMaster 的同引擎版本实验](https://github.com/wild1walker/portmaster-unity/blob/main/docs/mono-arm64.md#hollow-knight-on-the-handheld-the-mono-route-against-il2cpp-and-the-32-bit-port)使用 Linux 游戏数据和 ARM Linux 掌机，能作为 Mono 对接参考。Windows 数据、图形转换和鸿蒙系统接口仍需另验。

## B · 潜水员戴夫

下表是前期调研，实际文件以后文真机报告为准。

| 版本 | 已有证据 | 影响 |
| --- | --- | --- |
| [Windows Steam Depot 1868141](https://steamdb.info/depot/1868141/)，[Build 27054572](https://steamdb.info/patchnotes/27054572/) | 清单含 `Managed/Assembly-CSharp.dll`（17.86 MiB）、独立程序集及 3,981 个资源包，共 4.38 GiB。插件目录列出 `libOni.dll`、`lib_burst_generated.dll`、`lib_coacd.dll` 等 | 优先按 Mono 候选分析。网页只展示部分文件，尚不能断言玩家版本的脚本后端、引擎版本和插件调用情况 |
| [Windows 早期更新 10364569](https://steamdb.info/patchnotes/10364569/) | 更新记录中有 `GameAssembly.dll` 和 `il2cpp_data/Metadata/global-metadata.dat` | 该构建具有 IL2CPP 特征。遇到相同结构先判定原生库架构 |
| [macOS v1.0.6.768](https://github.com/wild1walker/portmaster-unity/blob/main/docs/macho-route.md) | 上游分析的是含 ARM64 指令的 macOS 版本 | 仅供后续平台比较，不能据此给 Windows 版指定 Unity 版本或脚本类型 |

## 测试环境和范围

- 设备报告型号 `MOR-M2`，类型 `2in1`，系统 `OpenHarmony-7.0.0.130`，API 26，`aarch64`，内存页 4096 字节。USB 调试可读不代表普通应用拥有同样的文件访问或执行权限。
- 《Stacklands》已从首轮样本移出。此前只读记录为 Unity 2022.3.4f1，带 Mono，`Assembly-CSharp.dll` 仅 8,192 字节，另有 1,380,352 字节的 `GameScripts.dll`。保留这条记录提醒识别工具覆盖多个程序集。
## 真机验收 S0

2026-12-23。使用调试包 `com.yiyi.unitylauncher`，SHA-256 为 `f5e8ac748debc960ff8bddf5fb57595b8f03a2d5e51b2a866802a30fcca7dc9b`。通过系统文件夹选择器分别选中两份 Windows 发行目录。界面和应用保存的[两份报告](windows-reports.json)一致。报告已去掉实际路径，主程序集 IL 统计由[只读脚本](../tools/managed_check.py)补充，依据 SHA-256 与应用报告匹配。商店补丁号无法从已读字段确定，用构建 GUID 标识样本。

| Windows x86-64 | Unity | 后端 | Managed DLL | 主程序集非空 IL 方法 | x64 插件 |
| --- | --- | --- | --- | --- | --- |
| 空洞骑士 | 6000.0.61f1 | Mono | 134 | 17,731 | 3 |
| 潜水员戴夫 | 6000.0.83f1 | Mono | 289 | 138,449 | 7 |

先后选择 A、B、A 后有 2 条记录。结束应用再打开仍有 2 条。用单独的临时目录仅复制 B 的 globalgamemanagers，界面报告缺少 DaveTheDiver.exe，已有记录保持 2 条。清理了测试副本。测试前后两份 globalgamemanagers 和两份 Assembly-CSharp.dll 的哈希逐一相同。

复查时以调试应用身份导出 `data/storage/el2/base/haps/entry/files/games.json` 到本地忽略目录，再执行 `python3 tools/check-report.py .local/game-reports.json`。脚本对照这两次构建的固定证据，生产识别逻辑不依赖此文件。

## 真机验证 Mono 子进程

2026-12-23。调试签名 HAP 的 SHA-256 为 `69aa9d6a56889aee62de35f6ba55ef8b36342bb01f183cc3be2459f6fb25669b`。在同一个启动器进程 52948 内按 A、B、A 顺序点「检查 Mono 运行环境」，以下记录来自 `UnitySession` 的 END 日志。

| 时间 | 样本 | 子进程 | ARM64 JIT 结果 | 主程序集方法总数 |
| --- | --- | --- | --- | --- |
| 18:23:44 | 空洞骑士 | 53280 | 64 字节，Abs(-37) = 37 | 18,239 |
| 18:24:00 | 潜水员戴夫 | 53635 | 64 字节，Abs(-37) = 37 | 140,468 |
| 18:24:15 | 空洞骑士 | 53770 | 64 字节，Abs(-37) = 37 | 18,239 |

三个子进程都在 `mono_jit_cleanup` 返回后写入通过结果，最后只剩启动器主进程。方法总数包含没有 IL 方法体的声明。日志有 GC 无法读取 /proc/stat 的警告。未借此推断实际游戏帧率、长时间运行稳定性或 S1、S2 通过。

修复记录如下。

- 应用更新后先重新激活所选目录的只读授权，再检查游戏指纹。子进程只读应用私有缓存中的 DLL。
- 鸿蒙没有导出 Linux 版收集器预期的 `__data_start`、`pthread_cancel` 和 `pthread_setcancelstate`。链接时以数据区地址定义边界，按 GC 提供的选项关闭线程取消依赖，并要求链接无未解析符号。
- 第一次清理在 `GC_destroy_thread_local → return_freelists` 崩溃。临时诊断证实同一线程已经由 GC 包装器登记，Mono 再登记返回 GC_DUPLICATE，退出时两个调用者重复注销，同一地址先后出现 flags 0、1，第二次读到了清理标记 0x1000。按 [GC 注册契约](https://github.com/Unity-Technologies/bdwgc/blob/1113fefc4ba0e895767ac780d84e9e456fd624db/include/gc.h#L1494-L1506)修正[注销归属](../native/mono-gc-ownership.patch)，保留完整清理流程，移除临时插桩后通过上表复测。

## 真机验证 Unity 脚本接口

2026-12-23 19:12–19:13。调试签名包 SHA-256 为 `f0f32cb763a22b47df0457b5fe737d69c7d291806a21a9b36587d876e4b3e371`。同一个 HAP 内依次点击 A、B、A 的「检查 Unity 接口」。使用[上游桥接源码](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/runtime/mono64/il2cpp_mono.c)和[本机测试入口](../launcher/entry/src/main/cpp/unity_bridge.cpp)。每轮调用结束后执行 Mono 清理，最后只剩启动器主进程。

| 来源 | Android 播放器模块数 | 子进程枚举的程序集 | 核心模块 SHA-256 前缀 | 游戏主程序集 SHA-256 前缀 |
| --- | --- | --- | --- | --- |
| A · 6000.0.61f1 | 69 | 134 | 4cfe70da33508fc8 | e9048ef6a633970f |
| B · 6000.0.83f1 | 72 | 289 | bde8ea2ecd2b22e4 | 5c107235aee18067 |

设备缓存的 UnityEngine.CoreModule.dll 与对应 Android 模块完整哈希一致，Assembly-CSharp.dll 与 Windows 原件完整哈希一致。两个版本的 `il2cpp_domain_assembly_open` 均能打开游戏主程序集。通过 `il2cpp_runtime_invoke` 调用 UnityEngine.Vector3.Dot，输入 (1, 2, 3) 和 (4, 5, 6)，三次都返回 32。反向测试中，用 61f1 的模块指定 83f1，准备脚本在复制前拒绝。

这里的 libil2cpp.so 实现了一组让播放器调用 Mono 的接口。未运行 Windows IL2CPP 游戏。宿主尚未装载 libunity.so，初始化记录为 0 个引擎内部调用。实际场景、图形、音频和插件仍需验证。已观察到 /proc/stat 访问警告和缓存调用优化不可用的提示。

## 真机验证 ARM64 播放器加载

2026-12-23。调试签名 HAP SHA-256 为 `6e20f85d3f3e013f5f0eec59b1a8dbf70fca70510bdf59badf9a7f0d40c9047e`。在同一应用按 A、B、A 依次点「加载播放器」。[子进程入口](../native/player/player_session.c)验证两个线程的 Android 线程局部存储彼此独立，再装载对应版本，要求未解析符号为 0。三次 JNI_OnLoad 均返回 0x10006，均找到 initJni 与 nativeRender。

| 设备时间 | 构建 | 子进程 | 缓存 libunity.so SHA-256 前缀 | Android 线程指针读取点数 |
| --- | --- | --- | --- | --- |
| 19:29:31 | A · 6000.0.61f1 | 58043 | d42a6805f3463080 | 4583 |
| 19:29:45 | B · 6000.0.83f1 | 58143 | 4413b91d93296bbf | 4760 |
| 19:29:54 | A · 6000.0.61f1 | 58231 | d42a6805f3463080 | 4583 |

鸿蒙与 Android 使用不同的线程内存布局。[适配层](../native/player/guest_tls.c)为每个线程分配独立的 Android 槽位，只在播放器的进程内代码副本中转换读取指令，保留鸿蒙线程指针及原文件。写入和执行权限分开。现仅验证 4096 字节内存页。补齐错误信息接口 __gnu_strerror_r，在播放器注册前准备事件循环，修复了未链接符号与缺失 Looper。

此处未调用上述两个方法。日志中 GameActivity、AR、相机、免提、音量、无障碍、软键盘等 7 个类仍是占位实现。音频输出和视频解码尚未接入。没有原生首帧、游戏脚本交互或帧率证据。

## 真机验证 Windows 资源转换

2026-12-23。使用[鸿蒙转换子进程](../native/src/prepare.rs)在目标机上复制并转换两款游戏。没有把开发机制作的游戏数据包推入设备。APK、OBB 在应用私有目录内作为数据文件读取。没有安装 Android 应用。保留原始贴图分辨率，未启用贴图转码。声音步骤只调整加载策略。

初次转换的调试包 SHA-256 为 `2e192659df3e66ca19596182a6ca224a17ccbafb4e8a97676917e5d877d3ea29`。使用与各自 Unity 版本匹配的 Android 默认资源，调用进程内 HLSLcc 转换 Direct3D 11 程序。

| 样本 | 有 GLES3 程序的着色器 | 转换后的程序数 | 着色器阶段 | 资源检查 |
| --- | --- | --- | --- | --- |
| A | 167 / 169 | 846 | 1.7 秒 | 1006 个序列化文件，22 个游戏程序集 |
| B | 528 / 560 | 32981 | 306.4 秒 | 6 个序列化文件，3981 个分包头，169 个游戏程序集 |

A 跳过了多重采样和 VR 的两个着色器。B 的水面、粒子等有未覆盖的变体，121 个计算着色器没有转换得到可用内核。B 的 Addressables 目录重写了 3981 个 Windows 路径，更新了 31 个资源包 CRC。以上仅说明文件处理的范围，着色器仍需实际编译绘制。

B 首次打包失败。两个扩展包各有 2 GiB 上限，[上游分配代码](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/setup-rs/crates/androiddata/src/pack.rs#L194-L249)只允许 assets/bin 下的文件回填 APK。[构建适配](../tools/prepare-converter.py)在扩展包不足时也允许 .bundle 使用 APK 的剩余空间，保留路径和单包上限。重试沿用转换日志中的已完成项。B 的分配日志显示 65 项移入主包，340 项进入主扩展包，5141 项进入补丁扩展包。

调试包 SHA-256 为 `ce932a88c3ea6be8d170ec1460e7f356d1b27844ff461e742a8357c215774c73`。以下记录取自 UnityAssets 日志和应用目录下的 ready-1.json，两个构建的 Source 和 Output 中间目录已清理。

| 时间 | 样本和 PID | APK 字节 | 主 OBB 字节 | 补丁 OBB 字节 | 结果 |
| --- | --- | --- | --- | --- | --- |
| 19:49:46 | A · 35306 | 2077359450 | 2127442725 | 973418532 | 4938 MiB |
| 19:50:18 | B · 36956 | 2080375678 | 2130707716 | 1829757725 | 5760 MiB |
| 19:51:02 | A · 43310 | 同上 | 同上 | 同上 | 复用原包 |

两套数据包均通过 ZIP32、存储方式、对齐和数据位置检查。Package/Managed/Assembly-CSharp.dll 的 SHA-256 分别与原件一致。主包内的分包能否被 Unity 正确检索、图形效果是否完整，仍待实测。

## 真机验证 原生窗口和首帧

2026-12-23，调试包 SHA-256 为 `217a24d7f351ccb72b147fdb9473cae63d6bb1121bfb9ed6d03a61c75edd71f4`。按 B、A 顺序点击「原生启动」。[启动器](../launcher/entry/src/main/cpp/game_window.cpp)将 ArkUI XComponent 的 OHNativeWindow 经 IPC 发给[播放器子进程](../native/player/game_host.c)。两者均由 Maleoon 935 的 OpenGL ES 3.2 绘制。核对了现场画面和 EGL 调用日志。没有启动外部游戏客户端。

| 样本 | 子进程 | Mono 程序集 | 引擎内部调用 | 可见画面 | 成功交换缓冲区次数下限 | 按钮退出 |
| --- | --- | --- | --- | --- | --- | --- |
| B | 49386 | 284 | 9657 | 角色加载图标 | 1800 | 20:00:50 |
| A | 50258 | 129 | 9644 | 语言选择 | 600 | 20:01:47 |

首测 A 在 glGetString(GL_RENDERER) 读到空值。确认当前 EGL 上下文有效，同线程查询 GLES 3 库能读到 Maleoon 935，GLES 2 接口报无效，后续还缺 GLES 3 的按索引查询函数。统一将播放器的 libGLESv2 和 libGLESv3 请求交给鸿蒙的 libGLESv3 后，两款都能绘制。初次退出崩溃发生在 pthread_join，鸿蒙适配的 up_quit 已等待 UnityMain 退出，再调用 up_wait 会对同一线程重复等待。修正后两次退出都有 END 记录。沿用上游默认退出策略，未执行 nativeDone，游戏内保存与恢复未验证。

本轮仍有 BCrypt.dll 和 SetThreadErrorMode 异常，FMOD 未打开输出。B 报 Addressables 初始化和 Screen.GetDisplayInfoForPoint 失败，并有缺失的着色器及桌面插件。未连接键鼠，未通过 S1 或 S2。交换缓冲次数没有换算为 FPS。

## 真机验证 Unix 标准库

2026-12-23 20:06–20:07，调试包 SHA-256 为 `6479a3d0384b3e9ea650c613e79133ba1e6fd781428c2b89e041e6723a5fcd05`。两个 Windows 版 mscorlib 的 System.IO 和 Guid 实现会调用 Windows 接口。按[上游的类库判别规则](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/setup-rs/crates/androiddata/src/winbcl.rs)选择同版 Unix 库。仅处理应用副本内名称和程序集版本均匹配的标准库。指定 Mono 动态库的绝对路径，使桥能在相同目录找到 libmono-native.so。

| 样本 | 运行 PID | 实际 mscorlib SHA-256 前缀 | 现场观察 |
| --- | --- | --- | --- |
| A | 53244 | 19c81960f79980f1 | 语言选择页。原先每帧出现的 InControl 类型初始化异常消失。仍有场景管理器缺失提示 |
| B | 54084 | c251339b8347ea51 | 初始化 Addressables 后请求了资源，随后因文件检查失败自行退出 |

两份 mscorlib 与对应发行版的 unityjit-linux 库完整摘要一致，Assembly-CSharp.dll 与 Windows 原件一致。两次游戏日志均为 0 条 BCrypt、SetThreadErrorMode、DllNotFoundException。B 仍有桌面显示器接口异常。其文件访问同时拼接了扩展包路径和 jar URL，报告 1000。另一次读取把 OBB 当作目录，在其下找不到 globalainfo，报告 1001。保留游戏自身的文件及商店检查。

## 真机验证 键鼠与关卡

2026-12-23，MOR-M2，目标为 Windows 版 A，版本 1.5.12620。使用普通键鼠输入，经 ArkUI、[键码转换](../launcher/entry/src/main/ets/pages/GameInput.ets)、异步 IPC 和[子进程事件队列](../native/player/game_ipc.c)送到 Unity。玩家输入不写入日志。游戏运行在 ARM64 Unity 与 Mono JIT 上，仍使用 Maleoon 935 的 OpenGL ES。

1. 首轮鼠标能选择简体中文并点击「是」。方向键未生效，布局中接收键盘事件的 Stack 没有焦点。改用游戏标题获取焦点，在游戏窗口处理按键。退出按钮仅响应点击。
2. 调试包 SHA-256 为 `30e7924a088dde947ddaf6c3e25240583145a05a9be6b6d1be825b7b28942fa7`。重新安装后保留了中文，方向键能在开始和选项间切换。选择应用私有存档第 1 槽，创建前四槽均为空。在边界和亮度设置中接受默认值。
3. 使用游戏内跳过操作通过开场，进入国王山道。通过 hdc uinput 在前台游戏窗口测试，方向键能持续移动，向右同时按 Z 可跳跃，X 能砍草、打破障碍、击中敌人。观察到货币从 0 变 1、生命值变化及死亡后重生。私有 User/files 生成 user1.dat 和版本备份。Esc 打开暂停菜单，选「退出到菜单」并确认后回到标题页。

4. 20:26:11，启动器的退出按钮正常结束 PID 2972，UnityMain 报告 15284 帧。返回游戏库，重新启动同一游戏。PID 21995 识别第 1 槽国王山道，另三槽为空。选择第 1 槽后重新进入起点，跳过了新游戏的校准和序章。user1.dat 与版本副本各 64538 字节，另有两份自动备份。未读取或写入兼容层存档。

原生验证的限制包括 H.264 过场无法解码、FMOD 无输出、场景日志出现 PlayMaker 缺失提示。键鼠通过仅说明当前场景，未覆盖滚轮、输入法和手柄。

## 真机验证 桌面资源目录

2026-12-23 20:29–20:45，针对 Unity 6000.0 的 Windows 成品。按 StreamingAssets/aa/settings.json 选择 Addressables 桌面目录，其他游戏保留播放器的归档方式。两个版本都使用 ARM64 Mono 和 Unity。现有包从已校验的 APK 和 OBB 中导出 StreamingAssets，新包在转换时直接生成。仅在应用副本中保留读文件所需的 EXE、插件和散装数据。转换阶段不执行这些 Windows 文件。

| 测试 | 证据与结果 |
| --- | --- |
| B 路径 | Unity 桥的两个路径接口返回应用私有目录。原始 Windows 资源直接供给 Android 播放器时，出现 8534 条目标平台错误。换成已转换的文件和匹配的目录后不再出现 |
| B 资源清单 | 一项 m_BundleSize 仍是 266243，转换结果为 268513 字节。保留上游生成的 CRC，在[生成清单时](../native/src/catalog.rs)统计转换产物的实际字节数。共更新 2283 个长度。独立读取 83430 条目录记录，核实 3981 个本地 bundle 名称和长度，0 个不符 |
| B 运行 | PID 30050 开始加载 CameraResolution，先前的 ValidateBundleFile Failed、File Check Failed 和 EXE 缺失不再出现。补齐发行版插件后，PID 31287 请求 SteamAPI_RestartAppIfNecessary，因缺少兼容的 steam_api64 接口退出 |
| A 回归 | 全部游戏都采用桌面布局时，A 的 DesktopPlatform 也尝试调用 Windows 插件，随后语言初始化失败。恢复普通资源的归档布局。20:44，PID 33515 重开后可见中文主菜单及原有第 1 槽。此前有一次切换读到 0 × 0 窗口，尚需单独修正 |
| 同包验证 | SHA-256 为 `9492ab3afecb06a98c0e58df9c7692886063381d768612239a49bb0e1ea2cd3c`。A 使用 archives，B 使用 desktop，均为 2090 × 1210。B 的 PID 34130 再次停在同一 Steam 接口，11 帧后退出 |

保留游戏原有的启动、资源检查和商店逻辑。Windows DLL 存在不代表鸿蒙进程能调用。按 [Steamworks 初始化说明](https://partner.steamgames.com/doc/sdk/api?l=schinese)，应让正式客户端建立游戏上下文。B 尚未通过原生游玩。另有 Screen.GetDisplayInfoForPoint、视频解码、声音和着色器未完成。桌面路径适配只验证了此版本的 JSON 目录与旧缓存迁移，其他资源布局、二进制目录以及新导入的直接展开流程需要另测。

## 真机验证 窗口首次布局

2026-12-23 20:48–20:49，签名包 SHA-256 为 `7f0a91e483151eac821c7e0598bdc9b689c19db87591e6bea3dea2b1deae7c74`。此前在 onLoad 交出窗口时，子进程有一次成功查询到 0 × 0。改为等 onSurfaceChanged 报告正数物理尺寸，交给子进程设置窗口缓冲区，再读回核对。未使用固定分辨率或人为延时。

按 B → A → A 复测，子进程 43006、43482、43630 均读到 2090 × 1210。B 在 Steam 初始化时自行退出，A 两次均能重新绘制，分别由启动器正常退出。三个会话都有 END 记录。这一轮只验证首次布局和切换后重建，尚未处理运行中拖动改变窗口大小。

## 真机验证 原生音频

2026-12-23 21:17–21:22，MOR-M2，调试签名包 SHA-256 为 `4928084116957393db6291e9f30a7e93f28aa5220522cebf6b8f198f3d2b77d4`。先前启动器报告 Android API 30，跟踪发现 FMOD 两次加载 libaaudio.so 失败，均未调用 OpenSL ES。两个转换包都没指定更高的 min_sdk。将 [JNI 及原生接口能力](../native/player/guest_api.h)和加载器默认系统属性统一为上游桌面数据使用的 API 22。此值属于播放器兼容接口，鸿蒙 PC 和 SDK 版本没有改变。

复用 PortMaster 的 OpenSL ES 播放队列和增益处理，使用[鸿蒙 OHAudio 回调](../native/player/oh_output.h)输出 PCM。未使用外部命令或录音，未更改系统音量。检测到非静音数据只报告一次，不保存内容。

| 游戏顺序 | 线程或进程 | 设备打开 | 观察 |
| --- | --- | --- | --- |
| A | 61791 | 48000 Hz，双声道，S16LE | 主菜单回调收到非静音 PCM，1558 帧后正常退出 |
| B | 63100 | 同上 | SteamAPI_RestartAppIfNecessary 处退出，共 12 帧。未验证声音内容 |
| A | UnityMain 63553 | 同上 | 回调再次收到非静音 PCM，中文选档页显示第 1 槽国王山道，另外三槽为空 |

本轮仅验证游戏到系统输出回调的链路。扬声器听感、延迟、音画同步、设备切换和其他采样格式尚未评估。依赖 AAudio 或更高 Android API 的游戏仍需额外适配。

## 真机验证 过场图像

2026-12-23，应用私有第 1 槽有此前的国王山道记录，选择空的第 2 槽复测。使用[鸿蒙视频解码](../native/player/media.c)读取播放器提供的 H.264 数据，按系统返回的行宽和对齐高度将 NV12 交给上游视频表面。MP4 解包、视频上传和着色器沿用同一套游戏运行环境。

- 调试包 `2f5b1b9b9f0f4b12d827d2c5667e17ae0dc342d0bc595f4f6511816c5013744b`。读到 1920 × 1080、30 FPS、906 个样本。鸿蒙返回 NV12，行宽 1920，对齐高度 1088。第一帧解码成功，但上传只尝试了 GL_LUMINANCE，EGLImage 创建失败，画面为绿色。
- 调试包 `53104f3f1cb0bfeb1745a9566c534d6dab4c66f702af0200a5c06bb5a2065ddc`。让媒体库也加载 libGLESv3.so，确认通过 GL_R8 创建 EGLImage，实际看到锁链、盔甲等不同画面。前台游戏进程 2777 在过场中由启动器结束。该段标称 30.2 秒，实际超过 2 分钟仍未播完。未提交逐帧诊断开关。

本轮仅验证 H.264 解码及画面，未验证 HEVC 和 VP8。AAC 在上游默认走静音计时，过场流畅度、音轨和自动进入关卡待测。HMDeck 同时在后台运行，未作性能对照。

## 真机验证 播放时钟

2026-12-23，A 的两段开场视频均为 1920 × 1080。下表计时使用鸿蒙单调时钟，从带画面输出的解码器启动到释放。排除此前仅用于探测的解码会话。帧数为交给播放器的计数，不等于实际呈现帧数。

| 视频 | 源时长 | 原始音频回调 | 按混音块请求低延迟回调 |
| --- | --- | --- | --- |
| 30 FPS | 30.20 秒 | 366.63 秒，903 帧 | 30.38 秒，906 帧 |
| 25 FPS | 38.12 秒 | 461.17 秒，950 帧 | 38.31 秒，953 帧 |

- 默认音频回调每次请求 17832 字节，即 4458 个立体声采样帧。系统过去约 60 秒，Unity 实时时钟为 59.982 秒，音频时钟仅为 4.928 秒。视频输出队列常常已满。关闭 HMDeck 后，25 FPS 视频每帧仍相隔约 480 毫秒。
- [OHAudio 输出](../native/player/oh_output.h)改用快速模式并按混音块大小请求回调，实测每次 2048 字节即 512 帧。Unity 实时时钟由 114.935 变为 138.918 秒时，音频时钟由 115.296 变为 139.275 秒，两个增量相差 4 毫秒。第一段连续 521 个视频纹理更新的平均间隔为 33.4 毫秒。第二段自动播完后进入国王山道。
- 复测签名调试包 SHA-256 为 `6c8ae5ba4ab19b0f7c64125c7e88986dcfe134606a21e1108d51673da1359bea`。此包还包含临时的计时诊断和实验性 AAC 解码，均不计入本次时钟修改。两次 AAC 均未交付有效数据。对照数据只说明本机视频时间恢复。

## 真机验证 AAC 解码

2026-12-23 21:55–21:57，签名调试包 SHA-256 为 `d977958b12812f1e08baeb902009506f923aede84809659b829c382dfc7f4671`。移除临时的逐帧和音频时钟诊断。复用视频解码的同步队列，按轨道参数生成 ADTS 帧头，原始 AAC 载荷不变。目前只接收带标准采样率索引和通道配置的 AAC-LC。

| A 的片段 | 探测阶段 AAC 输出块 | 正式播放阶段 AAC 输出块 | 播放阶段视频帧 |
| --- | --- | --- | --- |
| 片段一 | 4 | 0 | 906 |
| 片段二 | 4 | 0 | 953 |

按 LATM 交付 MP4 内裸包时探测为 0。改用 ADTS 后，两个片段的探测均在时间戳 0 开始返回 PCM，48000 Hz 双声道。实际播放阶段仍为 0，前一版逐帧记录在此阶段没有看到游戏继续送 AAC 包。确认了系统解码和视频回归，不能据此断定游戏播放了独立音轨或声音内容正确。主游戏的 FMOD 输出另见[原生音频](03-windows.md#真机验证-原生音频)。

## 真机验证 过场独立音源

2026-12-24，A 的签名诊断包 SHA-256 为 `a8c9cbae6e2377bf1414afe755b62cc13cb0bd28c0df120f3f25d489fa618792`，子进程 1139。让该次会话用应用缓存里的独立空目录，从新游戏连续播放两段开场，不跳过。沿用同一套播放器和游戏程序集。诊断只记录控制调用、单调时钟与计数，没有保存音视频样本。

| 片段 | VideoPlayer.Play 时刻（毫秒） | AudioSource.Play 时刻（毫秒） | 模式 | 探测 / 播放 AAC 块 | 视频帧 | 播放时非静音块累计值 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 566576088 | 566576089 | None | 4 / 0 | 906 | 7724 → 10384 |
| 2 | 566607086 | 566607086 | None | 4 / 0 | 953 | 10630 → 14137 |

两次都先观察到游戏设置 [VideoPlayer.audioOutputMode](https://docs.unity3d.com/6000.0/Documentation/ScriptReference/Video.VideoPlayer-audioOutputMode.html) 为 0。按同版 VideoModule 的枚举，0 对应 None。调用 Play 时重新读取仍为 0。随后 0–1 毫秒内均有独立的 AudioSource 以零延迟开始播放。游戏主动关闭了视频内音轨，保留这个选择，避免重复播放。

非静音块在 OHAudio 回调混音后统计，每个含非静音数据的回调计一次。表中取视频开始与解码结束前最后一次定期记录，末次时刻分别为 566604467 和 566644493 毫秒。两段内计数均持续增加。混音计数无法区分每种声源，尚未确认实际听感、声画同步，也不能证明依靠视频内嵌 AAC 的其他游戏可以持续播放。

第二段结束后自动进入国王山道。保存并返回标题，再从启动器结束会话，UnityMain 共 40061 帧。两份原有存档的 SHA-256 与测试前一致。

已删除临时测试目录，恢复不含诊断代码的签名调试包 `ec5ce5f6f42fd3d56f68aaa3711ad26376e9e74ac647ef58fe4f81960f4a4ac8`，与[渲染线程调度测试包](05-performance.md#渲染线程调度)解包后 403 项逐项 SHA-256 相同。01:51 从启动器打开全屏 50%，进程 21850，存档页显示第 1 槽德特茅斯 35M、7 枚吉欧，第 2 槽国王山道 33M、0 枚吉欧，第 3、4 槽空。返回标题并退出后再次核对两份存档和下载目录中 A 的 20 项、B 的 107 项原件摘要，均未改变。

## 真机验证 背景取样方向

2026-12-23，签名调试包 SHA-256 为 `e74d6d9d850f253a7e6c9bbd73758f331a451e098131c676df165b55a8f2e5e5`。全屏 3120 × 2080，A 渲染 1560 × 1040。调试包还包含窗口刷新率实验，该实验未纳入本次着色器修改。

在国王山道起点，画面上部出现了地面和角色的倒影，跳起时会反向移动。检查转换结果发现，Direct3D 的背景取样沿用了上下颠倒的坐标。[补丁](../native/converter/portmaster-shader.patch)复用上游的坐标计算，仅当所有 `_GrabTexture` 取样都能证明是屏幕位置 `(x, 1-y)` 的普通二维读取时，才在转换阶段翻转纵坐标。带偏移、依赖投影方向或已修正的程序不变。开发机单独运行 shaderx 库测试，33 项通过。

应用从原件重新转换 A，成功转换 167 / 169 个着色器。进入游戏前两份私有存档各 64538 字节。进程 8868 从第 1 槽进入国王山道，在原地站立和向右跳跃时均未见倒影，之后正常保存并退出。只核对了这两个动作及其附近地面，其他场景的特效仍需实测。

B 在 22:59–23:08 从下载目录重新生成资源，转换 528 / 560 个着色器、32981 个程序。打包阶段用时 129 秒。新版直接展开 StreamingAssets，修正 2283 条长度，独立核对 83430 条清单记录中的 3981 个本地包，文件集和长度全部相符。首次启动仍在读取 globalainfo 时失败，需单独处理路径长度。重试逻辑另在开发机上用两种目录名、模拟中断和重复转换检查，原件和私有存档未变。未在真机强制中断。

## 真机验证 桌面路径长度

上文的 B 不再需要扩展包。进程 36407 取得的是 128 个 UTF-16 单元的 APK 路径，桌面目录需要 129 个。原来的实现沿用 Unity 返回的缓冲区，长度不足时保留 APK 路径，导致游戏查找 `Game.apk/globalainfo` 时返回 1001。

在两版 CoreModule 核对了 BindingsAllocator.Malloc 的签名。[路径接口](../native/player/desktop.c)按实际字节数使用 Unity 分配器，由 Unity 正常释放。开发机用模拟分配器交替调用两个接口共 1000 次，逐字核对内容和长度。签名包 `29469a5020c61b196a9d57feb1605d3e39dd57ba98370f17174958d9a09d5be0` 的 B 进程 37766 复用新版包，通过游戏文件检查，在 SteamAPI_RestartAppIfNecessary 缺少 steam_api64，13 帧后结束。随后 A 进程 38072 直接复用缓存进入中文主菜单。

## 真机验证 跨场景存档和失败隔离

2026-12-23，沿用上一节签名调试包，未重新安装。设备 MOR-M2，两次 A 和中间的 B 均从同一启动器选择「全屏启动 · 50%」。两版 Unity 分别复用各自的转换缓存。全程使用游戏正常的键鼠输入及菜单，不编辑存档。

| 阶段 | 子进程 | 观察 |
| --- | --- | --- |
| A | 12569 | 第 1 槽起初为国王山道 16M。移动、跳跃、攻击、受伤重生、聚集回血，穿过尖刺区，击破大门。进入「衰落的小镇 德特茅斯」，完成虫长者对话，坐上长椅，由 3 格生命恢复至 5 格，持有 7 枚吉欧。回主菜单后退出，23:48:28 日志记录 81265 帧 |
| B | 34315 | Unity 6000.0.83f1，1560 × 1040，注册两个桌面路径，窗口请求 120 Hz。存在桌面显示器接口异常，在 SteamAPI_RestartAppIfNecessary 缺少 steam_api64，16 帧后自动退出。23:49:05 返回游戏列表 |
| A | 34658 | Unity 6000.0.61f1，选档页第 1 槽显示德特茅斯 23M、7 枚吉欧。加载后角色确实在长椅，生命 5 格。离开长椅，向右走到井口，下井显示「遗忘十字路」，落地后移动、跳跃和攻击均有效 |

第 1 槽在长椅存档前为 64538 字节，休息后为 65202 字节，保存退出后为 65222 字节。第 2 槽仍显示国王山道 14M，文件大小 64538 字节、修改时间 22:32。核对应用内两份游戏记录与[首次报告](windows-reports.json)一致。另从下载目录重新读取 A、B 的 globalgamemanagers 和首次记录中的 19、106 个脚本 DLL，127 个摘要全部与原值相符。未比较所有资源的完整内容。

这轮通过了 S1 的跨场景、重开及 S2 的失败隔离检查。B 尚未在原生路径进入可操作场景。

## 真机验证 主显示器

2026-12-24，签名包 `80dee66ba337d9244e5b91da6c538a373d871a147faeb5848d2b8619f7e5e1d8`。B 的报错提到 GetDisplayInfoForPoint。实际调用者是 CameraResolution.SanitizeSavedResolution，调用的属性为 Screen.mainWindowDisplayInfo。核对本机两版 Android CoreModule，属性体都直接抛出 NotSupportedException。B 的 Package/Game_Data/Managed 中该模块 SHA-256 和签名包内 6000.0.83f1 的模块相同。

[Mono 编译补丁](../native/mono-display.patch)在宿主已注册显示器接口时，将对应程序集、命名空间、类型和方法签名匹配的 getter 交给[桌面接口](../native/player/desktop.c)。UnityEngine.Device 下的转发方法保持原状。两个版本的 DisplayInfo 都按顺序存放句柄、宽高、刷新率分数、工作区和托管名称引用，ARM64 共 48 字节。升级播放器时需重新核对元数据和字段布局。构建时需重跑 [build-mono.sh](../tools/build-mono.sh)。

- B 进程 51482 在 1560 × 1040 窗口运行，三次查询均由鸿蒙主屏返回 3120 × 2080、120 Hz，工作区原点 (0, 0)，宽高 3120 × 2080。之前的显示器异常消失，初始化继续到 user32.dll 的 GetActiveWindow。另有 steam_api64 缺失。13 帧后退出。
- A 进程 52034 使用同一签名包，显示中文标题和 1.5.12620，00:31:44 退出，共 3349 帧。

只验证了内置主显示器。尚未覆盖跨屏拖动、枚举显示器布局和外接显示器。此变更没有修改游戏目录、游戏程序集或 Unity 播放器二进制。

## 真机验证 游戏窗口查询

2026-12-24，B 的 CameraResolution 初始化需要 GetActiveWindow，游戏程序集还声明了 GetClientRect。[游戏子进程](../native/player/game_host.c)为这两个 Windows 调用提供本进程的 OHNativeWindow 和以渲染像素计的内容区域。每次只有一个游戏窗口，其他句柄不接受。没有提供通用 Windows 窗口管理器，也没有实现 MessageBox。

初版进程 53552 的日志可见 Android 先尝试查找 libuser32.dll.so 和 libuser32.so，随后 Mono 通过已注册的 user32.dll 接口调用 GetActiveWindow。原先的 DllNotFoundException: user32.dll 消失。启动 12 帧共查询 10 次主显示器，改为每个子进程首次读取一次。游戏运行中切换屏幕或刷新率不会更新这份快照。

最终测试包 SHA-256 为 `f492bd84c8838cb63ab3d995493edb41e1ff030f01ece7e57c0e90e9a9db3e2e`，181448986 字节。按 B 窗口、B 全屏、A 全屏的顺序测试，未重新安装。

| 游戏与子进程 | 客户区 | 结果 |
| --- | --- | --- |
| B 54767 | 2090 × 1210 | 查询一次主显示器，3120 × 2080、60 Hz，工作区 3120 × 1955。成功调用 GetActiveWindow。SteamAPI_RestartAppIfNecessary 缺少 steam_api64，13 帧后退出 |
| B 55068 | 1560 × 1040 | 查询一次主显示器，3120 × 2080、120 Hz，工作区 3120 × 2080。成功调用 GetActiveWindow。同一 Steam 接口处退出，12 帧 |
| A 55333 | 1560 × 1040 | Maleoon 935，GLES 3.2。第 1 槽冷启动回到德特茅斯长椅，5 格生命、7 枚吉欧。向右移动、跳跃、挥刀，保存后返回标题，00:37:50 退出，共 9624 帧 |

三次启动都用 GetClientRect 对应的函数读取真实窗口大小。仅 GetActiveWindow 有来自 B 托管调用的独立日志。再次核对 A 的 20 项和 B 的 107 项原始文件摘要均与首次导入一致。签名包完整性检查通过。B 仍有 unity_app_guid 和部分着色器相关日志，未到原生可玩阶段。

## 真机验证 团结引擎鸿蒙播放器

2026-12-24，MOR-M2，OpenHarmony 7.0.0.130，API 26，ARM64。目标是验证只有 Windows 发行目录时，能否把现有播放器换成团结的鸿蒙播放器。**两款 Unity 6 样本都不能直接替换。** 团结 1.11.3 能在这台 PC 上加载并接上 Mono，两款游戏都在读取启动设置时退出。未进入场景，无法比较帧率、画质和输入。

使用[官方模块清单](https://download.tuanjie.cn/download_tuanjie/cb1d03ff0a43/Tuanjie-2022.3.62t20-osx.ini)的 OpenHarmony Build Support，完整包 MD5 与清单相同。播放器为 `2022.3.62t20 (cb1d03ff0a43)` 的 ARM64 Release 版。按[官方嵌入方式](https://docs.unity.cn/cn/tuanjiemanual/Manual/openharmony-used-as-a-library.html)使用随包的 classesLib、TuanjiePlayerView 与默认资源。调试 HAP 由单独工程构建。脚本桥与 Mono 取自常规启动器。[设备记录](results/tuanjie-1.11.3.json)包括包摘要、进程、错误原文、程序集及调用位置统计。

### 播放器实际启动

使用两款游戏各自的 `boot.config`、`globalgamemanagers`、`RuntimeInitializeOnLoads.json` 和 `ScriptingAssemblies.json`。主程序集与游戏类库由设备从原目录复制进隔离缓存，Unity 内置模块换为团结的 `Releasearm64_managed`。没有打包关卡或音视频。加载每个调试包前后均保留普通启动器的数据。

| 样本 | 原始启动文件 | 仅改变副本的平台字段 | 已加载程序集 |
| --- | --- | --- | --- |
| A 空洞骑士 | 11:37:41，进程 45519，拒绝平台 19 | 11:38:29，进程 46698，期望 2022.3.62t20，实际 6000.0.61f1 | 131 |
| B 潜水员戴夫 | 11:38:01，进程 45987，拒绝平台 19 | 11:38:50，进程 47082，期望 2022.3.62t20，实际 6000.0.83f1 | 283 |

两组对照都由团结播放器加载 `libil2cpp.so`，Mono 桥报告登记 11,178 个内部调用。原始文件的目标平台为 Windows x64，编号 19。第二组从团结默认资源读取编号 48，仅改实验副本的平台字段。逐字节核对已签名包，只有偏移 60 处的一个字节变化。播放器随后报 `Invalid serialized file version`。四次均未完成初始化，进程因 SIGABRT 退出。两个文件的容器格式均为 22，均无 TypeTree。实验未修改版本字符串，也未证明具体哪些对象布局不同。

**启动准备。** 单独加载原生库时，先沿用启动器的 `UA_MONO64_RUNTIME=libmonoboehm-2.0.so`。若漏设，桥接库会查找另一库名，探针会提前退出。实际窗口启动还需要团结的资源目录。只有 DLL 时，官方开发版明确报告从 `rawfile/Data/Managed` 提取资源失败。用样本 build-guid 作临时缓存标识，并在 Metadata、Resources 子目录各放一个文本标记保留目录后，播放器开始读取游戏启动文件。此处没有生成 IL2CPP 游戏代码。这是最小启动实验，未走完整的[团结工程导出流程](https://docs.unity.cn/cn/tuanjiemanual/Manual/openharmony-export-process.html)。

### 独立检查脚本接口

原生加载探针用 RTLD_NOW 加载成功。播放器二进制中提取的 234 个候选 `il2cpp_*` 名称均能在桥接库查到，未逐个验证调用约定。另一组测试以独立子进程运行同一个 Mono，固定游戏程序集和基础类库，只切换 Unity 内置模块。四次 `Vector3.Dot` 都返回 32，再用 Mono 实际解析主程序集引用的类型和完整方法签名。

| 样本 | 检查类型 / 方法引用数 | 原配 Unity 6 缺失类型 / 方法 | 团结缺失类型 / 方法 | 指向未解析方法的 IL 调用位置 |
| --- | --- | --- | --- | --- |
| A | 236 / 1326 | 0 / 0 | 1 / 11 | 191 个方法内共 410 处 |
| B | 433 / 2283 | 0 / 0 | 3 / 26 | 292 个方法内共 408 处 |

例如两款游戏都读写 `Rigidbody2D.linearVelocity`，A 有 393 处，B 有 237 处。B 还引用 `Awaitable`。范围仅为主程序集直接引用 UnityEngine 内置模块的 TypeRef 和方法 MemberRef。统计 call、callvirt、newobj 的直接操作数，未展开泛型 MethodSpec、反射、间接调用或其他 DLL。B 的 26 个未解析引用中有 25 个出现在这三种指令的直接操作数里。静态位置数不能推断游玩时调用次数。

**恢复和复核。** 安装日志确认已覆盖装回同签名常规 HAP，重新启动 0.1.0。逐项核对 437 个选定发行文件、780 个 User 目录文件、游戏列表及两个构建各自的就绪标识和主程序集，前后 SHA-256 全部相同。未对整个游戏目录逐字节校验。已移除本轮设备临时缓存和测试标记。

## 真机验证 统一运行计划

2026-12-24 14:34–14:38，MOR-M2，覆盖安装本地调试签名 HAP，SHA-256 为 `498f413759cdcaf6783390b28a78f1c4592ab13b7f116b94a50837956273ca25`。沿用旧游戏库和两个已转换的数据包。首次打开时两款游戏都显示已匹配 ARM64 播放器，资源布局在复查原件后确定。分别点击「准备游戏资源」和「原生启动」，转换进程均报告复用成功。

| 顺序 | 子进程 | 播放器版本与 SHA-256 前缀 | 资源布局 | 结果 |
| --- | --- | --- | --- | --- |
| A | 30530 | 6000.0.61f1 · `d42a6805f3463080` | archives | ARM64 Mono 启动，GLES 3.2 成功提交至少 600 帧，手动退出回到游戏库 |
| B | 31221 | 6000.0.83f1 · `4413b91d93296bbf` | desktop | 资源清单为 loose，已登记桌面 dataPath 和 streamingAssetsPath。缺少 steam_api64，UnityMain 运行 13 帧后结束。卡片提示 Steam 接口缺失，没有自动切换到 HMDeck |
| A | 31546 | 6000.0.61f1 · `d42a6805f3463080` | archives | 重新提交至少 600 帧，手动退出并确认返回游戏库 |

覆盖安装前后，游戏库、两份就绪标识、资源包清单和主程序集 SHA-256 一致。A 第 1 槽存档在首次启动游戏前和最后一次退出后 SHA-256 一致。本轮验证已有缓存复用和进程切换，未清空缓存重做首次转换，未进入存档，未实际启动外部客户端。帧计数仅证明提交画面，不用于比较性能。

## 真机验证 茶杯头

2026-12-24，MOR-M2，OpenHarmony 7.0.0.130，API 26，ARM64。经系统目录选择器导入 `Download/game/Cuphead`。Windows x64 版为 Unity 2017.4.9f1，61 个托管程序集，无构建 GUID。启动器以扫描指纹区分构建。与现有 Steam 安装的 800 个文件逐个核对 SHA-256，内容相同。原始清单以包含相对路径的校验行排序后计算 SHA-256，结果为 `645179cb25a176f8e982e6ee20f0f46904da1da134f60be9f02e080d93c7a85b`。

### 导入与转换

- 旧版 Mono 在 `Cuphead_Data/Mono/EmbedRuntime/mono.dll`。扫描器检查新旧布局和主程序架构，拒绝混在一起的运行库。非空 GUID 仍优先用于展示。
- [Unity 2017.4.16f1 的发行说明](https://unity.com/releases/editor/whats-new/2017.4.16f1)列出 Android ARM64 初步支持。经确认，仅对 2017.4.9f1 启用 [2017.4.40f1](https://unity.com/releases/editor/whats-new/2017.4.40f1) 的同分支转换。本地 Android 支持包 SHA-256 为 `ea232357648b56e0ad139538d878afee93415ddea2af5d3a938fa1fcb90ff63b`，ARM64 libunity.so 为 `79eddea99a16ceeac6d590df318baba769a1d00aaa10f7858d45e82bd28096db`。上游另有 [GOG macOS 版的记录](../upstream/portmaster-unity/docs/mono-arm64.md#a-net-35-game-on-the-4x-class-libraries-cuphead)，使用 Mono 5.0.1。本次沿用启动器的鸿蒙 ARM64 Mono 和 4.x 标准库。播放器报告 IL2CPP，实际托管逻辑通过桥接库交给 Mono JIT。
- 首次打包指出 MonoManager 登记的 GalaxyCSharp.dll 不存在。两份发行目录均如此。仅在发现 CSteamworks、确认 GalaxyCSharp 缺失、且所有托管 DLL 的直接引用表都可读且没有该依赖时，才允许打包工具移除这条失效登记。此检查不覆盖反射加载。未改写游戏程序集。
- 转换 151 个着色器中的 148 个，运行时仍有缺少平台着色器的日志。生成 Game.apk 547,134,879 字节，421 个 StreamingAssets 文件约 4985.5 MiB，按桌面布局单独存放。主程序集原件、打包结果及桌面副本的 SHA-256 均为 `d0eafb33fedb0eedcd5eda6d2423cc7b9fcb2e60c40e92814a0ff785e2d9cbed`。数据包同时记录源版本与播放器版本，复用前分别检查。

### 运行时定位

1. Unity 2017 选择 RGBX8888，窗口格式是 RGBA8888。EGL 报 BAD_MATCH，去掉窗口属性仍失败。未绑定图形上下文时 glGetString 返回 0x1f00，随后 strlen 崩溃。限制旧播放器的窗口配置选择，在未要求 alpha 位数时要求 8 位，成功绑定 Maleoon 935 的 GLES 3.2。
2. 第 4 帧在 mono_gchandle_free_internal 崩溃。当前 Mono 的旧接口会截断 64 位 Boehm 句柄。改用完整的 v2 句柄，在子进程内给旧引擎分配可回收的 32 位编号。Unity 6 继续直接使用指针。开发机 4 线程测试各分配、查找、释放 1024 个句柄，覆盖高位不同、扩容与复用。
3. 签名调试包 `9b7a7470386080c2f6bfffa8543b1a9aa4accac4ebe57ba30f1a4c84787a4d52`，进程 28636，窗口 2090 × 1210。Mono 加载 62 个程序集，登记 6027 个内部调用。普通启动出现胶片背景。在 SteamManager.Awake 调用 SteamAPI_RestartAppIfNecessary 时抛出 DllNotFoundException，无法加载 Windows x64 CSteamworks，UnityMain 在 74 帧后结束。
4. 仅在手动选择原生离线入口时使用[上游 CSteamworks 插件](../upstream/portmaster-unity/runtime/host/plugstubs.c)。确认 SteamAPI_Init 返回失败，游戏自行进入 StartScreen。进程 37677 在旧版对象扫描入口调用空指针。根据 [2017.4 Mono](https://github.com/Unity-Technologies/mono/blob/unity-2017.4-mbe/mono/metadata/unity-liveness.c) 的回调顺序，用当前 Mono 的分步接口完成暂停、扫描、恢复与清理。
5. 进程 39322 已显示标题。选档时 OnlineInterfaceSteam.SaveCloudData 调用 Directory.CreateDirectory，收到空路径。只读检查确认该 Windows 发行版按 Application.platform 选择存档位置，不识别 Android。对 2017 桌面布局向托管层报告源平台 WindowsPlayer，将 Mono 的应用数据目录放到当前构建的 User/files，处理 Windows 路径分隔符。

### 原生离线实测

签名调试包 `c00a2e59141156f4bcdf178ce2757d8d2fdedfc7e6343f211e0e1d1fd7b7a2ff`，进程 41359，窗口 2090 × 1210。15:28–15:33 用系统键盘事件验证。

- 原生离线进入标题，按 Z 打开菜单和选档页。初始三槽均为 NEW。下两次选第 3 槽，确认角色后显示故事书。Esc 跳过，进入开场小屋。Z 推进对话，向左移动出现 TUTORIAL 提示。
- 进入教学关，分别观察到 Z 跳跃离地和 X 发射蓝色子弹。Esc 打开暂停页，选 EXIT TO MAP，回到大地图小屋外。第 3 槽文件更新，前两个槽与初次创建后摘要相同。目录为 `User/files/Cuphead`。本次未连接 Steam 云存档。
- 该进程累计提交至少 30,900 帧。期间有 4 次 OptionsGUI.SetupButtons 的分辨率选项越界，进入可操作场景不代表所有设置正常。Rewired 原生设备通知接口不可用，游戏自行切换到 Unity 输入。没有验证手柄、全部关卡、声音内容或对照性能。

### 覆盖安装和读档复测

最终调试签名 HAP 的 SHA-256 为 `55c07fc65a0ce4bd39afbba3f35d57397155e09f6d28ebc9ca73eb010ff8c00f`。15:34–15:37，仍使用同一份本地转换结果。

- 普通「原生启动」进程 44518 缺少 CSteamworks，75 帧后结束，卡片显示具体原因。没有自动切换到离线或外部客户端。
- 「原生离线启动」进程 44904 明确记录未建立 Steam 会话。前两槽为 NEW，第 3 槽为 CUPHEAD C，0%，Inkwell Isle One。读档后出现在大地图小屋外。与覆盖安装前相比，第 3 槽摘要相同。
- 真机确认旧播放器提供空的 Screen.resolutions。仅在旧版 Windows 桌面模式且列表为空时，按当前渲染窗口创建一个分辨率项。进入 OPTIONS → VISUAL 显示 2090 × 1210，返回地图。累计提交至少 18,600 帧，此轮没有再出现 OptionsGUI 越界。画面菜单中的 FULLSCREEN 是播放器内部状态，鸿蒙宿主仍为窗口模式。
- 最后再次核对下载目录下全部 800 个文件，摘要清单与导入前逐字节一致。复测前后 games.json 与三份 ready-2.json 的 SHA-256 保持一致。已清理设备临时校验和诊断文件。游戏内的本地测试存档和启动器的派生数据保留。
- 开发机 Node 运行计划与 Steam 清单共 15 项通过，句柄测试通过地址及未定义行为检查。Rust 扫描测试在鸿蒙目标编译通过。真机禁止直接运行未签名测试程序，因此另在开发机临时依赖副本中排除无关的 Linux CPU 亲和性调用后执行扫描测试并通过。正式 HAP 使用原工程的鸿蒙构建。此轮没有在新包上重跑另外两款游戏。

## 真机验证 戴夫原生离线

2026-12-24 15:53–16:06，MOR-M2，Unity 6000.0.83f1，ARM64 Mono，2090 × 1210。复用「下载/game/Dave the Diver」的私有转换包。**没有 Steam 会话时，这一版能播片头，进不了主菜单。** 本轮未启动外部客户端或兼容层，未测试 Steam 客户端自身的离线模式。

1. 普通启动曾在第 13 帧因找不到 steam_api64 退出。临时诊断入口使用上游 steamstub，仅报告客户端不可用。进程 19690 已能加载对应接口，日志显示 SteamAPI_Init() 失败，随后 AndroidVideoMedia 无法定位压缩包内的片头。空格和 Esc 均未进入菜单。手动结束时累计 19,346 帧。
2. [资源转换器](../native/src/catalog.rs)在应用私有目录内把含 WebM 或 MP4 文件头的压缩视频包改成直接可读的布局，保留各节点的内容和顺序，写回目录长度。此次 3,981 个包中更新了 3 个。进程 53179 成功读取片头的 91 个视频样本，接着报告找不到 VP8 解码器。
3. [媒体适配](../native/player/media.c)把播放器请求的 video/x-vnd.on2.vp8 映射到鸿蒙的 VP8 类型。进程 54825 开始用系统解码器输出 1920 × 1080 的画面。Vorbis 音轨仍没有解码器。
4. 最后一次使用带有临时协程日志的签名调试包，SHA-256 为 `9d1b78a366c457bbdc4051d5b14959a9932df8ca14ee295b59c00761d9425538`。进程 57514 在 16:05:28 显示火箭片头。片尾进入 AgeGradeEvent，此后对同一 WaitUntil 对象的调用累计至少 3,300 次。窗口保持黑屏，手动退出时共 3,779 帧。
5. 只读检查同一发行版的 Assembly-CSharp.dll，SHA-256 为 `5c107235aee18067d0f2285f7a41d04e613aea5d75db8b87a553b5e4dff275a9`。LogoManager 在视频结束后启动 AgeGradeEvent，其第一个等待条件直接返回 SteamManager.Initialized，后面才会调用 StartGame。真机已进入该等待，未见继续加载。没有修改游戏判断或提供登录、拥有状态。

下载目录 5,910 个文件按相对路径计算 SHA-256，排序后清单摘要在测试前后均为 `c61e7ec9de08cca0c354c0f19fea3debb719a6a70287da58d573d9ecacf2bcc5`。游戏库与三份资源就绪记录摘要保持一致。应用私有目录新增 Unity 运行记录，没有进入存档界面。

移除本次离线试验入口和协程日志，保留视频布局与 VP8 修复。最终签名调试包 SHA-256 为 `0a0e38228d3d9a215368496c85bcb8a8da83db67b1673ff5f339bc0f84fe0127`。覆盖安装后核对了戴夫和茶杯头的启动选项，未重跑其他游戏。Node 测试 15 项通过。使用合成资源验证了视频包重排前后 CRC 相同、重复执行不再改写、非视频包保持原样。开发机上游依赖引用了 Linux CPU 亲和性接口，单独运行资源测试通过，另用排除这组接口的临时依赖副本运行资源与扫描测试，两项均通过。鸿蒙签名包使用正式工程构建。

## 真机验证 戴夫原生 Steam 只读

2026-12-24，MOR-M2，OpenHarmony 7.0.0.130，Unity 6000.0.83f1，ARM64 Mono，2090 × 1210。使用「下载/game/Dave the Diver」与 HMDeck 1.5.206 中匹配的 Steam 安装。本节记录当时的独立实验包。[主线已集成只读会话](../native/steam/README.md)，另见[主线真机复测](#主线原生-steam-只读与跨游戏切换)。

**已进中文菜单，从「继续」进入船上，空格能推进对话。不能保存新进度。** 本次游戏进程是启动器的 Native_libplayer1。HMDeck 为真实 Steam 客户端准备兼容环境时运行了辅助程序，游戏本身由 ARM64 播放器运行。

1. 初次覆盖后系统注册子进程退出通知返回 16000050。重启测试进程后返回 0。跨应用套接字连接与跨应用文件属性查询均出现 EACCES，系统允许映射通过 Want 传递的匿名共享内存。最终通过应用身份、一次性请求编号、游戏摘要和会话 AppID 核对归属。
2. 16:53，原生进程 31421 首次取得真实用户及订阅，随后缺少 SteamInternal_FindOrCreateUserInterface。接入通用接口查询后，进程 33539 取得地区，卡在 SteamRemoteStorage.FileRead。增加只读文件接口后，进程 45301 进入中文主菜单，加载船上场景时因缺少 FileDelete 中断。只读入口实现了拒绝写入和删除的返回值，未转发修改请求。
3. 最终复测 17:02:19 请求，17:02:22 HMDeck 交接，进程 54889 核实 AppID 1868140、subscribed=1、online=1。取得 26 种不同的 Steam 接口，游戏读到已有数据。17:02:56 菜单可见，17:03:24 进入船上，17:03:35 空格推进中文对话。17:04:08 手动退出，记录 4,926 帧，子进程结束，HMDeck 收到会话关闭。帧数用于确认会话，不作为性能测试。
4. 存储写入和删除已明确拒绝。加密应用票据、成就写入、部分回调与 Windows DualSense 插件未接通。日志存在云和水面着色器的 GLSL 资源超限。未验证水下操作、长期游玩或存档写回。没有把离线模式判为可用。
5. 下载目录 5,910 个文件的排序清单摘要与上节相同，游戏库 games.json 摘要也与实验前一致。HMDeck 原包 2,213 项运行组件逐项匹配，另加 libunity_session.so。启动器 15 项、HMDeck 启动范围 15 项本地检查通过。恢复默认源码后重编，libplayer.so 与实验前哈希一致。

| 本地签名包 | SHA-256 |
| --- | --- |
| 只读实验启动器 | `0762a937ac47f1d8d7fbe12b5c882a311df84b2828185c51664ceea4da3f654c` |
| HMDeck 实验包 | `0549c39d36ddcdcc98919344bdfd6920b69e6845d05fefe9378b40b81e1d7de8` |
| HMDeck 恢复包 | `01383a7eda8002b530b938bd665aba12239afe1915170bf1a838ac22bd9df22d` |

## 真机验证 四个 Unity 分支的原生离线启动

2026-12-24，MOR-M2，OpenHarmony 7.0.0.130，Maleoon 935，窗口初始渲染尺寸 2090 × 1210。四个 Windows Mono 版本都选「原生离线启动」，由同一启动器内的匹配版本 ARM64 播放器、鸿蒙 Mono JIT 和 GLES3 运行。设备后台有 Steam 客户端。四个游戏子进程均报告 `Steamworks: offline requested, no Steam session`，没有请求 HMDeck 会话。离线只表示游戏看不到 Steam 服务，个别游戏仍会尝试连接自己的联网服务。未修改 HMDeck，未做外部对照。

| 游戏 | Steam 安装目录 | 桌面架构 | 播放器 | 托管程序集 | 资源方式 | 构建目录前缀 |
| --- | --- | --- | --- | ---: | --- | --- |
| Stacklands | Stacklands | x64 | 2022.3.4f1 | 129 | 归档 | `6d43f52a` |
| Spiritfarer | Kami | x64 | 6000.0.85f2 | 147 | 桌面 | `fec9c726` |
| DREDGE | DREDGE | x86 | 2021.3.5f1 | 178 | 桌面 | `9d84eb82` |
| Slime Rancher | Slime Rancher | x64 | 2019.4.29f1 | 94 | 归档 | `87b46ff1` |

### 分步定位和复测

- 2019.4.29f1 自带的跨平台类库需要旧 Mono 内部调用。切换到与嵌入运行时配套的 4.x 类库后，替换了 18 个同名同版本系统程序集。播放器又在读取 `AttributeUsageAttribute` 的三个旧字段偏移时崩溃。仅在原字段缺失且类型匹配时查找新版字段。随后 Discord RPC 缺失打断场景初始化，复用上游未连接逻辑后可正常建档。
- 2019.4 播放器请求 800 × 600，原窗口没有同步，画面缩在左下角。同步缓冲区和鼠标比例后，进程 25849 创建启动器本地 Game1，W 向前移动完成第一项教学，保存退出。后续测试包的进程 35894 从实际按钮位置点击 Continue，读回第一天牧场和跳跃教学。该分辨率铺满窗口后宽高比例有变化。
- 2021.3 与 2022.3 的样本虽然着色器序列化号同为 202012090，参数位置却不同。改为识别实际布局后，2021.3.5f1 在 16 个文件里转换 260/263 个着色器，生成 5751 个 GLES 程序。两个资源包的旧 CRC 曾阻塞语言资源加载，按最终内容回填后通过校验。WebM 音轨缺少 Vorbis 解码器时在第 862 帧崩溃。接入鸿蒙解码器后，片头交付 1149 个音频输出和 181 个视频输出。
- DREDGE 的灯光数组按桌面 256 盏声明，片元阶段申请超过 4000 个 uniform 分量，GPU 上限为 1024。查明渲染库在 GLES 上只会访问 16 或 32 盏，复用已有移动端数组转换后，亮粉色的岛屿和水面恢复。补齐桌面压缩纹理后，进程 36988 进菜单、开场和码头并推进到镇长对话，未再出现 GLSL 链接超限。没有验证出海、钓鱼或 DLC。
- 6000.0.85f2 初次进入序章能看到船、角色和猫，但语言切换因找不到 Win32 窗口函数抛错。原生子进程只有渲染表面，查找窗口返回空句柄，改标题返回失败。复测进入简体中文菜单与选档页。仍有个别字形缺失、部分着色器使用了不可用的 `gl_Layer` 以及缺少可选 Burst 库等告警。
- 2022.3.4f1 初次进菜单时画面倒置，按钮背景黑，中文消失。驱动不支持部分 sRGB DXT 格式，纹理展开后按钮恢复。全屏复制阶段重复翻转了纵坐标，按顶点与采样方式修正后背景恢复。字形图集已有内容，文字也提交了绘制，但窗口交换后深度未定义，游戏只清了模板。交换后重置窗口深度，保留离屏深度，中文菜单及卡牌文字恢复。可选的 `cimgui` 接口仍缺失，未验证模组。

### 同包切换

保留此前安装的三个播放器、Steam 只读实验入口及其 IPC。当时的调试包单独应用了只读补丁。复测用的本地签名调试包 SHA-256 为 `b1c86d5e8e03e36bf7f1d19097bc535bd4ee470843be1c1096ac310139e0e14d`。本轮未复测《潜水员戴夫》的真实会话。

1. 进程 6187 复用 Stacklands 转换包。点击「开始新回合」，按默认设置开局，点卡包抽出村民，剩余数量从 5 变成 4。按 Esc 后选择「返回至菜单」，出现「继续回合」。
2. 进程 11190 进入 Spiritfarer 中文主菜单，按回车进入选档页，选空的第三格和单人玩家。约 50 秒后出现 `FINISHED LOADING LEVEL`，船上能看到角色、猫和摆渡人。按回车将对话从第一句推进到第二句。未验证保存和恢复。
3. 进程 21029 进入 DREDGE。按 F 到灯塔主菜单，鼠标点 Continue，播放开场，进入第一天 06:00 的港口。两次点击右下角的 Continue，依次出现镇长和他对玩家的欢迎词。没有验证序章之后的存档。
4. 重建 Slime Rancher 的转换包后，游戏进程 31671 将窗口缓冲区切到 800 × 600，返回码 0。鼠标点 Load，在列表里选择 Game1，点 Play 读回第一天牧场，余额 250。按空格完成跳跃教学，进入吸取教学。按 Esc 选 Save & Quit 回到菜单。
5. 进程 32628 再次复用 Stacklands 转换包。点击「继续回合」回到第一个月，村民卡及剩余 4 张的卡包与离开时一致。保存回到主菜单，再从窗口退出。启动器显示 7 款游戏。

四个构建最后一次运行都记录了音频非静音数据及 `END 已结束 Unity 会话`，未测帧率、全部场景或长时间运行。游戏进度位于启动器的 `files/builds/<构建 ID>/User`。原件复核从 Steam 的 `steamapps/common` 开始，对每个安装目录逐文件算 SHA-256，将含相对路径的结果排序后再算 SHA-256。四个目录均与测试前一致。补录三款游戏后的 `games.json` 与切换完成后的文件逐字节一致。

| Steam 目录 | 文件清单 SHA-256 |
| --- | --- |
| Stacklands | `c4f9c7dcf21315747153ecda4a9529cc1266b74e2cf8c1265f1c26abfca41367` |
| Slime Rancher | `115ad5c74d8223be72cd4ddd230c38e5e737edbd691c2f6962bb26f8f3f38d5b` |
| DREDGE | `4ce5f6d71861234eb80387f86fbc432f38a685df4fde8e8dcd987a9fd51f8364` |
| Kami | `ccd411a7cffa542ab7899da937711318db106da2cc1488ab1fa50f40b642eba3` |

开发机执行 `node --test tools/test-*.mjs` 通过 16 项。macOS 上使用适配主机依赖的临时构建副本，资源目录、纹理和发行目录扫描测试通过 4 项。单独测试应用补丁后的 shaderx 通过 46 项。设备使用鸿蒙目标正常构建的 ARM64 库。游戏文件、引擎、安装包、截图、存档和设备日志均未加入 Git。

## 真机验证 奥日与精灵意志

**引擎加载通过，游戏未运行。** 2026-12-24 在 MOR-M2、OpenHarmony 7.0.0.130、aarch64、4096 字节内存页上测试。Steam 库仅查到 Ori and the Will of the Wisps，已有 11.32 GiB 安装，云存档关闭。Steam 校验界面显示 4,732 项全部通过，日志为 `Fully Installed` 和 `No Error`，无需补下载。测试范围为 AppID 1057090、默认构建 5845748、Depot 1057091、清单 1069298212161557632。[分支记录](https://steamdb.info/app/1057090/depots/)还列出 patch2，未切换或验证该分支。

1. 系统目录选择器只读导入，构建 ID 前缀为 `e0f49bea`。Unity 2018.4.24f1，IL2CPP 元数据版本 24，29 个原生插件。主程序、UnityPlayer.dll、GameAssembly.dll 均为 Windows x64 PE，35 个 EXE 和 DLL 的 CLR 目录地址均为 0，未找到 Managed 目录或 ARM64 游戏库。[IL2CPP 的编译步骤](https://docs.unity3d.com/2018.4/Documentation/Manual/IL2CPP-HowItWorks.html)会将脚本编译到目标平台的机器码。当前文件缺少能交给 Mono 的游戏方法体。
2. 使用[同版本 ARM64 播放器](../launcher/README.md#检查-unity-接口)，`libunity.so` SHA-256 为 `88db141b63f270683086348a9df25c3795623c06527699ca7b90e2965969abdc`。设备拒绝直接运行临时目录的命令行探针，改用签名启动器的原生子进程。进程 64421 的双线程 TLS 检查、引擎链接和初始化成功，`JNI_OnLoad = 0x10006`，已注册 initJni 和 nativeRender。
3. 同一进程在私有缓存中复核游戏库副本的 PE 头偏移 264、机器类型 0x8664。播放器的 `so_load` 返回 `not an ELF file`，系统 `dlopen` 也未返回句柄。前者直接指出文件格式不符，即使只更换文件容器，x64 指令仍不能由 ARM64 直接执行。测试副本已删除。未进入游戏菜单或 Steam 初始化，未修改 HMDeck，未启动兼容环境。
4. 移除临时探针后重新签名安装，进程 518 再次通过引擎检查。界面明确显示「仅检查引擎，未启动游戏」。最终包仅在独立检查中加载签名包内的引擎。上一版的 7 套播放器及 9 个原生库逐文件一致，保留戴夫只读实验入口。最终调试包 SHA-256 为 `7035e39f8121e63b2cbc3b9ee13e1b1815536af9c18848577f6ce587908a0bb7`。
5. 对安装目录内 4,365 个普通文件逐个计算 SHA-256，排序后的相对路径清单与 Steam 校验前逐字节一致。此计数仅覆盖普通文件，和 Steam 界面统计口径分开记录。游戏库新增 1 项，原有 7 项不变，覆盖安装后 8 项游戏库文件保持不变。开发机启动器测试 17 项、Rust 主机副本测试 5 项通过。

若能取得合法的同版 ARM64 游戏逻辑库，需要继续验证系统接口、Unity 绑定和音频插件。若取得包含游戏方法体的 Mono 发行版，可以另行验证 2018.4 的脚本和资源转换。当前两种输入都未找到。

## 开发机验证 奥日静态重编译

2026-12-25。**现有 Steam 构建 5845748 可以作为静态重编译的输入。** 这一步在开发机上把 x64 指令翻译成 C，再用鸿蒙工具链编成 ARM64。目标是游玩时直接执行 ARM64 指令，仍要实现游戏依赖的 Windows 接口。本轮未启动游戏、切换 Steam 分支或安装测试包。后续[端侧实验](#真机验证-奥日端侧重编译)单独记录。

### 发行文件和上游进度

在 MOR-M2、OpenHarmony 7.0.0.130 上通过 HDC 只读核对。两个项目都能以当前默认版为输入。未核实 `patch2` 的脚本后端。

| 实验 | 本机输入核对 | 作者报告的结果 |
| --- | --- | --- |
| [WotW-Recomp](https://github.com/MathiasKowoll/WotW-Recomp/tree/05e36baabc16c655be19999a7aee107527f1b9ab) | [构建脚本](https://github.com/MathiasKowoll/WotW-Recomp/blob/05e36baabc16c655be19999a7aee107527f1b9ab/scripts/build.sh)校验的 `UnityPlayer.dll` 和 `GameAssembly.dll` 两份 SHA-256 都一致。主程序和 13 个插件齐全，脚本只检查这些文件是否存在 | Apple Silicon 上把 Windows Unity、游戏逻辑和 Wwise 等一起重编译，序章和前几个区域可操作、有声。[开发记录](https://github.com/MathiasKowoll/WotW-Recomp/blob/05e36baabc16c655be19999a7aee107527f1b9ab/NOTES.md)还指出垃圾回收依赖线程上下文，缺少图形子系统时启动会中断 |
| [ori-android-poco](https://github.com/relampin/ori-android-poco/tree/1465c08ba6cb7594507b2fb5a9ec6e71da1b84e2) | [主程序和两个 DLL](https://github.com/relampin/ori-android-poco/blob/1465c08ba6cb7594507b2fb5a9ec6e71da1b84e2/tools/build.py)、[元数据和 globalgamemanagers](https://github.com/relampin/ori-android-poco/blob/1465c08ba6cb7594507b2fb5a9ec6e71da1b84e2/tools/boot.py) 共 5 份 SHA-256 全部一致 | Poco X6 Pro 上用 ARM64 代码、Win64 兼容层和 D3D11 → Vulkan，场景 299 能移动和跳跃。关闭 Wwise，0.20.26 与 0.20.29 静止约 60 秒分别为 8.13 和 7.60 FPS，温度不同。不能据此预测鸿蒙性能 |

两项都保留 Windows 版 Unity 与游戏逻辑的配对关系，都在开发机完成构建。它们能说明这份 PC 成品有可行的移植方向，仍未证明玩家只装一个鸿蒙启动器就能导入运行。

### 鸿蒙编译和离线比对

取 [Recomp-Framework 的 wotw-port 版本](https://github.com/MathiasKowoll/Recomp-Framework/tree/8b677007b1b1f351e726f93c30b4506c3eff7a66)，用 `tools/recomp64.py` 的 `--only` 参数选函数，依赖 Capstone 5.0.6、LIEF 0.16.6。DevEco Native SDK 26.0.0.105、Clang 15.0.4，目标 `aarch64-linux-ohos`，使用 `-O2 -fPIC`。开发机用 Unicorn 2.1.4 分别执行原始 x64 指令和编译所得 ELF 中的 ARM64 指令。临时副本、从游戏生成的 C 和二进制已清理。

| 检查 | 结果 | 验证边界 |
| --- | --- | --- |
| 三个程序文件各选一个不调用其他函数的样本 | 按 Android 实验的[样本位置](https://github.com/relampin/ori-android-poco/blob/1465c08ba6cb7594507b2fb5a9ec6e71da1b84e2/tools/build.py)和[输入集合](https://github.com/relampin/ori-android-poco/blob/1465c08ba6cb7594507b2fb5a9ec6e71da1b84e2/tools/check.py)，各 100 组。两侧均正常返回，返回值、栈指针、栈和上下文取样一致，300/300 通过 | 仅链接所选函数，不依赖 Win32。工具识别的 331、60,964、158,504 个候选函数数目不代表已完成翻译 |
| 现有 2018.4.24f1 ARM64 `libunity.so` 与 `GameAssembly.dll` | 在播放器 `.rodata` 中提取 194 个以零结尾的不同 `il2cpp_*` 名称。游戏库共导出 210 个该前缀的名称，覆盖 194/194，去重后对应 174 个地址 | 这是静态字符串匹配。未测实际查找顺序、参数布局或回调 |
| 重编译这 174 个入口 | 生成 ARM64 可重定位目标文件。`llvm-nm -u` 仍列出 129 个未定义符号，其中 107 个指向本次未编译的函数，12 个是 Windows 导入，10 个来自运行时和标准库 | 这是所选入口的直接依赖。整个 `GameAssembly.dll` 从 8 个 DLL 静态导入 204 项，含线程、内存、动态加载。间接调用、异常和缺失函数处理仍需验证 |
| 为 5 个单参数只读接口编写临时 ARM64 调用封装 | `il2cpp_array_length`、`il2cpp_class_get_flags`、`il2cpp_class_get_name`、`il2cpp_object_get_class`、`il2cpp_class_is_generic` 各测 100 组，500/500 返回值和栈恢复符合预期 | 仅链接这 5 个入口。输入为 4 KiB 全零、全 1 和 98 份伪随机数据，每个接口都用 Python 3.9 的 `Random(5845748)`。只比返回数值或指针值，未创建 Unity 对象 |

### 两条路线

1. **整套重编译。** 沿用上游实验的 Windows Unity 和游戏逻辑配对。要适配地址布局、操作系统接口、异常处理和图形。后续需核对 DXVK 所需特性、压缩纹理和角色蒙皮，再接[鸿蒙 Vulkan 窗口](https://developer.huawei.com/consumer/en/doc/harmonyos-references/vulkan-guidelines/)。本轮没有走这条路线。
2. **只重编译游戏逻辑。** 复用启动器的 ARM64 Unity，减少重新适配图形和窗口的工作。现有 [libil2cpp.so](../native/player/player.cmake) 负责对接 Mono，无法直接承载 Windows IL2CPP 程序。上游翻译函数接收模拟寄存器状态 `CPU *`，Unity 按 ARM64 函数签名传参，需要处理两个方向的调用和垃圾回收。

## 真机验证 奥日端侧重编译

**第二条路线已验证部分代码可以在鸿蒙 PC 上生成、加载和再次执行。整个 `GameAssembly.dll` 尚未编译完成，未进入游戏。** 2026-12-25，MOR-M2、OpenHarmony 7.0.0.130、ARM64、4 KiB 页。沿用上面的 5845748 和 2018.4.24f1 播放器。使用同签名 0.1.0 调试包的「加载播放器」子进程。未启动外部兼容环境或 Steam。详见[关键日志、签名与校验值](results/ori-arm64-20261225.txt)和[复测工具](../tools/il2cpp-probe/)。

### 真机做了什么

测试包仅加入翻译器和诊断程序。游戏输入是玩家现有的 `GameAssembly.dll`、`global-metadata.dat`，两者均在设备上复制到本应用私有目录并校验 SHA-256。游戏代码和预先生成的库都没有打包。设备用 [Capstone](https://github.com/capstone-engine/capstone/releases/tag/5.0.6) 读取 x64 指令，仅将可完整识别的单参数只读函数转换成 C，再用 [TinyCC](https://bellard.org/tcc/tcc-doc.html) 生成 ARM64 机器码。只处理这对样本，不承诺兼容其他版本。

| 检查 | 实际观察 | 边界 |
| --- | --- | --- |
| 原生执行 | 两次 `JNI_OnLoad = 0x10006`。进程 48080 用自身进程号生成一段 C，调用自写的 ARM64 回调后返回预期的 48,122 | 只验证自写回调，未测真实 Unity 回调 |
| 筛选 | 210 个 `il2cpp_*` 导出中 50 个符合条件。从元数据和方法指针表定位主程序集 `__mainWisp.dll` 的 8,973 个有索引、非静态、无显式参数的 `get_*` 方法，转换 2,505 个，原始入口去重后 535 个 | 支持读字段、取地址及简单位运算。未翻译调用其他函数、访问全局状态或写入对象的逻辑。方法数不能折算为游戏完成度 |
| 首次编译 | 48080 在内存中编译并调用。再生成 394,067 字节的 ARM64 ELF 动态库，通过现有播放器的 `so_load`、`so_dlopen`、`so_dlsym` 逐一解析和执行 | 此时播放器和库位于同一进程，由诊断程序发起调用 |
| 新进程重载 | 49087 重新读取 PC 文件并生成 C，核对源码和 ELF 摘要后直接复用同一份库，未再调用编译器。随后删除输入副本、生成库和校验记录，目录删除成功 | 只验证第二个进程重载，未测设备重启、升级或跨游戏切换。两次 115 / 112 ms 仅覆盖探针内部，不能推算完整游戏启动时间 |
| 系统加载器 | 系统 `dlopen` 两次都没有返回句柄。此前同路径的 50 接口预检中，系统日志显示 `moduleNs_default`、`default`、`ndk` 均未通过命名空间可访问性检查 | 仅证实该调试包中启动器已有的 ELF 加载器可用。未验证发布包或其他系统版本 |

每个方法使用 100 份 4 KiB 合成数据，包括全零、全 1 和 98 份固定种子的伪随机数据。按返回宽度取值，返回对象内地址的转换为相对偏移。开发机用 LIEF 和元数据重新定位原始入口，用 Unicorn 执行 x64 机器码。**每轮 255,500 个返回值按顺序计算的 SHA-256 在 x64、真机内存、真机动态库和新进程中全部相同。** 未使用真实场景对象，未验证游戏层面的调用约定或画面。

### 为什么还不能进游戏

真机检查生成库，找不到 `il2cpp_init`、`il2cpp_add_internal_call`、`il2cpp_resolve_icall`、`il2cpp_runtime_invoke` 四个入口。原 DLL 有这些导出，它们超出本次翻译器的能力。测试在进入 Unity 游戏主循环前结束，没有请求加载首场景。当前[正式的游戏启动流程](../native/player/game_host.c)还会初始化 Mono，不能用它代替 IL2CPP 初始化。

开发机另做两次独立的 x64 入口测试。按 PE 首选地址映射原始文件，分别从 DLL 入口和 `il2cpp_init` 开始，在第一次读取 Windows 导入表时停下。前者读到 `GetSystemTimeAsFileTime`，后者读到 `EnterCriticalSection`。未提供 Windows 桩函数，两个入口也未串行初始化。这个结果用于定位依赖，不能视为真机启动时的实际调用顺序。

下一步先验证一个完整的初始化过程。运行库应能正确初始化线程、锁、线程局部数据和元数据，`il2cpp_init` 返回有效的域，随后通过一次垃圾回收，再验证 Unity 注册的回调能从游戏侧调用并返回。通过这些检查才进入首帧、输入和存档测试。D08 仍待确认。

### 恢复和复核

真机已覆盖恢复实验前备份的签名包，复测「加载播放器」通过，实验目录已清除。实验前、恢复前和恢复后，8 项游戏库文件、上述两份原件的 SHA-256 都一致，7 个 User 目录的路径和 inode 清单一致。调试 shell 无权逐份读取存档内容。开发机已移除游戏临时副本和生成的 C，恢复常规构建。重建包的 1,308 个原生库及播放器资源条目大小和 CRC 与备份一致，ArkTS 字节码逐字节一致。启动器 29 项测试通过。

## 真机验证 奥日上游重编译与运行时

**原始 IL2CPP 运行时已经能在鸿蒙 PC 上初始化，并调用《奥日》的游戏方法。没有进入游戏。** 2026-12-25，MOR-M2、OpenHarmony 7.0.0.130、ARM64，使用 Steam 5845748 和启动器 0.1.0 的临时签名包。[复测工具](../tools/ori-reuse/) · [诊断记录、签名和文件摘要](results/ori-reuse-20261225.txt)

### 本轮复用了什么

| 来源 | 实际用途 |
| --- | --- |
| [ori-android-poco](https://github.com/relampin/ori-android-poco/tree/1465c08ba6cb7594507b2fb5a9ec6e71da1b84e2) | 直接运行 `tools/assembly.py`、`assembly_objects.py` 和 `bulk_assembly.py`，复用 `android/boot.c`、`workers.h`、`files.h` 等的 DLL 装载、导入分派、临界区、协作线程、TLS 和元数据访问 |
| [WotW-Recomp](https://github.com/MathiasKowoll/WotW-Recomp/tree/05e36baabc16c655be19999a7aee107527f1b9ab) | 核对 `Makefile` 中 GameAssembly 的重定位基址 0x162000000 和构建脚本中的文件摘要。没有编译其 macOS 应用、Windows Unity 或 DXVK |
| 两者共用的 [Recomp-Framework](https://github.com/MathiasKowoll/Recomp-Framework/tree/8b677007b1b1f351e726f93c30b4506c3eff7a66) | 由 Poco 调用 `recomp64.py` 和 `pe.py`，复用 Win64 寄存器状态与函数表。开发机使用鸿蒙 Clang 交叉编译 |
| 本项目 | 把游戏逻辑从 Windows Unity 启动流程中拆出，接入鸿蒙时钟、内存、随机数和本地文件校验。独立测试入口按 Win64 调用约定传参，系统 `dlopen` 加载调试包内的 ARM64 动态库。2018.4.24f1 的 Android `libunity.so` 在同一子进程完成 JNI 注册，测试调用由诊断代码发起 |

### 从第一次中断到两轮通过

1. **初次测试。** 使用上游验证过的 2,190 个入口。原 DLL 的 700,691 处地址已重定位，`DllMain` 与 `il2cpp_init` 返回，读到 94 个程序集。GC 后能取回对象，接下来 `il2cpp_runtime_invoke` 在 0x16226d7f0 需要调用 0x162093440，首批表中缺少该目标。核对完整表确认该地址存在。
2. **完整函数表。** 增加 156,314 个入口，合计 158,504 个。首批使用 `-O2`，追加部分用上游默认的 `-O0`，生成的库打包后为 1,659,097,816 字节。开发机检查过 21 个已分配且有文件内容的 ELF 节，打包前后地址、大小和摘要相同。完整表调试包仅含 2018.4 播放器和本地生成的测试库，未内置两份原始输入。
3. **重复运行。** 进程 21735 和 27700 分别从设备上的两份 PC 原件复制并校验输入。每个进程均通过下面各项。两份日志的 `JNI_OnLoad`、`ORI` 和 `END` 行逐行相同。

| 每个进程的验证项 | 结果 |
| --- | --- |
| 初始化 | 210 个 IL2CPP 导出都能在重编译表中定位。成功注册和找回一个测试回调，初始化后取得有效域和当前线程，映射一次元数据，枚举 94 个程序集 |
| 垃圾回收及托管调用 | 对测试字符串持有 GC 句柄，调用 `il2cpp_gc_collect(2)` 后取回对象。通过 `il2cpp_runtime_invoke` 调用 `System.String.get_Length` 得到 9 |
| 真实游戏主程序集 `__mainWisp.dll` | 通过原始元数据找到 `Swing.FloatExtensions.sqr`，输入 −3.5 得到 12.25。`Utility.Wrap` 在区间 [2, 9) 上以 −4 至 15 为输入，20/20 返回值正确 |
| 托管代码回调 ARM64 | 通过 `UnityEngine.CoreModule.dll` 的 `Time.get_frameCount` 两次调用测试函数，分别返回进程号加 1 和加 2。只验证参数和返回值传递，没有取得真实渲染帧号 |
| 总数 | 每轮调用 `il2cpp_runtime_invoke` 24 次，其中 21 次为游戏方法。两轮都正常返回，私有测试目录均已删除 |

### 能否进入游戏

**本次独立实验未进入游戏。** 这版生成库只向鸿蒙公开诊断入口 `ori_test`，内部函数接收模拟寄存器状态。现有 ARM64 播放器需要能通过原生函数签名调用的 `il2cpp_*`，并把真实引擎回调注册回游戏。[运行条件](../launcher/entry/src/main/ets/pages/RuntimePlan.ts)只开放播放器检查，[游戏主流程](../native/player/game_host.c)还绑定 Mono。测试没有发起场景加载，没有帧率或可玩性结论。

- 在两份二进制里按类名和方法名比对 `UnityEngine.*::` 字符串，忽略参数。游戏侧 2,476 项中有 2,251 项同名，另有 225 项待查，其中涉及动画、渲染和物体接口。字符串不能证明实际注册、调用签名或启动必需性。
- 完整函数表仍含显式停止路径。两组源码中合计 377,600 个 `INT3` 停止点，另有 20 个函数含 1,042 处其他未支持指令，涉及向量运算等。两轮测试没有触发这些路径。没有验证跨线程回调、异常恢复或长时间垃圾回收。
- 后续[播放器双向调用实验](#真机验证-奥日与-arm64-unity-双向调用)已验证引擎注册及回调。开发机预编译的实验包仍不满足 D02、D03 的完整产品验收。

### 实验恢复

已用原签名包覆盖恢复 8 套播放器，原版「加载播放器」复测通过。8 项游戏库的文件摘要及两份 PC 输入的 SHA-256 均未变，7 个存档目录的路径和 inode 清单相同。调试 shell 无权逐份读取存档。主工程重建后，1,308 个库和播放器资源条目的大小及 CRC 与备份一致，ArkTS 字节码逐字节一致。未运行 Steam、HMDeck 或 WineHua。两份上游检出保持原状，游戏副本和生成的二进制不入库。

## 真机验证 原生显示

2026-12-25，MOR-M2，3120 × 2080。用相同签名覆盖安装，保留[只读实验入口](../native/steam/README.md)。未运行外部对照。两次覆盖后启动器仍有 8 项游戏，games.json 的 SHA-256 与安装前相同，7 个 User 目录的路径和 inode 均未变。应用私有目录不允许调试 shell 读取内部文件，未逐个核对存档。

首轮调试包 SHA-256 为 `e51a712db297ff40cd29ce4b54be6bec23a799b95444bcb981585a49d3f5d233`。在游戏库选全屏、1920 × 1080，保持宽高比。

- 《空洞骑士》原生启动，进程 56749。Unity 6000.0.61f1 返回 12 档。鼠标进入选项 → 视频，应用 1920 × 1200，等待确认倒计时恢复 1920 × 1080。两次窗口缓冲区切换返回 0。随后在游戏内从全屏切回浮窗，再切回全屏，恢复无边框选项。
- 《茶杯头》原生离线启动，进程 62915。Unity 2017.4.40f1 返回 12 个 12 字节的分辨率项。在设置 → 视频按左右键，1920 × 1080 → 1600 × 900 → 1920 × 1080。两次窗口缓冲区切换返回 0，菜单和窗口栏的尺寸同步变化。

最终签名调试包 SHA-256 为 `327f3d9a0d765d953cf3ce2b42b60bcecf1da521aa766b94e8e8f697b3532edb`。按播放器实际注册的 SetResolution 接口选择当前分辨率的刷新率布局，补充启动设置校验和读写异常处理。覆盖后仍显示全屏、1920 × 1080、保持宽高比。与改动前的包相比，播放器资源和原生库共 1308 项，按 ZIP 条目大小和 CRC 比较，只有 liblauncher、libplayer、libil2cpp 三个库不同。

- 《史莱姆牧场》原生离线启动，进程 8590。自动窗口为 2090 × 1210，Unity 2019.4.29f1 主动请求 800 × 600 全屏，左右留边。鼠标点击 Options，实际枚举 13 档，包含窗口尺寸。选择 1280 × 720 并应用，改为上下留边，取消后恢复 800 × 600。三次缓冲区切换均返回 0。退出时游戏库恢复原窗口、自动分辨率和等比开关。离线 Steam 和网络服务报错仍存在，未进入关卡。
- 《空洞骑士》原生启动，进程 17425。启动器自定义窗口渲染 1440 × 1080，Unity 6 返回含自定义尺寸的 13 档。鼠标打开视频菜单，显示 1440 × 1080 @ 120 Hz，改为 1560 × 1040，倒计时恢复原尺寸，两次返回 0。游戏全屏行文字仍显示「无边框窗口」，两次 SetResolution 均传入窗口模式 3，鸿蒙保持浮窗。游戏在 4:3 画面内自行添加上下黑边，外面的启动器按 4:3 等比显示。
- 《茶杯头》原生离线启动，进程 18770。自动窗口从 2090 × 1210 开始，读到 13 档。键盘进设置 → 视频，向左切为 1920 × 1200，向右恢复 2090 × 1210，窗口栏同步，缓冲区均返回 0。游戏正常退出后核对启动器仍为自动、窗口、等比。

[开发机测试](../launcher/README.md#显示设置回归测试)通过 20 个 Node 用例，指针映射与 Unity 接口两组 C 测试通过地址及未定义行为检查。未在其余游戏逐一打开显示菜单，未做性能对照。

## 主线原生 Steam 只读与跨游戏切换

2026-12-25，MOR-M2，OpenHarmony 7.0.0.130，主线 `4a76fc5`，调试包 0.1.0，HAP SHA-256 为 `7d52727e88df379cb5a4961937e46d7ac0a70f80483617d32b47c72ee81b5848`。覆盖安装仅更新启动器，设备上现有的 HMDeck 1.5.206 提供原生 Steam 会话。三次游戏启动均使用同一启动器进程 53956，分辨率 1920 × 1080。

1. 15:33，《空洞骑士》普通原生启动，Unity 6000.0.61f1，子进程 54778。性能面板可打开和收起，中文标题页按回车打开存档列表。前三槽分别是德特茅斯、国王山道、国王山道，吉欧数为 7、0、53，第 4 槽为空。退出回到游戏库。
2. 15:34，《潜水员戴夫》点击「原生 + Steam 只读」，Unity 6000.0.83f1，启动器子进程 `Native_libplayer3`，PID 56164。客户端核实 AppID 1868140、`subscribed=1`、`online=1`。日志确认读取 Steam 文件成功，拒绝批量写入和异步写入。全屏工具栏保持只读提示。菜单选「继续」进入船上，按两次空格从柯布拉的问候推进到戴夫询问寿司，性能面板正常显示。15:36 通过启动器退出，日志记录 `END 已结束 Unity 会话`，游戏进程消失。
3. 同一启动器切回《空洞骑士》，选择「原生离线启动」，子进程 2974 明确记录 `Steamworks: offline requested, no Steam session`。四个存档槽可见状态与第一次一致。15:37 正常退出回到游戏库。

覆盖安装前后和切换后，首次安装时间及签名指纹未变，`games.json` 的 SHA-256 均为 `30769557a1b3212df57789431a080d672f13efef2ee72f2495f0f8b07b72ce89`，7 个 `User` 存档目录标识相同。检查了全部 8 张游戏卡片，均无外部启动入口，仅《潜水员戴夫》显示 Steam 只读入口。此次没有逐文件比较存档，也未在《空洞骑士》中进入关卡。

《潜水员戴夫》仍报告缺少 Windows 手柄插件 `lib_dualsense_win`，未阻塞本次键盘操作。本轮未测手柄、水下操作或长时间运行，未触发云端删除请求。只读会话不支持保存新进度。

## 真机验证 奥日与 ARM64 Unity 双向调用

2026-12-25，MOR-M2，OpenHarmony 7.0.0.130，Unity 2018.4.24f1，Steam 构建 5845748。使用 0.1.0 独立调试包，1920 × 1080 原生窗口。详细步骤见[复测工具](../tools/ori-unity/)，关键数据见[设备日志摘要](results/ori-unity-20261225.txt)。

### 从游戏副本到播放器

- 继续复用 [Poco 的批量翻译和运行时](../tools/ori-reuse/README.md)。WotW-Recomp 用于核对构建及其共用框架。开发机生成 158,504 个函数入口，交给鸿蒙 ARM64 工具链。鸿蒙 PC 负责资源转换、装载和执行。实验库替换副本中的 Mono 桥，正常启动器维持原来的后端判断。
- 游戏元数据包含 94 个程序集，原始 MonoManager 列表中有 8 个应用程序集没有对应镜像。只接受该版本的原始差异，不删除条目。桌面图形设置及播放器设置比标准布局分别多 48 和 4 个零字节。先校验文件摘要，再转换到标准布局，并逐字节检查重新序列化的结果。
- 纹理内联会同时保留部分流文件，输出约 16 GiB。使用已有的独立纹理流选项，保留资源和 StreamingAssets。真机校验了 3 个 ZIP32 归档，共 11,353 MiB。每个归档都超过原先的 2 GiB 限制。打包校验无法保证每个场景都能读取纹理。转换器报告部分着色器变体缺少 GLES 支持。
- ARM64 Unity 主线程调用重编译库的导出。桥按 Win64 约定布置参数和栈，把引擎注册的函数指针与回调编号关联。只在匹配已实现的签名时调用原函数。未适配的回调会停止实验。共享的模拟 CPU 通过递归锁串行访问，尚未实现每个工作线程独立的托管线程状态。

### 引擎与游戏逻辑

1. Unity 发出 11,213 次内部调用注册，包含重复名称。随后调用原始 `il2cpp_init`，返回 1，加载了一份元数据。210 个导出都能定位到 ARM64 函数表，实际只执行了启动路径上的一部分。
2. 第一次在初始化返回点查询 `Time.get_frameCount`，已进入 `libunity.so + 0x718a78`，但计时对象尚未建立，读取偏移 200 时触发空指针。把帧号采样推迟到首次成功交换画面之后的主线程调用。
3. 启动诊断改为调用重编译的 `UnityEngine.CoreModule.dll` 中的 `Application.get_platform`。它回调播放器注册的 `libunity.so + 0x718e30`。该 Android 播放器返回平台编号 11，经过 IL2CPP 装箱、拆箱后读到 11。接着调用原游戏程序集 `__mainWisp.dll` 的 `Swing.FloatExtensions.sqr(-3.5)` 得到 12.25。两次方法调用都由诊断代码触发，不能据此认定游戏场景已运行。

### 窗口和脚本初始化

第一次继续启动时，`eglCreateWindowSurface` 报 `0x3009`。仅加查询日志复测，GLES 库和 EGL 查到的函数地址相同。调用 `glGetString(GL_RENDERER)` 时上下文为 0，拿到的仍是参数值 `0x1F01`，引擎按字符串读取该地址时崩溃。沿用旧版播放器的窗口匹配逻辑，仅在实验工程中把 2018.4.24f1 的窗口配置限定为至少 8 位 alpha。再次运行取得有效上下文，读到 Maleoon 935 和 OpenGL ES 3.2。

此后 Unity 主动调用重编译的 `InitializeSynchronizationContext`、`RegisterUECatcher`、`GetDefaultExecutionOrderFor` 等方法。进程 20210 记录到第 2,019,834 次调用，涉及 52 种 IL2CPP 接口。构造脚本对象时首次需要反向调用 `ScriptableObject.CreateScriptableObject`。还记录了两个 Android Java 代理方法缺失和 15 条着色器缺少平台 9 的错误。它们没有阻止这轮执行到对象构造阶段。

### 进入首场景的尝试

增加脚本对象等按签名分派的回调后，进程 30363 记录到 70 种接口。播放器在正常加载过程中构造游戏的 `MoonRenderPipelineAsset` 和 `LayeredRenderSettings`，两次经重编译代码回调 Unity 的 `ScriptableObject.CreateScriptableObject` 并返回。随后执行了反序列化回调、`Internal_ActiveSceneChanged` 和反射系统初始化。第一次 `nativeRender` 返回 1，**没有成功的 `eglSwapBuffers` 记录，未进入可见游戏画面**。加载线程报告 `sharedassets0.assets` 位置越界。

- 该文件和 `level0` 的 PC 原件摘要与 Poco 的 [managed_inputs.py](https://github.com/relampin/ori-android-poco/blob/1465c08ba6cb7594507b2fb5a9ec6e71da1b84e2/tools/managed_inputs.py) 完全相符。错误消息显示补丁 OBB 的虚拟路径，核查三个 ZIP 目录后发现两个条目实际都在 Game.apk，数据起点分别为 1,944,380,372 和 5,165,260，均低于 2 GiB。
- 用[场景检查工具](../tools/scene-check/)逐对象比较副本。共享资源里只有 10 个 Shader 的内容变更，动画片段 30 以及 3 个 AvatarMask 在两份文件中均不能按标准布局读完。每个遮罩的 147 条记录都含一个额外的 32 位字段，143 项能在同文件 Avatar 的路径表找到对应值。缺失路径没有猜填。首场景的 426 个对象内容全部一致，其中 195 个与标准布局不匹配，另有 28 个脚本对象未按业务类型解析。177 个 GameObject 在层号和名称间均多出一个值为 1 的 32 位字段。
- 因此确认存在定制序列化差异。引擎没有打印出越界对象编号，还不能把第一次越界唯一归因于某个具体字段。没有删掉对象、替换空场景或伪造首帧。

实验后已删除真机的 `OriUnityTrial` 缓存并恢复原签名包。普通播放器检查再次通过，8 项库文件、7 个存档目录的路径和 inode 清单、GameAssembly 和元数据摘要一致。未逐份检查存档内容。

## 真机验证 奥日原版引擎重编译与 Vulkan

2026-12-25，MOR-M2、OpenHarmony 7.0.0.130、Maleoon 935，仍用玩家的 Windows 5845748 和同签名 0.1.0 调试包。[构建与复测](../tools/ori-windows/) · [脱敏计数](results/ori-windows-20261225.txt)。原始输入、ARM64 生成库、运行日志和屏幕内容不分发。未用 WineHua、HMDeck 或 Steam 客户端启动。

为了保留定制对象的读取方式，把同一发行版的 oriwotw.exe、UnityPlayer.dll 和 GameAssembly.dll 一起用开发机静态重编译，在鸿蒙 ARM64 子进程里运行。沿用 Poco 的 PE 初始化、Win64 兼容实现和图形调用分派，复用两个项目依赖的 Recomp-Framework。WotW-Recomp 用于核对源版本和地址。DXVK Native 1.9.2b 编为鸿蒙 ARM64 库，通过 OHNativeWindow 和 VK_OHOS_surface 提交。同版本 Windows 原件供运行时校验并映射为数据。没有用换引擎、删对象或跳过场景处理越界。

| 实验 | 真机结果 |
| --- | --- |
| 原始启动程序、12,255 个引擎入口、2,190 个游戏入口 | 原版 UnityMain 和 IL2CPP 初始化返回，11,572 次内部调用注册，缺引擎地址 0x160e76e10 |
| 扩展到 60,964 个引擎入口 | 到达 CreateDXGIFactory1，DXVK 读到 Maleoon 935。首次创建设备返回 0x80004005，指定应用缓存目录保存状态后开始创建着色器。请求了精简游戏库未提供的 0x164c721c0 |
| 扩展到 158,504 个游戏入口 | 通过 Vulkan 创建交换链。读过 level0 和 sharedassets0.assets，没有出现标准 Android 播放器的越界错误。单核客体配置、8 项场景文件下成功创建 4,701 个着色器，因连续 16,384 次调度无进展而停，0 次绘制 |
| Poco 场景配置、完整输入表和宿主内存管理 | PID 61308 校验 419 个原版文件。第 1 次成功提交之前有 102 次绘制，窗口实际出现蓝色光迹。第 4,260 帧读取计数增至 507,062,284 字节。约 13 分钟后从启动器退出，最终 4,297 帧、434,334 次绘制、1,259,241,732 字节读取，仍在加载。几处设置同时改变，不能把出帧单独归功于其中一项 |

该版在场景切换时处理大量纹理。对正在运行的测试子进程做了 3 秒 CPU 周期采样。重建同一版 ELF 并核对 .text 摘要后，用链接映射将 66.89% 和 23.16% 两个采样位置定位到同一个 BC7 解码函数。复用上游解码优化，保留原版入口处理其他布局。Unicorn 对 4,103 个常规块和 2 个回退块逐字节比对通过。八个合成块对应的 ARM64 指令数从 58,149 降至 13,376。这组数字不代表游戏整体提速。

### 从标题进入新游戏

真机进程 24860 加入 BC7 解码优化、Poco 的引擎及游戏热点编译、异常处理和输入分派。完整校验 419 项输入，首次提交出现在 WinMain 计时 7.765 秒处，不含启动器准备文件和校验时间。之后仍有加载动画和长时间黑屏。Vulkan 的独立几何流能力错误从 2 次降到 0 次，仍有 10 次顶点着色器创建失败。

- 窗口显示葡语的标题提示。先后看到了主菜单、存档选择和难度选择。用键盘选择实验环境的第一个空槽及普通难度，菜单淡出，画面中出现夕阳、大树、飞鸟。共消费 6 次按下事件。首帧和按键数本身无法证明这些画面，另保留了仅含游戏窗口的本地截图。
- 3,420 至 3,480 帧之间耗时 112.043 秒，平均每秒提交 0.54 帧。场景读取计数随后从 2,644,825,335 增至 2,887,285,779 字节。记录到 21 条 AkSoundEngine 缺失、1 条 steam_api64 缺失和 312 条空引用异常。空引用包含 WwiseEventSystem.GetFreeSoundHandle，异常与耗时的关系还需拆分。
- 进程在第 3,706 次提交、473,043 次绘制后停止。Win64 兼容堆申请 0x599faf 字节时报告 boot heap capacity。上游预留最多 4 GiB，回收的大块按对齐后容量精确匹配。该版没有记录空闲块总量，无法仅凭失败断定物理内存不足或内存泄漏。未确认角色移动、跳跃和保存进度。

### 原版 Wwise 插件与兼容层

沿用同一套静态翻译器，额外编译玩家的 AkSoundEngine.dll。原件 2,719,232 字节，7,300 个函数、109 个导入、1,458 个导出。生成器仍标记了 920 个未支持的位置，进入这些位置需要另行处理。运行时在校验后映射 PE 数据，按原版入口执行初始化，按名称解析导出。未使用 AK_OFFLINE，未设置 disableAudio，也未替换游戏的声音事件返回值。

- 进程 46348 核验 420 项输入。WinMain 计时 7.291 秒首次提交，加载 level2 后首次进入插件 DllMain。第 2,507 帧后因未实现 GetModuleFileNameA 停止。堆预留已调整为 8 GiB，当时扩展至 1,702,031,440 字节，其中至少 1,036,778,896 字节为回收的大块。尚未达到上一轮中止位置。
- 进程 48782 增加 GetModuleFileNameA、GetModuleHandleExA 和插件宽字符路径。DllMain 返回成功。记录到前 24 个导出查询，包括创建初始化配置、设置声道和采样率。插件报告 Wwise SDK 2019.1.7 Build 7135，在第 2,534 帧后请求 VirtualFree 时停止。以上记录不能证明音频设备已经启动。
- 进程 58334 支持插件实际使用的 MEM_RELEASE 模式，释放完整的客体内存分配。59 次导出查询后 Wwise 报告创建流式 I/O 设备失败。游戏以默认配置重试，第二次仍失败。第 2,543 帧后的托管异常匹配到游戏处理函数 0x165214170，因 0x16471a1a0 的栈帧未保留而停止。该处理函数提供的返回位置 0x16471a2d0 已在翻译表内。
- 进程 11454 保留原始异常处理栈帧后，日志确认在 0x16471a2d0 恢复。随后游戏报告读取 StreamingAssets/wwise_guid_map.bin 超时。两个 AK::IOThread 已被创建，第一个线程在 0x18005b090 发起的间接调用不在已编译范围内。已查询 66 次导出。该版清单确实未包含索引。索引超时发生在第一次创建流式设备失败之后，不能把两件事等同。
- 进程 14444 校验 421 项输入，完整读取 160,520 字节的 wwise_guid_map.bin，已查询 78 次导出。索引超时消失，但两次创建流式设备仍失败。定位到插件要求 I/O 线程避开前两个核心。客体收到 14 个在线处理器，掩码为 0x3fff，上游对含额外高位的 0xfffffffc 直接返回失败。最后的停止位置仍为 0x18005b090。
- 进程 16870 保持这套输入和插件，调度器在不扩大宿主可用集合的前提下应用线程亲和性。四个工作线程 29 至 32 均从系统读回 0x1fc，即编号 2 至 8。创建流式设备报错为 0 次。后续报告找不到声音库目录，原件中的 Audio/GeneratedSoundBanks/Windows 有 2,925 个文件，约 1.5 GiB，包括 124 个 .bnk。实验清单未映射这批声音文件。没有验证音频输出。

### 兼容堆复用

在 [开发机分配器测试](../tools/ori-windows/test-heap.py)中，取原分配器和调整后的分配器，先回收一个 8 MiB 加 1 字节的块，再申请现场同样大小的 0x599faf 字节、1 MiB 和 120 组不同尺寸的缓冲。新策略优先精确匹配，其次选足够大的最小空闲块并回收余量。原版扩展到 48,679,920 字节，调整后为 8,392,752 字节。保留脏页和模拟清零两组均通过 ASan、UBSan、零填充、边界及不重叠检查。这个合成用例只说明分配策略的差异。

真机进程 48782 和 58334 在第 360 帧均读取了 155,666,463 字节。堆扩展量分别为 1,348,710,688 和 924,478,640 字节，其中可复用大块分别占 435,183,840 和 10,379,616 字节。这时还未调用插件。两次 WinMain 计时分别为 31.237 和 31.456 秒。只能确认堆扩展量下降，无法据此推断整机物理内存、帧率或加载速度改善。

### 未带插件的序章验证

进程 20896 使用 419 项输入版，未带 Wwise 插件，保留原版音频请求。复用了兼容堆调整和菜单采样定位的 3 个热点编译单元。第 3,406 帧首次读取 level8，连续 4 次回车，从标题进入主菜单，选择空槽和普通难度。第 3,420 到 3,480 帧之间用时 80.029 秒，平均每秒提交约 0.75 帧。第 3,601 帧首次读取 level70，第 3,660 帧场景读取计数达到上一轮停机时的 2,887,285,779 字节。第 3,720 帧仍有画面，奥日站在岩石上，飞鸟掠过。堆扩展量 2,627,036,592 字节，低于旧版 4 GiB 上限。但大块空闲内存仍在增长，未证明能持续游玩。

序章收到向右和空格，过场镜头移动，观察不到可归因于输入的角色移动或跳跃。Esc 打开暂停菜单，方向键下移选中游戏自带的“跳过序章”，回车确认。两个原始异常处理函数 0x1624c5fe0 和 0x1632ae9e0 都有命中记录。第 3,803 帧首次读取 level296、level288。该步骤测试游戏内置跳转选项，没有完整播放序章。

第 3,840 至 4,020 帧，场景读取计数不再增加，屏幕仍显示奥日站在岩石上。末段再次按空格也没有观察到跳跃。选择跳转后继续出帧 263 次，未记录到 level299。使用启动器退出，最后记录 4,066 帧、690,404 次绘制、10 次按键消费，堆地址扩展量 4,833,403,184 字节，其中 3,810,853,808 字节为可回收大块。没有确认角色可操作或存档重开。

### 资源回收与内存统计

进程 60726 增加相邻大块合并、系统内存查询和 Unity 资源清理计数，仍未带声音插件。真机进入标题、主菜单和选槽界面。第 3,420 至 3,480 帧之间，兼容堆累计扩展量从 1,156,108,784 增至 1,168,128,256 字节，增加约 12 MB。上一次相同帧号区间增加约 348 MB。本轮耗时 86.676 秒，约 0.69 FPS。内存分配和菜单时机都有变化，无法仅凭这组数字归因或推断物理内存占用。

在已定位的原版 Unity 资源清理函数 0x160822790 入口计数，并继续执行原函数。这 60 帧间清理调用从 7 增至 67，GlobalMemoryStatusEx 查询保持 7 次。后者先使用系统空闲页，后两轮优先使用 MemAvailable，并将结果限制在客体可用堆空间。尚无证据证明空闲页估计触发了逐帧清理。

### 原版插件下的角色操作与跨场景验证

进程 16870 使用 421 项输入和原版 Wwise，运行的是 dx16 调试包。WinMain 计时 6.961 秒首次提交，不含准备文件和校验时间。完整执行 2,977 个初始化项，载入 158,504 个游戏入口、60,964 个引擎入口和 7,300 个声音插件入口。记录到 106 次插件导出查询，索引读取 160,520 字节。仍缺少 steam_api64 和声音库。未使用 Steam 会话。

1. 第 3,227 帧首次读 level8。通过键盘进入主菜单，选择第一个实验空槽和普通难度。第 4,182 帧首次读 level70。等开场镜头停稳，连续两次按空格观察到奥日腾空。向左和向右时，角色相对岩石尖端的位置随之变化。
2. 向左跑，出现区域名 Ninho da Andorinha。继续到树桩旁，左键配合空格越过树桩，沿斜坡走到木板，再跳到底部。Esc 暂停，选择继续后可反向跑回木板下方。以上步骤走正常开场路线。
3. 另测暂停菜单的“跳过序章”。未完整播放其余序章。第 6,461、6,477 帧开始读 level296 和 level288。黑屏加载后，第 7,246、7,252 帧开始读 level301 和 level299。画面变为下雨的蓝色森林，奥日从地上起身。待生命、能量和技能栏出现，向右跑到坡脚，左键加空格跳起，落地后位于起点和右坡之间。留有游戏窗口的本地截图，未放入仓库。
4. 从启动器正常退出。总计 8,684 次提交、3,631,138 次绘制、37 次按键消费。兼容堆扩展到 1,288,495,568 字节。整个进程记录到 2 次资源清理，没有观察到 NullReferenceException。对照进程 60726 同一标题帧号区间清理了 60 次。两者间修改了插件、调度及内存报告，不能由此认定性能变化来自单项改动。

| 1280 × 720 画面 | 提交帧区间 | 用时 | 平均提交 FPS |
| --- | --- | --- | --- |
| 标题，首次按键前 | 3,420 至 3,480 | 4.253 秒 | 14.11 |
| 序章开场镜头 | 4,320 至 4,440 | 10.520 秒 | 11.41 |
| 序章跑跳，含操作间隔 | 5,160 至 5,880 | 112.113 秒 | 6.42 |
| 蓝色森林，含向右移动、反向跳跃和落地 | 8,280 至 8,640 | 62.307 秒 | 5.78 |

按同一进程的 WinMain 单调计时和提交序号计算，取样包含等待操作的时间，非全程平均或屏幕刷新率。还有 10 次顶点着色器创建失败、5 条 PhysX 网格清理失败和 213 条脚本引用缺失提示。尚未验证声音输出、完整流程、本地存档重开或长期稳定性。下一步优先采样森林区间的 CPU 耗时，分别验证原版声音库的只读映射和音频设备输出。

### 复测与恢复

[复测脚本](../tools/ori-windows/check.py)的 --plugin --keyboard --forest 检查通过，缺少后两个场景读取的早期记录未通过 --forest。两版签名实验包都共用启动器的窗口、键鼠和退出流程。进程结束后确认约 6.1 GiB 的 PC 目录自动清理。用同签名备份覆盖恢复 0.1.0 原包并重新打开，看到游戏库仍有 8 项。games.json、GameAssembly.dll 和 global-metadata.dat 的 SHA-256 与测试前一致，已有 7 个 User 目录的路径和 inode 列表摘要未变。未比对存档内容。原包不带实验模块。

运行计划按签名清单与构建 ID 选择模块，游戏名不参与分派。没有对应模块时不会激活重编译入口。只有《奥日》一款 Windows IL2CPP 样本，尚未在设备上完成第二款 IL2CPP 游戏的切换。这个实验依赖开发机生成并签入安装包的特定构建模块。端侧按任意 PC 游戏原件直接生成整套代码仍待验证。

### 保留实验入口和缓存的复装验证

2026-12-26，在 MOR-M2 上以同签名 0.1.0 调试包覆盖安装。保留该版启动器，未恢复旧包。使用构建 5845748 的 421 项输入和 Wwise 版模块。原包 8 套播放器共 1,299 个文件，包内路径、长度和 CRC 均匹配。签名 HAP 为 2,539,459,261 字节，SHA-256 为 `bde26015acb2eb2be9e9ed0595357d2d73795cf56a8e9dbaee22d75a5dd8f5cc`。开发机保留[编译目录和复装包](../tools/ori-windows/README.md#保留缓存与复测)。

DXVK 状态缓存原先写在退出时删除的 Player/PC 目录。本版由原生宿主将其放在同一构建的 Player 目录，继续按会话清理 PC 输入副本。进程 54530 从游戏卡片的「重编译启动实验」启动，首次创建缓存。提交 165 帧后正常退出，PC 目录已清理，缓存文件保留 8,548 字节。再次用同一入口启动，进程 55148 报告读取 44 条有效状态记录，两次均通过 421 项输入校验并加载三张函数表。第二次 Wwise 入口返回成功，第 3,384 帧开始读取 level8，第 3,900 帧记录时缓存文件已增至 50,336 字节。以上只验证重新安装、启动和状态复用。本轮未目视核对标题或重测角色操作，未测缓存对帧率的影响。

复装后游戏库仍有 8 项。games.json、GameAssembly.dll、global-metadata.dat 的 SHA-256 和已有 7 个 User 目录的路径及 inode 摘要均与复装前一致。未核对存档内容。
