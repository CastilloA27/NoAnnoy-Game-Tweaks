//! Loads the built library. The parts' logic is tested in their own folders.
use std::{env, path::PathBuf, process::Command};

fn compile_and_run(name: &str, sources: &[&str], flags: &[&str], args: &[PathBuf]) {
    let exe = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(name);
    let cxx = env::var("CXX").unwrap_or_else(|_| "c++".into());
    let built = Command::new(cxx)
        .current_dir(env!("CARGO_MANIFEST_DIR"))
        .args(["-std=c++17", "-Wall", "-Wextra", "-Isrc", "-I../leonida-senses/vendor/pengvin", "-o"])
        .arg(&exe)
        .args(sources)
        .args(flags)
        .status()
        .expect("a C++ compiler");
    assert!(built.success(), "{name} does not compile");
    assert!(Command::new(&exe).args(args).status().expect("runs").success(), "{name} failed");
}

#[test]
fn built_library() {
    // `cargo test` alone doesn't place the library anywhere fixed, so build it into a folder of its own.
    let target = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join("library");
    let built = Command::new(env!("CARGO"))
        .current_dir(env!("CARGO_MANIFEST_DIR"))
        .args(["build", "--release", "--locked", "--target-dir"])
        .arg(&target)
        .status()
        .expect("cargo");
    assert!(built.success(), "the library does not build");
    let library = target.join("release/libnoannoy.so");
    compile_and_run("load_test", &["tests/pengvin_load_test.cpp"], &["-ldl"], &[library]);
}
