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
}
# A slowed (frozen) enemy wears ice: its body pens become ICE and WHITE.
FROZEN = {'l': 'i', 'y': 'w', 'r': 'i', '6': 'w', 'g': 'w'}


def check(name, rows, w, h):
    assert len(rows) == h, (name, len(rows))
    for r in rows:
        assert len(r) == w and all(c in PENS for c in r), (name, r)


def c_array(name, rows):
    vals = [PENS[c] for r in rows for c in r]
    lines = ",".join(str(v) for v in vals)
    return "static const unsigned char %s[%d]={%s};\n" % (name, len(vals), lines)


def main():
    out = ["/* Written by tools/make_art.py: tower and enemy pixel art (pens 0-15,\n"
           " * 0 transparent). Towers 16x16 in type order (BOLT, FROST, MORTAR, ROCK);\n"
           " * enemies 12x10, kind 0-2, frames 0-1, then the same frozen. */\n",
           "enum { ART_TOWER=16, ART_ENEMY_W=12, ART_ENEMY_H=10 };\n"]
    towers = []
    for n in ("bolt", "frost", "mortar", "rock"):
        check(n, TOWERS[n], 16, 16)
        towers.append(TOWERS[n])
    out.append("static const unsigned char *const art_tower[4]={%s};\n" % ",".join("art_t_" + n for n in ("bolt", "frost", "mortar", "rock")))
    body = "".join(c_array("art_t_" + n, TOWERS[n]) for n in ("bolt", "frost", "mortar", "rock"))
    enemies = []
    for frozen in (0, 1):
        for n in ("beetle", "wasp", "brute"):
            for f, rows in enumerate(ENEMIES[n]):
                check(n, rows, 12, 10)
                if frozen:
                    rows = ["".join(FROZEN.get(c, c) for c in r) for r in rows]
                name = "art_e_%s%d%s" % (n, f, "_ice" if frozen else "")
                body += c_array(name, rows)
                enemies.append((name, rows))
    out.insert(2, body)
    out.append("/* [frozen][kind][frame] */\n")
    out.append("static const unsigned char *const art_enemy[2][3][2]={%s};\n" % ",".join(
        "{%s}" % ",".join("{%s,%s}" % (enemies[z * 6 + k * 2][0], enemies[z * 6 + k * 2 + 1][0]) for k in range(3))
        for z in range(2)))
    open("src/art.h", "w").write("".join(out))
    if "--preview" in sys.argv:
        from PIL import Image
        sc = 6
        img = Image.new("RGB", (6 * (12 * sc + 6), (16 + 10 * 2) * sc + 30), (0x55, 0x44, 0x33))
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
            put(rows, (i % 6) * (12 * sc + 6), 16 * sc + 10 + (i // 6) * (10 * sc + 6))
        import os
        os.makedirs("build", exist_ok=True)
        img.save("build/art-preview.png")


if __name__ == "__main__":
    main()
