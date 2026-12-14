"""Itamar's Ruins logic (2026-12-06), as rules - a first draft of every Ruins room for the level editor.
Learned from his own edits (room_area1, room_ruins1, room_ruins2):
  1. the black void around the room is see-through - but the 1-px black outlines / brick mortar next to drawn pixels
     stay black (his ruins2: he traced them back in black)
  2. a black doorway (black framed by the room on both sides and with the room below it) stays black (exits pitch black;
     his area1: the gate's dark inside painted back to black)
  0. red leaves are NEVER walls (Itamar, said twice)
  3. brick wall fronts that end on a floor (bricks, the light ledge, a black line, then floor) stand up; two that touch
     at different depths are joined: the front one reaches back to the other, its end in its own bricks
  4. a door between two walls on the same line pops out (his area1 gate, ruins2 door)
Input: the room's whole picture (ppm, the floor plane). Output: that room's layout (editor format).
Usage: python3 ruins_layout.py <pictures dir> <out.json> room_a room_b ...
"""
import json
import sys
from collections import deque

from PIL import Image

BRICK = (0x84, 0x35, 0x7D)
LEDGE = (0xA3, 0x49, 0xA4)


def dark(c):
    return c[0] + c[1] + c[2] < 30


def leaf(c):   # red leaves (Itamar: never walls)
    return c[0] > 100 and c[1] < 60 and c[2] < 40


def load(path):
    im = Image.open(path).convert("RGB")
    return im, im.load()


