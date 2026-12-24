use std::{env, fs, process};
use unity_harmony::scan;

// Only the headers inspected by the scanner. No game files or executable code.
fn pe(machine: u16) -> [u8; 70] {
    let mut bytes = [0; 70];
    bytes[..2].copy_from_slice(b"MZ");
    bytes[0x3c] = 64;
    bytes[64..68].copy_from_slice(b"PE\0\0");
    bytes[68..].copy_from_slice(&machine.to_le_bytes());
    bytes
}

#[test]
fn windows_il2cpp_requires_matching_native_code_and_metadata() -> std::io::Result<()> {
    let root = env::temp_dir().join(format!("unity-il2cpp-{}", process::id()));
    let data = root.join("Sample_Data");
    let metadata = data.join("il2cpp_data/Metadata/global-metadata.dat");
    fs::create_dir_all(metadata.parent().unwrap())?;
    let mut header = [0; 64];
    header[11] = 17;
    header[20..31].copy_from_slice(b"2018.4.24f1");
    fs::write(data.join("globalgamemanagers"), header)?;
    let x64 = pe(0x8664);
    fs::write(root.join("Sample.exe"), x64)?;
    fs::write(root.join("UnityPlayer.dll"), x64)?;
    let code = root.join("GameAssembly.dll");
    fs::write(&code, x64)?;
    assert!(scan(&root)["games"].as_array().unwrap().is_empty());
    fs::write(&metadata, [0xaf, 0x1b, 0xb1, 0xfa, 24, 0, 0, 0])?;
    let result = scan(&root);
    let game = &result["games"][0];
    assert_eq!(game["unity"], "2018.4.24f1");
    assert_eq!(game["backend"], "il2cpp");
    assert_eq!(game["arch"], "x86_64");
    assert_eq!(game["managed"], 0);
    fs::write(&metadata, b"changed")?;
    assert_ne!(game["id"], scan(&root)["games"][0]["id"]);
    fs::write(&code, pe(0x14c))?;
    assert!(scan(&root)["errors"][0].as_str().unwrap().contains("GameAssembly"));
    fs::remove_dir_all(root)
}

#[test]
fn windows_mono_layouts() -> std::io::Result<()> {
    let root = env::temp_dir().join(format!("unity-scan-{}", process::id()));
    fs::create_dir(&root)?;
    let data = root.join("Sample_Data");
    let legacy = data.join("Mono/EmbedRuntime/mono.dll");
    let modern = root.join("MonoBleedingEdge/EmbedRuntime/mono-2.0-bdwgc.dll");
    fs::create_dir_all(data.join("Managed"))?;
    fs::create_dir_all(legacy.parent().unwrap())?;
    fs::create_dir_all(modern.parent().unwrap())?;
    let mut header = [0; 64];
    header[11] = 17;
    header[20..30].copy_from_slice(b"2017.4.9f1");
    fs::write(data.join("globalgamemanagers"), header)?;
    for name in ["mscorlib", "UnityEngine.CoreModule", "Assembly-CSharp"] {
        fs::write(data.join(format!("Managed/{name}.dll")), b"MZ")?;
    }
    let x64 = pe(0x8664);
    fs::write(root.join("Sample.exe"), x64)?;
    fs::write(root.join("UnityPlayer.dll"), x64)?;
    assert!(scan(&root)["games"].as_array().unwrap().is_empty());
    fs::write(&legacy, pe(0x14c))?;
    assert!(scan(&root)["errors"][0].as_str().unwrap().contains("架构"));
    fs::write(&legacy, x64)?;
    let game = &scan(&root)["games"][0];
    assert_eq!(game["backend"], "mono");
    assert_eq!(game["unity"], "2017.4.9f1");
    assert_eq!(game["hasAssetBundles"], false);
    fs::create_dir_all(data.join("StreamingAssets/AssetBundles"))?;
    assert_eq!(scan(&root)["games"][0]["hasAssetBundles"], true);
    fs::write(root.join("GameAssembly.dll"), x64)?;
    assert!(scan(&root)["errors"][0]
        .as_str()
        .unwrap()
        .contains("同时发现 Mono 和 IL2CPP"));
    fs::remove_file(root.join("GameAssembly.dll"))?;
    fs::write(&modern, x64)?;
    assert!(scan(&root)["errors"][0]
        .as_str()
        .unwrap()
        .contains("两套 Mono"));
    fs::remove_file(legacy)?;
    assert_eq!(scan(&root)["games"][0]["backend"], "mono");
    fs::remove_dir_all(root)
}
