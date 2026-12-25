# 奥日 · Unity 双向调用实验

这组工具给 Steam 5845748 和 Unity 2018.4.24f1 做一次隔离的原生启动实验。只在本机处理玩家提供的副本。正常启动器不会构建或分发这组工具和生成库。

## 构建

在项目根目录按[前置实验](../ori-reuse/README.md)准备两个参考项目、固定版本的框架、编译工具、签名环境以及自己的游戏输入。还需要同一版官方 Android 支持包 `.local/unity-2018.4.24f1.pkg` 和主工程的 Rust 依赖缓存。先备份当前签名包。实验目录会包含本机签名配置，禁止提交或分享。

```bash
bash tools/ori-reuse/build.sh attach
bash tools/ori-reuse/build.sh full
bash tools/ori-unity/prepare.sh
bash tools/ori-unity/core.sh
bash tools/ori-unity/link.sh full
bash tools/ori-unity/hap.sh full
```

- 两次重编译沿用 Poco 的选择集和全量翻译器，有这两份目标文件可以直接从第三步开始。生成库需要开发机编译及同签名打包。保留原启动器的代码路径。
- `prepare.sh` 只在新建的 `.local/ori/bridge/project` 应用 [trial.patch](trial.patch)。`core.sh` 编译资源转换器。`link.sh` 把重编译表和 [bridge.c](bridge.c) 链接成原生库，生成可被播放器查找的 210 个入口。用 `attach` 参数只验证初始化，缺少运行完整游戏方法需要的代码。
- `hap.sh` 在 `.local/ori/bridge/` 下生成签名 HAP，核对包内 ARM64 库与输入的 ELF 节。命令不安装应用。只用调试包在专用设备测试，确保当前没有其他游戏会话。用同一签名覆盖安装，不卸载。

## 真机复测

选择已导入构建 ID 前缀为 `e0f49bea` 的目标，点击「原生启动」。第一次从发行目录复制数据、转换图形设置和着色器、打包及校验。打包失败后可对已转换的副本重试。只读取目标构建，所有资源和临时 User 写入应用缓存下 `<构建 ID>/OriUnityTrial`。真机需要给源副本、中间输出及约 11.1 GiB 资源包留出空间。

从应用私有缓存保存 `assets-<构建 ID>.log` 和 `<构建 ID>/Player/game.log`。用 `python3 tools/ori-unity/check.py <游戏日志文件>` 检查同一进程里的绑定、调用、回调地址和装箱结果。单独看 `eglSwapBuffers OK`、引擎错误、屏幕和输入响应。双向诊断通过后，程序仍可在后续启动中止。

退出实验会话后在目标卡片点击「清理本轮实验」，核实缓存目录已移除。用备份签名包覆盖恢复，核对应用版本、游戏库、原件和原有存档目录。清除开发机的临时工程、输入副本、翻译产物和实验包。只提交代码和去掉本机信息的诊断结果。
