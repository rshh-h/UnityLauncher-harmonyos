/// Same interface as upstream, with the translator linked to the conversion process.
pub struct Translator {
    pub crashes: usize,
}

extern "C" {
    fn oh_translate(
        stages: *const *const u8,
        sizes: *const usize,
        n: usize,
        flags: u32,
        data: *mut std::ffi::c_void,
        emit: extern "C" fn(*mut std::ffi::c_void, *const u8, usize),
    ) -> bool;
}

extern "C" fn receive(out: *mut std::ffi::c_void, data: *const u8, len: usize) {
    unsafe {
        let text = std::slice::from_raw_parts(data, len);
        (*out.cast::<Vec<String>>()).push(String::from_utf8_lossy(text).into_owned());
    }
}

impl Translator {
    pub fn new(_: Option<String>) -> Result<Translator, String> {
        Ok(Self { crashes: 0 })
    }
    pub fn close(&mut self) {}
    pub fn translate(
        &mut self,
        stages: &[Vec<u8>],
        flags: Option<u32>,
    ) -> Result<Vec<String>, Unsupported> {
        let data: Vec<_> = stages.iter().map(Vec::as_ptr).collect();
        let lengths: Vec<_> = stages.iter().map(Vec::len).collect();
        let mut result = Vec::new();
        let ok = unsafe {
            oh_translate(
                data.as_ptr(),
                lengths.as_ptr(),
                data.len(),
                flags.unwrap_or(FLAGS),
                (&mut result as *mut Vec<String>).cast(),
                receive,
            )
        };
        if ok && result.len() == stages.len() {
            Ok(result)
        } else {
            Err(Unsupported(
                result.pop().unwrap_or_else(|| "HLSLcc failed".into()),
            ))
        }
    }
}
