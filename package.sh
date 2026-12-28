#!/bin/sh
# Builds, tests and packs one mod's release archive into dist/. Usage: ./package.sh noannoy|no-raid-cops|well-fed|leonida-senses|seamless-radio|bret-buys-it-all
set -eu
root=$(cd "$(dirname "$0")" && pwd)
cd "$root/${1:?usage: package.sh MOD_FOLDER}"
version=$(sed -n 's/^version = "\(.*\)"/\1/p' mod.toml)
library=$(sed -n 's/^library = "\(.*\)"/\1/p' mod.toml)
export CARGO_TARGET_DIR="$PWD/target"
cargo build --release --locked
cargo test --release --locked
lib=target/release/$library
[ "$(nm -D --defined-only "$lib" | awk '{print $3}')" = pengvin_mod_entry ] || { echo "unexpected exports"; exit 1; }
glibc=$(objdump -T "$lib" | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1)
[ "$(printf '%s\nGLIBC_2.38\n' "$glibc" | sort -V | tail -1)" = GLIBC_2.38 ] || { echo "needs $glibc"; exit 1; }
mkdir -p "$root/dist"
out=$root/dist/$1-$version-linux-x86_64.tar.gz
tar --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$(git log -1 --format=%ct -- .)" --mode=a+rX,u+w,go-w \
    -C target/release -cf - "$library" -C "$PWD" mod.toml README.md LICENSE THIRD-PARTY.txt | gzip -n9 > "$out"
sha256sum "$out"
stat -c '%s bytes' "$out"
