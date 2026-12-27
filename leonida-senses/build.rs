//! Compiles the mod's C++ (src/*.cpp) into the library. It uses no C++ runtime, so the result needs only libc and libm.
fn main() {
    println!("cargo::rerun-if-changed=src");
    println!("cargo::rerun-if-changed=vendor");
    let version = std::env::var("CARGO_PKG_VERSION").expect("cargo sets the version");
    cc::Build::new()
        .cpp(true)
        .cpp_link_stdlib(None)
        .std("c++17")
        .opt_level(2)
        .debug(false)
        .extra_warnings(true)
        .include("vendor/pengvin")
        .define("MOD_VERSION", format!("\"{version}\"").as_str())
        .flag("-fvisibility=hidden")
        .flag("-fno-exceptions")
        .flag("-fno-rtti")
        .flag("-fno-threadsafe-statics")
        .file("src/pengvin_mod.cpp")
        .file("src/senses_core.cpp")
        .file("src/outline_gpu.cpp")
        .compile("mod_cpp");
    println!("cargo::rustc-cdylib-link-arg=-Wl,-z,defs");
    println!("cargo::rustc-cdylib-link-arg=-lm");
}
