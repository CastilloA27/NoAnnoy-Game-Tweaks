//! Builds the library and runs the C++ test that loads it into a mocked host.
use std::{env, path::PathBuf, process::Command};

#[test]
fn built_library() {
    let tmp = PathBuf::from(env!("CARGO_TARGET_TMPDIR"));
    // `cargo test` alone doesn't place the library anywhere fixed, so build it into a folder of its own.
    let target = tmp.join("library");
    let built = Command::new(env!("CARGO"))
        .current_dir(env!("CARGO_MANIFEST_DIR"))
        .args(["build", "--release", "--locked", "--target-dir"])
        .arg(&target)
        .status()
        .expect("cargo");
    assert!(built.success(), "the library does not build");
    let exe = tmp.join("load_test");
    let built = Command::new(env::var("CXX").unwrap_or_else(|_| "c++".into()))
        .current_dir(env!("CARGO_MANIFEST_DIR"))
        .args(["-std=c++17", "-Wall", "-Wextra", "-Ivendor/pengvin", "-o"])
        .arg(&exe)
        .args(["tests/pengvin_load_test.cpp", "-ldl"])
        .status()
        .expect("a C++ compiler");
    assert!(built.success(), "the test does not compile");
    let library = target.join("release/libbret_buys_it_all.so");
    assert!(Command::new(&exe).arg(library).status().expect("runs").success(), "the test failed");
}
