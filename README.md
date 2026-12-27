# NoAnnoy Game Tweaks

Small [PengVIn](https://radicle.network/nodes/oak.radicle.garden/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b) mods that each take one annoyance out of the game. Install only the ones you want; every mod has its own switches in the pause menu.

| Mod | What it does |
| --- | --- |
| [No Raid Cops](no-raid-cops) | No police during gang hideout raids. |
| [Well Fed](well-fed) | Food and drink buffs always on, and no hunger. From 1.2.0 (not released yet), Focus drains only in combat. |
| [Leonida Senses](leonida-senses) | Not released yet. Nearby loot, doors and usable things outlined without Focus; Focus without slow motion or time limit outside fights, and hold to use. |
| [Seamless Radio](seamless-radio) | Not released yet. The radio carries on between your car and your earbuds, in the same place in the song. |

## Install

In the PengVIn launcher's mod browser, add this link under **Sources**, then install the mods you want and switch them on:

```
https://github.com/ShaneMain/NoAnnoy-Game-Tweaks
```

Or unpack a [release](https://github.com/ShaneMain/NoAnnoy-Game-Tweaks/releases) into its own folder in your mods folder: `no-raid-cops/`, `wellfed/`, `leonida_senses/` or `seamless_radio/`.

Written for title build 1.0.2.1, single player.

## Build

Each folder is a separate Cargo project. In it, `cargo build --release --locked` needs Rust 1.88 or newer and a C++ compiler, and `cargo test --release --locked` runs the offline tests. `./package.sh <folder>` makes a release archive.

`catalog.json` is what the mod browser reads. It pins each mod to its released commit and archive, so update it after every release. Release tags are `<folder>-v<version>`.

## Licence

[MIT](LICENSE). Bundled code is listed in each mod's `THIRD-PARTY.txt`.
