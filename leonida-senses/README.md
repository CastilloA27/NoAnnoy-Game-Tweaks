# Leonida Senses

Loot highlights and Focus changes for [PengVIn](https://radicle.network/nodes/oak.radicle.garden/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b). Part of [NoAnnoy](../noannoy).

**Highlights, without Focus**
- Loot, animal carcasses, doors and usable things such as cash machines get an outline, a tint, a light sweep or a mix.
- Outlines and tints need an upscaler switched on. Without one you get the light sweep.
- Loot can also show on the minimap (off by default).
- Nothing is highlighted in fights, cutscenes or vehicles.

**Focus, outside fights**
- No slow motion, except while aiming or driving.
- No 30-second limit.
- You can sprint without ending it.
- No grey screen.
- Music keeps playing.
- Hold L3 + R3 to use it, let go to stop. A quick press still toggles it. You can set another key or button in PengVIn's hotkeys.

Each of these has its own setting. For title build 1.0.2.1, single player; on other builds it does nothing.

## Build

Needs the Vulkan headers. After changing the shader:

```
glslc -O --target-env=vulkan1.2 -mfmt=num -o src/outline.spv.inc src/outline.comp
```

## Licence

[MIT](LICENSE). Bundled code: [THIRD-PARTY.txt](THIRD-PARTY.txt). Native names come from [vi-natives](https://github.com/ragetools/vi-natives).
