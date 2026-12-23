use crate::{c_char, fingerprint, CStr, CString};
use androiddata::winbcl::{assembly_version, is_class_library, is_win32_profile};
use serde_json::{json, Value};
use std::{fs, path::Path};

fn select_profile(player: &Path, pack: &Path) -> Result<(), Box<dyn std::error::Error>> {
    let dst = pack.join("Managed");
    if !is_win32_profile(&dst.to_string_lossy()) {
        return Ok(());
    }
    let bcl = player.join("Bcl");
    if is_win32_profile(&bcl.to_string_lossy()) {
        return Err("标准库仍为 Windows 版本".into());
    }
    let mut compatible = Vec::new();
    for module in fs::read_dir(&bcl)? {
        let module = module?;
        let name = module.file_name().to_string_lossy().into_owned();
        if !is_class_library(&name) || !dst.join(&name).is_file() {
            continue;
        }
        if let Some(version) = assembly_version(&module.path().to_string_lossy()) {
            if Some(version) == assembly_version(&dst.join(&name).to_string_lossy()) {
                compatible.push(name);
            }
        }
    }
    // Replace the platform marker last, so that interrupted upgrades are retried.
    compatible.sort_by_key(|s| s == "mscorlib.dll");
    if compatible.last().map(String::as_str) != Some("mscorlib.dll") {
        return Err("没有匹配的 Unix 版 mscorlib.dll".into());
    }
    for name in &compatible {
        let tmp = pack.join("assembly.tmp");
        fs::copy(bcl.join(name), &tmp)?;
        fs::rename(tmp, dst.join(name))?;
    }
    println!("已选择 {} 个 Unix 标准程序集", compatible.len());
    Ok(())
}

fn prepare(root: &Path) -> Result<String, Box<dyn std::error::Error>> {
    let game = root.join("Source/Game_Data");
    let player = root.join("AndroidPlayer");
    let out = root.join("Output");
    let pack = root.join("Package");
    let config = root.join("config.json");
    let version = androiddata::android_data::player_version(&player.to_string_lossy())
        .ok_or("播放器版本缺失")?;
    let ready = pack.join("ready-2.json");
    if ready.exists() {
        let record: Value = serde_json::from_slice(&fs::read(&ready)?)?;
        let sizes = record["archives"].as_object().ok_or("资源包记录不完整")?;
        if record["unity"] != version.to_string()
            || !sizes.contains_key("Game.apk")
            || sizes.iter().any(|(file, size)| {
                fs::metadata(pack.join(file)).map(|m| m.len()).ok() != size.as_u64()
            })
            || !pack.join("Managed/mscorlib.dll").is_file()
        {
            return Err("已准备的数据包发生变化，请重新生成".into());
        }
        select_profile(&player, &pack)?;
        return Ok(format!("通过 · 已复用 Unity {version} 资源包"));
    }
    // Publish a converted package and its matching readiness marker together.
    // Only these derived directories are swapped. User/ stays outside both.
    let active = pack;
    let pack = root.join("Package.next");
    let previous = root.join("Package.previous");
    let db = game.join("Managed/Assembly-CSharp.dll");
    let addressables = game.join("StreamingAssets/aa/settings.json").is_file();
    let before = if db.exists() {
        Some(fingerprint(&db)?)
    } else {
        None
    };

    let settings = json!({
        "steps": ["shaders", "settings", "audio"],
        "settings": {"graphics_apis": [11]},
        "shaders": {"from": ["glcore", "d3d11"], "precision": "highp"}
    });
    fs::write(&config, settings.to_string())?;
    println!("开始处理图形和声音资源，Unity {version}");
    let cli = convert::cli::Cli {
        data: game.to_string_lossy().into_owned(),
        config: config.to_string_lossy().into_owned(),
        ..Default::default()
    };
    convert::cli::run(&cli)?;
    let argv = [
        "--src",
        &cli.data,
        "--pkg",
        &player.to_string_lossy(),
        "--out",
        &out.to_string_lossy(),
        "--name",
        "Game",
        "--package",
        "com.yiyi.unitylauncher",
        "--mono64",
        "--streaming-assets",
        if addressables { "loose" } else { "obb" },
        "--pack",
        "all",
        "--zip-dir",
        &pack.to_string_lossy(),
    ]
    .map(str::to_string);
    androiddata::android_data_main(&argv).map_err(|e| format!("打包失败 {e:?}"))?;
    let manifest: Value = serde_json::from_slice(&fs::read(pack.join("android_package.json"))?)?;
    if manifest["scripting"] != "mono"
        || manifest["abi"] != "arm64-v8a"
        || manifest["unity_version"] != version.to_string()
    {
        return Err("生成的数据包与播放器不匹配".into());
    }
    let mut total = 0;
    let mut sizes = json!({});
    for key in ["apk", "main_obb", "patch_obb"] {
        if let Some(name) = manifest[key].as_str() {
            let size = fs::metadata(pack.join(name))?.len();
            if size == 0 {
                return Err(format!("空资源包 {name}").into());
            }
            sizes[name] = json!(size);
            total += size;
        }
    }
    if !pack.join("Game.apk").is_file() {
        return Err("找不到游戏主资源包".into());
    }
    let managed = pack.join("Managed");
    fs::create_dir_all(&managed)?;
    for file in fs::read_dir(out.join("Game/assets/bin/Data/Managed"))? {
        let file = file?;
        if file.file_type()?.is_file() {
            fs::copy(file.path(), managed.join(file.file_name()))?;
        }
    }
    if !managed.join("mscorlib.dll").is_file() {
        return Err("缺少 Mono 核心库".into());
    }
    if let Some(hash) = before {
        if fingerprint(&managed.join("Assembly-CSharp.dll"))? != hash {
            return Err("生成后的主程序集不符".into());
        }
    }
    select_profile(&player, &pack)?;
    crate::catalog::finish(&pack)?;
    fs::write(
        pack.join("ready-2.json"),
        json!({"unity":version.to_string(), "archives": sizes}).to_string(),
    )?;
    if active.exists() {
        fs::rename(&active, &previous)?;
    }
    if let Err(error) = fs::rename(&pack, &active) {
        if previous.is_dir() {
            fs::rename(&previous, &active)?;
        }
        return Err(error.into());
    }
    // Keep the verified package, never store persistent saves under either scratch path.
    for scratch in [root.join("Source"), out, previous] {
        if !scratch.exists() {
            continue;
        }
        if let Err(e) = fs::remove_dir_all(scratch) {
            eprintln!("工作目录清理失败 {e}");
        }
    }
    Ok(format!(
        "通过 · Unity {version} · 已准备 {} MiB 游戏数据",
        total / 1048576
    ))
}

#[no_mangle]
pub unsafe extern "C" fn convert_game(path: *const c_char) -> *mut c_char {
    let root = CStr::from_ptr(path).to_string_lossy();
    let result = std::panic::catch_unwind(|| prepare(Path::new(root.as_ref())))
        .unwrap_or_else(|_| Err("转换中断，请检查应用日志".into()))
        .unwrap_or_else(|e| format!("资源转换失败 · {e}"));
    CString::new(result.replace(['\r', '\n', '\0'], " "))
        .unwrap()
        .into_raw()
}
