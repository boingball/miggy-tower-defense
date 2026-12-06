# Miggy Tower Defense

Defend the core through eight waves on a tabletop battlefield. Miggy keeps
the original wooden board artwork and runs in native 320×200 planar graphics
on a 68020 or better with AmigaOS 3.x. The earlier prototypes remain in the
repository for reference.

Boot `MiggyTD.adf`, double-click the `MiggyTD` Workbench icon beside the
executable, or run `MiggyTD` from the Shell.

| Control | Action |
| --- | --- |
| 1 | Bolt tower, 40 credits |
| 2 | Frost tower, 60 credits. Slows targets. |
| 3 | Mortar tower, 80 credits. Damages clustered enemies. |
| Left click | Place the chosen tower on an empty tile or select a tower |
| Right click | Clear the selection |
| U / S | Upgrade or sell the selected tower |
| Space | Start the next wave |
| R | Retry after defeat or completion |
| Esc | Quit |

The line shows the route for new enemies. You can reshape it during a wave.
Placement checks that the spawn and every live enemy can still reach the
core before charging credits. Targets already moving between tiles finish
their current step before taking a new route. Towers have three levels.
Kill rewards and wave bonuses fund upgrades. Later waves add runners and
armoured enemies.

`make all adf test` builds the game and verifies route rollback, tower
economy, and victory and defeat. `MiggyTD SMOKE` runs a short native test.
`tools/board_art.py` uses Pillow to regenerate the embedded planar texture
from the preserved `tower_bg.png`. A normal build uses the tracked texture
and needs no image conversion tools or external art files.

The towers (Bolt: a tesla coil, Frost: an ice crystal, Mortar: a cannon, and
the rocks) and the enemies (a green beetle, a quick lime wasp and an armoured
red brute, each with a two-frame walk and an icy look while slowed) are
original pixel art drawn as text grids in `tools/make_art.py`, which writes
`src/art.h` (`make art`; `--preview` also writes `build/art-preview.png`). The
game builds them into one masked sprite sheet at start-up and blits them.
