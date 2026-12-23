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

## 潜水员戴夫

- 19:04 同一启动器准备 5.4 GB 副本并通过 WineHua 发起运行，日志中的路径包含本作构建前缀 b67825d84911 和 EXE 前缀 131d11bb。子进程 28937 于 19:04:03.619 建立，19:04:04.798 报告退出码 53。使用 dxvk_legacy 和 venus_broker_present。该错误在应用内外均可复现。
- 对上述副本重新核对 EXE、UnityPlayer.dll、Assembly-CSharp.dll、globalgamemanagers，四个文件与原始目录一致。
- WineHua 直接运行副本时，18:42 子进程 35620 启动后约 0.8 秒退出，返回 53。进程退出码无法单独确定根因。两个原始 EXE 的导入表均只列 UnityPlayer.dll 和 KERNEL32.dll。仅本作还包含 .bind 节。按 [Steamworks 的说明](https://partner.steamgames.com/doc/features/drm)保留商店启动和所有权检查。
- 另在本机 HMDeck 1.5.206 已登录的 Steam 客户端看到 AppID 1868140，构建 27054572。商店安装目录中的 EXE、UnityPlayer.dll、Assembly-CSharp.dll、globalgamemanagers 与下载目录逐字节相同。由 Steam 客户端启动，子进程 44600，游戏版本 v1.0.6.2144.steam。此项未通过我们的启动器发起。
- 进入序幕，空格推进对话，D 移动到船尾，长按空格进入潜水教学。使用 S 和 D 游至目标，深度从 2.9 米变化到约 8 米，出现完成对话并切到水下刀教学。鸿蒙窗口收到鼠标按下和抬起，水下刀计数仍为 0/3。适配层一条 unknown action 出现在移动阶段，未证实与按键失败的因果关系。捕获和返航待验证。

## 性能证据范围

HMDeck 画面显示输出为 3120 × 1955。船上多次可见约 15 FPS，水下教学约 24–30 FPS。仅为屏幕上的瞬时值。WineHua 的 GL-PERF 是呈现层统计。两者没有同场景、同口径的帧时间记录，不能据此比较两款游戏、两个兼容环境或原生路径的性能。多窗口同时运行期间不做性能验收。