def see_through(im, px):
    """Rules 1 and 2: rectangles (row runs) of the void to make see-through."""
    w, h = im.size
    void = [[False] * w for _ in range(h)]
    q = deque()
    for x in range(w):
        for y in (0, h - 1):
            if dark(px[x, y]) and not void[y][x]:
                void[y][x] = True
                q.append((x, y))
    for y in range(h):
        for x in (0, w - 1):
            if dark(px[x, y]) and not void[y][x]:
                void[y][x] = True
                q.append((x, y))
    while q:
        x, y = q.popleft()
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            X, Y = x + dx, y + dy
            if 0 <= X < w and 0 <= Y < h and not void[Y][X] and dark(px[X, Y]):
                void[Y][X] = True
                q.append((X, Y))

    def drawn(x, y):
        return 0 <= x < w and 0 <= y < h and not dark(px[x, y])

    keep = [[False] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            if not void[y][x]:
                continue
            # rule 1: an outline / mortar pixel (drawn pixel right next to it)
            if any(drawn(x + dx, y + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)):
                keep[y][x] = True
    # rule 2: doorways - framed by drawn pixels left and right (within 50) and with drawn pixels below (within 60)
    for y in range(h):
        row_drawn = [drawn(x, y) for x in range(w)]
        last = -1
        left = [-1] * w
        for x in range(w):
            if row_drawn[x]:
                last = x
            left[x] = last
        nxt = -1
        right = [-1] * w
        for x in range(w - 1, -1, -1):
            if row_drawn[x]:
                nxt = x
            right[x] = nxt
        for x in range(w):
            if void[y][x] and not keep[y][x] and left[x] >= 0 and right[x] >= 0 and x - left[x] <= 50 and right[x] - x <= 50:
                if any(drawn(x, y + k) for k in range(1, 61)):
                    keep[y][x] = True
    rects = []
    for y in range(h):
        x = 0
        while x < w:
            if void[y][x] and not keep[y][x]:
                x0 = x
                while x < w and void[y][x] and not keep[y][x]:
                    x += 1
                rects.append([x0, y, x - x0, 1])
            else:
                x += 1
    # join equal runs of consecutive rows into rectangles
    out = []
    open_ = {}
    for r in rects:
        key = (r[0], r[2])
        prev = open_.get(key)
        if prev is not None and prev[1] + prev[3] == r[1]:
            prev[3] += 1
        else:
            rr = list(r)
            out.append(rr)
            open_[key] = rr
    return [{"type": "clear", "x": r[0], "y": r[1], "w": r[2], "h": r[3], "height": 1} for r in out]


def brick_column(px, x, h):
    """Rule 3 per column: (top, foot) of each wall front standing on a floor, whatever its colours (black-mortar bricks,
    light bricks, vines). Its bottom: a black line with floor right under it. Its top: the black line under the frame
    band (5+ rows of one colour) or under the void. In between it keeps changing colour (bricks, mortar, vines) -
    12 rows of one colour = floor, not a wall."""
    out = []
    for y in range(1, h - 1):
        if not (dark(px[x, y]) and not dark(px[x, y + 1]) and not dark(px[x, y - 1])):
            continue
        if any(dark(px[x, y + k]) for k in range(1, 9) if y + k < h):   # floor under it (mortar has bricks under it)
            continue
        if any(leaf(px[x, y + k]) for k in range(1, 4) if y + k < h):   # leaves under it: a leaf pile's outline, not a wall
            continue
        t = y - 1
        run = 0
        last = None
        top = -1
        bricks = 0
        while t >= 0:
            c = px[x, t]
            if leaf(c):   # red leaves are never walls: no wall through them
                break
            if c == last:
                run += 1
            else:
                run = 0
                last = c
            if run >= 12 and not dark(c):
                break
            if dark(c):
                k = t - 1
                band = px[x, k] if k >= 0 else None
                solid = 0
                while k >= 0 and band == BRICK and px[x, k] == band and solid < 6:   # the Ruins frame band
                    solid += 1
                    k -= 1
                void_above = all(t - j < 0 or dark(px[x, t - j]) for j in range(1, 7))
                if (solid >= 5 or void_above) and y - t >= 20:
                    top = t
                    break
            else:
                bricks += 1
            t -= 1
        if top >= 0 and bricks >= 12 and y + 1 - top <= 200:
            out.append((top, y + 1))
    return out


def walls(im, px):
    w, h = im.size
    cols = []
    for x in range(w):
        segs_x = brick_column(px, x, h)
        keep = [sg for sg in segs_x if not any(o != sg and o[0] <= sg[0] and o[1] >= sg[1] for o in segs_x)]   # a piece inside a taller one: the taller
        cols.append(keep)
    segs = []   # [x0, x1, top, foot]
    for x in range(w):
        for (top, foot) in cols[x]:
            for s in segs:
                if s[1] == x - 1 and s[3] == foot and abs(s[2] - top) <= 3:
                    s[1] = x
                    s[2] = min(s[2], top)
                    break
            else:
                segs.append([x, x, top, foot])
    segs.sort(key=lambda s: s[0])
    # pieces of one wall (a plaque / switch on it broke a few columns): same line, a small gap -> one wall
    merged = []
    for sg in segs:
        for m in reversed(merged):   # the same line nearby, even with other small pieces in between
            if m[3] == sg[3] and abs(m[2] - sg[2]) <= 3 and sg[0] - m[1] - 1 <= 20:
                m[1] = max(m[1], sg[1])
                m[2] = min(m[2], sg[2])
                break
        else:
            merged.append(list(sg))
    # small pieces now inside a wall's columns (a plaque's edges...) go
    merged = [p for p in merged if not any(q is not p and q[0] <= p[0] and q[1] >= p[1] and q[3] - q[2] > p[3] - p[2] for q in merged)]
    def keepable(q):   # not a thin upright strip (vines, a side wall's edge seen from above), not a crumb
        wq, hq = q[1] - q[0] + 1, q[3] - q[2]
        return wq >= 6 and wq * hq >= 250
    segs = sorted([sg for sg in merged if keepable(sg)], key=lambda q: q[0])
    # its ends: the light shading strip / outline columns at each side belong to it (up to 4 px)
    def wallish(x, sg):   # a strip of the wall's own colours, or its outline
        cols = set(px[x0, y] for x0 in range(sg[0], min(sg[1] + 1, sg[0] + 12)) for y in range(sg[2], sg[3]))
        n = sum(1 for y in range(sg[2], sg[3]) if px[x, y] in cols or dark(px[x, y]))
        return n >= 0.9 * (sg[3] - sg[2])
    # the walls in front claim the strips between them first (a strip is the front wall's visible end)
    for i in sorted(range(len(segs)), key=lambda j: -segs[j][3]):
        sg = segs[i]
        lim_l = segs[i - 1][1] + 1 if i > 0 else 0
        lim_r = segs[i + 1][0] - 1 if i + 1 < len(segs) else w - 1
        for _ in range(4):
            if sg[0] - 1 >= lim_l and wallish(sg[0] - 1, sg):
                sg[0] -= 1
        for _ in range(4):
            if sg[1] + 1 <= lim_r and wallish(sg[1] + 1, sg):
                sg[1] += 1
    # thin upright strips (vines, a side wall seen from above) are not wall fronts - judged at their full width
    segs = [q for q in segs if not ((q[1] - q[0] + 1) < 12 and (q[3] - q[2]) > 2.5 * (q[1] - q[0] + 1)) and not (q[3] - q[2]) > 3.5 * (q[1] - q[0] + 1)]
    shapes = []
    for s in segs:
        shapes.append({"type": "stand", "x": s[0], "y": s[2], "w": s[1] - s[0] + 1, "h": s[3] - s[2], "height": 14,
                       "tex": [s[0] + 1, s[2] + 1, min(s[1] - s[0], 256), min(s[3] - s[2] - 1, 256)]})
    # joins (touching at different depths) and doors (a gap between two on the same line)
    figs = []
    for i in range(len(shapes) - 1):
        a, b = shapes[i], shapes[i + 1]
        fa, fb = a["y"] + a["h"], b["y"] + b["h"]
        gap = b["x"] - (a["x"] + a["w"])
        if gap <= 1 and fa != fb:
            front = a if fa > fb else b
            front["depth"] = abs(fa - fb)
        elif 8 <= gap <= 60 and abs(fa - fb) <= 1:
            x0 = a["x"] + a["w"]
            top = min(a["y"], b["y"])
            # a door: something drawn there (not black, not the floor's colour all the way)
            drawn = sum(1 for x in range(x0, x0 + gap) for y in range(top, fa) if not dark(px[x, y]))
            if drawn > gap * (fa - top) * 0.3:
                figs.append({"type": "figure", "x": x0, "y": top, "w": gap, "h": fa - top, "height": 14})
    return shapes + figs


def main():
    pics, out_path = sys.argv[1], sys.argv[2]
    rooms = {}
    for name in sys.argv[3:]:
        im, px = load("%s/%s.ppm" % (pics, name))
        scenery = name in ("room_ruins18", "room_ruins18A", "room_ruins18OLD")   # the castle view: one backdrop, no walls
        shapes = see_through(im, px) + ([] if scenery else walls(im, px))
        rooms[name] = {"keep_auto": True, "objects": {}, "shapes": shapes}
        n = {}
        for s in shapes:
            n[s["type"]] = n.get(s["type"], 0) + 1
        print(name, n)
    json.dump({"version": 1, "rooms": rooms}, open(out_path, "w"))


if __name__ == "__main__":
    main()
