fn main() {
    let root = std::env::args_os().nth(1).expect("provide a game directory");
    println!("{}", unity_harmony::scan(std::path::Path::new(&root)));
}
