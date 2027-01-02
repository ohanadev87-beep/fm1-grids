#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 ohanadev87-beep
"""The pattern map (firmware/app/map.c) from 16 written rhythms.

    python3 tools/gen_map.py            write firmware/app/map.c and print the map's measures
    python3 tools/gen_map.py --check    fail if map.c is not what this file makes

The principle is that of Mutable Instruments Grids: no axis has a name, every place is a groove, near places are
alike and the corners are far apart. (The rhythms are written for this project; none of Grids' data is used.)

The 16 rhythms sit on every second node of the 7 x 7 map. A node takes the rhythms around it, weighted by distance.
Averaging levels alone would leave the nodes in between with only middling levels, silent at a medium fill. So the
average decides only the ORDER of a drum's steps, which one comes first as the fill goes up; HOW MANY sound at each
fill is the average of the rhythms' own level curves. Steps two neighbours share come first, their own ones later.
"""
import math
import os
import sys

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "firmware", "app", "map.c")
N, STEPS, DRUMS = 7, 32, ("BD", "SD", "HH", "PC")
LEVEL = {"X": 255, "x": 200, "o": 160, "+": 110, "-": 70, ",": 30, ".": 0}
SIGMA = 0.85            # the reach of a rhythm, in nodes
REACH = {"HOUSE": 0.62}     # four on the floor: kept to its own node

# y (top to bottom), x (left to right): name, then BD SD HH PC, two bars each
RHYTHMS = [
    [("HALF TIME", "X.........-..,..X.....o...+..,.-", "........X......,........X....-.+",
      "x.-.o.-.x.-.o.-.x.-.o.-.x.+.o.-.", "......x.....,..o...+..x........-"),
     ("TRAP", "X......o..x..-..X..-..x...o..+..", "........X...............X....+.-",
      "x-x-x-x-x-x+xoxox-x-x+x-xoxxx-x+", "...o......+...x....o..-...x....+"),
     ("BOOM BAP", "X..-..-x..X..,..X.-...-x.oX..-..", "....X..-.,..X..-....X..-.-..X.-+",
      "x.o.x.o.x.o.x.o+x.o.x.o.x.o.x+o.", "..........o..-.....-......o....+"),
     ("JUNGLE", "X.X...-...XX..-.X.X...+..-X..-..", "....X..x.o..X..x.o..X..x.o.-..X-",
      "x+x+x+x+x+x+x+x+x+x+x+x+x+xox+xo", ".....-.o.....-........-.o.....+o")],
    [("ONE DROP", "-.......X.......-.......X.....-,", "........x......,........x..-..o-",
      "..x...x...x...x...x..-x.o.x..-x+", "....-..o..+.........-..o..x...+."),
     ("HIP HOP", "X..o...-..x..-..X..x..-...xo...-", "....X.......X..-....X..-....X.-.",
      "x-o-x-o-x-o-x-o-x-o-x-o-x-o+x-o+", "......+..o....-....-..+..o....o."),
     ("FUNK", "X.x...-o..x..o..X.x..-.o-.x..-o.", "....X..+.+..X..+....X..o.+.-X..+",
      "x.x.x.x.x.x.x.x-x.x.x.x.x.xox.o.", "x..-..o...o.-...o..-..o...x.-..+"),
     ("DNB", "X.........x....-X..-......x..o.-", "....X..-....X..,....X..+.-..X..+",
      "x.o.x.o.x.o.x.o.x.ox.oo.x.o.x.oo", ".......o......-...+....o.+...o..")],
    [("DANCEHALL", "X.....-.x.....-.X.....-.x..-...+", "...X..X....X..X....X..X....X..X-",
      "o.-.x.-.o.-.x.-.o.-.x.-.o.-.x.o+", "......-...o..+...+....-...o..+o."),
     ("AFROBEAT", "X.....x...o..x..o..-..x...X..o..", "....o..x.+....x.-...o..x..+.o..+",
      "x.xox.xox.xox.xox.xox.xox.xoxoxo", "x..x..x...x.x...x..x..x...x.x.-."),
     ("2-STEP", "X.........x..-..X......o..x....-", "....X..-....X..-....X..-.+..X..o",
      "-.x.-.xo-.x.-.xo-.x+-.xo-ox.-.x+", ".-.o...+.o....-....o..-..o...+.o"),
     ("ELECTRO", "X.....X...-..x..X.....X..-x...+.", "....X.......X.......X.......X.+o",
      "x.xxx.x.x.xxx.x.x.xxx.x.x.xxxxxo", "o.+.o..o.o.-+...o.+.o..o.o.o.-.+")],
    [("SAMBA", "+..oX..-+..oX..-+..oX..-+..oX.-o", "..o..+.-o..o..+.o..+.-o..o.-+.+.",
      "x-+xx-+xx-+xx-+xx-+xx-+xx-+xxo+x", "x.x.xx.x.x.x.xx.x.x.xx.x.x.x.xx-"),
     ("BAILE FUNK", "X....-..o..X....X..-.-..o..X..-.", "...X..X...X.X......X..X...X.X.-+",
      "..o...o...o...o...o...o...o.-.o+", ".o.-o.+o.o-.o.+x.o.+o.+o.oo.o.xo"),
     ("HOUSE", "X...X...X...X...X...X...X...X..-", "....X.......X.......X..-....X..+",
      "-.x.-.x.-.x.-.x.-.x.-.x.-.x+-.xo", "...o..o....-..o....o..o...+..o.-"),
     ("FOOTWORK", "X..X..X.x..X..X.X..X..X..X..X..o", "............X.........+.....X.-o",
      "..x..o..x..o..x..x..x..o..x..xoo", ".oo.-x.o.-o.xo.--.oo.x-o.oo.+xxx")],
]
METRE = [5, 0, 2, 1, 4, 0, 2, 1, 4.5, 0, 2, 1, 4, 0, 2, 1]        # breaks ties: the stronger beat first


