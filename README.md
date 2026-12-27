# NoAnnoy Game Tweaks

[PengVIn](https://radicle.network/nodes/oak.radicle.garden/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b) mods that remove small annoyances. [NoAnnoy](noannoy) has all of them in one mod.

![A bag outlined in white and a pistol outlined in red on tarmac, with a light sweeping across both](noannoy/images/highlights.gif)

*Loot is outlined in a colour for its kind, here a bag in white and a pistol in red, and a light sweeps across it.*

![Focus switched on in the woods: Jason by a creek in a bright, full-colour scene, with white trails across the ground and the minimap at the bottom left](noannoy/images/screenshot.jpg)

*Focus with NoAnnoy: the screen gets brighter instead of darker.*

| Part | What it does |
| --- | --- |
| [Leonida Senses](leonida-senses) | Highlights loot, and Focus without slow motion or a time limit |
| [Seamless Radio](seamless-radio) | Music carries on between car and headphones |
| [Well Fed](well-fed) | Food buffs always on, no hunger |
| [No Raid Cops](no-raid-cops) | No police in gang hideout raids |

## Install

In PengVIn's mod browser, add this under **Sources**, then install NoAnnoy and switch it on:

```
https://github.com/ShaneMain/NoAnnoy-Game-Tweaks
```

Or unpack a [release](https://github.com/ShaneMain/NoAnnoy-Game-Tweaks/releases) into `noannoy/` in your mods folder.

For title build 1.0.2.1, single player.

## Build

Needs Rust 1.88 or newer, a C++ compiler and the Vulkan headers (`vulkan-headers`, or `libvulkan-dev` on Debian and Ubuntu). In a mod's folder:

```
cargo build --release --locked
cargo test --release --locked
```

`./package.sh <folder>` makes the release archive. After a release, update `catalog.json`, which the mod browser reads. Release tags are `<folder>-v<version>`.

## Licence

[MIT](LICENSE). Bundled code is listed in each mod's `THIRD-PARTY.txt`.
