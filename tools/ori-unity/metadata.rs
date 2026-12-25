// The source is the player's hash-checked 2018.4 (v24) binary and metadata pair.
fn stage_il2cpp(game: &Path, folder: &Path) -> Result<(), Box<dyn std::error::Error>> {
    fn collect(root: &Path, rel: &Path, files: &mut Vec<String>) -> std::io::Result<()> {
        for e in fs::read_dir(root.join(rel))? {
            let e = e?;
            let path = rel.join(e.file_name());
            if e.file_type()?.is_dir() {
                collect(root, &path, files)?;
            } else if e.file_type()?.is_file() {
                files.push(path.to_string_lossy().into_owned());
            }
        }
        Ok(())
    }
    let md = game.join("il2cpp_data/Metadata/global-metadata.dat");
    if fingerprint(&md)? != "c3704eeaab71f0199cfda92dd209799a168bf0f9229e8eb8becd0446d52b35be" {
        return Err("IL2CPP 元数据与编译输入不符".into());
    }
    let bytes = fs::read(md)?;
    let word = |i| u32::from_le_bytes(bytes[i..i + 4].try_into().unwrap()) as usize;
    let mut names = Vec::new();
    let images = word(8 + 21 * 8);
    for row in (images..images + word(12 + 21 * 8)).step_by(40) {
        let offset = word(8 + 2 * 8) + word(row);
        let end = bytes[offset..].iter().position(|&v| v == 0).ok_or("程序集名未终止")?;
        names.push(std::str::from_utf8(&bytes[offset..offset + end])?);
    }
    fs::create_dir_all(folder.join("Data"))?;
    fs::rename(game.join("il2cpp_data"), folder.join("Data/Managed"))?;
    let mut files = Vec::new();
    collect(folder, Path::new("Data/Managed"), &mut files)?;
    let info = json!({"unity":"2018.4.24f1", "abi":"arm64-v8a","metadata_version":24,
        "files":files, "assemblies":names, "streaming_assets":"obb"});
    println!("ORI metadata assemblies={} files={}", names.len(), files.len());
    fs::write(folder.join("il2cpp.json"), serde_json::to_vec(&info)?)?;
    Ok(())
}
