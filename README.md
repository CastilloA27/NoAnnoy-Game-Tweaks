# NoAnnoy Game Tweaks

[PengVIn](https://radicle.network/nodes/oak.radicle.garden/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b) mods that remove small annoyances. [NoAnnoy](noannoy) has all of them in one mod.

![A bag and a pistol on the ground, outlined, with a light sweeping over them](noannoy/images/highlights.gif)

![In game with NoAnnoy](noannoy/images/screenshot.jpg)

| Part | What it does | Separate download |
| --- | --- | --- |
| [Leonida Senses](leonida-senses) | Highlights loot, and Focus without slow motion or a time limit | No |
| [Seamless Radio](seamless-radio) | Music carries on between car and headphones | No |
| [Well Fed](well-fed) | Food buffs always on, no hunger | Yes |
| [No Raid Cops](no-raid-cops) | No police in gang hideout raids | Yes |

## Install

In PengVIn's mod browser, add this under **Sources**, then install NoAnnoy and switch it on:

```
https://github.com/ShaneMain/NoAnnoy-Game-Tweaks
```

Or unpack a [release](https://github.com/ShaneMain/NoAnnoy-Game-Tweaks/releases) into `noannoy/` in your mods folder.

For title build 1.0.2.1, single player.

## Build

Needs Rust 1.88 or newer and a C++ compiler. In a mod's folder:

```
cargo build --release --locked
cargo test --release --locked
```

`./package.sh <folder>` makes the release archive. After a release, update `catalog.json`, which the mod browser reads. Release tags are `<folder>-v<version>`.

## Licence

[MIT](LICENSE). Bundled code is listed in each mod's `THIRD-PARTY.txt`.
