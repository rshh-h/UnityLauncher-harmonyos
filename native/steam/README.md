# 原生 Steam 只读启动实验

[真机结果](../../docs/03-windows.md#真机验证-戴夫原生-steam-只读)。此目录只保留配套实验补丁。默认启动器没有这个入口。当前只验证了单个发行构建，不能直接替代 Windows Steamworks SDK。

## 两个应用的分工

启动器先核对安装清单、主程序、Unity 播放器和关键托管与 Steam 文件。HMDeck 收到经过系统身份检查的请求后，调用它已有的 Steam 启动流程。只有客户端发出匹配的游戏请求，才会把本次原生启动交给 Unity。Steam 检测到其他设备正在游戏、需要登录或没有许可时，应让用户在客户端处理。

HMDeck 保留 Steam 辅助进程的连接信息和凭据。两个应用用[鸿蒙 Want 的文件描述符传递能力](https://developer.huawei.com/consumer/cn/doc/harmonyOS-references/js-apis-app-ability-want/)交接匿名共享内存。启动器校验系统提供的调用方信息、一次性请求编号和 AppID，再用窗口 IPC 转交描述符。客户端调用 SteamClient020，检查真实的管道、用户、AppID、订阅和登录状态。启动器未新增联网权限。

云存档只允许游戏通过本次会话读取。批量写入、异步写入和删除返回失败，不向 Steam 转发。不要用它积累新进度。传输上限为单帧 1 MiB，单次文件读取还须扣除协议开销。服务端空闲超时约 30 秒，尚未做长时间或休眠恢复测试。

## 本地复现

使用配对的 HMDeck 开发分支及其 patches/unity-session，基线为 b999bf80。该补丁只保留在 HMDeck 本地。先在 HMDeck 的临时构建目录应用该补丁，按原签名构建。此处不包含 HMDeck、Valve SDK、账号数据或第三方二进制。

在本项目根目录运行以下命令。HMDECK 指向本地 HMDeck 根目录，PROTON 指向其 steam_bridge_sdk.lock.json 所指定的 Proton 源码根目录。脚本离线校验头文件及双方方法表，在 .local/dave-bridge 下生成构建依赖。

```sh
python3 native/steam/prepare.py "$HMDECK" "$PROTON" --clang /usr/bin/clang++
git apply --check native/steam/launcher.patch
git apply native/steam/launcher.patch
node --test tools/test-runtime-plan.mjs tools/test-steam.mjs
```

按原流程构建启动器调试包。安装匹配的两个包后从戴夫卡片点「原生 + Steam 只读」。独立入口「Steam 启动」仍走 HMDeck 默认运行方式。不要把它用作原生验证。

实验结束后可用 `git apply -R native/steam/launcher.patch` 移除配套改动并重新构建。设备恢复需要分别同签名覆盖两个原包，保留应用数据。
