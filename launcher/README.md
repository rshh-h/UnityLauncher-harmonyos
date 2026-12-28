# 鸿蒙 PC 启动器工程

在 DevEco Studio 里选择 **Open**，打开包含本文件的 `launcher` 目录。可在同一层看到 `AppScope`、`entry` 和 `hvigorfile.ts`。

当前应用叫「Unity 游戏启动器」，包名为 `com.yiyi.unitylauncher`。按现有 PC 配置，目标和最低版本均为 HarmonyOS SDK 26.0.0，设备类型为 `2in1`，仅编译 `arm64-v8a`。使用系统文件夹选择器和 FILE_ACCESS_PERSIST 记录已选目录的只读授权。

## 构建识别与资源转换库

从仓库根目录执行以下命令。本机已配好工程内的 Rust 工具链，新环境需要安装 Rust 和目标 `aarch64-unknown-linux-ohos`。脚本默认使用 macOS DevEco Studio 的 SDK，可通过 `DEVECO_SDK_HOME` 指定包含 default 的 SDK 目录。

```sh
git submodule update --init upstream/portmaster-unity
git -C upstream/portmaster-unity submodule update --init runtime/thirdparty/libhybris
tools/build-core.sh --locked
tools/build-mono.sh
python3 native/steam/prepare.py "$HMDECK" "$PROTON" --clang /usr/bin/clang++
```

`HMDECK` 和 `PROTON` 分别指向配套客户端与指定版本的 SDK 参考源码。构建前按[原生 Steam 依赖说明](../native/steam/README.md)生成接口头文件。运行普通原生或离线游戏时不需要安装客户端。

首次检出时，若缺少工程级配置，按下文复制空签名模板。DevEco 同步并构建 entry。Rust 逻辑变化后先重建转换库。[转换库准备脚本](../tools/prepare-converter.py)需要 Python 3、curl、rsync 和 tar。脚本按上游指定版本下载并核验 Unity HLSLcc 和 UnityPy 资源结构数据库，保留它们的许可文件。只在 .local 内的副本中将外部命令改为库调用，使用鸿蒙 libc++。Cargo 的路径依赖指向生成的副本，首次构建请用上面的脚本。

