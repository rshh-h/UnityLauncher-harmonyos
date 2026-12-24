mod catalog;
mod prepare;
mod texture;
use check::{asm, route};
use serde_json::{json, Value};
use sha2::{Digest, Sha256};
use std::ffi::{c_char, CStr, CString};
use std::fs::{self, File};
use std::io::{self, Read};
use std::path::{Path, PathBuf};

fn fingerprint(path: &Path) -> Result<String, String> {
    let mut f = File::open(path).map_err(|_| format!("缺少或无法读取 {}", path.display()))?;
    let mut hash = Sha256::new();
    io::copy(&mut f, &mut hash).map_err(|e| e.to_string())?;
    Ok(format!("{:x}", hash.finalize()))
}

fn is_dll(path: &Path) -> bool {
    path.extension().is_some_and(|s| s.eq_ignore_ascii_case("dll"))
}

fn inspect(data: &Path) -> Result<Value, String> {
    let root = data.parent().ok_or("游戏路径无效")?;
    let facts = route::examine(&data.to_string_lossy());
    let name = facts.str("name");
    let unity = facts.str("unity");
    if unity.is_empty() {
        return Err("无法识别 Unity 版本，检查 globalgamemanagers".into());
    }
    let exe = facts.list("executables").iter().filter_map(|v| v.as_dict())
        .find(|v| v.str("format") == "pe").ok_or_else(|| format!("缺少有效的 {name}.exe"))?;
    let arch = exe.str("arch");
    let require_pe = |file: &str| -> Result<(), String> {
        let binary = route::binary_kind(&root.join(file).to_string_lossy());
        if binary != Some(("pe", arch.to_string())) {
            return Err(format!("缺少 {file} 或其架构与主程序不符"));
        }
        Ok(())
    };
    require_pe("UnityPlayer.dll")?;
    let app = fs::read_to_string(data.join("app.info")).unwrap_or_default();
    let title = app.lines().nth(1).map(str::trim).filter(|s| !s.is_empty()).unwrap_or(name);
    let boot = fs::read_to_string(data.join("boot.config")).unwrap_or_default();
    let guid = boot.lines().find_map(|s| s.strip_prefix("build-guid=")).unwrap_or("");
    let engine = fingerprint(&data.join("globalgamemanagers"))?;
    let mut managed = Vec::new();
    let mut scripts = Vec::new();
    let mut backend_data = Value::Null;
    let backend = facts.str("backend");
    // Older Windows players ship Mono inside the data directory.
    let modern = "MonoBleedingEdge/EmbedRuntime/mono-2.0-bdwgc.dll";
    let legacy = format!("{name}_Data/Mono/EmbedRuntime/mono.dll");
    let runtime = match (root.join(modern).is_file(), root.join(&legacy).is_file()) {
        (true, false) => Some(modern),
        (false, true) => Some(legacy.as_str()),
        (false, false) => None,
        (true, true) => return Err("同时发现两套 Mono 运行库，请选择未混合的发行目录".into()),
    };
    match backend {
        "mono" => {
            require_pe(runtime.ok_or_else(|| format!("未找到 Mono 运行库，已检查 {modern} 和 {legacy}"))?)?;
            let dir = data.join("Managed");
            for entry in fs::read_dir(&dir).map_err(|_| "无法读取 Managed")? {
                let file = entry.map_err(|e| e.to_string())?.path();
                if is_dll(&file) { managed.push(file); }
            }
            managed.sort();
            if !dir.join("mscorlib.dll").is_file() || !dir.join("UnityEngine.CoreModule.dll").is_file() {
                return Err("缺少 mscorlib.dll 或 UnityEngine.CoreModule.dll".into());
            }
            for file in &managed {
                let base = file.file_name().unwrap().to_string_lossy();
                if asm::is_platform_assembly(&base[..base.len()-4]) { continue; }
                let mut magic = [0; 2];
                File::open(file).and_then(|mut f| f.read_exact(&mut magic)).map_err(|_| format!("无法读取 {base}"))?;
                if &magic != b"MZ" { return Err(format!("程序集损坏 {base}")); }
                scripts.push(json!({"name":base,"sha256":fingerprint(file)?}));
            }
            if scripts.is_empty() { return Err("Managed 内未找到游戏程序集".into()); }
        }
        "il2cpp" => {
            if runtime.is_some() && data.join("Managed").exists() {
                return Err("同时发现 Mono 和 IL2CPP 文件，请选择未混合的发行目录".into());
            }
            require_pe("GameAssembly.dll")?;
            let md = data.join("il2cpp_data/Metadata/global-metadata.dat");
            backend_data = json!({"metadata":fingerprint(&md)?,"gameAssembly":fingerprint(&root.join("GameAssembly.dll"))?});
        }
        _ => return Err("缺少可识别的 Managed 或 IL2CPP 运行文件".into()),
    }
    let plugins: Vec<_> = facts.list("plugins").iter().filter_map(|v| v.as_dict())
        .map(|p| json!({"file":p.str("file"),"arch":p.str("arch")})).collect();
    let key = json!([engine, guid, scripts, backend_data, arch, plugins]);
    let id = format!("{:x}", Sha256::digest(key.to_string()));
    Ok(json!({
        "id":id, "title":title, "dir":root, "exe":exe.str("file"), "data":data,
        "platform":"Windows", "unity":unity, "backend":backend, "arch":arch,
        "build":guid, "version":"未知", "plugins":plugins, "managed":managed.len(),
        "scripts":scripts, "engineHash":engine, "il2cpp":backend_data,
        "hasAddressables":data.join("StreamingAssets/aa/settings.json").is_file(),
        "hasAssetBundles":data.join("StreamingAssets/AssetBundles").is_dir()
    }))
}

pub fn scan(root: &Path) -> Value {
    let mut games = Vec::new();
    let mut errors = Vec::new();
    if let Err(e) = fs::read_dir(root) {
        errors.push(format!("目录无法访问，请重新选择。{e}"));
    } else {
        let dirs = route::find_data_dirs(&root.to_string_lossy(), 2);
        if dirs.is_empty() { errors.push("未找到含 globalgamemanagers 的 Unity 数据目录".to_string()); }
        for data in dirs {
            match inspect(Path::new(&data)) {
                Ok(game) => games.push(game),
                Err(e) => errors.push(format!("{} · {e}", Path::new(&data).file_name().unwrap_or_default().to_string_lossy())),
            }
        }
    }
    json!({"games":games, "errors":errors})
}

#[no_mangle]
pub unsafe extern "C" fn scan_library(path: *const c_char) -> *mut c_char {
    let root = PathBuf::from(CStr::from_ptr(path).to_string_lossy().as_ref());
    let report = std::panic::catch_unwind(|| scan(&root))
        .unwrap_or_else(|_| json!({"games":[],"errors":["无法解析发行文件"]}));
    CString::new(report.to_string()).unwrap().into_raw()
}

#[no_mangle]
pub unsafe extern "C" fn free_report(report: *mut c_char) {
    drop(CString::from_raw(report));
}
