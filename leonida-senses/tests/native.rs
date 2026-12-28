//! Builds and runs the C++ tests: the logic against a mocked host, then the built library itself.
use std::{env, path::PathBuf, process::Command};

fn compile_and_run(name: &str, sources: &[&str], flags: &[&str], args: &[PathBuf]) {
    let exe = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(name);
    let cxx = env::var("CXX").unwrap_or_else(|_| "c++".into());
    let built = Command::new(cxx)
        .current_dir(env!("CARGO_MANIFEST_DIR"))
        .args(["-std=c++17", "-Wall", "-Wextra", "-Isrc", "-Ivendor/pengvin", "-o"])
        .arg(&exe)
        .args(sources)
        .args(flags)
        .status()
        .expect("a C++ compiler");
    assert!(built.success(), "{name} does not compile");
    assert!(Command::new(&exe).args(args).status().expect("runs").success(), "{name} failed");
}

#[test]
fn core() {
    compile_and_run("core_test", &["tests/core_test.cpp", "src/senses_core.cpp"], &["-fsanitize=address,undefined"], &[]);
}

#[test]
fn outlines_on_the_gpu() {
    // Says so and passes on a machine without a Vulkan device.
    compile_and_run("outline_test", &["tests/outline_test.cpp", "src/outline_gpu.cpp"], &["-lvulkan"], &[]);
    compile_and_run("sweep_test", &["tests/outline_test.cpp", "src/outline_gpu.cpp"], &["-lvulkan"], &["/dev/null".into(), "sweep".into()]);
    compile_and_run("gun_test", &["tests/outline_test.cpp", "src/outline_gpu.cpp"], &["-lvulkan"], &["/dev/null".into(), "gun".into()]);
    compile_and_run("bag_test", &["tests/outline_test.cpp", "src/outline_gpu.cpp"], &["-lvulkan"], &["/dev/null".into(), "bag".into()]);
    compile_and_run("body_test", &["tests/outline_test.cpp", "src/outline_gpu.cpp"], &["-lvulkan"], &["/dev/null".into(), "body".into()]);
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
    let library = target.join("release/libleonida_senses.so");
    compile_and_run("load_test", &["tests/pengvin_load_test.cpp"], &["-ldl"], &[library]);
}
