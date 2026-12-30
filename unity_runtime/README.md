# Unity Runtime SDK

独立启动器直接依赖本模块。其他宿主按[构建说明](../launcher/README.md#向宿主交付-sdk)选择整套制品。用 manifest.json 校验版本、API、架构、文件大小和 SHA-256。同一构建的 HAR、native/arm64-v8a 和 players 必须一起安装。宿主提供一份兼容的 libc++_shared.so。可选离线库仅用于玩家明确选择的本地离线模式。

1. 用 probe 扫描获准访问的游戏目录，按实际可执行文件选中唯一构建。调用 installedPlayers 和 createRuntimePlan 检查 actions。SDK 不从文件推断 Steam 身份。
2. 为每次启动创建一个 UnityRuntime。prepare 接收应用上下文、进度回调及应用私有缓存和存档目录。只有 copy 事件在已知总量时提供字节数。verify、convert 使用阶段提示。仅有结果中的 session 能启动。
3. 宿主提供有效 Surface，把 session 和显示配置按示例拼成启动参数。start 成功仅表示受理。定期调用 windowState，等到 presented 才显示游戏画面，status 离开 1 后结束轮询。输入和焦点由当前游戏窗口处理。
4. 取消时调用 stop，等待准备结束或游戏进程退出。页面不再轮询时调用 dispose。进程同一时刻只接受一个会话，旧实例无法停止新游戏。
5. 可选宿主插件按 [ABI](../native/host/unity_host_plugin.h) 导出 unity_host_plugin_v1，随应用签名安装。宿主传入的文件描述符需为非负值，原生层复制后仅供本次游戏子进程使用。SDK 不建立 Steam 连接。离线模式与宿主通道互斥。非负描述符只会加载签名包中的 libunity_platform_plugin.so。本地离线只加载 libunity_host_plugin.so。宿主无需传入插件路径。

参考 [启动器页面](../launcher/entry/src/main/ets/pages/Index.ets) 和 [主机测试](../tools/test-sdk.mjs)。API 23 构建通过只证明可编译，实际 JIT、首帧和存档仍需在目标设备上验收。

## 发布到 GitHub Releases

SDK Release 和最终安装包有不同的边界。Release 包含运行库、HAR、插件头文件、许可说明和下载工具。七版播放器、引擎 DLL、默认资源和 Mono 基础类库仅记录名称、来源与摘要。宿主在构建时从 Unity 官方下载，在自己的私有构建目录内还原。发布前检查相关使用与分发授权。不得把还原后的目录作为 SDK 发布。

宿主固定版本和整个 ZIP 的 SHA-256，在校验成功后解压到版本专属的缓存目录。使用 Python 3.9 以上版本，运行解压目录中的 `prepare_players.py --cache <安装包缓存目录>`。缺省还原该 SDK 的全部播放器，也可以多次指定 `--player <完整版本>`。工具不安装编辑器，不执行安装程序。Android 支持包按 SHA-256 缓存，编辑器只读取锁定的 DLL 数据区间。中断后从 .part 续传，每次按 manifest.json 校验最终文件。宿主仍需校验所选文件并提供自己的平台插件和签名。

### 维护者更新版本

1. 按启动器说明准备和真机验收播放器。保留官方版本元数据 `.local/unity-<版本>.json` 和 Android 模块 `.local/unity-<版本>.pkg`。2017 和 2019 使用已验证的 6000.0.61f1 类库。每次更换核心库，使用新的构建目录重新运行 `tools/build-mono.sh`。
2. 对每套基础类库，使用 `cargo run --locked --manifest-path tools/player-bcl/Cargo.toml --example ranges -- <官方 Windows x64 安装包 URL>` 将标准输出保存为 `.local/ranges-<版本>.json`。在仓库根目录用 `python3 tools/sdk/lock_players.py <已验收 SDK 目录>` 生成下载清单。在没有 players 的空目录运行还原测试，逐文件检查摘要。把清单、脚本和源码提交到同一个发布提交。
3. 使用 `tools/build-runtime.py` 携带清单中每个版本的 `--player` 构建干净 SDK。用 `python3 tools/sdk/release.py <该 SDK 目录>` 生成 `.local/releases/<版本>/`。只发布其中的 ZIP、manifest.json、players.json 和 SHA256SUMS。标签指向生成 SDK 的源码提交。不得覆盖已发布的版本。
