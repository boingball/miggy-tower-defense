#!/usr/bin/env python3
"""Tower and enemy pixel art for Miggy Tower Defense (original designs).

    tools/make_art.py            writes src/art.h
    tools/make_art.py --preview  also writes build/art-preview.png

Each picture is a grid of characters, one per pixel: '.' is transparent,
the rest name the game's pens (its 16-colour palette in src/native.c).
Towers are 16x16 (a tile); enemies 12x10, two walking frames each.
"""
import sys

PENS = {'.': 0, '1': 1, '2': 2, '3': 3, '4': 4, '5': 5, '6': 6, '7': 7,
        'k': 8, 'w': 9, 'b': 10, 'i': 11, 'g': 12, 'r': 13, 'l': 14, 'y': 15}
PALETTE = [0x543, 0x864, 0xb97, 0xdba, 0x435, 0x879, 0xb99, 0xfcb,
           0x123, 0xffe, 0x38c, 0x8df, 0xfb5, 0xe55, 0x495, 0xbe6]

BASE = ["..kk55555555kk..",
        "..k4444444444k..",
        "..kkkkkkkkkkkk.."]

TOWERS = {
    # BOLT: a tesla coil, its orb crackling
    "bolt": ["......kkkk......",
             ".....kbiibk.....",
             "....kbiwwibk....",
             "....kbiwwibk....",
             ".....kbiibk.....",
             "......kbbk......",
             "......k55k......",
             ".....k5665k.....",
             ".....k5665k.....",
             "....k556655k....",
             "....k566665k....",
             "...k55666655k...",
             "...k56666665k..."] + BASE,
    # FROST: an ice crystal on a stone plinth
    "frost": [".......kk.......",
              "......kiwk......",
              ".....kiiwik.....",
              "....kiiwiiik....",
              "....kiwiiibk....",
              "...kiwiiiibbk...",
              "...kiiiiibbbk...",
              "....kiiibbbk....",
              ".....kiibbk.....",
              "......kbbk......",
              ".....k5665k.....",
              "....k566665k....",
              "...k55666655k..."] + BASE,
    # MORTAR: a squat cannon tilted up
    "mortar": ["................",
               "..........kkk...",
               ".........krrrk..",
               "........krrwrk..",
               ".......krrrrk...",
               "......krrrrk....",
               ".....kgrrrk.....",
               "....kkgggkk.....",
               "...k5566655k....",
               "..k556666655k...",
               "..k566666665k...",
               "..k566666665k...",
               "..k556666655k..."] + BASE,
    # SPRAY: twin quick nozzles over a green tank
    "spray": ["................",
              "...kk......kk...",
              "..kwyk....kywk..",
              "..kylk....klyk..",
              "...kllk..kllk...",
              "....kllkkllk....",
              ".....kllllk.....",
              ".....kylllk.....",
              "....kylllllk....",
              "....kylllllk....",
              "....klllllkk....",
              "...k5kkkkkk5k...",
              "...k56666665k..."] + BASE,
    # FLAK: four barrels pointing up
    "flak": ["...kk.kk.kk.kk..",
             "...kwkkwkkwkkwk.",
             "...k6kk6kk6kk6k.",
             "...k6kk6kk6kk6k.",
             "...k5kk5kk5kk5k.",
             "...k5kk5kk5kk5k.",
             "...kkkkkkkkkkkk.",
             "....kbiibbbbk...",
             "....kbibbbbkk...",
             ".....kbbbbk.....",
             "......k55k......",
             "....kk5665kk....",
             "...k56666665k..."] + BASE,
    # SHOCK: a heavy hammer plate with gold sparks
    "shock": [".g............g.",
              "..g..kkkkkk..g..",
              ".....k5665k.....",
              ".....k5665k.....",
              "......k66k......",
              "......k55k......",
              "......k66k......",
              "g..kkkkkkkkkk..g",
              "..kgggggggggwk..",
              "..kgggggggggwk..",
              "..kkkkkkkkkkkk..",
              "...k44444444k...",
              "...k56666665k..."] + BASE,
    # BOOST: a gold star turning on a stand
    "boost": ["......kkkk......",
              "......kwgk......",
              ".kkkkkkggkkkkkk.",
              ".kgwggggggggggk.",
              "..kkgwggggggkk..",
              "....kgggggggk...",
              "....kgggggggk...",
              "...kgggkkkgggk..",
              "...kgkk...kkgk..",
              "...kk..k5k..kk..",
              ".......k6k......",
              "......k565k.....",
              "...k55666655k..."] + BASE,
    # ROCK: a heap of boulders
    "rock": ["................",
             "................",
             "................",
             "......kkkk......",
             ".....k6665k.....",
             "....k666555k....",
             "....k665554k....",
             "..kkk655544kk...",
             ".k666k5544k65k..",
             ".k6655k44k6654k.",
             "k66555kkk665544k",
             "k65554k.k655444k",
             "k55444k.k554444k",
             ".kk44kk..kk444k.",
             "...kk.....kkkk..",
             "................"],
}

