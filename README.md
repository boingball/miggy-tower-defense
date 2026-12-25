# Miggy Tower Defense

Bugs are crossing your desk. Build towers in their way, make them walk a
maze, and stop them reaching the other side. In the spirit of the old Flash
desktop tower defense games, for a 68020 or better with AmigaOS 3.0 and AGA,
ECS or OCS graphics.

Boot `MiggyTD.adf`, double-click the `MiggyTD` icon, or run `MiggyTD` from the
Shell.

| Control | Action |
| --- | --- |
| Right button | A menu of towers. Hold it and let go on one, or click one |
| Left button | Build the chosen tower, or pick a tower |
| Right button on a tower | Upgrade it or sell it |
| 1 to 7 | Choose a tower |
| U / S | Upgrade or sell the tower under the pointer |
| Space | Start, or send the next wave early for more points and gold |
| F | Speed: normal, fast, faster |
| P or Esc | Pause |

On a PAL screen the towers, the next wave and these buttons are also in a bar
at the bottom.

**Mazes.** Towers block the way, and may stand half a tower out of line. The
bugs always take the shortest way through, and find a new one if you build in
front of them. You can't shut the way completely.

| Tower | Gold | |
| --- | --- | --- |
| Bolt | 5 | Cheap, hits anything |
| Spray | 15 | Very quick, short range |
| Mortar | 20 | Long range, hits a crowd. Not flyers |
| Flak | 30 | Four flyers at once, and only flyers |
| Shock | 30 | Hits everything round it, and may stun. Not flyers |
| Frost | 40 | Slows everything round it. Not flyers |
| Boost | 80 | Towers touching it hit harder |

Towers have five levels. A tower can't fire while it is being upgraded. Selling
gives back three quarters of what it cost, or all of it before the first wave.

**Bugs.** Beetles, ants in a crowd, quick spiders, wasps that fly over the maze,
brutes that don't feel the cold, mothers that carry two mites each, and a giant
every tenth wave. The next wave is always shown. Waves come on a timer.

Three maps (The Desk, Crossroads with two ways across, and Clutter), and three
levels of 20, 30 and 40 waves. After a win you can go on for ever. The best score
for each map and level is kept in `MiggyTD.scores` beside the game.

`make all adf test` builds the game and tests the rules: routes, blocking,
building in front of walking bugs, and whole games on every map and level.
`MiggyTD SMOKE` runs a short native test, `MiggyTD BENCH` times 200 frames of a
full desk, and `MiggyTD DEMO` shows one. The earlier prototypes remain in the
repository for reference.
`tools/board_art.py` uses Pillow to regenerate the embedded planar texture
from the preserved `tower_bg.png`. A normal build uses the tracked texture
and needs no image conversion tools or external art files.

The towers, stones and bugs are original pixel art drawn as text grids in
`tools/make_art.py`, which writes `src/art.h` (`make art`; `--preview` also writes
`build/art-preview.png`). The game builds them into one masked sprite sheet at
start-up and blits them.