def weights(x, y):
    w = {}
    for j in range(4):
        for i in range(4):
            s = SIGMA * REACH.get(RHYTHMS[j][i][0], 1.0)
            w[j, i] = math.exp(-((2 * i - x) ** 2 + (2 * j - y) ** 2) / (2 * s * s))
    total = sum(w.values())
    return {k: v / total for k, v in w.items()}


def node(x, y):
    w, out = weights(x, y), []
    for d in range(4):
        rows = {k: [LEVEL[c] for c in RHYTHMS[k[0]][k[1]][1 + d]] for k in w}
        score = [sum(w[k] * rows[k][s] for k in w) for s in range(STEPS)]
        sorted_rows = {k: sorted(rows[k], reverse=True) for k in w}
        curve = [sum(w[k] * sorted_rows[k][n] for k in w) for n in range(STEPS)]
        order = sorted(range(STEPS), key=lambda s: (-round(score[s] + METRE[s % 16], 3), s))
        line = [0] * STEPS
        for n, s in enumerate(order):
            if score[s] >= 4:
                line[s] = spread(curve, n)
        out.append(line)
    return out


def spread(curve, n):           # equal levels a little apart, in their order: a fill brings them in one by one
    same = [k for k in range(STEPS) if abs(curve[k] - curve[n]) < 1]
    wide = 7 if curve[n] > 192 else 14          # (never over the accent's 192 or the middle fill's 127)
    at = 1 - 2 * (n - same[0]) / (len(same) - 1) if len(same) > 1 else 0
    return max(0, min(255, round(curve[n] + wide * at)))


def text_of(line):              # for people: the nearest character
    return "".join(min(LEVEL, key=lambda c: abs(LEVEL[c] - v)) for v in line)


def blend(m, x, y, d):          # seq.c map_blend
    def pos(v):
        v *= N - 1
        return v + ((v + N - 1) >> 8)
    px, py = pos(x), pos(y)
    i, j = min(px >> 8, N - 2), min(py >> 8, N - 2)
    fx, fy = px - (i << 8), py - (j << 8)
    a, b, c, e = m[j][i][d], m[j][i + 1][d], m[j + 1][i][d], m[j + 1][i + 1][d]
    return [((a[s] * (256 - fx) + b[s] * fx) * (256 - fy) +
             (c[s] * (256 - fx) + e[s] * fx) * fy) >> 16 for s in range(STEPS)]


def fires(levels, fill=128):
    return frozenset(s for s, v in enumerate(levels) if v > 255 - fill)


def hits(n, fill=128):
    return [fires(row, fill) for row in n]


