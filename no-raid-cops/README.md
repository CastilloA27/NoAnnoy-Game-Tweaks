# No Raid Cops

No police in gang hideout raids ("Illegal Operations"), for [PengVIn](https://radicle.network/nodes/oak.radicle.garden/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b). Included in [NoAnnoy](../noannoy).

- Your wanted level stays at 0 inside a hideout and for 10 seconds after you leave.
- If you arrive with stars, you keep them until you lose them.
- Police work as usual everywhere else.

## Install

In PengVIn's mod browser, add `https://github.com/ShaneMain/NoAnnoy-Game-Tweaks` under **Sources**, then install No Raid Cops and switch it on. Or unpack a release into `no-raid-cops/` in your mods folder.

Settings are in **Pause → PengVIn → Mods → No Raid Cops**. A notification when a raid starts is off by default.

For title build 1.0.2.1, single player.

## Build

Needs Rust 1.88 or newer and a C++ compiler. Run `cargo build --release --locked`, and `cargo test --release --locked` for the tests.

## Licence

[MIT](LICENSE). Bundled code: [THIRD-PARTY.txt](THIRD-PARTY.txt). Native names come from [vi-natives](https://github.com/ragetools/vi-natives).
