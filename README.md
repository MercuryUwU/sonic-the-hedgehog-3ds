# Sonic The Hedgehog for 3DS

> **Version 0.2.** Tested on a New 3DS.

The Genesis game, recompiled to run directly on the New 3DS. It is not an emulator. 

![cover](images/cover.png)

## Support

Donations are very much appreciated, but never required: ☕ [ko-fi.com/mercuryuwu](https://ko-fi.com/mercuryuwu)

## Download

- [Download 0.2 (.zip)](downloads/Sonic1-3DS-v0.2.zip): `.cia` for FBI and `.3dsx` for the Homebrew Launcher.

**No ROM is included.** You need your own copy: Sonic The Hedgehog, first release (REV00), 512 KB, CRC32 `F9394E97`.

## Install

Your New 3DS, New 3DS XL or New 2DS XL needs custom firmware (Luma3DS).
1. Unzip the download.
2. Put your ROM (any file name) in `/3ds/Sonic1/` on the SD card.
3. Install `Sonic1.cia` with FBI, or start `Sonic1.3dsx` from the Homebrew Launcher.

## New in 0.2

- Much faster drawing and lighter sound; a late picture no longer leaves the game at 30 pictures a second.

## Controls

| 3DS | Game |
|---|---|
| D-Pad or Circle Pad | D-Pad |
| B, A | Genesis B, C (jump) |
| Y or X | Genesis A |
| START | Start |
| SELECT, L or R | Picture size |

Bottom screen: Save, Load and 3 slots.

## Report a bug

Open a [bug report](../../issues/new?template=bug_report.yml) with your 3DS model, the app version, `/3ds/Sonic1/log.txt` and a photo of the screen.

## Build it yourself

See [source/BUILD.txt](source/BUILD.txt). It needs your own ROM. Code made from the ROM is not in this repository.

## More 3DS ports

- [Beetle Adventure Racing! (N64)](https://github.com/MercuryUwU/beetle-adventure-racing-3ds)
- [Ogre Battle 64: Person of Lordly Caliber (N64)](https://github.com/MercuryUwU/ogre-battle-64-3ds)
- [Quest 64 (N64)](https://github.com/MercuryUwU/quest-64-3ds)
- [Blast Corps (N64)](https://github.com/MercuryUwU/blast-corps-3ds)
- [Hybrid Heaven (N64)](https://github.com/MercuryUwU/hybrid-heaven-3ds)
- [Chase H.Q. II (Genesis)](https://github.com/MercuryUwU/chase-hq-2-3ds)
- [007 The World Is Not Enough (N64)](https://github.com/MercuryUwU/007-the-world-is-not-enough-3ds)
- [1080 Snowboarding (N64)](https://github.com/MercuryUwU/1080-snowboarding-3ds)
- [Super Robot Taisen 64 (N64)](https://github.com/MercuryUwU/super-robot-taisen-64-3ds)
- [Final Fantasy (NES)](https://github.com/MercuryUwU/final-fantasy-3ds)
- **Sonic The Hedgehog (Genesis)** ⬅ this repo
- [Sonic The Hedgehog 2 (Genesis)](https://github.com/MercuryUwU/sonic-the-hedgehog-2-3ds)
- [Metroid Zero Mission (GBA)](https://github.com/MercuryUwU/metroid-zero-mission-3ds)
- [Metroid Fusion (GBA)](https://github.com/MercuryUwU/metroid-fusion-3ds)
- [Digimon Rumble Arena (PS1)](https://github.com/MercuryUwU/digimon-rumble-arena-3ds)

## Credits and licenses

- 3DS port and testing: [MercuryUwU](https://github.com/MercuryUwU)
- [segagenesisrecomp](https://github.com/mstan/segagenesisrecomp) and [SonicTheHedgehogRecomp](https://github.com/mstan/SonicTheHedgehogRecomp) by mstan (PolyForm Noncommercial 1.0.0)
- Parts used by the engine, each under its own license: see `licenses/THIRD-PARTY-LICENSES.md`
- [s2disasm](https://github.com/sonicretro/s2disasm) by Sonic Retro (addresses)
- [devkitPro](https://github.com/devkitPro), libctru and citro2d
- Icon and banner: original artwork made for this project

License: PolyForm Noncommercial 1.0.0 (see LICENSE): **free, non-commercial use only**. Other licenses are in [licenses](licenses).

Sonic The Hedgehog is a trademark of its owners. This is a free fan project, not made, approved or supported by the game's publishers. Please don't ask for ROMs or share them.
