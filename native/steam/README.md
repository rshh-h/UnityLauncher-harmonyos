# 原生 Steam 只读会话

主线直接编译 [client.cpp](client.cpp)。目前只对《潜水员戴夫》Windows x64 Mono、Unity 6000.0.83f1、构建 GUID `e26e9ca110a74a58b056bb5e0441be91`、AppID `1868140` 开放。此前[实验包已实机读档](../../docs/03-windows.md#真机验证-戴夫原生-steam-只读)。[主线签名包](../../docs/03-windows.md#主线原生-steam-只读与跨游戏切换)已在 MOR-M2 实测读档、对话和切换。

## 使用条件

设备端需使用配套签名、支持 `unity-session` 的 HMDeck 1.5.206 开发版，已登录并安装相同版本的 Steam 游戏。普通版客户端缺少会话服务。原生启动与原生离线启动不依赖该服务。

1. 在启动器选择「原生 + Steam 只读」。首次只读授权 HMDeck 的 `SteamLinuxARM64/library/steamapps`。核对清单、构建指纹、EXE、UnityPlayer.dll、游戏主程序集、Steamworks.NET 和 steam_api64.dll。
2. 启动器只向 HMDeck 发出 `unity-native` 请求。配套客户端沿用 `winehua.mode`、`winehua.app_id` 两个协议字段。只有收到 Steam 授权并匹配本次请求，才会交接[匿名共享内存](https://developer.huawei.com/consumer/cn/doc/harmonyOS-references/js-apis-app-ability-want/)。客户端保留凭据。启动器核对调用方、随机请求编号、AppID，等待上限 190 秒。
3. 游戏在 ARM64 子进程内运行。客户端适配层核对真实管道、用户、订阅与登录状态。单帧最大 1 MiB，文件读取还需扣除协议开销。配套服务空闲约 30 秒会超时，长时间游玩和休眠恢复待测。
4. **只读已有 Steam 存档，不保存新进度。** 批量写入、异步写入和删除返回失败，不传给客户端。成就写入、加密票据和部分回调尚未接入。

## 构建

在项目根目录执行。`HMDECK` 指向含 `patches/unity-session` 的 HMDeck 源码，配套基线 `b999bf80`。`PROTON` 指向其 `docs/linux-steam/steam_bridge_sdk.lock.json` 所指定的 Proton 源码根目录，须包含 `lsteamclient`。生成器离线核对 SDK 源文件摘要和允许调用的方法编号，输出到 `.local/steam`。更新任一端协议后重新生成。仓库不包含 SDK、第三方二进制或账号数据。

```sh
python3 native/steam/prepare.py "$HMDECK" "$PROTON" --clang /usr/bin/clang++
node --test tools/test-runtime-plan.mjs tools/test-steam.mjs
```

按[主工程流程](../../launcher/README.md)构建签名包。启动器无需再应用补丁。配套服务由 HMDeck 工程独立维护，构建启动器不会改动或安装 HMDeck。

## 开发机验证

2026-12-25 主线调试 HAP 的 SHA-256 为 `7d52727e88df379cb5a4961937e46d7ac0a70f80483617d32b47c72ee81b5848`。签名验证通过，证书与此前 MOR-M2 的调试包一致。包内有 8 个版本的 ARM64 播放器。运行计划、安装清单和会话模块通过严格类型检查，全部 29 个 Node 测试、4 组原生显示与性能测试、下方 4 种 Steam 场景通过。

以下测试用临时文件模拟会话，使用主线客户端、接口表与编码器，覆盖读取、拒绝写入与删除、无许可、离线、AppID 不符和退出回收。测试通道仅在这条命令中加入头文件路径。

```sh
c++ -std=c++17 -fsanitize=address,undefined -Itools/steam-test -I.local/steam \
  -I.local/steam/generated -I.local/steam/win-layout -Iupstream/portmaster-unity/runtime/loader \
  tools/steam-test/client.cpp -o .local/test-steam-client
for scenario in read unlicensed offline other-app; do
  .local/test-steam-client "$scenario" || exit 1
done
```

真机已完成普通原生游戏 → 只读读档与船上操作 → 原游戏离线启动。设备端未授权、版本不符及长时间运行仍待验证。
