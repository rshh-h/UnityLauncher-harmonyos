# 从发行目录到一次游戏会话

**已定方向**　首轮使用《空洞骑士》和《潜水员戴夫》的 Windows 成品。一个启动器按版本匹配 Unity Android ARM64 播放器，共用鸿蒙适配层。对保留 IL 的游戏优先验证 Mono JIT。独立进程、图形后端与具体构建方式待验证。

## 上游仓库与修改边界

建议以 [wild1walker/portmaster-unity 的 b14c7eed](https://github.com/wild1walker/portmaster-unity/tree/b14c7eed20a1621f5633828dbd7b18299f7292c8) 作为第一次移植的源码基线。2026-12-23 已核对该提交与当时的 `main` 一致。本地已用 Git 子模块锁定该提交，应用调用 check::route 获取版本、后端、入口与插件证据。未创建远程分支。

| 位置 | 建议处理方式 | 首次验证 |
| --- | --- | --- |
| [setup-rs/crates/check](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/setup-rs/crates/check/src/lib.rs) | 保留游戏文件识别，鸿蒙端独立判断可用的运行方式 | 检查结果对得上《空洞骑士》的 Windows、6000.0.61f1、Mono 和原生插件记录。掌机可用不能直接判定鸿蒙可用 |
| [setup-rs/crates/convert](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/setup-rs/crates/convert/src/job.rs#L4-L10) | 选用单独输出目录的 overlay 模式。保留资源、纹理及着色器转换代码 | 首次转换、中断重试、清理缓存后，玩家原件均不变 |
| [runtime/host/ua_host.c](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/runtime/host/ua_host.c#L1-L15) 与 [display.c](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/runtime/host/display.c) | 从这里分离掌机窗口、事件循环和音频依赖。鸿蒙目标单独实现窗口、输入、音频和生命周期 | 打通一个窗口的创建、首帧与退出。原有 Linux 入口仍能用于对照 |
| [runtime/host/mono64.c](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/runtime/host/mono64.c) 与 [runtime/mono64/il2cpp_mono.c](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/runtime/mono64/il2cpp_mono.c#L1-L9) | 保留播放器和 Mono 之间的接口映射。重评 glibc、库加载与原生插件依赖 | 用匹配版本的播放器调用托管脚本。该桥接要求输入仍有 IL，不能直接运行 Windows x64 的 GameAssembly |
| [tools/mono64/build-mono.sh](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/tools/mono64/build-mono.sh#L24-L43) | 参考其按版本选择 Mono 源码的方法。《空洞骑士》对应 [Unity-Technologies/mono 的 unity-6000.0-mbe](https://github.com/Unity-Technologies/mono/tree/unity-6000.0-mbe) | 单独固定 Mono 源码提交。现有脚本面向 ARM Linux，鸿蒙目标的构建和应用签名环境尚未验证 |

**仓库组织建议。** 将 PortMaster 的平台改动维护在独立分支，保留上游远程和 Linux 构建入口。鸿蒙应用仓按提交引用该分支，维护 ArkUI、HAP、游戏库和运行计划。每次同步先比较两款游戏的识别结果、资源输出和首帧证据。上游不含可直接分发的 Unity 播放器，另查[第三方组件清单](https://github.com/wild1walker/portmaster-unity/blob/b14c7eed20a1621f5633828dbd7b18299f7292c8/THIRD_PARTY.md)和播放器来源。

**其他项目的用途。** [Producdevity 的 Toolkit](https://github.com/Producdevity/portmaster-unity-toolkit/blob/6a243dc6eb41396efbe9e42bd9b31ebec747f3ca/README.md#L234) 的构建说明也指向 wild1walker。两边历史已分叉，按需对照差异。[PortHub](https://github.com/PepePondo/PortHub) 用于研究多游戏安装流程，[HSL](https://github.com/cocolinfff/HSL) 用于研究鸿蒙应用如何管理游戏窗口。两者不作为 Unity 运行核心的修改起点。

## 谁负责每一帧

```text
启动器（ArkUI）
  选择发行目录 → 识别版本和依赖 → 生成本次运行计划
                              ↓
  准备阶段：按需转换资源并缓存，保留原始目录
                              ↓
  独立游戏进程（候选，一次只加载一个播放器）
    对应版本的 ARM64 Unity 播放器 ←→ 游戏逻辑（优先评估 ARM64 Mono）
                ↓                         ↓
          图形、声音、输入        游戏所需插件及平台接口
                └──────── 鸿蒙窗口、GPU、音频与键鼠
                              ↓
  退出后回到启动器，保留本款游戏的存档、诊断和缓存
```

启动器处理选择、进度、启动和退出。游戏进程直接接收输入、向系统窗口提交画面，不把每帧图像拷回 ArkUI。首次准备耗时单列，尽量把格式转换留在游戏循环外。进程隔离有助于切换不同播放器版本，不能单独保证提速。鸿蒙 PC 上窗口归属、子进程权限和签名仍需验证。

## 两款游戏如何共用

| 范围 | 可以共用 | 各自保留 |
| --- | --- | --- |
| 导入和启动 | 发行文件检查、运行计划、启动退出协议、性能采样口径 | 版本指纹、兼容条件和缺失原因 |
| 引擎和脚本 | 鸿蒙窗口、输入、音频适配接口，托管程序集检查 | 匹配的播放器、Mono 类库、引擎绑定和插件。实证兼容时才共享同一份二进制 |
| 图形和存储 | 资源读取、转换工具与缓存管理 | 着色器变体、资源包索引、转换结果、存档和偏好 |

**A · 《空洞骑士》先验证最短路径。** 从匹配 6000.0.61f1 的播放器入手，检查脚本能否在目标 Mono 上调用 Unity 接口。再验证真实场景能否绘制，键盘输入能否触发跳跃，换房间后能否恢复控制。画面正常而角色不响应时，分别查系统输入、游戏输入插件与脚本事件。

**B · 《潜水员戴夫》验证复用边界。** 先按[样本记录](03-windows.md)区分构建。若能取得 IL，复用 Mono 路径，单独处理分包资源目录、物理和 Burst 依赖。若只剩 x64 原生逻辑，报告限制，按 D08 讨论兼容运行。即使标题界面可见，也要进入潜水场景检查运动、碰撞与捕获行为。

## 播放器选型依据

| 路线 | 利益与成本 | 决定是否继续的证据 |
| --- | --- | --- |
| 优先研究匹配版本的 Unity Android ARM64 播放器，参考 [PortMaster](https://github.com/wild1walker/portmaster-unity/blob/main/docs/mono-arm64.md) | 接近原游戏的序列化布局，CPU 可使用 ARM64 指令。需适配 Android 的库依赖、JNI、图形窗口和生命周期，还要对接合适的 Mono | 在允许的签名与分发条件下取得匹配播放器，验证依赖能加载、硬件绘制首帧、真实脚本调用和键鼠反馈 |
| 备选 · 团结引擎鸿蒙播放器 | [官方提供嵌入方式](https://docs.unity.cn/cn/tuanjiemanual/Manual/openharmony-used-as-a-library.html)，平台接入工作较少。仍需验证 Unity 6 成品的资源布局和脚本绑定，官方还列出实例重建限制 | 直接用同一份 Windows 样本验证场景、材质、脚本和退出重开。只有自建示例能跑，仍保留为候选 |

优先级依据是玩家只有 PC 成品这一条件。两条路线都要核对引擎使用和分发条件。ARM64 播放器配系统接口适配层仍有跨平台成本，不能称为全栈鸿蒙原生。若两条都可用，再按同场景慢帧和维护成本选定。

**图形先按实际着色器格式选路。** 如果 Windows 数据只有 Direct3D 11 着色器，可参考[上游转换流程](https://github.com/wild1walker/portmaster-unity/blob/main/docs/shaders.md)评估 GLES。遇到计算着色器或其他格式要单列缺口。Vulkan 是否更好取决于可用着色器、驱动与画面正确性，不预设性能优势。

## 从文件判断脚本类型

《空洞骑士》的目标目录已观察到 Mono 运行库。《潜水员戴夫》的玩家版本待核对。按发行构建检查方法体和依赖，分别记录游戏入口、引擎、游戏脚本及原生插件的执行方式。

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
| 游戏记录与运行计划 | 启动器 | 本地持久化。版本变化后重新判定，保留旧记录以便回退 |
| 资源缓存 | 转换工具 | 按游戏版本、目标引擎和转换参数隔离。失败时只丢弃未完成的本次输出 |
| 存档与个人设置 | 各游戏 | 按游戏身份独立保存。更新运行环境不清存档，不自动跨版本迁移 |
| 会话和性能证据 | 运行环境与采样工具 | 每次启动单独记录。默认保留在本机，导出前去掉账号和用户目录信息 |

## 最先验证的技术风险

- **鸿蒙 PC 和签名。** [HSL 的设备记录](https://github.com/cocolinfff/HSL/blob/master/docs/device-matrix.md)提供了部分 MateBook 上的可执行内存或游戏运行证据。该项目使用 Godot 与 CoreCLR。这里仍要在目标 PC 上以目标签名执行 Mono 编译出的函数，并记录返回值和实际执行模式。
- **引擎和系统。** [PortMaster 的 Mono 桥接](https://github.com/wild1walker/portmaster-unity/blob/main/docs/mono-arm64.md)在 ARM Linux 上对接 Unity Android 播放器。要单独验证鸿蒙上的库依赖、窗口、硬件渲染、音频和键鼠。能在 Linux 运行只证明了上游组合。
- **资源和版本。** 先检查[上游 Rust 工具](https://github.com/wild1walker/portmaster-unity/tree/main/setup-rs)的识别、资源读写、纹理与着色器功能。[上游数据格式文档](https://github.com/wild1walker/portmaster-unity/blob/main/docs/android-data.md)记录了播放器的版本与布局限制。团结引擎可作为[鸿蒙项目导出候选](https://docs.unity.cn/cn/tuanjiemanual/Manual/openharmony-sdksetup.html)，仍须证明它能读入样本发行数据。

## 交付和回退

候选交付物为同一个鸿蒙启动器安装包。游戏目录由玩家在安装后选择。运行环境是随包交付还是按版本准备，取决于目标设备的签名、依赖和分发条件。验证时固定安装包、运行环境和样本版本，保留上次能启动的组合。当前无已发布版本，也没有需要迁移的历史存档格式。

## 已有证据提醒

| 观察 | 原因和后续检查 |
| --- | --- |
| [上游对《空洞骑士》的同场景测试](https://github.com/wild1walker/portmaster-unity/blob/main/docs/mono-arm64.md)中，ARM64 Mono 为 34.0 FPS，IL2CPP 为 34.4 FPS | 上游判断该场景受 GPU 限制。每次宣称优化前，先核对画质和 CPU、GPU 各自的耗时。该结果只适用于上游掌机 |
| [PortMaster 对 macOS 版 IL2CPP 的研究](https://github.com/wild1walker/portmaster-unity/blob/main/docs/macho-route.md)找到了 ARM64 指令，但文档仍列出待解决的系统接口和调用约定 | 发行目标与鸿蒙不同。识别出 ARM64 后继续验证加载、函数调用和场景操作，单独记录每一步 |

[真机记录](03-windows.md)包含运行库移植、子进程退出故障和回归结果。