ENEMIES = {
    # kind 0: a green beetle
    "beetle": (["....k..k....",
                ".....kk.....",
                "...kkkkkk...",
                "..kllyylllk.",
                ".kllywlwllk.",
                ".klllkkllllk",
                ".kllllllllk.",
                "..kllllllk..",
                ".k.kk..kk.k.",
                "k..........k"],
               ["....k..k....",
                ".....kk.....",
                "...kkkkkk...",
                "..kllyylllk.",
                ".kllywlwllk.",
                ".klllkkllllk",
                ".kllllllllk.",
                "..kllllllk..",
                "..kk.kk.kk..",
                ".k...kk...k."]),
    # kind 1: a quick lime wasp
    "wasp": (["..iii..iii..",
              ".iwwi.iwwi..",
              "..iikkkii...",
              "...kyyyyk...",
              "..kyykkyyk..",
              ".kyywkywyyk.",
              "..kkyyyykk..",
              "...kykkyk...",
              "....kyyk....",
              ".....kk....."],
             ["............",
              "..iii..iii..",
              ".iwwikiwwi..",
              "..iikkkii...",
              "..kyykkyyk..",
              ".kyywkywyyk.",
              "..kkyyyykk..",
              "...kykkyk...",
              "....kyyk....",
              ".....kk....."]),
    # kind 2: an armoured red brute
    "brute": ([".kk......kk.",
               "k66k....k66k",
               "kkrrkkkkrrkk",
               "krrrrrrrrrrk",
               "krrwkrrkwrrk",
               "krrrrggrrrrk",
               ".krrkkkkrrk.",
               ".k66krrk66k.",
               ".kk.k..k.kk.",
               "kk........kk"],
              [".kk......kk.",
               "k66k....k66k",
               "kkrrkkkkrrkk",
               "krrrrrrrrrrk",
               "krrwkrrkwrrk",
               "krrrrggrrrrk",
               ".krrkkkkrrk.",
               ".k66krrk66k.",
               "..kk.kk.kk..",
               "..kk....kk.."]),
    # kind 1: an ant
    "ant": (["............",
             "..........k.",
             ".........k..",
             "..kk....kk..",
             ".k55k.kk44k.",
             "k5665k54wk..",
             "k5555k5444k.",
             ".k55kkkk44k.",
             "..kk.k..kk..",
             ".k..k.k..k.."],
            ["............",
             ".........k..",
             "..........k.",
             "..kk....kk..",
             ".k55k.kk44k.",
             "k5665k54wk..",
             "k5555k5444k.",
             ".k55kkkk44k.",
             "..kkk.k.kk..",
             "..k.k..kk..."]),
    # kind 2: a quick spider
    "spider": (["k..........k",
                ".k..kkkk..k.",
                "..kkgrrgkk..",
                "k.kgrrrrgk.k",
                ".kkrrrrrrkk.",
                "..kwkrrkwk..",
                ".kkrrrrrrkk.",
                "k..kgrrgk..k",
                "..k.kkkk.k..",
                ".k........k."],
               [".k........k.",
                "..k.kkkk.k..",
                "k.kkgrrgkk.k",
                ".kkgrrrrgkk.",
                "..krrrrrrk..",
                ".kkwkrrkwkk.",
                "k.krrrrrrk.k",
                "..kkgrrgkk..",
                ".k..kkkk..k.",
                "k..........k"]),
    # kind 5: a mother, two mites on her back
    "mother": (["...kk..kk...",
                "..kyykkyyk..",
                "..kywkkywk..",
                ".kkkkkkkkkk.",
                "kgwggggggggk",
                "kggggggggggk",
                "krkggggggkrk",
                ".krrrrrrrrk.",
                "..kkkkkkkk..",
                ".k..k..k..k."],
               ["............",
                "...kk..kk...",
                "..kywkkywk..",
                ".kkkkkkkkkk.",
                "kgwggggggggk",
                "kggggggggggk",
                "krkggggggkrk",
                ".krrrrrrrrk.",
                "..kkkkkkkk..",
                "..k..kk..k.."]),
    # kind 6: a mite
    "mite": (["............",
              "............",
              "............",
              "....kkkk....",
              "...kyyyyk...",
              "...kywywk...",
              "...kyyyyk...",
              "...kkkkkk...",
              "...k.kk.k...",
              "............"],
             ["............",
              "............",
              "....kkkk....",
              "...kyyyyk...",
              "...kywywk...",
              "...kyyyyk...",
              "...kkkkkk...",
              "....k..k....",
              "............",
              "............"]),
}
# The giant: the brute at twice the size, its corners rounded (Scale2x).
def twice(rows):
    out = []
    h, w = len(rows), len(rows[0])
    at = lambda x, y: rows[y][x] if 0 <= x < w and 0 <= y < h else '.'
    for y in range(h):
        a = b = ""
        for x in range(w):
            u, d, l, r, c = at(x, y - 1), at(x, y + 1), at(x - 1, y), at(x + 1, y), at(x, y)
            q = [c] * 4
            if u != d and l != r:
                q = [l if l == u else c, r if u == r else c, l if l == d else c, r if d == r else c]
            a += q[0] + q[1]
            b += q[2] + q[3]
        out += [a, b]
    return out


