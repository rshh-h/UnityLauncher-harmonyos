//! Publish the real compressed sizes of converted, local Addressables bundles.
//! PortMaster already regenerates the CRC and normalizes RuntimePath in its catalog.
use androiddata::streaming::{b64decode, b64encode};
use serde_json::{json, Value};
use std::{collections::BTreeMap, fs, path::Path};

type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;
const RUNTIME: &str = "{UnityEngine.AddressableAssets.Addressables.RuntimePath}/";

fn word(src: &[u8]) -> usize {
    u32::from_le_bytes(src[..4].try_into().unwrap()) as usize
}

// Each entry stores an offset into the extra-data blob. Rebuild in old offset
// order so a size gaining or losing digits relocates all later records once.
fn update(catalog: &mut Value, dir: &Path) -> Result<usize> {
    let ids = catalog["m_InternalIds"].as_array().ok_or("缺少资源标识")?;
    let mut entries = b64decode(
        catalog["m_EntryDataString"]
            .as_str()
            .ok_or("缺少资源索引")?,
    )?;
    let extra = b64decode(
        catalog["m_ExtraDataString"]
            .as_str()
            .ok_or("缺少资源属性")?,
    )?;
    if entries.len() < 4 || entries.len() != 4 + 28 * word(&entries) {
        return Err("不支持的 Addressables 索引".into());
    }
    let mut offsets = BTreeMap::<usize, Vec<usize>>::new();
    for (i, row) in entries[4..].chunks_exact(28).enumerate() {
        let offset = word(&row[16..]);
        if offset != u32::MAX as usize {
            offsets.entry(offset).or_default().push(4 + 28 * i);
        }
    }
    let mut count = 0;
    let mut next = Vec::with_capacity(extra.len());
    let mut last = 0;
    for (offset, rows) in offsets {
        next.extend_from_slice(extra.get(last..offset).ok_or("无效的资源偏移")?);
        let new_offset = u32::try_from(next.len())?.to_le_bytes();
        let mut size = None;
        for row in rows {
            entries[row + 16..row + 20].copy_from_slice(&new_offset);
            let Some(id) = ids.get(word(&entries[row..])).and_then(Value::as_str) else {
                continue;
            };
            let Some(rel) = id.strip_prefix(RUNTIME) else {
                continue;
            };
            if !rel.ends_with(".bundle") || rel.split('/').any(|p| matches!(p, "" | "." | "..")) {
                continue;
            }
            let n = fs::metadata(dir.join(rel))?.len();
            if size.replace(n).is_some_and(|other| other != n) {
                return Err("不同大小的资源共用同一条属性".into());
            }
        }
        last = offset;
        let Some(size) = size else {
            continue;
        };
        if extra.get(offset) != Some(&7) {
            continue;
        } // JsonObject, two short type names + UTF-16 LE
        let mut p = offset + 1;
        for _ in 0..2 {
            p += 1 + *extra.get(p).ok_or("缺少资源类型名")? as usize;
        }
        let len = word(extra.get(p..p + 4).ok_or("缺少资源属性长度")?);
        let bytes = extra.get(p + 4..p + 4 + len).ok_or("资源属性不完整")?;
        let units: Vec<_> = bytes
            .chunks_exact(2)
            .map(|s| u16::from_le_bytes([s[0], s[1]]))
            .collect();
        let mut options: Value = serde_json::from_str(&String::from_utf16(&units)?)?;
        let Some(old) = options["m_BundleSize"].as_u64() else {
            continue;
        };
        if old == size {
            continue;
        }
        options["m_BundleSize"] = json!(size);
        let text = options.to_string();
        next.extend_from_slice(&extra[offset..p]);
        next.extend_from_slice(&u32::try_from(2 * text.encode_utf16().count())?.to_le_bytes());
        next.extend(text.encode_utf16().flat_map(u16::to_le_bytes));
        last = p + 4 + len;
        count += 1;
    }
    if count > 0 {
        next.extend_from_slice(&extra[last..]);
        catalog["m_ExtraDataString"] = json!(b64encode(&next));
        catalog["m_EntryDataString"] = json!(b64encode(&entries));
    }
    Ok(count)
}

pub fn finish(pack: &Path) -> Result<()> {
    let dir = pack.join("Game_Data/StreamingAssets/aa");
    if !dir.is_dir() {
        return Ok(());
    }
    for entry in fs::read_dir(&dir)? {
        let file = entry?.path();
        let name = file.file_name().unwrap().to_string_lossy();
        if !name.starts_with("catalog") || !name.ends_with(".json") {
            continue;
        }
        let mut c: Value = serde_json::from_slice(&fs::read(&file)?)?;
        if !c["m_EntryDataString"].is_string() {
            continue;
        }
        let count = update(&mut c, &dir)?;
        if count > 0 {
            let temp = file.with_extension("json.tmp");
            fs::write(&temp, serde_json::to_vec(&c)?)?;
            fs::rename(temp, file)?;
            println!("已写入 {count} 个转换后资源包的实际长度");
        }
    }
    Ok(())
}
