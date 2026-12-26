# 从发行目录到一次游戏会话

**已定方向**　首轮使用《空洞骑士》和《潜水员戴夫》的 Windows 成品。一个启动器按版本匹配 Unity Android ARM64 播放器，共用鸿蒙适配层。两款样本均保留了 IL。已用[签名调试包](../launcher/README.md)在原生子进程验证 ARM64 Mono JIT、OpenGL ES 3.2 和窗口提交。

## 上游仓库与修改边界

以 [wild1walker/portmaster-unity 的 b14c7eed](https://github.com/wild1walker/portmaster-unity/tree/b14c7eed20a1621f5633828dbd7b18299f7292c8) 作为第一次移植的源码基线。2026-12-23 已核对该提交与当时的 `main` 一致。本地已用 Git 子模块锁定该提交，应用调用 check::route 获取版本、后端、入口与插件证据。未创建远程分支。

| 位置 | 处理方式 | 验证范围 |
| --- | --- | --- |
| [setup-rs/crates/check](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/setup-rs/crates/check/src/lib.rs) | 保留游戏文件识别，鸿蒙端独立判断可用的运行方式 | 检查结果对得上《空洞骑士》的 Windows、6000.0.61f1、Mono 和原生插件记录。掌机可用不能直接判定鸿蒙可用 |
| [setup-rs/crates/convert](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/setup-rs/crates/convert/src/job.rs#L4-L10) | 只在应用内 Source 副本上转换。用 Package.next 生成资源并校验，存档放在独立的 User | [真机重建两款游戏](03-windows.md#真机验证-背景取样方向)，开发机模拟重试。尚未真机断电测试 |
| [runtime/host/ua_host.c](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/runtime/host/ua_host.c#L1-L15) 与 [display.c](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/runtime/host/display.c) | 从这里分离掌机窗口、事件循环和音频依赖。鸿蒙目标单独实现窗口、输入、音频和生命周期 | 打通一个窗口的创建、首帧与退出。原有 Linux 入口仍能用于对照 |
| [runtime/host/mono64.c](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/runtime/host/mono64.c) 与 [runtime/mono64/il2cpp_mono.c](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/runtime/mono64/il2cpp_mono.c#L1-L9) | 保留播放器和 Mono 之间的接口映射。重评 glibc、库加载与原生插件依赖 | 用匹配版本的播放器调用托管脚本。该桥接要求输入仍有 IL，不能直接运行 Windows x64 的 GameAssembly |
| [tools/mono64/build-mono.sh](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/tools/mono64/build-mono.sh#L24-L43) | 参考其按版本选择 Mono 源码的方法。《空洞骑士》对应 [Unity-Technologies/mono 的 unity-6000.0-mbe](https://github.com/Unity-Technologies/mono/tree/unity-6000.0-mbe) | [鸿蒙构建脚本](../tools/build-mono.sh)固定 Mono 源码提交，已在[真机](03-windows.md#真机验证-mono-子进程)执行编译后的函数 |

**仓库组织**　子模块固定上游版本。鸿蒙仓在构建副本中应用[运行环境补丁](../native/player/portmaster-ohos.patch)和[着色器补丁](../native/converter/portmaster-shader.patch)，保留上游原来的 Linux 入口。每次同步先比较两款游戏的识别结果、资源输出和首帧证据。上游不含可直接分发的 Unity 播放器，另查[第三方组件清单](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/THIRD_PARTY.md)和播放器来源。

**其他项目的用途。** [Producdevity 的 Toolkit](https://github.com/Producdevity/portmaster-unity-toolkit/blob/6a243dc6eb41396efbe9e42bd9b31ebec747f3ca/README.md#L234) 的构建说明也指向 wild1walker。两边历史已分叉，按需对照差异。[PortHub](https://github.com/PepePondo/PortHub) 用于研究多游戏安装流程，[HSL](https://github.com/cocolinfff/HSL) 用于研究鸿蒙应用如何管理游戏窗口。两者不作为 Unity 运行核心的修改起点。

## 谁负责每一帧

```text
启动器（ArkUI）
  选择发行目录 → 识别版本和依赖 → 生成本次运行计划
                              ↓
  准备阶段：按需转换资源并缓存，保留原始目录
                              ↓
  独立游戏进程（每次启动只加载一个播放器）
    对应版本的 ARM64 Unity 播放器 ←→ 游戏逻辑（ARM64 Mono JIT）
                ↓                         ↓
          图形、声音、输入        游戏所需插件及平台接口
                └──────── 鸿蒙窗口、GPU、音频与键鼠
                              ↓
  退出后回到启动器，保留本款游戏的存档、诊断和缓存
```

启动器处理选择、进度、启动和退出。ArkUI 通过 IPC 传递窗口和键鼠事件。[游戏进程](../native/player/game_host.c)直接向系统窗口提交画面。首次准备耗时单列，尽量把格式转换留在游戏循环外。进程隔离有助于切换不同播放器版本，不能单独保证提速。调试包全屏模式在子进程中请求屏幕支持的最高刷新率，实测见[帧时间记录](05-performance.md#原生全屏刷新率)。

## 统一运行计划 RuntimePlan

[扫描器](../native/src/lib.rs)报告发行文件的事实，包括完整 Unity 版本、脚本后端、平台、架构、插件、Addressables 配置和 StreamingAssets/AssetBundles 目录是否存在。构建 ID 的算法不变。[运行计划](../launcher/entry/src/main/ets/pages/RuntimePlan.ts)只使用这些事实和当前 HAP 的播放器目录。导入或打开游戏库时生成预览，点击操作后只读复查原件，用同一套规则生成本次计划。旧游戏库里的文字提示不会决定启动方式。

| 阶段 | 运行计划如何生效 |
| --- | --- |
| 选择操作 | `detectSteamPlugins` 只读取 DLL 的名称和架构。`createRuntimePlan` 根据原生运行条件、插件识别结果和可用接口生成 `actions`。玩家明确指定 `executionMode` 后，启动器再次核对原件和操作资格 |
| 原生运行 | Unity 2019.4、2021.3、2022.3 和 6000.0 正式版 Mono 按完整版本匹配 `players/<版本>`。分别检查引擎、核心模块、默认资源和 Unix 标准库。缺失项显示在游戏卡片上，仍保留具备条件的单项检查 |
| 独立检查引擎 | Windows IL2CPP 游戏仅按完整版本匹配签名包里的 ARM64 `libunity.so`。匹配后可检查引擎链接和 JNI 注册，游戏自身的 `GameAssembly.dll` 仍需单独解决。跨补丁迁移仅适用于已验证的 Mono 版本组合 |
| Windows IL2CPP 重编译实验 | 同版本播放器目录出现签名包内的 `pc-v1-<构建 ID>.json` 才提供入口。重查发行文件，按清单复制输入，在独立子进程加载安装包内的 `libpc_<构建 ID>.so` 并调用 `pc_start_v1`。不走 Mono、GLES 资源转换或 Steam 会话。模块必须自行校验原版输入和支持的版本。常规包没有这份清单，仍可单独检查引擎 |
| 原生离线启动 | 仅对具备原生运行条件且带 CSteamworks.dll、steam_api.dll 或 steam_api64.dll 的发行版提供单独入口。该次子进程向游戏报告 Steam 不可用，游戏自行决定是否继续。普通启动不注册离线接口 |
| 原生 + Steam 只读 | 仅开放给已验证的 Windows x64 Mono 构建。通过配套服务取得一次性真实 Steam 会话后开启原生游戏窗口。缺少授权、版本不符或超时均停在游戏库 |
| 转换与复用 | `assetLayout` 决定归档（`archives → obb`）或桌面目录（`desktop → loose`）。旧记录缺少布局信息时先标为待核对。按源版本、目标播放器版本、脚本后端、架构和布局核对缓存清单，匹配后仍由 Rust 校验就绪记录、包大小和核心库 |
| 启动游戏 | [运行入口](../launcher/entry/src/main/ets/pages/Runtime.ets)将版本、GLES3、资源模式和复用决定传给[转换子进程](../native/src/prepare.rs)。仅当转换返回成功、原件复查通过且包清单匹配时，原生启动才把同一份计划的布局传给游戏进程 |

开发机用 `node --test tools/test-runtime-plan.mjs` 检查决策。真机复测见[旧游戏库和跨游戏切换](03-windows.md#真机验证-统一运行计划)。

2017.4 和 2019.4 的原始类库与嵌入式 Mono 不配套，独立 Mono、桥接诊断不能直接加载它们。资源准备阶段选用显式指定的 4.x 类库，旧播放器按旧字段名读取属性元数据时，桥接层在同类型上查找对应新字段。其他游戏程序集保持原件不变。

转换 D3D11 着色器时，同一序列化版本可以有两种参数布局。用 `stageCounts` 是否存在区分独立参数表与内联参数，按 GLES 的 URP 附加灯光上限生成数组。完成着色器替换和视频重排后，再对最终的 Addressables 包计算文件长度与启用的 CRC。WebM 的 Vorbis 音轨和 MP4 的 AAC 音轨分别提供解码器需要的头信息，音视频都按原时间戳交付。

上传二维颜色纹理时，按 GLES 驱动列出的具体压缩格式判断支持情况。缺少对应的 DXT1、DXT3、DXT5 或 BC7 格式时，逐级解码为 RGBA，保留线性或 sRGB 颜色空间和局部更新位置。这会增加显存占用。全屏复制按顶点和纹理坐标处理上下方向。窗口交换成功后只重置默认缓冲区的深度，保留离屏深度及游戏原有的深度测试。

### 原生显示与输入

[DisplayPlan](../launcher/entry/src/main/ets/pages/DisplayPlan.ts) 根据屏幕和首次有效的游戏区域生成启动尺寸与去重、排序后的分辨率列表。启动器只保存全局偏好。窗口 IPC 把本次启动尺寸、刷新率请求、全屏、等比开关和列表交给子进程。系统物理显示器、渲染缓冲区和窗口显示区域可以有三个不同的尺寸。

[Unity 显示接口](../native/player/screen.c) 对桌面目录和归档使用同一份列表。旧播放器按托管数组元素大小填充 12 或 16 字节，Unity 6 通过 BlittableArrayWrapper 复制子进程持有的只读数据。游戏调用 SetResolution 时保留播放器原有的渲染流程。只有原生窗口接受新尺寸后才更新当前分辨率。全屏请求由启动器切换沉浸式窗口，退出时恢复游戏库窗口。

默认使用鸿蒙 SCALE_FIT。鼠标事件携带当时的窗口像素尺寸，子进程按当前缓冲区和[居中留边规则](../native/player/game_display.h)换算。黑边上的按下不进入游戏，已开始的拖动离开画面时仍发送边缘释放。见[原生显示验证](03-windows.md#真机验证-原生显示)。

## 两款游戏如何共用

| 范围 | 可以共用 | 各自保留 |
| --- | --- | --- |
| 导入和启动 | 发行文件检查、运行计划、启动退出协议、性能采样口径 | 版本指纹、兼容条件和缺失原因 |
| 引擎和脚本 | 鸿蒙窗口、输入、音频适配接口，托管程序集检查 | 匹配的播放器、Mono 类库、引擎绑定和插件。实证兼容时才共享同一份二进制 |
| 图形和存储 | 资源读取、转换工具与缓存管理 | 着色器变体、资源包索引、转换结果、存档和偏好 |

**A · 《空洞骑士》**　6000.0.61f1 使用归档资源。通过[键鼠与关卡测试](03-windows.md#真机验证-键鼠与关卡)。

**B · 《潜水员戴夫》**　6000.0.83f1 复用 Mono 路径，根据 Addressables 配置提供[桌面资源目录](03-windows.md#真机验证-桌面路径长度)。通过[主显示器](03-windows.md#真机验证-主显示器)和[单窗口查询](03-windows.md#真机验证-游戏窗口查询)后，普通原生启动缺少匹配的 Steam 接口。[无 Steam 会话的原生实测](03-windows.md#真机验证-戴夫原生离线)已播放 VP8 片头，游戏随后等待 Steam 初始化成功。[原生 Steam 只读](../native/steam/README.md)保留相同的播放器和资源准备流程，增加单次会话，允许读档。

## 通用化方案

**目标**　当新游戏使用已有播放器且依赖均已支持时，玩家用同一安装包导入 PC 成品即可游玩。用新增一款游戏需要改动多少代码、配置和游戏文件来衡量通用性。具体步骤见[通用化验证计划](01-roadmap.md#通用化验证计划)。

### 四层职责

下表按问题归属划分职责，沿用现有工程目录。最后一列是计划，尚未全部实现。

| 层次 | 已有实现 | 下一步 |
| --- | --- | --- |
| 通用启动器 | [识别发行文件](../native/src/lib.rs)，按构建隔离资源与存档，管理独立游戏进程 | 汇总运行计划，显示选择依据、缺失依赖和上次失败位置 |
| Unity 版本适配 | [按完整版本准备播放器](../tools/stage-player.py)，匹配引擎模块、默认资源、Mono 桥接和标准库 | 集中记录各版本可用组件及已验证组合，统一导入和启动时的版本判断 |
| 通用兼容层 | [资源转换与标准库选择](../native/src/prepare.rs)、桌面资源路径、着色器转换、键鼠和音视频接口 | 按实际调用识别插件与平台服务，补充可独立测试的转换规则 |
| 鸿蒙原生层 | [窗口、GLES、刷新率与渲染线程调度](../native/player/game_host.c)、[OHAudio](../native/player/oh_output.h) 和[系统解码](../native/player/media.c) | 按设备能力选择输出方式，按场景复测画质、帧时间和功耗 |

[导入](../launcher/entry/src/main/ets/pages/Library.ets)可识别新版和旧版 Mono。2019.4 及之后已支持分支的[运行检查](../launcher/entry/src/main/ets/pages/Runtime.ets)仍按完整版本匹配。另有一组[旧版跨补丁实验](03-windows.md#真机验证-茶杯头)，将 2017.4.9f1 的资源副本转换给 2017.4.40f1 播放器。运行时向桥接层传入实际播放器版本。其他组合不自动选邻近版本。

### 从空洞骑士提取的通用规则

当前鸿蒙路径未启用上游的《空洞骑士》专用程序集补丁。两款游戏[转换前后的主程序集摘要一致](03-windows.md#真机验证-unix-标准库)。下表区分已复用的机制和仍需按游戏验证的行为。

| 观察 | 可复用的处理 | 验证边界 |
| --- | --- | --- |
| InControl 初始化异常，方向键无响应 | 按名称和程序集版本选择 Unix 标准库，处理窗口焦点并[转发键鼠事件](../launcher/entry/src/main/ets/pages/GameInput.ets) | 跳跃、攻击由游戏解释按键。只验证了[键鼠操作](03-windows.md#真机验证-键鼠与关卡)，手柄另测 |
| 国王山道出现上下颠倒的角色和地面 | [着色器规则](../native/converter/portmaster-shader.patch)仅在能证明全部 `_GrabTexture` 普通二维采样都使用 `(x, 1-y)` 时修正纵坐标 | 保留有偏移、依赖投影方向或已修正的采样。[实测](03-windows.md#真机验证-背景取样方向)覆盖起点站立和跳跃 |
| 过场绿屏，30 秒片段播放超过 6 分钟 | 用 GLES 3 上传 H.264 解码结果，按混音块请求低延迟音频回调，恢复[播放时钟](03-windows.md#真机验证-播放时钟) | 游戏自行关闭内嵌音轨并启动[独立音源](03-windows.md#真机验证-过场独立音源)。其他游戏依赖的内嵌 AAC 连续播放仍待验证 |
| 高刷新率下出现慢帧 | 在第一次成功提交画面时识别渲染线程并申请交互调度 | [性能提升](05-performance.md#渲染线程调度)限于已测设备和场景。50% 渲染比例是本次测试条件，其他游戏可独立选择 |
| 两款发行目录都含 `steam_api64.dll` | 区分文件存在、运行时调用、调用失败阻塞游戏三个状态 | 《空洞骑士》已测关卡可玩。《潜水员戴夫》原生启动被阻塞，详见[Steam 会话的边界](#steam-会话的边界) |

### 新增适配的处理顺序

1. 复现最早的失败步骤，先检查鸿蒙窗口、图形、输入、音频和调度，再核对 Unity 版本、脚本绑定及资源布局。
2. 若问题来自公共框架、插件或平台服务，按接口、版本和调用证据处理。能从文件或运行行为判断的条件写成通用规则，同时覆盖应当命中和应当跳过的样例。
3. 只有游戏自身的特殊行为才考虑可选配置。按发行构建指纹匹配，记录适用范围、原因、可关闭的选项和回归场景。构建变化后重新核对。禁止按游戏标题分支，原始发行文件始终只读。
4. 分别记录默认运行、使用专属配置、修改游戏副本及兼容运行的结果。每次改动都复测原有样本，保留独立存档和上一次可用缓存。

## Steam 会话的边界

普通原生运行不接入 Steam。选择「原生离线启动」后，[游戏子进程](../native/player/game_host.c)注册[替代接口](../upstream/portmaster-unity/runtime/host/steamstub.c)。Steam 初始化返回失败，`SteamAPI_RestartAppIfNecessary` 也固定返回无需重启。游戏不会由该调用交回 Steam 启动。按 [Valve 的启动说明](https://partner.steamgames.com/doc/sdk/api?l=schinese#SteamAPI_RestartAppIfNecessary)，这会影响依赖该检查的游戏。仅凭检测到 Steam 插件，无法判断某个发行版是否允许独立离线运行。

当前只读模式由[启动器发起](../launcher/entry/src/main/ets/pages/Runtime.ets)。先转换或复用私有资源包，再[核对安装清单和五个关键文件](../launcher/entry/src/main/ets/pages/Steam.ets)，向配套 HMDeck 申请本次会话。HMDeck 负责登录与客户端授权，启动器不接收账号凭据，不运行原版 Windows EXE。尚未验证从 Steam 游戏库点击「开始游戏」直接进入这条路径。

[会话接收器](../launcher/entry/src/main/ets/pages/SteamSession.ts)检查系统调用方、一次性请求编号及 AppID。[窗口层](../launcher/entry/src/main/cpp/game_window.cpp)把连接描述符单独传给游戏子进程。显示参数和录制头只包含模式名，不携带连接信息。[原生客户端](../native/steam/client.cpp)核实 AppID、订阅与在线状态，拒绝云端写入和删除，游戏退出时释放会话。

## 播放器选型依据

| 路线 | 利益与成本 | 决定是否继续的证据 |
| --- | --- | --- |
| 主线 · 匹配版本的 Unity Android ARM64 播放器，参考 [PortMaster](https://github.com/wild1walker/portmaster-unity/blob/main/docs/mono-arm64.md) | 接近原游戏的序列化布局，CPU 可使用 ARM64 指令。需适配 Android 的库依赖、JNI、图形窗口和生命周期，还要对接合适的 Mono | 在允许的签名与分发条件下取得匹配播放器，验证依赖能加载、硬件绘制首帧、真实脚本调用和键鼠反馈 |
| 实验记录 · 团结引擎鸿蒙播放器 | [1.11.3 真机实验](03-windows.md#真机验证-团结引擎鸿蒙播放器)已接上 Mono。两款 Unity 6 样本均在读取启动设置时退出，另有 11、26 个方法引用解析失败 | 仅保留实验结果，已移除实验代码 |

玩家只有 PC 成品，选择与原游戏匹配的 Android ARM64 播放器可以减少资源格式和脚本接口的版本差异。仍需适配鸿蒙系统接口，核对引擎使用和分发条件。

**图形格式**　当前按[上游转换流程](https://github.com/wild1walker/portmaster-unity/blob/main/docs/shaders.md)将可用的 GLCore、Direct3D 11 着色器转为 GLES。遇到计算着色器或其他格式要单列缺口。Vulkan 是否更好取决于可用着色器、驱动与画面正确性，不预设性能优势。

## 从文件判断脚本类型

两款实际发行目录均为 Windows x64 版 Unity 6 Mono，[两份报告](windows-reports.json)中的主程序集均有 IL 方法体。按发行构建检查方法体和依赖，分别记录游戏入口、引擎、游戏脚本及原生插件的执行方式。

| 读到的内容 | 在 ARM64 鸿蒙 PC 上优先验证什么 | 不能据此推断的结论 |
| --- | --- | --- |
| Mono，游戏程序集仍有 IL 方法体 | 让匹配的 Unity 运行环境调用 ARM64 Mono，验证游戏逻辑能否即时编译成本机指令 | 能运行一个 C# 函数不代表 Unity 能正确加载场景和脚本 |
| IL2CPP，游戏逻辑已有 ARM64 机器码 | 先核对文件格式、系统接口、调用约定、Unity 版本及本机插件，逐项验证其可用性 | 同为 ARM64 不保证不同系统的库能直接加载 |
| IL2CPP，只有 x64 机器码 | 明确标出架构不匹配。保留发行文件、架构证据和所缺能力 | 更换引擎或转换贴图不能把 x64 游戏逻辑变成 ARM64 |
| IL2CPP 主程序另附带有方法体的热更新 DLL | 对这部分脚本评估 HybridCLR，另查主程序、原生插件与引擎绑定 | 能解释一部分脚本不代表整个游戏已能运行 |

### HybridCLR 的边界

Windows 成品中的两个文件都可能以 `.dll` 结尾，内容却完全不同。普通托管程序集可以保留 C# 编译后的中间指令（IL）。[Unity 的 IL2CPP 流程](https://docs.unity3d.com/6000.0/Documentation/Manual/il2cpp-introduction.html)会将 IL 转成 C++ 再编译为特定平台的机器码。[Windows 版的 GameAssembly.dll](https://docs.unity3d.com/ru/current/Manual/WindowsPlayerIL2CPPBuildProducedFiles.html) 通常属于后者。

[HybridCLR 加载热更新程序集](https://www.hybridclr.cn/docs/basic/runhotupdatecodes)需要可用的托管代码。它的[补充元数据功能](https://www.hybridclr.cn/docs/basic/aotgeneric)使用带有所需 IL 的程序集。仅有 `global-metadata.dat` 和 x64 原生库时，缺少完整的 IL 方法体。识别阶段应检查真实文件格式与方法体，不能只看扩展名或类名清单。

## 共用流程与数据归属

1. **选择目录。** 玩家授予本地读取权限。启动器仅读取选中的游戏目录，检查入口、引擎数据、程序集与原生插件。未识别或证据冲突时显示缺失项，不执行其中的代码。
2. **建立游戏记录。** 一款游戏可以有多个发行版本。同一份文件重复导入只更新这一条记录。用关键文件内容识别版本变化，不能只靠显示名合并游戏。
3. **制订运行计划。** 分别记录引擎来源、游戏逻辑执行方式、原生插件架构、图形接口和需要转换的资源。未试过的组合标为“待验证”。保留选择理由，运行失败时不静默切换到另一种执行方式。
4. **准备并启动。** 仅转换必要的资源。临时输出校验通过后才成为可用缓存。每次启动只绑定一个游戏版本、一个运行计划和该游戏自己的可写目录。
5. **退出或恢复。** 正常退出释放窗口、输入和运行环境，保留存档与诊断结果。异常退出后标明最后成功步骤，重试沿用上次完好的缓存。再次启动 A 时核对其状态，不沿用 B 的设置。

| 数据 | 谁维护 | 生命周期与失败处理 |
| --- | --- | --- |
| 原始发行目录 | 玩家 | 原件始终只读。目录移动后要求重新定位，核对版本再关联 |
| 游戏记录与运行计划 | 启动器 | 本地保存扫描事实。计划按当前安装包和所选操作重新生成，保留不同构建的记录 |
| 资源缓存 | 转换工具 | 按游戏版本、目标引擎和转换参数隔离。失败时只丢弃未完成的本次输出 |
| 存档与个人设置 | 各游戏 | 按游戏身份独立保存。更新运行环境不清存档，不自动跨版本迁移 |
| 会话和性能证据 | 运行环境与采样工具 | 每次启动单独记录。默认保留在本机，导出前去掉账号和用户目录信息 |

### Mono 副本与分发授权

**法务风险判断（2026-12-26）。** 玩家有权运行某款游戏、玩家有权复制和修改其中的内容、启动器提供者有权适配和分发 Unity 组件，是三个独立问题。[四款游戏的真机记录](03-windows.md#真机验证-四个-unity-分支的原生离线启动)证明当次测试没有改写安装目录。原件保持不变、Steam 验证通过，都不足以证明后两项权利。

#### Unity 对自用和分发的限制

以下依据 2026-11-16 更新的 [Unity 编辑器软件条款第 2 节及文末定义](https://unity.com/legal/editor-terms-of-service/software)和[通用服务条款第 17.2、26 节](https://unity.com/legal/terms-of-service)。Unity 按完整平台判断支持范围。[Unity 6.0 的 Android 播放器要求](https://docs.unity3d.com/6000.0/Documentation/Manual/system-requirements.html)包括原生运行 Android 系统。仅凭同为 ARM64，无法认定在鸿蒙 PC 上使用该播放器属于官方支持范围。

若目标平台不在支持范围内，第 2.1 节对自用和向他人分发作了区分。条款所称的用户修改（User Modifications）涵盖对编辑器或运行时的移植、封装、转换、插件及工具。是否改写引擎二进制并非唯一判断依据。

| 主体和用途 | 许可边界与风险 |
| --- | --- |
| 游戏开发者为自己的项目内部适配 | 第 2.1 节允许为自有项目创建适配修改，限本人及授权用户使用，且本人和关联方均不得拥有或控制目标平台。授权用户包括个人订户本人、已获相应订阅的指定员工或承包人等。购买游戏的玩家不会因此成为开发者的授权用户。 |
| 平台所有者、控制者及其关联方 | 即使仅供内部使用，也不能援引上述例外。关联关系包括直接或间接控制、被控制或共同受控。能否开展相关适配，取决于是否另获授权及授权范围。 |
| 独立第三方向玩家分发通用启动器 | 为第三方游戏提供兼容能力，超出了自有项目内部使用的范围。若工具构成上述用户修改并使非支持平台可用或得到优化，分发需要 Unity 单独授权。免费、开源或不附带播放器都不会自动豁免。 |

**播放器的拆分与分发另受限制。** [调试包准备脚本](../tools/stage-player.py)会打入 Android 版 `libunity.so`、托管模块和默认资源。Mono 开源许可不涵盖这些 Unity 组件。软件条款第 2.2 节允许在满足条件时将运行时嵌入自有项目分发，不能据此推定有权将它作为多款第三方游戏的通用播放器提供。通用服务条款第 17.2(h) 项还限制拆分组件后分别使用，适用条款、政策、文档或 Unity 书面许可明确允许的情形除外。第 17.2 节规定，违反该节限制将导致相关许可权利立即终止。

**授权证据的限度。** [PortMaster 收录的《空洞骑士》](https://github.com/PortsMaster/PortMaster-New/pull/2880)及其[随包许可声明](https://github.com/PortsMaster/PortMaster-New/blob/e073927f6bd32a6eca7b555d47a47f496d4c7fbb/ports/hollowknight/hollowknight/licenses/LICENSE.unity-donor.txt)只能证明作者援引了 Unity Personal 和通用条款，无法证明 Unity 是否另行批准提取和跨平台复用。软件条款允许符合条件者沿用先前接受的条款，并要求保留证明。仅凭游戏的 Unity 版本号，无法确定本项目适用的协议。现有材料不足以确认各版本的历史条款、地区协议或专项授权。

#### Steam 接入与技术保护措施

[Steam 订户协议第 2.G、4 节](https://store.steampowered.com/subscriber_agreement/)限制未经许可干预运行流程，以及模拟或重定向特定网络功能的通信协议。即使玩家在 Steam 点击「开始游戏」并通过订阅验证，也无法据此推定 Valve 许可第三方改变启动流程，或原游戏的其他授权检查均已执行。

[离线接口](../upstream/portmaster-unity/runtime/host/steamstub.c)固定返回无需通过 Steam 重启。[Valve 文档](https://partner.steamgames.com/doc/sdk/api?l=schinese#SteamAPI_RestartAppIfNecessary)指出该检查可选，[Steam DRM 包装器](https://partner.steamgames.com/doc/features/drm?l=schinese)也可独立验证游戏使用资格。是否存在故意规避有效技术措施的风险，取决于具体发行版采用了哪些保护、实际执行了哪些检查及有无许可或法定例外。仅有离线功能不足以认定规避。[《著作权法》第四十九、五十条](https://ipc.court.gov.cn/zh-cn/news/view-6244.html)规定了软件反向工程研究等例外，但禁止援引该例外向他人提供规避技术、装置或部件。

#### Steam 游戏本地转换

以下限于中国大陆玩家通过国际版 Steam 获得的 Windows Mono 游戏。即使每次运行均通过原游戏要求的授权检查，仍没有充分依据认定玩家可以长期保留整套转换结果。

**实际发生的复制和修改。** 首次准备时，启动器[复制游戏数据目录](../launcher/entry/src/main/ets/pages/Library.ets)，转换器[生成可复用的数据包](../native/src/prepare.rs)，并按需要[更新资源索引中的长度和校验值](../native/src/catalog.rs)。[首次真机记录](03-windows.md#真机验证-windows-资源转换)中，《空洞骑士》和《潜水员戴夫》的包分别为 4,938 和 5,760 MiB，均含原游戏资源。后续版本支持散装目录，包大小会变化。保留副本用于日常运行，不能仅以防损坏备份解释。主程序集哈希相同也不能证明没有复制游戏内容。

| 争点 | 能确认的边界 |
| --- | --- |
| Steam 订阅 | [订户协议第 1.B、2.A、2.F、2.G 节](https://store.steampowered.com/subscriber_agreement/)覆盖第三方游戏，授予个人非商业使用许可，保留副本所有权，并限制复制、修改等行为。协议另允或适用法律允许的情形除外。Steam 验证成功只能说明当前用户有相应的游戏使用资格。 |
| 必要修改 | [《计算机软件保护条例》第二、八、十六条](https://ipc.court.gov.cn/zh-cn/news/view-6245.html)允许合法复制品所有人因运行环境或性能需要作必要修改。将桌面着色器转换为 GLES 有明确的适配目的，但 Steam 订户是否满足主体条件、是否需要整套复制并长期保存，仍须分别论证。 |
| 判例范围 | [（2022）最高法知民终1460号](https://ipc.court.gov.cn/zh-cn/news/view-4328.html)涉及与专用芯片配套销售的软件。法院认定买方取得复制件所有权，依据交易和使用需要判断复制数量，并认可必要适配的原则。判决没有认定所有付费下载用户均取得复制件所有权。 |
| 美术、音乐和视频 | [《著作权法》第三、十、二十四条](https://ipc.court.gov.cn/zh-cn/news/view-6244.html)分别保护符合条件的各类作品。原样打包仍涉及复制。个人欣赏有适用条件，不能据此推定整包复制或商业服务均获许可。单纯转换格式也不当然构成创作新作品的改编。 |
| 工具与分发 | 单独提供通用工具和发送包含游戏内容的转换包是两种行为。前者需核查有无教唆、帮助他人实施侵权，见[《民法典》第一千一百六十九条](https://www.samr.gov.cn/zw/zfxxgk/fdzdgknr/bgt/art/2023/art_60fb3863b7364b759123a42d1df568ca.html)。若经营者自己超出许可范围商业使用软件，另见[最高法著作权民事纠纷司法解释第十九条](https://ipc.court.gov.cn/zh-cn/news/view-6242.html)。未经授权向公众提供游戏包还涉及复制和信息网络传播等权利。 |

**两款游戏的证据缺口。** [Team Cherry 的 FAQ](https://www.teamcherry.com.au/faq)允许制作和传播游戏视频等原创媒体内容。[《潜水员戴夫》的官方公告](https://jp.nexon.com/news/136067?category=0&keyword=id)介绍了模组支持计划。两者均未明确授权本项目的跨平台转换。未取得这两款游戏购买或首次启动时用户实际接受的完整协议，不能据此判断厂商一律允许或禁止。国际版 Steam 协议第 10 节有法律选择条款，跨境合同与侵权的准据法还需分别核对[《涉外民事关系法律适用法》第四十二、四十八至五十条](https://www.hengqin.gov.cn/lab/flfg/fl/content/post_3509542.html)。

**复制范围与必要性。** 处理发生在启动前还是运行中、文件是否命名为缓存，都不能单独决定是否合法。判断依据包括实际复制了哪些受保护内容、复制数量和保存期限是否为运行所必需、授权失效后副本能否独立使用，以及是否提供给第三方。减少复制量可能缩小涉及的作品范围，但不会扩大玩家的修改权限或启动器提供者的分发权限。

## 初期风险与参考依据

- **鸿蒙 PC 和签名。** [HSL 的设备记录](https://github.com/cocolinfff/HSL/blob/master/docs/device-matrix.md)提供了部分 MateBook 上的可执行内存或游戏运行证据。该项目使用 Godot 与 CoreCLR。本项目已在目标 PC 上[独立验证 Mono](03-windows.md#真机验证-mono-子进程)。
- **引擎和系统。** [PortMaster 的 Mono 桥接](https://github.com/wild1walker/portmaster-unity/blob/main/docs/mono-arm64.md)在 ARM Linux 上对接 Unity Android 播放器。要单独验证鸿蒙上的库依赖、窗口、硬件渲染、音频和键鼠。能在 Linux 运行只证明了上游组合。
- **资源和版本。** 先检查[上游 Rust 工具](https://github.com/wild1walker/portmaster-unity/tree/main/setup-rs)的识别、资源读写、纹理与着色器功能。[上游数据格式文档](https://github.com/wild1walker/portmaster-unity/blob/main/docs/android-data.md)记录了播放器的版本与布局限制。

## 交付和回退

本轮调试 HAP 保留 Unity 2017.4、2019.4、2021.3、2022.3 各一个播放器和 Unity 6000.0 的三个播放器。另有 [Unity 2018.4.24f1](03-windows.md#真机验证-奥日与精灵意志) 供独立检查引擎。游戏目录由玩家在安装后选择。播放器的公开分发方式待定。验证时固定安装包、运行环境和样本版本，保留上次能启动的组合。当前无已发布版本，也没有需要迁移的历史存档格式。

## 已有证据提醒

| 观察 | 原因和后续检查 |
| --- | --- |
| [上游对《空洞骑士》的同场景测试](https://github.com/wild1walker/portmaster-unity/blob/main/docs/mono-arm64.md)中，ARM64 Mono 为 34.0 FPS，IL2CPP 为 34.4 FPS | 上游判断该场景受 GPU 限制。每次宣称优化前，先核对画质和 CPU、GPU 各自的耗时。该结果只适用于上游掌机 |
| [PortMaster 对 macOS 版 IL2CPP 的研究](https://github.com/wild1walker/portmaster-unity/blob/main/docs/macho-route.md)找到了 ARM64 指令，但文档仍列出待解决的系统接口和调用约定 | 发行目标与鸿蒙不同。识别出 ARM64 后继续验证加载、函数调用和场景操作，单独记录每一步 |

[真机记录](03-windows.md)包含运行库移植、子进程退出故障和回归结果。