# A slowed (frozen) enemy wears ice: its body pens become ICE and WHITE.
FROZEN = {'l': 'i', 'y': 'w', 'r': 'i', '6': 'w', 'g': 'w', '5': 'i', '4': 'b', '2': 'i'}


def check(name, rows, w, h):
    assert len(rows) == h, (name, len(rows))
    for r in rows:
        assert len(r) == w and all(c in PENS for c in r), (name, r)


def c_array(name, rows):
    vals = [PENS[c] for r in rows for c in r]
    lines = ",".join(str(v) for v in vals)
    return "static const unsigned char %s[%d]={%s};\n" % (name, len(vals), lines)


TOWER_ORDER = ("bolt", "spray", "mortar", "flak", "shock", "frost", "boost", "rock")
ENEMY_ORDER = ("beetle", "ant", "spider", "brute", "wasp", "mother", "mite")


def main():
    towers = [TOWERS[n] for n in TOWER_ORDER]
    body = ""
    for n in TOWER_ORDER:
        check(n, TOWERS[n], 16, 16)
        body += c_array("art_t_" + n, TOWERS[n])
    enemies, giants = [], []
    for frozen in (0, 1):
        ice = lambda rows: ["".join(FROZEN.get(c, c) for c in r) for r in rows] if frozen else rows
        for n in ENEMY_ORDER:
            for f, rows in enumerate(ENEMIES[n]):
                check(n, rows, 12, 10)
                enemies.append(("art_e_%s%d%s" % (n, f, "_ice" if frozen else ""), ice(rows)))
        for f, rows in enumerate(ENEMIES["brute"]):
            giants.append(("art_giant%d%s" % (f, "_ice" if frozen else ""), twice(ice(rows))))
    for name, rows in enemies + giants:
        body += c_array(name, rows)
    out = ["/* Written by tools/make_art.py: tower and enemy pixel art (pens 0-15,\n"
           " * 0 transparent). Towers 16x16 in type order, then the rocks; enemies\n"
           " * 12x10 in kind order, two frames each, then the same frozen; the giant 24x20. */\n",
           "enum { ART_TOWER=16, ART_ENEMY_W=12, ART_ENEMY_H=10, ART_ENEMIES=%d };\n" % len(ENEMY_ORDER), body,
           "static const unsigned char *const art_tower[%d]={%s};\n" % (len(towers), ",".join("art_t_" + n for n in TOWER_ORDER)),
           "/* [frozen * 2 * ART_ENEMIES + kind * 2 + frame] */\n",
           "static const unsigned char *const art_enemy[%d]={%s};\n" % (len(enemies), ",".join(n for n, r in enemies)),
           "static const unsigned char *const art_giant[4]={%s};\n" % ",".join(n for n, r in giants)]
    open("src/art.h", "w").write("".join(out))
    if "--preview" in sys.argv:
        from PIL import Image
        sc = 6
        img = Image.new("RGB", (14 * (12 * sc + 6), 520), (0xbb, 0x99, 0x77))
        def put(rows, ox, oy):
            for y, r in enumerate(rows):
                for x, c in enumerate(r):
                    if c == '.':
                        continue
                    p = PALETTE[PENS[c]]
                    rgb = ((p >> 8) * 17, ((p >> 4) & 15) * 17, (p & 15) * 17)
                    for dy in range(sc):
                        for dx in range(sc):
                            img.putpixel((ox + x * sc + dx, oy + y * sc + dy), rgb)
        for i, t in enumerate(towers):
            put(t, i * (16 * sc + 10), 0)
        for i, (n, rows) in enumerate(enemies):
            put(rows, (i % 14) * (12 * sc + 6), 16 * sc + 10 + (i // 14) * (10 * sc + 6))
        for i, (n, rows) in enumerate(giants):
            put(rows, i * (24 * sc + 6), 270)
        import os
        os.makedirs("build", exist_ok=True)
        img.save("build/art-preview.png")


if __name__ == "__main__":
    main()
