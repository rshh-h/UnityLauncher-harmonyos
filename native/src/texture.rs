//! Expand one unsupported desktop color mip at upload time. The player keeps
//! the compressed source, including readable textures and streamed bundles.
use std::ffi::c_void;
use texcodec::decode::{parse_image_data, tf};

fn rgba(format: u32, width: usize, height: usize, src: &[u8]) -> Option<Vec<u8>> {
    let kind = match format {
        0x83f0 | 0x83f1 | 0x8c4c | 0x8c4d => tf::DXT1,
        0x83f2 | 0x8c4e => tf::DXT3,
        0x83f3 | 0x8c4f => tf::DXT5,
        0x8e8c | 0x8e8d => tf::BC7,
        _ => return None,
    };
    // The version parameter only affects Crunch containers. GLES gets raw blocks.
    let mut px = parse_image_data(src, width, height, kind, [0, 0]).ok()?.px;
    if matches!(format, 0x83f0 | 0x8c4c) {
        for alpha in px.iter_mut().skip(3).step_by(4) {
            *alpha = 255;
        }
    }
    Some(px)
}

// The upload callback consumes the pixels synchronously while the Vec is live.
#[no_mangle]
pub unsafe extern "C" fn upload_color_blocks(
    format: u32,
    width: usize,
    height: usize,
    data: *const u8,
    len: usize,
    context: *const c_void,
    upload: extern "C" fn(*const c_void, *const u8),
) -> bool {
    let Some(px) = rgba(format, width, height, std::slice::from_raw_parts(data, len)) else {
        return false;
    };
    upload(context, px.as_ptr());
    true
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn block_edges_and_color_space_preserve_rgba() {
        let red = [0, 248, 0, 0, 0, 0, 0, 0];
        for format in [0x83f1, 0x8c4d] {
            assert_eq!(
                rgba(format, 3, 1, &red).unwrap(),
                [255, 0, 0, 255].repeat(3)
            );
        }
        let mut dxt5 = [0; 16];
        dxt5[0] = 76;
        dxt5[8..].copy_from_slice(&red);
        assert_eq!(rgba(0x8c4f, 1, 1, &dxt5).unwrap(), [255, 0, 0, 76]);
        assert!(rgba(0x8c4f, 5, 4, &dxt5).is_none());
        assert!(rgba(0x8058, 1, 1, &red).is_none());
    }
}
