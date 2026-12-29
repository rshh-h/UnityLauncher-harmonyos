# Unity Runtime SDK

独立启动器直接依赖本模块。其他宿主按[构建说明](../launcher/README.md#向宿主交付-sdk)选择整套制品。用 manifest.json 校验版本、API、架构、文件大小和 SHA-256。同一构建的 HAR、native/arm64-v8a 和 players 必须一起安装。宿主提供一份兼容的 libc++_shared.so。可选离线库仅用于玩家明确选择的本地离线模式。

1. 用 probe 扫描获准访问的游戏目录，按实际可执行文件选中唯一构建。调用 installedPlayers 和 createRuntimePlan 检查 actions。SDK 不从文件推断 Steam 身份。
2. 为每次启动创建一个 UnityRuntime。prepare 接收应用上下文、进度回调及应用私有缓存和存档目录。只有 copy 事件在已知总量时提供字节数。verify、convert 使用阶段提示。仅有结果中的 session 能启动。
3. 宿主提供有效 Surface，把 session 和显示配置按示例拼成启动参数。start 成功仅表示受理。定期调用 windowState，等到 presented 才显示游戏画面，status 离开 1 后结束轮询。输入和焦点由当前游戏窗口处理。
4. 取消时调用 stop，等待准备结束或游戏进程退出。页面不再轮询时调用 dispose。进程同一时刻只接受一个会话，旧实例无法停止新游戏。
5. 可选宿主插件按 [ABI](../native/host/unity_host_plugin.h) 导出 unity_host_plugin_v1，随应用签名安装。宿主传入的文件描述符需为非负值，原生层复制后仅供本次游戏子进程使用。SDK 不建立 Steam 连接。离线模式与宿主通道互斥。非负描述符只会加载签名包中的 libunity_platform_plugin.so。本地离线只加载 libunity_host_plugin.so。宿主无需传入插件路径。

参考 [启动器页面](../launcher/entry/src/main/ets/pages/Index.ets) 和 [主机测试](../tools/test-sdk.mjs)。API 23 构建通过只证明可编译，实际 JIT、首帧和存档仍需在目标设备上验收。
