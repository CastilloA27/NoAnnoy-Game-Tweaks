//! Compiles NoAnnoy: its own front end and the five parts from their folders. No C++ runtime: only libc and libm.
const PARTS: [(&str, &str, &[&str]); 5] = [
    ("leonida-senses", "senses", &["senses_core.cpp", "outline_gpu.cpp"]),
    ("seamless-radio", "radio", &["radio_core.cpp"]),
    ("well-fed", "food", &["wellfed_core.cpp"]),
    ("bret-buys-it-all", "bret", &[]),
    ("no-raid-cops", "raids", &["raid_core.cpp"]),
];

fn cpp() -> cc::Build {
    let mut build = cc::Build::new();
    build
        .cpp(true)
        .cpp_link_stdlib(None)
        .std("c++17")
        .opt_level(2)
        .debug(false)
        .extra_warnings(true)
        .include("../leonida-senses/vendor/pengvin")
        .flag("-fvisibility=hidden")
        .flag("-fno-exceptions")
        .flag("-fno-rtti")
        .flag("-fno-threadsafe-statics");
    build
}

fn main() {
    println!("cargo::rerun-if-changed=src");
    let version = std::env::var("CARGO_PKG_VERSION").expect("cargo sets the version");
    let version = format!("\"{version}\"");
    cpp().define("MOD_VERSION", version.as_str()).file("src/noannoy.cpp").compile("noannoy_front");
    for (folder, name, cores) in PARTS {
        println!("cargo::rerun-if-changed=../{folder}/src");
        cpp()
            .define("MOD_VERSION", version.as_str())
            .define("mod_entry", format!("{name}_entry").as_str())
            .file(format!("../{folder}/src/pengvin_mod.cpp"))
            .files(cores.iter().map(|core| format!("../{folder}/src/{core}")))
            .compile(&format!("noannoy_{name}"));
    }
    println!("cargo::rustc-cdylib-link-arg=-Wl,-z,defs");
    println!("cargo::rustc-cdylib-link-arg=-lm");
}