def apart(a, b):                # 0: the same hits, 1: none in common; the mean of the four drums
    return sum(1 - len(p & q) / len(p | q) if p | q else 0 for p, q in zip(a, b)) / 4


def measures(m):
    h = [[hits(n) for n in row] for row in m]
    near = [(apart(h[j][i], h[j + b][i + a]), (i, j), (i + a, j + b)) for j in range(N) for i in range(N)
            for a, b in ((1, 0), (0, 1)) if i + a < N and j + b < N]
    c = {"NW": h[0][0], "NE": h[0][6], "SW": h[6][0], "SE": h[6][6]}
    corners = {p + "-" + q: apart(c[p], c[q]) for p in c for q in c if p < q}
    beat = {0, 4, 8, 12, 16, 20, 24, 28}
    floor = few = total = jump = 0
    for y in range(0, 256, 5):
        prev = None
        for x in range(0, 256, 5):
            now = [fires(blend(m, x, y, d)) for d in range(4)]
            total += 1
            floor += beat <= now[0]
            few += min(len(v) for v in now) == 0
            if "-w" in sys.argv and min(len(v) for v in now) == 0:
                print("silent: x %d y %d %s" % (x, y, [len(v) for v in now]))
            if prev:
                jump = max(jump, sum(len(p ^ q) for p, q in zip(prev, now)))
            prev = now
    return near, corners, floor / total, few / total, jump


def source(m):
    o = ["""/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 ohanadev87-beep */
/* The pattern map, MADE BY tools/gen_map.py: change the rhythms there, then run it. 7 x 7 nodes, built as Grids' map
 * is: no axis has a name, near nodes are alike, the corners are far apart. Per node 4 drums (BD SD HH PC) of 32
 * sixteenths, two bars, one a line. A step fires when its level is above 255 - fill, so a low fill keeps the high
 * levels; above 192 it is accented, at 0 it never fires. `gen_map.py -n -v` prints the nodes in a readable form. */

/* the rhythms the map is made from, on every second node: what the screen calls the nearest place */
static const char *const STYLE_NAME[4][4] = {"""]
    for row in RHYTHMS:
        o.append("    {" + ", ".join('"%s"' % r[0] for r in row) + "},")
    o.append("};\n\nstatic const uint8_t MAP[MAP_N][MAP_N][NDRUM][NSTEP] = {")
    for j, row in enumerate(m):
        o.append("    {")
        for i, n in enumerate(row):
            o.append("        {   /* x %d, y %d */" % (i, j))
            for line in n:
                for k, (a, b) in enumerate(((0, 16), (16, 32))):
                    o.append("            %s%s%s" % (" " if k else "{", ", ".join("%3d" % v for v in line[a:b]),
                                                     "}," if k else ","))
            o.append("        },")
        o.append("    },")
    o.append("};\n")
    return "\n".join(o)


def main():
    for row in RHYTHMS:
        for r in row:
            for d, line in zip(DRUMS, r[1:]):
                if len(line) != STEPS or set(line) - set(LEVEL):
                    sys.exit("gen_map: %s %s: %d steps" % (r[0], d, len(line)))
    m = [[node(x, y) for x in range(N)] for y in range(N)]
    text = source(m)
    if "--check" in sys.argv:
        with open(OUT, encoding="utf-8") as f:
            same = f.read() == text
        print("map.c is %s" % ("what gen_map.py makes: ok" if same else "NOT what gen_map.py makes: FAIL (run it)"))
        sys.exit(0 if same else 1)
    near, corners, floor, few, jump = measures(m)
    print("corners apart:   ", "  ".join("%s %.2f" % kv for kv in corners.items()))
    print("neighbours apart: mean %.2f, the most %.2f %s %s" % (sum(n[0] for n in near) / len(near), *max(near)))
    print("four on the floor: %.1f %% of the map; a drum silent at fill 128: %.1f %%" % (100 * floor, 100 * few))
    print("largest change for 5 of X's 256: %d hits of 128" % jump)
    if "-v" in sys.argv:
        for j in range(N):
            for i in range(N):
                print("(%d,%d) %s" % (i, j, [len(v) for v in hits(m[j][i])]))
                for d, line in zip(DRUMS, m[j][i]):
                    print("   ", d, text_of(line)[:16], text_of(line)[16:])
    if "-n" not in sys.argv:
        with open(OUT, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)


if __name__ == "__main__":
    main()
