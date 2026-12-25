# 启动场景结构检查

适用于已解包的小型 Unity 序列化文件。可只读一份，也可以比较原件与转换后的副本。在项目根目录准备好转换器依赖和 UnityPy 类型库后执行。

```bash
export PMU_TPK="$PWD/.local/unitypy-1.25.4/UnityPy/resources/lzma.tpk"
cargo run --locked --manifest-path tools/scene-check/Cargo.toml -- /path/to/level0 /path/to/converted/level0
```

按原件的对象编号读取，统计标准类型树不能完整解析的对象，报告每个类的第一个错误。提供副本时也比较原始对象字节和读取结果。两份文件需保留相同的对象编号。缺少脚本类型信息时不解析 MonoBehaviour。结果用于定位版本与定制引擎差异，不能用来判断游戏可玩或断定文件损坏。
