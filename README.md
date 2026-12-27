# NoAnnoy Game Tweaks

[PengVIn](https://radicle.network/nodes/oak.radicle.garden/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b) mods that take annoyances out of the game. **[NoAnnoy](noannoy) is all of them in one**, with one settings page: that is the one to get.

![A bag and a pistol on the ground, outlined, with a light sweeping over them](noannoy/images/highlights.gif)

![In game with NoAnnoy](noannoy/images/screenshot.jpg)

| Part | What it does |
| --- | --- |
| [No Raid Cops](no-raid-cops) | No police during gang hideout raids. Also released on its own. |
| [Well Fed](well-fed) | Food and drink buffs always on, no hunger, and Focus drains only in combat. Also released on its own. |
| [Leonida Senses](leonida-senses) | Highlights nearby loot, doors and usable things without Focus; Focus without slow motion or time limit outside fights, and hold to use. |
| [Seamless Radio](seamless-radio) | The radio carries on between your car and your headphones, in the same place in the song. |

## Install

In the PengVIn launcher's mod browser, add this link under **Sources**, then install the mods you want and switch them on:

```
https://github.com/ShaneMain/NoAnnoy-Game-Tweaks
```

Or unpack a [release](https://github.com/ShaneMain/NoAnnoy-Game-Tweaks/releases) into its own folder in your mods folder: `noannoy/`, `no-raid-cops/` or `wellfed/`.

Written for title build 1.0.2.1, single player.

## Build

Each folder is a separate Cargo project. In it, `cargo build --release --locked` needs Rust 1.88 or newer and a C++ compiler, and `cargo test --release --locked` runs the offline tests. `./package.sh <folder>` makes a release archive.

`catalog.json` is what the mod browser reads. It pins each mod to its released commit and archive, so update it after every release. Release tags are `<folder>-v<version>`.

## Licence

[MIT](LICENSE). Bundled code is listed in each mod's `THIRD-PARTY.txt`.
