# Castlevania: Symphony of the Night on the Wii

Konami's 1997 PlayStation game as a native Wii program, made for the fan-made [SOTN Ultimate](https://github.com/renanbianchi/sotn-ultimate) version of it. It is not an emulator: the game's own PlayStation code is translated into C++ from your disc and compiled for the Wii, and the Wii's graphics chip draws the picture.

* **The whole castle, both ways up**, with the movies, music and voices from your disc
* **Alucard, Richter and Maria**, with SOTN Ultimate's menus, options, bestiary and areas from the Saturn version
* **Full screen by default**: no black bars above and below
* **Runs at full speed**, at about 6 to 8 of the 16.7 milliseconds a frame has. Where the PlayStation itself could not keep up and slowed down, the game is given more time
* **No frame is ever skipped**
* **Saves** to an ordinary PlayStation memory card file, so saves can be moved to and from emulators
* Classic Controller, GameCube pad, Wii Remote and Nunchuk

**There is no game data here.** You need your own disc. Nothing made from the disc is here either: no translated code, no pictures, no sounds.

## Where it stands

It is being played on a real Wii, from the prologue through the first areas and bosses, with saving and loading. It has not been played to the end.

| | |
|---|---|
| Prologue, Entrance, Alchemy Laboratory, Marble Gallery, Outer Wall | played on a Wii |
| All other areas and bosses, both castles, and the Saturn version's areas | started and played for a short while on a computer |
| Saving and loading | work on a Wii |
| Richter and Maria, their pause menu, the bestiary, the Japanese dub | work on a computer |
| The ending and the credits | not tried yet |

If something goes wrong, open an issue and attach `cps2/sotn.log` from your card or stick.

## The disc

A `.bin` with 2352 bytes a sector (the usual `.bin` and `.cue`) of one of these:

* **SOTN Ultimate v1.6**, 677,667,648 bytes, MD5 `bb540de60ee3b245ae793847ffef39ab`. This is the one it is made for. You make it from your own disc, as its page says.
* **SOTN Ultimate v1.5**: an earlier build of this port was tested with it on a computer.
* The plain US release (SLUS-00067) should work too, and has not been tried.

## Build it

You need devkitPPC with libogc and libfat (devkitPro's `wii-dev` group), and Python 3.

```sh
sh setup.sh "/path/to/the disc.bin"
make -j4
```

`setup.sh` writes the translated code into `work/gen`, and takes a minute or so. `make` compiles about 220 files, which takes a while the first time. It gives two files that belong together: `build/boot.dol`, the program, and `build/sotn.code`, the castle's areas.

## Run

1. Copy the disc's `.bin` to your SD card or USB stick as `cps2/sotn/sotn.bin`. The folder is called `cps2` because this port shares it with our other games.
2. Copy `build/sotn.code` to the same folder.
3. Copy `build/boot.dol` to the same card or stick as `apps/sotn/boot.dol`.
4. Start it from the Homebrew Channel.

After every new build copy both files again.

Games are saved to `cps2/sotn.mcr`, a memory card file as emulators keep one. It writes `cps2/sotn.log`, with timing every 300 frames.

The picture is 240p unless `cps2/cps2.cfg` has a line `video=480i` or `video=480p` (component cable only). To have the PlayStation's black bars back, pause and choose System, Extra settings, Screen, Classic.

### Controls

| PlayStation | Classic Controller | GameCube | Wii Remote sideways | With a Nunchuk |
|---|---|---|---|---|
| Cross (jump) | B | B | 2 | A |
| Square (right hand) | Y | Y | 1 | B |
| Circle (left hand) | A | A | B | Z |
| Triangle | X | X | | C |
| L1, R1 | L, R | L, R | R1: A | 1, 2 |
| L2, R2 | ZL, ZR | | | |
| START | PLUS | START | PLUS | PLUS |
| SELECT (map) | MINUS | Z | MINUS | MINUS |
| Leave | HOME | L + R + START | HOME | HOME |

## How it works

| File | What it does |
|---|---|
| `tools/setup.py` | Takes the program and its nearly two hundred later pieces of code off the disc |
| `tools/recomp_mips.py`, `find_mips.py` | Find the code and turn it into C++ |
| `tools/pack.py`, `wii/piece.ld` | Put the castle's areas, each compiled apart, into `sotn.code` |
| `runtime/` | What the translated code runs on |
| `machine/psx.cpp` | The PlayStation around it: BIOS calls, disc, timers, controllers, memory card |
| `machine/psx_gpu.cpp`, `psx_gte.cpp`, `psx_spu.cpp`, `psx_mdec.cpp` | Its picture, geometry, sound and movie chips |
| `machine/psx_scene.cpp` | Turns what the game draws into runs of quads for the Wii's chip |
| `wii/gx_psx.cpp` | Draws those with GX |
| `wii/main_psx.cpp` | Start-up, disc reading, controls, sound, log |
| `port/` | The game with no window, for a computer, with an interpreter to check the translation against |

The files in `machine/` have no Wii code in them, so they are the ones to read for other ports.

`sh tools/build_host.sh OUT` builds the test program. With `--scene` it draws every frame twice, as the PlayStation does and as the Wii will, and counts the pixels that differ.

## Things worth knowing

* **It is 1.8 million PlayStation instructions**, about 40 MB as Wii code, far more than the Wii's main memory. So each area is linked for one fixed place, all of them are kept in the second memory, and the one the game has just loaded is copied in. That takes 3 to 8 milliseconds.
* **Pieces of code are known by their contents.** The game copies some of them itself, a sector at a time, so what lies in memory is looked at again at every blank.
* **SOTN Ultimate changes numbers in its own code while it runs**, for the full screen among other things. Those instructions read their number from memory each time.
* **The video memory's left half is the Wii's frame buffer**, a pixel to a pixel, because the game uses its own picture as a texture: Dracula's change, the melting death screen, Cerberus's fire.
* **The PlayStation writes messages with a font in its BIOS.** Here that is the X Window System's public domain k14, and for the Latin letters 7x14, which has the width the game's boxes are made for.

## Known limits

* Only the US game works. The Japanese and European discs do not.
* The melting death screen is slightly wrong in places, and rain, lasers and fire can be a pixel off.
* No rumble.

## Credits

* **renanbianchi** and everyone who worked on [SOTN Ultimate](https://github.com/renanbianchi/sotn-ultimate), and **paul_met**, whose Quality Hack its full screen comes from.
* The **[sotn-decomp](https://github.com/Xeeynamo/sotn-decomp)** project: its work told where each piece of the game goes in memory and what it does. None of its code is here.
* **Martin Korth**, [PSX specifications](https://problemkaputt.de/psx-spx.htm): how the console works.
* **devkitPro**: devkitPPC, libogc and libfat.

The code is GPL-3.0-only, see `LICENSE`. Put together with AI help by NullByte.

Castlevania belongs to Konami. This project is not connected with or endorsed by Konami or Sony.
