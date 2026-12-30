//! Maintainer tool. Record public installer offsets, never the assemblies.
use pkgzip::nsis::Nsis;
use serde_json::json;
use std::collections::BTreeMap;

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let url = std::env::args().nth(1).ok_or("expected installer URL")?;
    let nsis = Nsis::open(&url, Box::new(|s| eprintln!("{s}"))).map_err(|e| format!("{e:?}"))?;
    let (base, chunked, solid) = nsis.layout();
    let mut files = BTreeMap::new();
    for (path, offset, size) in nsis.files().map_err(|e| format!("{e:?}"))? {
        if let Some((_, name)) = path.split_once("MonoBleedingEdge/lib/mono/unityjit-linux/") {
            if !name.contains('/') && name.ends_with(".dll") && size > 0 {
                files.insert(name.to_string(), (base + offset, size));
            }
        }
    }
    if !files.contains_key("mscorlib.dll") {
        return Err("missing JIT profile".into());
    }
    println!(
        "{}",
        json!({"solid":solid, "chunked":chunked, "files":files, "url":url})
    );
    Ok(())
}
