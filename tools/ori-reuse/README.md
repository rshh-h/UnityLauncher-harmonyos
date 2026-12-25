# 奥日 · 复用上游 IL2CPP

[真机结果](../../docs/03-windows.md#真机验证-奥日上游重编译与运行时) · [诊断摘要](../../docs/results/ori-reuse-20261225.txt)

目标是脱离 Windows 版 Unity 单独启动玩家的 GameAssembly，检查能否在鸿蒙上执行游戏自己的方法。工具只在开发机上重编译。生成库只用于本地调试，禁止放进常规安装包或仓库。正常启动器不会编译本目录。

## 准备

- 从项目根目录运行。参考项目位于同级目录 `../reference-projects/`。使用 [ori-android-poco](https://github.com/relampin/ori-android-poco/tree/1465c08ba6cb7594507b2fb5a9ec6e71da1b84e2) 的原始检出，保持只读。WotW-Recomp 用于核对构建和模块地址。没有运行其 macOS 脚本。
- 在 `.local/ori/recomp-check/` 准备两项上游共用的 [Recomp-Framework](https://github.com/MathiasKowoll/Recomp-Framework/tree/8b677007b1b1f351e726f93c30b4506c3eff7a66)。需要 `tools/pe.py`、`tools/recomp64.py`、`runtime/cpu.h`、`runtime/tables.h`、`runtime/rt.h`。构建校验[五份摘要](framework.sha256)。在该目录的 `.venv` 安装 capstone 5.0.6、lief 0.16.6 和 unicorn 2.1.4。实测 Apple Silicon，Python 3.9，DevEco Studio SDK 26，LLVM 15。
- 先按[主工程说明](../../launcher/README.md)准备签名、原生依赖和 2018.4.24f1 ARM64 播放器。备份测试前的签名包。将自己的 Steam 构建 5845748 中的 `GameAssembly.dll` 和 `global-metadata.dat` 复制到本机忽略路径 `.local/ori/reuse/input/`。真机使用已导入的相同构建。测试目录需独立，实测临时占用约 17 GiB。

## 开发机构建

```bash
bash tools/ori-reuse/build.sh attach
bash tools/ori-reuse/build.sh full
bash tools/ori-reuse/package.sh
```

1. [translate.py](translate.py) 给 Poco 的 `build` 和 `boot` 配置鸿蒙编译器及本机路径。先运行上游 `assembly.py --verified --compile-only`，再运行 `bulk_assembly.py`。后者基于前者的 2,190 项选择，重新生成完整函数表，不链接首批的 `pending.c`。只测第一步时可以在 attach 后直接打包。
2. [prepare.py](prepare.py) 在忽略目录组装 `runtime.inc`。保留上游重定位、线程、调度、内存和文件模型。共享代码中的 Windows Unity 和 DirectX 启动路径一旦被调用就中止。空布局和配置头表示本实验未提供 Windows 播放器、引擎资源或本地化快照。实验堆为 128 MiB。测试专用回调仅返回当前进程号加调用次数。
3. [runtime.c](runtime.c) 仅向鸿蒙公开 `ori_test`。它读取私有目录中经 SHA-256 校验的副本，按上游地址以数据方式映射 PE 和元数据，不覆盖已有映射。每次调用从真实导出名定位目标，构造 Win64 参数和栈，调用 ARM64 代码并检查返回。没有为 Android Unity 导出一套可直接使用的 `il2cpp_*` 函数。
4. [package.sh](package.sh) 复制最小调试工程到忽略目录 `demo/`，在副本应用 [trial.patch](trial.patch)，只保留一个播放器。生成 `.local/ori/reuse/test.hap`。[verify.py](verify.py) 核对签名包中 ELF 的已分配且有文件内容的节，允许打包工具剥离调试信息。脚本不安装或启动游戏。

## 真机复测

在没有游戏会话时用同签名测试包覆盖安装，只点目标游戏的「加载播放器」。每次保存私有缓存 `player-<构建 ID>.log` 后再重复。两次应有不同的进程号和相同的关键行。检查 `attached`、`assemblies`、GC 后结果、游戏方法、回调和 `cleanup`。测试后用备份签名包覆盖恢复，检查游戏库、原件和存档目录。验证普通播放器日志不含 `ORI` 行。

在 `.local/ori/reuse/` 下运行 `python3 ../../../tools/ori-reuse/counts.py` 可复核指令停止点。运行 `python3 ../../../tools/ori-reuse/bindings.py input/GameAssembly.dll ../../../launcher/entry/src/main/resources/rawfile/players/2018.4.24f1/libunity.so` 可比对名称。仅保留测试摘要，清理专用实验目录内的游戏副本、派生代码、调试包和包含本地签名配置的临时工程。
