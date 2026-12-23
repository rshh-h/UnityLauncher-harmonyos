# Windows 首轮样本记录

2026-12-23。用于[运行架构讨论](02-architecture.md)。A 有真机文件证据，B 有公开清单。两款均没有本项目的帧率、进程加载或游戏可玩性结论。

## A · 空洞骑士

从 USB 连接的鸿蒙 PC 上只读查看了 `Download/game/Hollow Knight`。仅以下文件信息经过核对，不能推定商店来源和游戏补丁号。

| 观察 | 对运行方案的影响 |
| --- | --- |
| `hollow_knight_Data/globalgamemanagers` 中的版本为 `6000.0.61f1` | 从这一版 Unity 6 的资源布局和脚本接口开始评估 |
| `hollow_knight.exe`、`UnityPlayer.dll` 和 `MonoBleedingEdge/EmbedRuntime/mono-2.0-bdwgc.dll` 均为 Windows x86-64 | ARM64 路径需要匹配的播放器和运行库 |
| `Managed` 有 134 个 DLL，`Assembly-CSharp.dll` 为 3,652,608 字节。标准位置未见 `GameAssembly.dll` 和 `global-metadata.dat` | 文件组合符合 Mono 发行版。未解析 IL 方法体，也没有证明 ARM64 Mono 能正确执行它们 |
| `InControlNative.dll`、`XInputInterface64.dll`、`steam_api64.dll` 均为 x86-64 | 区分启动时必需依赖、仅手柄需要的接口和商店服务。文件存在本身不证明某个功能可以关闭 |

文件工具把托管 DLL 的外层容器标成 PE32 x86。判断是否能复用还要看 CLR 标志、方法体和原生调用依赖，不能只读容器架构。

[PortMaster 的同引擎版本实验](https://github.com/wild1walker/portmaster-unity/blob/main/docs/mono-arm64.md#hollow-knight-on-the-handheld-the-mono-route-against-il2cpp-and-the-32-bit-port)使用 Linux 游戏数据和 ARM Linux 掌机，能作为 Mono 对接参考。Windows 数据、图形转换和鸿蒙系统接口仍需另验。

## B · 潜水员戴夫

按用户要求暂停设备测试后调整了样本，未在设备上查找或读取本作。以下按具体发行版本区分证据。

| 版本 | 已有证据 | 影响 |
| --- | --- | --- |
| [Windows Steam Depot 1868141](https://steamdb.info/depot/1868141/)，[Build 27054572](https://steamdb.info/patchnotes/27054572/) | 清单含 `Managed/Assembly-CSharp.dll`（17.86 MiB）、独立程序集及 3,981 个资源包，共 4.38 GiB。插件目录列出 `libOni.dll`、`lib_burst_generated.dll`、`lib_coacd.dll` 等 | 优先按 Mono 候选分析。网页只展示部分文件，尚不能断言玩家版本的脚本后端、引擎版本和插件调用情况 |
| [Windows 早期更新 10364569](https://steamdb.info/patchnotes/10364569/) | 更新记录中有 `GameAssembly.dll` 和 `il2cpp_data/Metadata/global-metadata.dat` | 该构建具有 IL2CPP 特征。遇到相同结构先判定原生库架构 |
| [macOS v1.0.6.768](https://github.com/wild1walker/portmaster-unity/blob/main/docs/macho-route.md) | 上游分析的是含 ARM64 指令的 macOS 版本 | 仅供后续平台比较，不能据此给 Windows 版指定 Unity 版本或脚本类型 |

## 测试环境和范围

- 设备报告型号 `MOR-M2`，类型 `2in1`，系统 `OpenHarmony-7.0.0.130`，API 26，`aarch64`，内存页 4096 字节。USB 调试可读不代表普通应用拥有同样的文件访问或执行权限。
- 系统列出 WineHua 1.0.31 和 HMDeck 1.5.206。未启动它们，未确认游戏可用性。
- 《Stacklands》已从首轮样本移出。此前只读记录为 Unity 2022.3.4f1，带 Mono，`Assembly-CSharp.dll` 仅 8,192 字节，另有 1,380,352 字节的 `GameScripts.dll`。保留这条记录提醒识别工具覆盖多个程序集。
- [本地检查脚本草稿](../tools/managed_check.py)仅查看过命令帮助，未在游戏文件上执行。没有向设备传送或安装程序，没有运行游戏或修改存档。
