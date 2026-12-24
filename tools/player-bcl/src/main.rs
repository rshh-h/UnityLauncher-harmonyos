//! Extract the portable Unity class library profile, without installing the editor.
use pkgzip::nsis::Nsis;
use serde_json::Value;
use sha2::{Digest, Sha256};
use std::{env, fs, path::PathBuf};

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let v = env::args().nth(1).ok_or("需要 Unity 版本")?;
    let local = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../.local");
    if !v.bytes().all(|c| c.is_ascii_alphanumeric() || c == b'.') {
        return Err("Unity 版本无效".into());
    }
    let record = local.join(format!("unity-{v}.json"));
    if !record.is_file() {
        fs::create_dir_all(&local)?;
        let uri = format!(
            "https://services.api.unity.com/unity/editor/release/v1/releases?version={v}&limit=1"
        );
        let bytes = pkgzip::http::fetch(&uri).map_err(|e| format!("{e:?}"))?;
        fs::write(&record, bytes)?;
    }
    let api: Value = serde_json::from_slice(&fs::read(record)?)?;
    let release = &api["results"][0];
    if release["version"] != v {
        return Err("版本不匹配".into());
    }
    let url = release["downloads"]
        .as_array()
        .unwrap()
        .iter()
        .find(|d| d["platform"] == "WINDOWS" && d["architecture"] == "X86_64")
        .and_then(|d| d["url"].as_str())
        .ok_or("无 Windows x64 安装源")?;
    if !url.starts_with("https://download.unity3d.com/download_unity/") {
        return Err("未知下载源".into());
    }
    let installer = env::args().nth(2).unwrap_or_else(|| url.into());
    if installer != url && !std::path::Path::new(&installer).is_file() {
        return Err("可选参数应为本机已有的 Unity 安装文件".into());
    }
    let mut archive =
        Nsis::open(&installer, Box::new(|s| eprintln!("{s}"))).map_err(|e| format!("{e:?}"))?;
    // Before 2021.2 Unity shipped a single cross-platform JIT profile.
    let files = archive.files().map_err(|e| format!("{e:?}"))?;
    let profile = ["unityjit-linux", "unityjit"]
        .into_iter()
        .find(|name| {
            let marker = format!("MonoBleedingEdge/lib/mono/{name}/mscorlib.dll");
            files.iter().any(|(path, _, _)| path.ends_with(&marker))
        })
        .ok_or("未找到 Mono 基础类库")?;
    let prefix = format!("MonoBleedingEdge/lib/mono/{profile}/");
    let dir = local.join(format!("engine-{v}/{profile}"));
    fs::create_dir_all(&dir)?;
    let mut selected = Vec::new();
    for (path, off, _) in files {
        let Some((_, name)) = path.split_once(&prefix) else {
            continue;
        };
        if !name.ends_with(".dll") || name.contains('/') {
            continue;
        }
        selected.push((name.to_owned(), off));
    }
    selected.sort_by_key(|(_, offset)| *offset);
    eprintln!("{profile}: {} assemblies", selected.len());
    for (name, offset) in selected {
        let path = dir.join(&name);
        if path.exists() {
            continue;
        }
        let bytes = archive.extract(offset).map_err(|e| format!("{e:?}"))?;
        if !bytes.starts_with(b"MZ") {
            return Err(format!("无效的程序集 {name}").into());
        }
        fs::write(path, &bytes)?;
        println!("{:x}  {name}", Sha256::digest(&bytes));
    }
    Ok(())
}
