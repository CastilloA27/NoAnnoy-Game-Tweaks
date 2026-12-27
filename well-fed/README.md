# Well Fed

Food and drink buffs without eating, for [PengVIn](https://radicle.network/nodes/oak.radicle.garden/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b). Part of [NoAnnoy](../noannoy).

- **Buffs always on:** health, stamina and Focus stay buffed.
- **No hunger:** Jason and Lucia never get hungry.
- **Focus only drains in combat.**

Sleep and weight work as usual. The mod adds no calories, so a character who never eats can still lose weight.

For title build 1.0.2.1, single player. On other builds you only get the buffs on load and respawn.

## Build

Needs Rust 1.88 or newer and a C++ compiler. Run `cargo build --release --locked`, and `cargo test --release --locked` for the tests.

## Licence

[MIT](LICENSE). The hunger part is based on Kerosene; see [THIRD-PARTY.txt](THIRD-PARTY.txt). Native names come from [vi-natives](https://github.com/ragetools/vi-natives).
