# Miggy Tower Defense

Experimental tower defence prototype for classic AmigaOS.

This project explores building a simple tower defence game on Amiga, including tile-based rendering, background graphics, sprite/BOB experiments, and early gameplay engine structure.

## Status

Prototype / preservation state.

This repository is being preserved first and cleaned later. Several source files represent different experimental versions while testing rendering approaches and gameplay ideas.

## Target

- Classic AmigaOS
- m68k-amigaos-gcc / Bebbo GCC
- ECS/AGA-style 320x240 / 320x256 graphics experiments
- Intended for accelerated classic Amiga systems

## Included Files

### Main Prototypes

- `main.c` - early tower defence prototype
- `main2.c` - second prototype iteration
- `main3.c` - later prototype iteration
- `main4.c` - later/possibly most complete prototype
- `old-main4.c` - older snapshot kept for reference

### Tests

- `sprite-test.c` - sprite/BOB rendering experiment
- `test-image.c` - image/background loading test

### Assets

- `bk-tower_bg.iff`
- `tower_bg.iff`
- `tower_bg.png`
- `wooden_playfield_320x240.png`
- `output.png`

## Possible Future Direction

The project could be improved using the BOB/sprite handling ideas from the AG Bear Amiga project, especially for enemies, towers, projectiles, and UI icons.

Useful next steps:

- Pick the most complete source version as the new main branch
- Move old versions into `archive/`
- Add proper BOB-based rendering
- Add pathing logic
- Add basic tower placement
- Add enemy waves
- Add projectile collision
- Add simple sound effects

## Example Build

```bash
m68k-amigaos-gcc -m68020 -O2 -noixemul main4.c -o Miggy-Tower-Defense -lamiga -lm

Build commands may need adjustment depending on the current toolchain and which prototype version is being compiled.

Notes

This is an experimental Amiga game prototype and is not currently a finished game.
