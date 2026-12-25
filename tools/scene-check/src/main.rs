// Compare player serialization schemas against actual PC and converted objects.
// Use on small bootstrap files, not full games. No file is modified.
use std::{collections::BTreeMap, env, path::Path, sync::Arc};
use unityfs::{ClassDb, DataFile, Options};

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let args: Vec<_> = env::args_os().skip(1).collect();
    if !(1..=2).contains(&args.len()) {
        return Err("scene-check SOURCE [PACKED]".into());
    }
    let opts = Options {
        db: Some(Arc::new(ClassDb::default_db()?)),
        ..Default::default()
    };
    let source = &DataFile::open(Path::new(&args[0]), &opts)?.sf;
    let packed = args
        .get(1)
        .map(|p| DataFile::open(Path::new(p), &opts))
        .transpose()?;
    let mut failures = BTreeMap::new();
    let mut changed = BTreeMap::new();
    let mut skipped = 0;
    for object in &source.objects {
        let id = object.path_id;
        let class = source.class_name(object);
        if let Some(file) = &packed {
            if source.original_bytes(id)? != file.sf.original_bytes(id)? {
                *changed.entry(class.clone()).or_insert(0) += 1;
            }
        }
        // Without the game's managed type information only the common header is known.
        if class == "MonoBehaviour" {
            skipped += 1;
            continue;
        }
        let failure = source.read_typetree(id).err().map(|e| e.to_string());
        if let Some(file) = &packed {
            let after = file.sf.read_typetree(id).err().map(|e| e.to_string());
            if failure != after {
                println!("changed read result {class} id={id} {failure:?} -> {after:?}");
            }
        }
        if let Some(e) = failure {
            let count = failures.entry(class.clone()).or_insert(0);
            *count += 1;
            if *count == 1 {
                println!("{class} first id={id} {e}");
            }
        }
    }
    println!(
        "objects={} skipped_scripts={skipped} incompatible={failures:?}",
        source.objects.len()
    );
    if let Some(file) = packed {
        println!(
            "packed_objects={} changed_bytes_by_class={changed:?}",
            file.sf.objects.len()
        );
    }
    Ok(())
}
