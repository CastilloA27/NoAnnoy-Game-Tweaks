#!/bin/sh
# Builds, tests and packs the release archive into dist/.
set -eu
cd "$(dirname "$0")"
version=$(sed -n 's/^version = "\(.*\)"/\1/p' mod.toml)
export CARGO_TARGET_DIR="$PWD/target"
cargo build --release --locked
cargo test --release --locked
lib=target/release/libno_raid_cops.so
[ "$(nm -D --defined-only $lib | awk '{print $3}')" = pengvin_mod_entry ] || { echo "unexpected exports"; exit 1; }
glibc=$(objdump -T $lib | grep -o 'Gno_raid_copsC_[0-9.]*' | sort -Vu | tail -1)
[ "$(printf '%s\nGno_raid_copsC_2.38\n' "$glibc" | sort -V | tail -1)" = Gno_raid_copsC_2.38 ] || { echo "needs $glibc"; exit 1; }
mkdir -p dist
out=dist/no-raid-cops-$version-linux-x86_64.tar.gz
tar --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$(git log -1 --format=%ct)" --mode=a+rX,u+w,go-w \
    -C target/release -cf - libno_raid_cops.so -C "$PWD" mod.toml README.md LICENSE THIRD-PARTY.txt | gzip -n9 > "$out"
sha256sum "$out"
stat -c '%s bytes' "$out"
