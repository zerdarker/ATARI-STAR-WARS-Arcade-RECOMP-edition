"""The dark arcade hall around the cockpit cabinet: 24 games of 1983-1986 and a few players, the glow baked on the carpet and the walls.
usage: python build_room.py art_dir room.pkl          (after hall_games.py; art_dir gets room.png and carpet.png; make_cabin.py adds room.pkl)
build_room_inventes.py is the version with invented games, the one that can be published.
Metres, on the cabinet's axes: x to the player's left, y up, z towards the screen."""
import math, os, pickle, random, sys
import numpy as np
from PIL import Image, ImageDraw

art, out_f = sys.argv[1:3]
random.seed(1983)
V = lambda *a: np.array(a, float)
UP = V(0, 1, 0)

# ---- the pictures: hall_games.py made the screens and the marquees; the sides are drawn here -------------
GAMES = [(g, tuple(int(v * 255) for v in vivid), shown) for g, vivid, shown in pickle.load(open(os.path.join(art, 'hall_games.pkl'), 'rb'))]
atlas = Image.new('RGB', (2048, 1024))
for k, (_, c, _) in enumerate(GAMES):
    side = Image.new('RGB', (240, 324), (26, 26, 32))
    d = ImageDraw.Draw(side)
    for q in range(4):
        d.line((-20, 290 - q * 26, 130, 180 - q * 26, 260, 50 - q * 26), fill=tuple(int(v * (.9 - q * .2)) for v in c), width=11)
    atlas.paste(side, (8 + k % 8 * 256, 8 + k // 8 * 340))
atlas.save(os.path.join(art, 'room.png'))
carpet = Image.new('RGB', (512, 512), (17, 14, 40))
d = ImageDraw.Draw(carpet)
for n in range(46):                                  # the carpet of the time
    x, y, c = random.randrange(30, 470), random.randrange(30, 470), random.choice([(200, 40, 140), (30, 150, 190), (190, 150, 30), (90, 50, 190)])
    a = random.uniform(0, 6.3)
    kind = n % 3
    if kind == 0:
        d.arc((x - 16, y - 16, x + 16, y + 16), math.degrees(a), math.degrees(a) + 230, fill=c, width=5)
    elif kind == 1:
        d.line([(x + q * 9 * math.cos(a) - 7 * (-1) ** q * math.sin(a), y + q * 9 * math.sin(a) + 7 * (-1) ** q * math.cos(a)) for q in range(5)], fill=c, width=4)
    else:
        d.polygon([(x + 12 * math.cos(a + q * 2.09), y + 12 * math.sin(a + q * 2.09)) for q in range(3)], fill=c)
carpet.save(os.path.join(art, 'carpet.png'))
ROOM, CARPET, SCREENS, MARQUEES = (os.path.join(art, n + '.png') for n in ('room', 'carpet', 'ecrans', 'marquees'))
cell = lambda x, y, w, h: (x / 2048, 1 - (y + h) / 1024, (x + w) / 2048, 1 - y / 1024)        # left, bottom, right, top

# ---- the hall ------------------------------------------------------------------------------------------
X, Z0, Z1, H = 3.9, -4.6, 4.2, 2.9
machines = []                                        # back of the machine on the floor, the way it faces, its game
for n in range(9):
    z = Z0 + .75 + n * .88
    machines += [(V(X - .06, 0, z), V(-1, 0, 0), 6 + n * 2), (V(-X + .06, 0, z), V(1, 0, 0), 7 + n * 2)]
for n in range(6):
    machines.append((V(-2.2 + n * .88, 0, Z0 + .06), V(0, 0, 1), n))
WIDE = .66
lamps = []                                           # place, direction (or None), colour x strength
for o, f, g in machines:
    c = np.array(GAMES[g][1]) / 255
    s = np.array(GAMES[g][2]) / (max(GAMES[g][2]) + .05)
    lamps += [(o + f * .55 + UP * 1.3, f, (s * .6 + .25) * .15), (o + f * .68 + UP * 1.72, f, (c * .7 + .2) * .09)]
NEON = [(1.0, .12, .62), (.10, .62, 1.0)]
for n, x in enumerate((X - .05, -X + .05)):          # a tube along the top of each wall
    lamps += [(V(x, 2.62, z), None, np.array(NEON[n]) * .16) for z in np.arange(Z0 + .5, Z1, 1.1)]
out = {}


def lit(p, n):
    c = np.full(3, .010)
    for q, f, k in lamps:
        d = q - p
        r = np.linalg.norm(d) + 1e-6
        d = d / r
        c = c + k * max(0, n @ d) * (1 if f is None else max(0, -(f @ d)) ** .7) / (r * r + .12)
    return c


def quad(a, b, c, d, n, tint=(1, 1, 1), image=None, uv=(0, 0, 1, 1), size=9., glow=None, part=3):
    """a (bottom left), b, c, d; cut into pieces of about size metres, lit at their corners"""
    I, J = max(1, round(np.linalg.norm(b - a) / size)), max(1, round(np.linalg.norm(d - a) / size))
    P = [[a + (b - a) * i / I + (d - a) * j / J + (a - b + c - d) * i * j / I / J for i in range(I + 1)] for j in range(J + 1)]
    C = [[np.array(tint) * (glow if glow is not None else lit(p, n)) for p in row] for row in P]
    T = lambda i, j: (uv[0] + (uv[2] - uv[0]) * i / I, uv[1] + (uv[3] - uv[1]) * j / J)
    for j in range(J):
        for i in range(I):
            for t in (((i, j), (i + 1, j), (i + 1, j + 1)), ((i, j), (i + 1, j + 1), (i, j + 1))):
                out.setdefault(image, []).append(([P[y][x].tolist() for x, y in t], [list(T(x, y)) for x, y in t], [np.minimum(1, C[y][x]).tolist() for x, y in t], part))


# the last number: 3 stands still, 4 the carpet (the screens' light moves on it), 5 a tube that flickers, 6 + n somebody, 14 + n their arms
quad(V(X, 0, Z0), V(-X, 0, Z0), V(-X, 0, Z1), V(X, 0, Z1), UP, (2.1, 2.1, 2.1), CARPET, (0, 0, 5, 5.6), .45, part=4)
quad(V(X, H, Z0), V(-X, H, Z0), V(-X, H, Z1), V(X, H, Z1), -UP, (.16, .16, .20), size=.9)
for x, s in ((X, -1), (-X, 1)):
    quad(V(x, 0, Z0), V(x, 0, Z1), V(x, H, Z1), V(x, H, Z0), V(s, 0, 0), (.22, .18, .34), size=.7)
for z, s in ((Z0, 1), (Z1, -1)):
    quad(V(X, 0, z), V(-X, 0, z), V(-X, H, z), V(X, H, z), V(0, 0, s), (.22, .18, .34), size=.7)
for n, x in enumerate((X - .05, -X + .05)):
    quad(V(x, 2.60, Z0), V(x, 2.60, Z1), V(x, 2.635, Z1), V(x, 2.635, Z0), UP, glow=np.array(NEON[n]) * .75, part=5 if n else 3)

BLACK = (.30, .30, .34)
for o, f, g in machines:
    r = np.cross(-f, UP)                             # to the right of somebody facing the machine
    P = lambda d, y, w: o + f * d + UP * y + r * (w * WIDE / 2)
    c = np.array(GAMES[g][1]) / 255

    def panel(a, b, tint=BLACK, w=1, **k):           # across the machine, from (depth, height) a up to b
        n = f * (b[1] - a[1]) - UP * (b[0] - a[0])
        quad(P(*a, -w), P(*a, w), P(*b, w), P(*b, -w), n / np.linalg.norm(n), tint, **k)
    panel((.70, 0), (.70, .80)); panel((.70, .80), (.80, .87)); panel((.80, .87), (.80, .95))
    panel((.80, .95), (.45, 1.06), (.6, .6, .65)); panel((.50, 1.60), (.64, 1.63)); panel((.64, 1.80), (0, 1.80))
    panel((.45, 1.06), (.50, 1.60), (.10, .10, .12))
    panel((.462, 1.10), (.508, 1.57), w=.80, image=SCREENS, uv=(g % 6 / 6, 1 - (g // 6 + 1) / 4, (g % 6 + 1) / 6, 1 - g // 6 / 4), glow=.95)
    panel((.645, 1.63), (.645, 1.80), w=.97, image=MARQUEES, uv=cell(8 + g % 4 * 512, 8 + g // 4 * 144, 480, 128), glow=.95)
    for s in (-1, 1):                                # the coin slots
        q = [P(.703, y, s * .22 + e) for y, e in ((.50, -.07), (.50, .07), (.57, .07), (.57, -.07))]
        quad(*q, f, glow=V(.55, .12, .04))
    for s in (-1, 1):                                # the sides: art, and a bright edge
        u0, v0, u1, v1 = cell(8 + g % 8 * 256, 8 + g // 8 * 340, 240, 324)
        T = lambda d, y: (u0 + (u1 - u0) * d / .8, v0 + (v1 - v0) * y / 1.8)
        side = [(0, 0), (.70, 0), (.70, .80), (.80, .87), (.80, .95), (.45, 1.06), (.50, 1.60), (.64, 1.63), (.64, 1.80), (0, 1.80)]
        L = [lit(P(d, y, s), r * s) * 2.2 + .012 for d, y in side]
        for t in ((0, 1, 2), (0, 2, 5), (2, 3, 4), (2, 4, 5), (0, 5, 6), (0, 6, 9), (6, 7, 8), (6, 8, 9)):
            out.setdefault(ROOM, []).append(([P(*side[i], s).tolist() for i in t], [list(T(*side[i])) for i in t], [np.minimum(1, L[i]).tolist() for i in t], 3))
        for a, b in zip(side[1:9], side[2:]):
            quad(P(*a, s), P(*a, s * .965), P(*b, s * .965), P(*b, s), f, c * .16 + .02, glow=1.)

# ---- the players: people.pkl, by build_people.py, lit by the screen in front of them ----------------------
PEOPLE = [(15, 1.12, .02), (12, 1.14, -.03), (13, 1.55, .62), (16, 1.10, .0), (7, 1.13, .0), (4, 1.12, .03), (20, 1.12, -.02)]      # machine, how far from its back, to its side
for n, (mc, away, aside) in enumerate(PEOPLE):
    o, f, g = machines[mc]
    ahead, across = -f, np.cross(-f, UP)
    foot = o + f * away + across * aside
    for pts, normals, tri, tint, arm in pickle.load(open(os.path.join(art, 'people.pkl'), 'rb'))[n]:
        to = lambda q: q[:, :1] * across + q[:, 1:2] * UP + q[:, 2:] * ahead
        W = foot + to(pts)
        L = np.array([lit(p, q) + .014 for p, q in zip(W, to(normals))])        # a little light from the room itself
        for t, c in zip(tri, tint):
            out.setdefault(None, []).append((W[t].tolist(), [[0, 0]] * 3, np.minimum(1, L[t] * c * 6.5).tolist(), [6 + n + 8 * int(a) for a in arm[t]]))
spot = [(o + f * .55 + UP * 1.3).tolist() + f.tolist() for o, f, g in sorted(machines, key=lambda q: q[2])]
pickle.dump((out, spot), open(out_f, 'wb'), protocol=4)
print(sum(len(v) for v in out.values()), 'triangles,', len(machines), 'machines,', len(PEOPLE), 'people')
