# Well Fed

A [PengVIn](https://radicle.network/nodes/oak.radicle.garden/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b) mod that keeps you buffed and fed, so you don't have to eat and drink every time you load a save.

- **Buffs always on:** health, stamina and Focus stay buffed, as after a meal, an energy drink and a coffee. The mod applies them when a save has loaded and after a respawn or character switch, and again whenever one runs out.
- **No hunger:** Jason and Lucia never get hungry, so there is no Hungry notice and no slower health regeneration. The mod keeps their last meal recent. A save that is already hungry is fed a few seconds after it loads.
- **Focus drains only in combat:** using Focus costs nothing until you are in a fight. It drains as usual while you are fighting someone or someone is fighting you, and for 3 seconds after.

Sleep and weight work as usual. The mod adds no calories, so a character who never eats can still lose weight.

## Install

In the PengVIn launcher's mod browser, add `https://github.com/ShaneMain/NoAnnoy-Game-Tweaks` under **Sources**, then install the mod and switch it on. Or unpack a release into `wellfed/` in your mods folder.

## Settings

**Pause → PengVIn → Mods → Well Fed**

| Setting | Default |
| --- | --- |
| Food and drink buffs always on | On |
| No hunger | On |
| Focus drains only in combat | On |

There are no hotkeys. The log is `.pengvin/logs/wellfed.log` in your mods folder. Written for title build 1.0.2.1, single player. On any other build only the buffs on load and respawn work.

## Build

`cargo build --release --locked` with Rust 1.88 or newer and a C++ compiler. `cargo test --release --locked` runs the offline tests; `../package.sh well-fed` makes the release archive.

## Licence

[MIT](LICENSE). Bundled code, and the Kerosene work the hunger part is based on: [THIRD-PARTY.txt](THIRD-PARTY.txt). Native names come from [vi-natives](https://github.com/ragetools/vi-natives).