[Mono 构建脚本](../tools/build-mono.sh)需要 Git、rsync、autoconf、automake、libtool、make 和 DevEco SDK 的 LLVM。输出位于本机忽略目录。目标为 HarmonyOS ARM64，使用 Unity 的 [6000.0 Mono 源码](https://github.com/Unity-Technologies/mono/tree/e3f5e86f047452d5ae757c195490df0059418621)及其固定的 GC 和 corefx 依赖。切换 Mono 源码或补丁时用新的构建目录。

## 检查游戏的 Mono 环境

选择 Windows 成品目录，在游戏卡片上点「检查 Mono」。应用重新核对构建身份，将托管 DLL 复制到按构建隔离的应用缓存，再启动独立原生子进程。子进程使用该游戏的 mscorlib 编译并执行一个整型绝对值函数，核对机器码大小和返回值，读取主程序集方法表，再调用 Mono 清理接口。此时不会运行游戏主循环。Unity 2021.3、2022.3、6000.0 的 Mono 样本提供此检查。2017.4 和 2019.4 需要先转换并替换旧类库，只开放转换后的启动及独立播放器检查。

## 检查 Unity 接口

本机调试使用对应 Unity 版本的 Android Build Support。[类库工具](../tools/player-bcl/src/main.rs)按版本查询 Unity 官方安装源，分段读取安装器中的 unityjit-linux，旧版使用跨平台的 unityjit。可在版本号后提供本机已有的对应 Windows x64 编辑器安装文件。不会执行安装器。先将各版本 AndroidPlayer 的 Variations 和 Data 解出到 .local/engine-版本 目录，再准备类库和播放器。

```sh
for v in 2021.3.5f1 2022.3.4f1 6000.0.61f1 6000.0.83f1 6000.0.85f2; do
  cargo run --locked --manifest-path tools/player-bcl/Cargo.toml -- "$v" &&
    python3 tools/stage-player.py "$v" ".local/engine-$v" || break
done
python3 tools/stage-player.py 2019.4.29f1 .local/engine-2019.4.29f1 --mono-profile .local/engine-6000.0.61f1/unityjit-linux
```

2019.4 的原版跨平台类库依赖旧 Mono 内部调用。保留同版本播放器和 UnityEngine 模块，显式提供与运行时配套的类库。播放器目录中 `Bcl/core-<SHA-256>` 记录核心库版本。启动器发现标记变化后更新私有副本，转换器只替换名称和程序集版本均匹配的系统库。

脚本校验同目录播放器版本及架构，将托管模块和 ARM64 libunity.so 放入本机调试资源目录。未提供的版本不会从其他版本中猜选。调试包包含本机提供的第三方模块，不随仓库提供。点击「检查 Unity 接口」会在独立缓存里使用这些模块，保留游戏程序集，通过 PortMaster 的桥接库调用向量点积。结果见[真机记录](../docs/03-windows.md#真机验证-unity-脚本接口)。

点击「加载播放器」会在独立子进程中对签名包提取的播放器副本完成动态链接、执行构造函数并检查 JNI 注册结果。构建使用 patch 命令对[构建目录中的上游副本](../native/player/player.cmake)应用鸿蒙适配。此按钮不会进入游戏。

Windows IL2CPP 发行目录也可以单独检查同一完整版本的 ARM64 引擎。将官方 Android Build Support 中的 `Variations/il2cpp/Release/Libs/arm64-v8a/libunity.so` 按相对路径解出后执行以下命令，再构建签名包。此模式不需要 Mono 类库，不能为游戏生成 ARM64 逻辑。见[《奥日与精灵意志》实测](../docs/03-windows.md#真机验证-奥日与精灵意志)。

```sh
python3 tools/stage-player.py 2018.4.24f1 .local/engine-2018.4.24f1 --engine-only
```

## Unity 2017.4.9f1 原生启动实验

[Unity 2017.4.16f1](https://unity.com/releases/editor/whats-new/2017.4.16f1) 才开始提供 Android ARM64 支持。针对 2017.4.9f1 的 Windows Mono 发行目录，启动器使用 [2017.4.40f1 官方 Android Build Support](https://unity.com/releases/editor/whats-new/2017.4.40f1) 的 ARM64 引擎和托管引擎模块。只转换应用私有副本，保留源版本和目标版本。这个组合共用现有鸿蒙 ARM64 Mono，使用与之配套的 4.x 类库。旧版 2.0 核心库无法直接用于「检查 Mono」。

沿用上文已准备的 6000.0.61f1 类库目录。将 2017.4.40f1 的 AndroidPlayer 解出到本地忽略目录后，运行以下命令再构建 HAP。

```sh
python3 tools/stage-player.py 2017.4.40f1 .local/engine-2017.4.40f1 --mono-profile .local/engine-6000.0.61f1/unityjit-linux
```

## 原生离线启动

带 CSteamworks、steam_api 或 steam_api64 的 Mono 游戏可点「原生离线启动」。只有本次子进程向游戏报告 Steam 服务不可用，不会登录、读取或同步云存档。是否继续运行和保存进度由游戏决定。「原生启动」和「原生离线启动」共用游戏库顶部的显示设置。原生进度位于启动器构建目录下的 `User/files`。真机结果和限制见[《茶杯头》记录](../docs/03-windows.md#真机验证-茶杯头)和[四个 Unity 分支的离线实测](../docs/03-windows.md#真机验证-四个-unity-分支的原生离线启动)。

## 性能面板与录制

三种原生启动方式共用这套工具。窗口顶栏或全屏右上角点「性能」查看近 5 秒的提交 FPS、1% Low、P99、线程 CPU 和交换时间，以及当前屏幕刷新率和子进程 RSS。屏幕 Hz 来自系统显示接口，读取失败显示「—」。录制的每个 frames 批次用 `displayHz` 记录该读数，0 表示未知，旧记录没有这个字段。图中显示最近 150 个提交间隔，超过 50 毫秒的点在图顶，文件保留原始值。游戏提交速度可能高于屏幕显示速度。

1. 进入要测试的场景，点「开始录制」。可以关闭面板，录制仍会继续。经过相同路线或复现卡顿后点「停止录制」。退后台和退出会自动结束本段。
2. 回游戏库点「性能记录」。每段最多 12 万个间隔或一小时，应用保留最近 8 份。点「导出 JSONL」选本地保存位置。文件包含游戏标题、构建标识、设备型号和系统版本，分享前可先检查。
3. 可在项目根目录复算导出的文件。加上同一次启动产生的 game.log 能按时间核对 300 帧批次。每次重开游戏会覆盖该游戏的 game.log。

```sh
python3 tools/check-performance.py perf.jsonl --slow-ms 25
python3 tools/check-performance.py perf.jsonl --render-log game.log
```

GC 和资源调用可能与画面提交并行，不能加到最慢帧里。具体定义、限制与真机数据见[性能录制方案](../docs/06-performance-recording.md)。

## 原生 + Steam 只读

仅对已匹配播放器的《潜水员戴夫》Windows x64 Mono 指定构建开放。使用支持原生会话的配套 HMDeck，在 Steam 登录并安装相同版本。选择「原生 + Steam 只读」，首次在系统选择器确认「下载/com.hmdeck.app/SteamLinuxARM64/library/steamapps」。启动器仅读取该目录，核对游戏后申请本次会话。游戏使用本应用的 ARM64 播放器、显示设置、输入和性能工具。

**此模式只能读已有 Steam 存档，不能保存新进度。** 普通版 HMDeck 缺少会话服务。未取得授权时启动器会提示失败，不会改用其他启动方式。见[依赖与验证](../native/steam/README.md)。

## 第一次调试签名

签名之前请确认各播放器目录也包含同版本的 `Data/Resources/unity default resources`。Unity 2017 对应 `Data/unity default resources`。该文件和引擎一起打入本机调试包。第三方文件不进 Git。

1. 等工程同步完成。使用 `default` 产品和 `entry` 模块。若账号已有固定包名，先核对 [AppScope/app.json5](AppScope/app.json5)。
2. 进入 **File → Project Structure → Project → Signing Configs**。选中 `default`，勾选 **Automatically generate signature**。若界面还显示 **Support HarmonyOS**，一并勾选。
3. 按提示登录华为开发者账号，确认调试设备。在受限权限提示里核对 `kernel.ALLOW_WRITABLE_CODE_MEMORY` 和 `FILE_ACCESS_PERSIST`，点击 **OK** 保存。详见[华为自动签名说明](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/ide-signing-auto/)。

本机已备好工程级 `build-profile.json5`，它可能包含签名信息，已加入忽略规则。仅在新检出且缺少此文件时，复制 [build-profile.json5.example](build-profile.json5.example) 为同名去掉 `.example` 的文件。不要覆盖已签名的本地配置，也不要上传证书和密钥。

### 系统升级后检查 JIT 权限

播放器在两个线程上执行适配代码，Mono 也要运行即时编译的游戏脚本。两者都需要能执行匿名内存中的代码。[应用清单](entry/src/main/module.json5)声明了华为为游戏脚本引擎提供的 [ALLOW_WRITABLE_CODE_MEMORY](https://developer.huawei.com/consumer/cn/doc/harmonyos-guides/restricted-permissions/)。坚盾守护模式仍会限制该能力。

如果覆盖安装返回 `9568289` 且点名此权限，检查 **Signing Configs → Provisioning Profile** 中的 ACL。旧的调试 Profile 可能仍为空，重新构建 HAP 会继续沿用它。保留原签名材料，刷新该包名的调试 Profile，确认包含此权限再构建。用 `hdc install -r` 覆盖安装，避免卸载时清除私有存档。依次验证「检查 Mono」「加载播放器」和实际游戏启动。

2026-12-28 在 MOR-M2、系统 `7.0.0.136(SP7C00E101R10P2)` 上复测。旧包在普通安全模式下把一个 4096 字节匿名页改为可执行时，`mprotect` 返回 `EINVAL`，游戏报「Android 线程隔离自检失败」。独立检查 Mono 在初始化类库时退出。补齐声明和调试授权后，签名包 `0.1.0`（SHA-256 `daee39ebcb26232d44f038db7353e43b6e961e9a7c980bbd5238e64f33d5e213`）覆盖安装成功。ARM64 JIT 算出 `Abs(-37) = 37`，Unity 桥返回 `Vector3.Dot = 32`，播放器通过双线程自检和 JNI 注册。

同一启动器依次原生离线启动《空洞骑士》《堆叠大陆》《空洞骑士》，均在 1920 × 1080 进入中文菜单并正常退出。《空洞骑士》可用键盘打开存档页，显示 3 个已有存档。两轮从首次刷新日志到首次提交画面均约 32～34 秒，按约 2 秒一次的帧计数定位。覆盖安装前后和三次启动结束后，游戏库索引、7 份资源清单及《空洞骑士》15 份存档相关文件的 SHA-256 均一致。此次未进入关卡或写入新进度。

## 在鸿蒙 PC 准备游戏资源

选择 Windows 安装目录并点击「准备游戏资源」。首次在应用私有目录复制游戏的 `*_Data` 和 Mono 配置，转换图形数据、调整声音加载策略，生成 Unity 播放器需要的 APK 和 OBB。这些文件只作为数据包读取，系统不会安装 APK。磁盘峰值预留约三份游戏空间。

子进程在转换副本内写进度，成功后核对包清单和主程序集，再清理复制与转换中间目录。再次准备会核对构建身份、Unity 版本、包大小和 Mono 核心库。此复查无法发现任意同尺寸内容替换。本地存档和转换副本分开管理。详见[Windows 测试记录](../docs/03-windows.md)。

## 原生启动

游戏库顶部的「原生显示」对所有原生游戏生效。启动器只保存一份全局设置，不改游戏的配置文件。

- 「自动」在窗口模式使用首次取得的游戏区域像素，开启「全屏」后使用屏幕宽高的 50%。例如 3120 × 2080 屏幕会渲染 1560 × 1040，共四分之一像素。
- 「启动分辨率」也可以选屏幕宽高的 100%、75%、50%、40%，常见桌面分辨率或自定义像素。窗口和全屏都使用所选尺寸。游戏启动后可以自行切换，窗口栏会显示实际渲染尺寸。游戏自身可能记住画面设置，这不会改变启动器的全局选择。
- 默认「保持宽高比」，画面完整居中，剩余区域留黑。关闭后画面拉伸铺满窗口。拖动窗口时只改变显示大小和鼠标换算。游戏内全屏请求使用鸿蒙沉浸式窗口，不修改系统显示设置。
- [刷新率管理](../docs/07-refresh-rate.md)自动跟随游戏窗口。直接全屏和游戏内切到全屏都会在前台申请屏幕支持的最高刷新率，回到窗口、最小化或退出时释放。实际刷新率由系统决定，无需打开性能面板。

点击「原生启动」会先准备或复查数据，开启独立游戏窗口。点「退出游戏」请求子进程停止，返回游戏列表。首次可见画面与已知异常见[真机首帧记录](../docs/03-windows.md#真机验证-原生窗口和首帧)。每次运行覆盖本构建的 cache/<构建 ID>/Player/game.log，原生游戏资料在 files/builds/<构建 ID>/User 下。

转换规则更新后，第一次启动会重新读取游戏目录。新资源在 `Package.next` 内准备，完成校验才替换旧的 `Package`，后续启动复用 `Package/ready-4.json` 对应的资源。更新期间需要同时容纳旧包、转换副本和新包。存档位于同级的 `User`，不参与替换。

## 后续真机检查

启动后，[首页](entry/src/main/ets/pages/Index.ets) 通过 [C++ 原生库](entry/src/main/cpp/napi_init.cpp) 调用 `uname` 和 `sysconf`。若出现「原生调用成功」，可对照[之前的设备记录](../docs/03-windows.md)检查架构和内存页大小。点「重新检查」会再次读取并刷新时间。若提示失败，在 DevEco 的日志窗口筛选 `Launcher`。

## 本地构建记录

在本机 DevEco Studio 26 环境执行 `ohpm install` 和 `assembleHap`，调试构建通过。使用空签名模板在独立目录重建并检查了 HAP 的完整性、应用入口、页面字节码和 ARM64 动态库。未签名文件位于 `entry/build/default/outputs/default/entry-default-unsigned.hap`。编译器提示未使用 SDK 传入的 `--gcc-toolchain` 参数，已完成编译和链接。

2026-12-23 首次真机验证。使用本地调试签名重新构建，安装并启动了 `com.yiyi.unitylauncher`。用 `uitest dumpLayout -b com.yiyi.unitylauncher` 核对首页显示「原生调用成功」、MOR-M2、OpenHarmony-7.0.0.130、API 26、aarch64 和 4096 字节。该次签名包的 SHA-256 为 `4e6185fab170b25e4c71d3bf900fb50d0690a20365d073493cf61e8d85f1d40a`。首次验证只覆盖 ArkUI 和 C++ 接口，后续按[项目路线图](../docs/01-roadmap.md)推进。

## 显示设置回归测试

在仓库根目录用 Node 24 和主机 C 编译器执行。测试覆盖自动窗口、全屏、比例、预设、自定义、留边坐标、Unity 分辨率结构和全屏调用。真机步骤与边界见[原生显示验证](../docs/03-windows.md#真机验证-原生显示)。

```sh
node --test tools/test-*.mjs
mkdir -p .local/display
for t in display screen refresh performance; do
  cc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined "tools/test-$t.c" -o ".local/display/test-$t" &&
    ".local/display/test-$t" || exit 1
done
```
