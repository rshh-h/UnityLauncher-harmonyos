//! Publish the sizes and enabled CRCs of the final local Addressables bundles.
//! Shader conversion can change the payload before PortMaster sees the original CRC.
use androiddata::streaming::{b64decode, b64encode, bundle_crc};
use serde_json::{json, Value};
use std::{collections::BTreeMap, fs, path::Path};
use unityfs::bundle::{pack_file, Bundle, PackHeader, PackNode};
use unityfs::platform::MiniBundle;

type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;
const RUNTIME: &str = "{UnityEngine.AddressableAssets.Addressables.RuntimePath}/";
pub const READY: &str = "addressables-v2";

fn word(src: &[u8]) -> usize {
    u32::from_le_bytes(src[..4].try_into().unwrap()) as usize
}

// Android's VideoPlayer needs a file descriptor plus an offset into raw data.
// Only repack compressed UnityFS bundles with a streamed MP4 or WebM resource.
fn prepare_video(path: &Path) -> Result<()> {
    let Ok(header) = MiniBundle::open(path) else {
        return Ok(());
    };
    if !header.blocks.iter().any(|b| b[2] & 0x3f != 0) {
        return Ok(());
    }
    let mut video = false;
    for (offset, size, _, name) in &header.nodes {
        if !name.ends_with(".resource") || *size < 8 || *offset < 0 {
            continue;
        }
        let head = header.read_plain(&mut fs::File::open(path)?, *offset as u64, 8)?;
        if head.get(4..) == Some(b"ftyp") || head.starts_with(b"\x1a\x45\xdf\xa3") {
            println!("视频资源 {name}，原包 {} 字节", header.size);
            video = true;
            break;
        }
    }
    if !video {
        return Ok(());
    }
    let bundle = Bundle::open(path)?;
    // pack_file writes one contiguous block. Keep every byte covered by the
    // catalog CRC, including the order and offsets of all non-video nodes.
    let mut offset = 0;
    let mut nodes = Vec::new();
    for (i, n) in bundle.header.nodes.iter().enumerate() {
        if n.offset != offset {
            return Err("视频包节点不连续".into());
        }
        offset += n.size;
        nodes.push(PackNode {
            name: n.name.clone(),
            flags: n.flags,
            src: bundle.node(i),
        });
    }
    if offset as u64 != bundle.header.data_size() || offset > u32::MAX as i64 {
        return Err("视频包长度无法原样保留".into());
    }
    let temp = path.with_extension("bundle.tmp");
    // Directory at end so the packer streams the payload instead of buffering it.
    pack_file(&temp, &PackHeader::of(&bundle.header), &nodes, 0xc0, 0)?;
    fs::rename(temp, path)?;
    Ok(())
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
        let mut paths = Vec::new();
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
            paths.push(dir.join(rel));
        }
        last = offset;
        if paths.is_empty() {
            continue;
        }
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
        let check = options["m_Crc"].as_u64().is_some_and(|crc| crc != 0);
        let mut actual = None;
        for path in paths {
            prepare_video(&path)?;
            let size = fs::metadata(&path)?.len();
            let crc = if check {
                Some(bundle_crc(&path)?)
            } else {
                None
            };
            let facts = (size, crc);
            if actual.replace(facts).is_some_and(|prev| prev != facts) {
                return Err("不同大小或校验值的资源共用同一条属性".into());
            }
        }
        let (size, crc) = actual.unwrap();
        let resize = options["m_BundleSize"]
            .as_u64()
            .is_some_and(|old| old != size);
        if !resize && crc.is_none_or(|n| options["m_Crc"] == n) {
            continue;
        }
        if resize {
            options["m_BundleSize"] = json!(size);
        }
        if let Some(crc) = crc {
            options["m_Crc"] = json!(crc);
        }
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
            println!("已更新 {count} 条资源包长度或 CRC");
        }
    }
    // Publish only after updating all catalogs. An interrupted migration can retry.
    fs::write(pack.join(READY), [])?;
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::Arc;
    use unityfs::source::MemSource;

    #[test]
    fn catalog_checks_final_payload_even_when_size_is_unchanged() -> Result<()> {
        let dir = std::env::temp_dir();
        let name = format!("test-crc-{}.bundle", std::process::id());
        let path = dir.join(&name);
        let header = PackHeader {
            signature: "UnityFS".into(),
            format: 8,
            player: "5.x.x".into(),
            engine: "2021.3.5f1".into(),
            aligned: true,
        };
        let node = PackNode {
            name: "CAB-test".into(),
            flags: 4,
            src: Arc::new(MemSource(vec![31; 1024])),
        };
        pack_file(&path, &header, &[node], 0xc2, 2)?;
        let crc = bundle_crc(&path)?;
        let size = fs::metadata(&path)?.len();
        for initial in [1, 0, crc] {
            let options = json!({"m_BundleSize": size, "m_Crc": initial});
            let text: Vec<_> = options
                .to_string()
                .encode_utf16()
                .flat_map(u16::to_le_bytes)
                .collect();
            let mut extra = vec![7, 1, b'a', 1, b'c'];
            extra.extend((text.len() as u32).to_le_bytes());
            extra.extend(text);
            let mut entries = vec![0; 32];
            entries[0] = 1;
            let mut catalog = json!({
                "m_InternalIds": [format!("{RUNTIME}{name}")],
                "m_EntryDataString": b64encode(&entries),
                "m_ExtraDataString": b64encode(&extra)
            });
            assert_eq!(update(&mut catalog, &dir)?, usize::from(initial == 1));
            let record = b64decode(catalog["m_ExtraDataString"].as_str().unwrap())?;
            let units: Vec<_> = record[9..]
                .chunks_exact(2)
                .map(|c| u16::from_le_bytes([c[0], c[1]]))
                .collect();
            let result: Value = serde_json::from_str(&String::from_utf16(&units)?)?;
            assert_eq!(result["m_Crc"], if initial == 0 { 0 } else { crc });
            assert_eq!(update(&mut catalog, &dir)?, 0);
        }
        fs::remove_file(path)?;
        Ok(())
    }

    #[test]
    fn only_video_is_uncompressed_and_payload_crc_is_preserved() -> Result<()> {
        let header = PackHeader {
            signature: "UnityFS".into(),
            format: 8,
            player: "5.x.x".into(),
            engine: "6000.0.83f1".into(),
            aligned: true,
        };
        let path = std::env::temp_dir().join(format!("video-{}.bundle", std::process::id()));
        for (magic, video) in [
            (b"\x1a\x45\xdf\xa3webm", true),
            (b"\0\0\0 ftyp", true),
            (b"FSB5data", false),
        ] {
            let nodes = [
                PackNode {
                    name: "CAB-test".into(),
                    flags: 4,
                    src: Arc::new(MemSource(vec![0; 200_000])),
                },
                PackNode {
                    name: "CAB-test.resource".into(),
                    flags: 0,
                    src: Arc::new(MemSource(magic.repeat(256))),
                },
            ];
            pack_file(&path, &header, &nodes, 0xc2, 2)?;
            let crc = bundle_crc(&path)?;
            let old = fs::read(&path)?;
            prepare_video(&path)?;
            let new = fs::read(&path)?;
            assert_eq!(old != new, video);
            assert_eq!(crc, bundle_crc(&path)?);
            let h = MiniBundle::open(&path)?;
            assert_eq!(h.blocks.iter().all(|b| b[2] & 0x3f == 0), video);
            prepare_video(&path)?;
            assert_eq!(new, fs::read(&path)?);
        }
        fs::remove_file(path)?;
        Ok(())
    }
}
