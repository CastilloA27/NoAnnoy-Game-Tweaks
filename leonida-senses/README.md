# Leonida Senses

A [PengVIn](https://radicle.network/nodes/oak.radicle.garden/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b) mod that lets you see what's worth picking up without living in Focus, and makes Focus itself quicker to use.

**Without Focus**, nearby loot, doors and usable things such as cash machines are highlighted: a thin outline, a tint, a sweep of light, or a mix, in the colour you like. Outlines and tints follow the thing's real shape, are hidden by whatever stands in front of it, and stay under the HUD and menus. They need an upscaler switched on; without one you get the light sweep. Loot also gets minimap blips, with their own size, colour and number, and a dot on the loot itself if you want one. All of it goes away in fights, cutscenes and vehicles.

**In Focus**, outside fights:

- no slow motion (while driving or aiming it stays, unless you switch that off)
- no 30-second limit
- you can run and sprint in it, and it stays on
- no grey screen; Focus's glow stays
- your headphones and radios play on, and fade out only while it slows time (or not even then)
- hold L3 + R3 and Focus ends when you let go; a quick press switches it on or off as usual

Everything has its own switch in Pause > PengVIn > Mods > Leonida Senses. A separate "Hold for Focus" key or button can be set in PengVIn's hotkeys.

Made for title build 1.0.2.1, single player. On any other build it stays off.

## Build

Needs the Vulkan headers. `src/outline.spv.inc` is `glslc -O --target-env=vulkan1.2 -mfmt=num -o src/outline.spv.inc src/outline.comp`.

## Licence

[MIT](LICENSE). The PengVIn mod interface header is bundled: [THIRD-PARTY.txt](THIRD-PARTY.txt). Native names come from [vi-natives](https://github.com/ragetools/vi-natives).
