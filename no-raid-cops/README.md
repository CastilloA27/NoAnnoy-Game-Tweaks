# No Raid Cops

A [PengVIn](https://radicle.network/nodes/oak.radicle.garden/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b) mod that keeps the police out of gang hideout raids. Inside a hideout (an "Illegal Operation") your wanted level stays at 0, so neither the gang's call nor your shooting brings police. Everywhere else the police work as usual.

- If you arrive with stars, nothing changes until you lose them.
- The mod keeps holding for 10 seconds after you leave, because reports arrive late. Then it puts the maximum wanted level back.

## Install

In the PengVIn launcher's mod browser, add `https://github.com/ShaneMain/NoAnnoy-Game-Tweaks` under **Sources**, then install the mod and switch it on. Or unpack a release into `no-raid-cops/` in your mods folder.

## Settings

**Pause → PengVIn → Mods → No Raid Cops**

| Setting | Default | |
| --- | --- | --- |
| Hideout raids without police | On | The mod itself. |
| Notification | Off | A toast when a raid starts and the police are held off. |

There are no hotkeys. The log is `.pengvin/logs/no-raid-cops.log` in your mods folder. Written for title build 1.0.2.1, single player.

## Build

`cargo build --release --locked` with Rust 1.88 or newer and a C++ compiler. `cargo test --release --locked` runs the offline tests; `../package.sh no-raid-cops` makes the release archive.

## Licence

[MIT](LICENSE). Bundled code: [THIRD-PARTY.txt](THIRD-PARTY.txt). Native names come from [vi-natives](https://github.com/ragetools/vi-natives).
