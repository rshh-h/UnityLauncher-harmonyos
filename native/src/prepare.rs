use crate::{c_char, fingerprint, CStr, CString};
use androiddata::winbcl::{assembly_version, is_class_library, is_win32_profile};
use serde_json::{json, Value};
use std::{fs, path::Path};

fn select_profile(player: &Path, pack: &Path) -> Result<(), Box<dyn std::error::Error>> {
    let dst = pack.join("Managed");
    let bcl = player.join("Bcl");
    // Older cross-platform class libraries can have the same CLI version
    // but require internal calls absent from the embedded Mono runtime.
    if fingerprint(&dst.join("mscorlib.dll"))? == fingerprint(&bcl.join("mscorlib.dll"))? {
        return Ok(());
    }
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
    // Replace the core library last, so that interrupted upgrades are retried.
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

// Some Steam builds retain a Galaxy entry in MonoManager after the publisher
// removed that SDK. Preserve missing-dependency errors for actual references.
fn stale_galaxy_entry(data: &Path) -> bool {
    let managed = data.join("Managed");
    if !data.join("Plugins/CSteamworks.dll").is_file() || managed.join("GalaxyCSharp.dll").exists() {
        return false;
    }
    let Ok(mut files) = fs::read_dir(managed) else { return false };
    files.all(|entry| {
        let Ok(entry) = entry else { return false };
        !super::is_dll(&entry.path()) || androiddata::clrmeta::Assembly::open(entry.path())
            .and_then(|asm| asm.assembly_refs())
            .is_ok_and(|refs| !refs.iter().any(|name| name.eq_ignore_ascii_case("GalaxyCSharp")))
    })
}

fn prepare(params: &str) -> Result<String, Box<dyn std::error::Error>> {
    // The launcher owns routing. The converter validates the requested format and files.
    let request: Value = serde_json::from_str(params)?;
    let root = Path::new(request["root"].as_str().ok_or("缺少转换目录")?);
    let bundle = request["bundleName"].as_str().ok_or("缺少宿主包名")?;
    if bundle.is_empty() || !bundle.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'.' || b == b'_') {
        return Err("宿主包名无效".into());
    }
    let reuse = request["reuse"].as_bool().ok_or("缺少资源复用标记")?;
    let streaming = match request["streamingAssets"].as_str() {
        Some(mode @ ("loose" | "obb")) => mode,
        _ => return Err("资源布局无效".into()),
    };
    let graphics_api = match request["graphicsApi"].as_str() {
        Some("GLES3") => 11,
        _ => return Err("不支持的图形接口".into()),
    };
    let game = root.join("Source/Game_Data");
    let player = root.join("AndroidPlayer");
    let out = root.join("Output");
    let pack = root.join("Package");
    let config = root.join("config.json");
    let version = androiddata::android_data::player_version(&player.to_string_lossy())
        .ok_or("播放器版本缺失")?;
    let source = request["unityVersion"].as_str().ok_or("游戏版本缺失")?;
    if request["playerVersion"] != version.to_string() {
        return Err("播放器版本与运行计划不符".into());
    }
    let ready = pack.join("ready-4.json");
    if reuse {
        let record: Value = serde_json::from_slice(&fs::read(&ready)?)?;
        let sizes = record["archives"].as_object().ok_or("资源包记录不完整")?;
        if record["unity"] != version.to_string()
            || record["bundleName"] != bundle
            || !sizes.contains_key("Game.apk")
            || sizes.iter().any(|(file, size)| {
                fs::metadata(pack.join(file)).map(|m| m.len()).ok() != size.as_u64()
            })
            || !pack.join("Managed/mscorlib.dll").is_file()
        {
            return Err("已准备的数据包发生变化，请重新生成".into());
        }
        select_profile(&player, &pack)?;
        if streaming == "loose" && !pack.join(crate::catalog::READY).exists() {
            crate::catalog::finish(&pack)?;
        }
        return Ok(format!("通过 · 已复用 Unity {version} 资源包"));
    }
    // Publish a converted package and its matching readiness marker together.
    // Only these derived directories are swapped. User/ stays outside both.
    let active = pack;
    let pack = root.join("Package.next");
    let previous = root.join("Package.previous");
    let db = game.join("Managed/Assembly-CSharp.dll");
    let before = if db.exists() {
        Some(fingerprint(&db)?)
    } else {
        None
    };

    let settings = json!({
        "steps": ["shaders", "settings", "audio"],
        "settings": {"graphics_apis": [graphics_api]},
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
    let mut argv = [
        "--src",
        &cli.data,
        "--pkg",
        &player.to_string_lossy(),
        "--out",
        &out.to_string_lossy(),
        "--name",
        "Game",
        "--package",
        bundle,
        "--mono64",
        "--streaming-assets",
        streaming,
        "--pack",
        "all",
        "--zip-dir",
        &pack.to_string_lossy(),
    ]
    .map(str::to_string).to_vec();
    // The ARM64 bridge runs a 4.x profile. Supply framework DLLs at pack time
    // so the archived data and the child process use the same assembly set.
    if androiddata::android_data::dotnet_level(&cli.data) == Some(2) {
        let profile = player.join("Bcl");
        for name in port::config::MONO64_CLASSLIBS {
            let path = profile.join(name);
            if !path.is_file() {
                return Err(format!("旧版 Mono 需要 4.x 类库 {name}").into());
            }
            argv.push("--managed-file".into());
            argv.push(path.to_string_lossy().into_owned());
        }
    }
    if stale_galaxy_entry(&game) {
        argv.extend(["--drop-missing-assembly".into(), "GalaxyCSharp.dll".into()]);
    }
    androiddata::android_data_main(&argv).map_err(|e| format!("打包失败 {e:?}"))?;
    let manifest_path = pack.join("android_package.json");
    let mut manifest: Value = serde_json::from_slice(&fs::read(&manifest_path)?)?;
    if manifest["scripting"] != "mono"
        || manifest["abi"] != "arm64-v8a"
        || manifest["unity_version"] != source
        || manifest["streaming_assets"]["mode"].as_str().unwrap_or("obb") != streaming
    {
        return Err("生成的数据包与播放器不匹配".into());
    }
    // PortMaster records the source release for same-line migrations.
    manifest["player_version"] = json!(version.to_string());
    fs::write(manifest_path, serde_json::to_vec(&manifest)?)?;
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
        pack.join("ready-4.json"),
        json!({"unity":version.to_string(), "archives": sizes, "bundleName": bundle}).to_string(),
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
pub unsafe extern "C" fn convert_game(params: *const c_char) -> *mut c_char {
    let request = CStr::from_ptr(params).to_string_lossy();
    let result = std::panic::catch_unwind(|| prepare(&request))
        .unwrap_or_else(|_| Err("转换中断，请检查应用日志".into()));
    let reply = match result {
        Ok(message) => format!("OK {message}"),
        Err(error) => format!("ERROR 资源转换失败 · {error}"),
    };
    CString::new(reply.replace(['\r', '\n', '\0'], " "))
        .unwrap()
        .into_raw()
}
