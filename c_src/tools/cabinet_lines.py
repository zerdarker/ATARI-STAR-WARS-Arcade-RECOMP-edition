"""The menu's turning cabinet: the parts of build_cabin.py as strokes, and the solid panels that hide what is behind them.
usage: python cabinet_lines.py loops.pkl panel.pkl selector_src/cabinet_lines.h
Inches: u from the screen end, v up, x to the player's right. Written in millimetres: x to the left, y up, z to the screen."""
import math, pickle, sys

loops, (panel, tall) = (pickle.load(open(f, 'rb')) for f in sys.argv[1:3])
LENGTH, FLOOR, INNER, WOOD = 72.85, .3, 11.875, .75
WALL, CANOPY, BLACK, SEAT, PANEL, RED, YELLOW, WHITE, GREEN, FAINT = range(10)     # colours, see cabinet() in selector.c
lines, solid = [], []


def at(u, v, x): return (-x * 25.4, (v + FLOOR) * 25.4, (LENGTH / 2 - u) * 25.4)
def line(c, *p): lines.append((c, [tuple(round(k) for k in q) for q in p]))
def ring(c, p): line(c, *p, p[0])
def box(q): return min(a for a, b in q), min(b for a, b in q), max(a for a, b in q), max(b for a, b in q)


def ears(q):
    """triangles of a flat outline given in 2D, as indices"""
    n = list(range(len(q)))
    cross = lambda a, b, c: (q[b][0] - q[a][0]) * (q[c][1] - q[a][1]) - (q[b][1] - q[a][1]) * (q[c][0] - q[a][0])
    if sum(q[i - 1][0] * q[i][1] - q[i][0] * q[i - 1][1] for i in n) < 0:
        n.reverse()
    out = []
    while len(n) > 2:
        for i in range(len(n)):
            a, b, c = n[i - 1], n[i], n[(i + 1) % len(n)]
            if cross(a, b, c) > 1e-9 and not any(cross(a, b, k) >= 0 and cross(b, c, k) >= 0 and cross(c, a, k) >= 0 for k in n if k not in (a, b, c)):
                out.append((a, b, c))
                del n[i]
                break
            if cross(a, b, c) <= 1e-9 and abs(cross(a, b, c)) < 1e-6:
                del n[i]
                break
        else:
            raise SystemExit('cannot fill an outline')
    return out


def fill(flat, put):
    for t in ears(flat):
        solid.append([tuple(round(k) for k in put(*flat[i])) for i in t])


def quad(a, b, c, d):
    for t in ((a, b, c), (a, c, d)):
        solid.append([tuple(round(k) for k in p) for p in t])


def outline(w, h, tol):
    q = next(q for q in loops if (lambda b: abs(b[2] - b[0] - w) < .05 and abs(b[3] - b[1] - h) < .05)(box(q)))
    return thin(q[:-1], tol)


def thin(q, tol):
    """Douglas-Peucker on a closed outline, from its two farthest points"""
    def go(p):
        a, b = p[0], p[-1]
        d = math.dist(a, b)
        k, far = max(((i, abs((b[0] - a[0]) * (p[i][1] - a[1]) - (b[1] - a[1]) * (p[i][0] - a[0])) / d) for i in range(1, len(p) - 1)), key=lambda t: t[1], default=(0, 0))
        return go(p[:k + 1])[:-1] + go(p[k:]) if far > tol else [a, b]
    i, j = max(((i, j) for i in range(len(q)) for j in range(i)), key=lambda t: math.dist(q[t[0]], q[t[1]]))
    return go(q[j:i + 1])[:-1] + go(q[i:] + q[:j + 1])[:-1]


def inset(q, d):
    """the outline moved d inches inwards"""
    s = 1 if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(q, q[1:] + q[:1])) > 0 else -1
    out = []
    for a, b, c in zip(q[-1:] + q[:-1], q, q[1:] + q[:1]):
        n = []
        for p, r in ((a, b), (b, c)):
            l = math.dist(p, r)
            n.append((-(r[1] - p[1]) / l * s, (r[0] - p[0]) / l * s))
        k = d / max(.35, 1 + n[0][0] * n[1][0] + n[0][1] * n[1][1])
        out.append((b[0] + (n[0][0] + n[1][0]) * k, b[1] + (n[0][1] + n[1][1]) * k))
    return out


def far(cx, cy, k, yaw, pitch, roll):
    """a turned ship's point seen from far away"""
    def p(x, y, z):
        x, y = x * math.cos(roll) - y * math.sin(roll), x * math.sin(roll) + y * math.cos(roll)
        x, z = x * math.cos(yaw) + z * math.sin(yaw), z * math.cos(yaw) - x * math.sin(yaw)
        return cx + k * x, cy + k * (y * math.cos(pitch) - z * math.sin(pitch))
    return p


def tie(*view, bent=False):
    """a TIE, or Vader's with its bent wings: (colour, [(x, y) ...]) strokes"""
    p, out = far(*view), []
    for s in (-1, 1):
        if bent:
            for v in (-1, 1):
                out.append((WHITE, [p(s * 1.75, v * .5, -.95), p(s * 1.75, v * .5, .95), p(s * 1.05, v * 1.45, .7), p(s * 1.05, v * 1.45, -.7), p(s * 1.75, v * .5, -.95)]))
            for z in (-.95, .95):
                out.append((WHITE, [p(s * 1.75, -.5, z), p(s * 1.75, .5, z)]))
        else:
            out.append((WHITE, [p(s * 1.5, y, z) for y, z in ((1.6, -.6), (1.6, .6), (0, 1.15), (-1.6, .6), (-1.6, -.6), (0, -1.15), (1.6, -.6))]))
        out.append((WHITE, [p(s * .6, 0, 0), p(s * (1.75 if bent else 1.5), 0, 0)]))
    x, y = p(0, 0, 0)
    out.append((WHITE, [(x + view[2] * .62 * math.cos(a * math.pi / 4), y + view[2] * .62 * math.sin(a * math.pi / 4)) for a in range(9)]))
    return out


def xwing(*view):
    """an X-wing: (colour, [(x, y) ...]) strokes"""
    p = far(*view)
    out = [(WHITE, [p(-.45, 0, -1.4), p(-.35, 0, .4), p(0, -.1, 3.2), p(.35, 0, .4), p(.45, 0, -1.4), p(-.45, 0, -1.4)]), (WHITE, [p(0, .5, -1.4), p(0, .5, 0), p(0, 0, 1.2)])]
    for a in (-1, 1):
        for b in (-1, 1):
            out.append((WHITE, [p(a * .45, b * .1, .1), p(a * 2.7, b * .95, -.3), p(a * 2.7, b * .95, -1.1), p(a * .45, b * .1, -1.2)]))
            out.append((RED, [p(a * 2.7, b * .95, -1.1), p(a * 2.7, b * .95, 1.2)]))
    return out


# ---- the side walls and their artwork (read off left_front.png and left_rear.png, inches) ----
front, rear = outline(38.98, 54.77, .35), outline(33.87, 41.84, .35)
fb, rb = box(front), box(rear)
front = [(a - fb[0], b - fb[1]) for a, b in front]
rear = [(LENGTH - (a - rb[0]), b - rb[1]) for a, b in rear]
R = 38.98
art = [
    # Vader: helmet, face, shoulders, cape; the sabre
    (WHITE, [(17.4, 30.4), (14.2, 30.2), (15.4, 33), (15.7, 36), (17.2, 38.2), (19.2, 38.8), (21.2, 38.2), (22.7, 36), (23, 33), (24.2, 30.2), (21, 30.4)]),
    (WHITE, [(15.6, 34.9), (17.4, 35.6), (19.2, 34.8), (21, 35.6), (22.8, 34.9)]),
    (WHITE, [(16.6, 34.3), (18.6, 33.7), (18, 32.6), (16.8, 33), (16.6, 34.3)]), (WHITE, [(21.8, 34.3), (19.8, 33.7), (20.4, 32.6), (21.6, 33), (21.8, 34.3)]),
    (WHITE, [(19.2, 33), (17.4, 30.4), (18.2, 29.4), (20.2, 29.4), (21, 30.4), (19.2, 33)]),
    (PANEL, [(5.4, 26.2), (9.6, 31.4), (12.4, 33), (14.6, 32.4), (16.4, 31)]), (PANEL, [(11, 29.6), (15.5, 28.4), (19.4, 28), (21.4, 30.4), (24.2, 31)]),
    (RED, [(23.6, 31), (34, 46.4), (24.8, 30.4)]), (WHITE, [(23, 32), (33.6, 47.6), (35.2, 47.8), (35, 46), (25.6, 30.4)]),
    # the Death Star's rim and dish, the coin door
    (CANOPY, [(.8, 27), (6, 26), (10.5, 23.8), (14, 20.8), (16, 17.6)]), (CANOPY, [(24.6, 11), (26, 7.4), (27, 3.6), (27.4, 1.4)]),
    (CANOPY, [(1.4, 22.4), (3.4, 23.8), (6.2, 23), (10, 20.6), (13.4, 17), (15.6, 13.6), (15.6, 11.2), (12.6, 11.2), (8.4, 13.2), (4.2, 16.6), (1.6, 20.2), (1.4, 22.4)]),
    (BLACK, [(16.4, 6), (16.4, 25.4), (17.2, 26), (23.4, 26), (24.2, 25.2), (24.2, 6.4), (23.4, 5.6), (17, 5.6), (16.4, 6)]), (BLACK, [(16.4, 15.7), (24.2, 15.7)]),
    (RED, [(17.6, 23), (17.6, 24.6), (18.8, 24.6), (18.8, 23), (17.6, 23)]), (RED, [(20.1, 23), (20.1, 24.6), (21.3, 24.6), (21.3, 23), (20.1, 23)]),
    # a TIE and an X-wing exchanging fire
    *tie(27.2, 48.4, 1.0, .75, .15, .5),
    (RED, [(24.6, 46.6), (4, 34.2), (24.6, 45.8)]), (RED, [(24.8, 45.6), (5.8, 32.4), (25, 45)]),
    *xwing(11, 41, 1.75, -2.2, .35, .25),
    # rear: TIE Advanced, its fire, an X-wing below
    *[(c, [(R + a, b) for a, b in p]) for c, p in (
        *tie(27.9, 26.4, 1.5, .2, .35, .3, bent=True),
        (RED, [(27.6, 23.4), (15.4, 11.4)]), (RED, [(27.8, 23.4), (23, 12)]), (RED, [(28, 23.4), (24.4, 9.4)]),
        *xwing(17.4, 7.2, 2.1, -2.5, .5, .3))],
]
for s in (-1, 1):
    out = s * (INNER + WOOD)
    for q in (front, rear):
        ring(WALL, [at(u, v, out) for u, v in q])
        ring(WALL, [at(u, v, s * INNER) for u, v in q])
        ring(FAINT, [at(u, v, out) for u, v in inset(q, 1.1)])
        fill(q, lambda u, v: at(u, v, out))
        fill(q, lambda u, v: at(u, v, s * INNER))
        for a, b in zip(q, q[1:] + q[:1]):
            quad(at(*a, out), at(*b, out), at(*b, s * INNER), at(*a, s * INNER))
    for c, q in art:
        line(c, *[at(u, v, out + s * .1) for u, v in q])

# ---- the canopy: two arches, their windows, the smoked glass (which hides nothing) ----
arch = outline(17.11, 46.01, .3)
ab = box(outline(17.11, 46.01, .01))
cut = [thin(s[:-1], .3) for s in loops if (lambda b: b[0] > ab[0] and b[1] > ab[1] and b[2] < ab[2] and b[3] < ab[3] and b[3] - b[1] > 8)(box(s))]
T = math.radians(70)
turned = lambda q: [(a * math.cos(T) - b * math.sin(T) + 39.24, a * math.sin(T) + b * math.cos(T) - 64.9) for a, b in q]
arch, cut = turned(arch), [turned(c) for c in cut]
ARCH = INNER - 2 * WOOD
for s in (-1, 1):
    for x in (INNER, ARCH):
        ring(CANOPY, [at(u, v, s * x) for u, v in arch])
        fill(arch, lambda u, v: at(u, v, s * x))
    for a, b in zip(arch, arch[1:] + arch[:1]):
        quad(at(*a, s * INNER), at(*b, s * INNER), at(*b, s * ARCH), at(*a, s * ARCH))
    for c in cut:
        ring(WALL, [at(u, v, s * (INNER + .1)) for u, v in c])
glass = [(31.6, 54.2), (54.4, 58.3), (70.7, 49.2), (73.0, 40.6)]
for p in glass:
    line(FAINT, at(*p, -ARCH), at(*p, ARCH))
for s in (-1, 1):
    line(FAINT, *[at(*p, s * ARCH) for p in glass])


# ---- the boards between the walls ----
def sheet(c, profile, half=INNER, shut=False):
    for p in profile:
        line(c, at(*p, -half), at(*p, half))
    for a, b in zip(profile, profile[1:] + profile[:1] if shut else profile[1:]):
        quad(at(*a, -half), at(*b, -half), at(*b, half), at(*a, half))
    if half != INNER:
        for s in (-1, 1):
            line(c, *[at(*p, s * half) for p in (profile + profile[:1] if shut else profile)])
            if shut:
                fill(profile, lambda u, v: at(u, v, s * half))


sheet(WALL, [(6.9, 1), (1, 24), (1, 38.6), (19.5, 51.9), (29.3, 53.95), (33.4, 52)])
sheet(BLACK, [(6, 3.6), (48.4, 4), (49.5, 11.4)])
sheet(SEAT, [(49.5, 12.3), (50.6, 12.7), (63.3, 10.1), (69.1, 39.4)])
sheet(WALL, [(63.4, 1), (67.4, 21), (72.6, 24.2), (72.6, 26.3)])
sheet(CANOPY, [(69, 41.3), (72.8, 40.7), (73.4, 39.2), (72.6, 38.6), (69.1, 39.4)], ARCH, True)
for k in range(-4, 5):                                                                   # the ribbed mat
    line(FAINT, at(26, 4.2, k * 2.4), at(48, 4.2, k * 2.4))
for s in (-1, 1):                                                                        # the seat's cushion and back, stitched
    line(SEAT, at(51.4, 12.75, s * 9.5), at(62.4, 10.5, s * 9.5), at(67.6, 36.5, s * 9.5))
line(SEAT, at(67.6, 36.5, -9.5), at(67.6, 36.5, 9.5))

# ---- the lit sign on the back: one title per game, on the same board ----
sign = [(0, 0), (23.75, 0), (23.75, 8.2), (22.25, 8.2), (22.25, 12.4), (1.5, 12.4), (1.5, 8.2), (0, 8.2)]
S = lambda a, v, lift=0: at(72.6 + lift, 26.3 + v, INNER - a)                            # read from behind
ring(PANEL, [S(*p) for p in sign])
fill(sign, S)
LETTERS = {'S': '01 10 30 41 42 33 13 04 05 16 36 45', 'T': '06 46 , 20 26', 'A': '00 04 26 44 40 , 02 42', 'R': '00 06 36 45 44 33 03 , 13 40',
           'W': '06 10 23 30 46', 'I': '10 30 , 20 26 , 16 36', 'H': '00 06 , 40 46 , 03 43', 'E': '40 00 06 46 , 03 33', 'M': '00 06 23 46 40',
           'P': '00 06 36 45 44 33 03', 'K': '00 06 , 46 03 40', 'B': '03 33 44 45 36 06 00 30 41 42 33', 'C': '41 30 10 01 05 16 36 45', ' ': ''}


def title(*words):
    out = []
    for text, v, k, c in words:
        a = 11.875 - (5.6 * len(text) - 1.6) * k / 2
        for ch in text:
            out += [(c, [tuple(round(n) for n in S(a + int(p[0]) * k, v + int(p[1]) * k, .15)) for p in stroke.split()]) for stroke in LETTERS[ch].split(' , ') if stroke]
            a += 5.6 * k
    return out


titles = {'sw': title(('ATARI', 9.3, .2, WHITE), ('STAR', 5.3, .58, YELLOW), ('WARS', 1.2, .58, PANEL)),
          'esb': title(('ATARI', 10.6, .2, WHITE), ('STAR WARS', 7.5, .4, YELLOW), ('THE EMPIRE', 4.3, .38, PANEL), ('STRIKES BACK', 1.3, .34, PANEL))}
line(FAINT, S(1, .7, .1), S(22.8, .7, .1))

# ---- the housing round the screen ----
G = lambda x, v, d=0: at(33.5 + .12 * (33.6 - v) + d, v, x)
O = lambda x, v, d=0: at(33.5 - .311 * (v - 33.6) + d, v, x)
both = lambda q: q + [(-x, v) for x, v in reversed(q)]
rim = both([(8.75, 33.7), (8.75, 46.2), (6.7, 48.65)])
hole = both([(6.35, 33.7), (8.2, 35.3), (8.2, 45.05), (6.3, 47.06)])
ring(WHITE, [O(*p, .15) for p in hole])
fill(rim, O)
fill([(-11.875, 19.8), (11.875, 19.8), (11.875, 37.7), (-11.875, 37.7)], lambda x, v: G(x, v, -.3))
hood = lambda u, v, s: at(u, v, s * (8.75 + .085 * (u - 33.5 + .311 * (v - 33.6))))
for s in (-1, 1):
    ring(BLACK, [G(s * x, v) for x, v in ((8.3, 34.75), (6.2, 32.35), (8.35, 29), (8.5, 34.6))])
    E, L, P = (33.1, 37.8), (38.5, 47.1), (33.1, 51.7)
    line(BLACK, O(s * 8.75, 37.7), hood(*E, s), hood(*L, s), hood(*P, s), O(s * 6.7, 48.65))
    line(BLACK, hood(*L, s), at(*L, s * INNER))
    quad(O(s * 8.75, 37.7), hood(*E, s), hood(*L, s), O(s * 8.75, 46.2))
    quad(O(s * 8.75, 46.2), hood(*L, s), hood(*P, s), O(s * 6.7, 48.65))
    quad(hood(*E, s), hood(*L, s), at(*L, s * INNER), at(*E, s * INNER))
    quad(hood(*L, s), hood(*P, s), at(*P, s * INNER), at(*L, s * INNER))
    ring(RED, [hood(u + .3, v, s) for u, v in ((37.2, 46.7), (33.2, 49.4), (31.6, 45.6), (32.8, 39.4))])
    for d in (-.8, .8):                                                                  # the pipes and their elbow
        line(BLACK, at(38.6, 47.2, s * 10.45 + d), at(34, 38, s * 10.45 + d))
        line(BLACK, at(34.2, 36, s * 10.45 + d), at(35.6, 26, s * 10.45 + d * .8), at(35.9, 22.4, s * 10.45))
    ring(BLACK, [at(34.6 + .2 * math.cos(k * math.pi / 4), 37.2 + 1.3 * math.cos(k * math.pi / 4), s * 10.45 + 1.3 * math.sin(k * math.pi / 4)) for k in range(8)])
quad(at(28.8, 48.65, -6.7), at(28.8, 48.65, 6.7), at(33.1, 51.7, 9.2), at(33.1, 51.7, -9.2))
line(BLACK, at(33.1, 51.7, -9.2), at(33.1, 51.7, 9.2))
for a in (-3.6, 1.2):
    ring(GREEN, [at(u, v - .1, x) for u, v, x in ((30, 49.4, a), (30, 49.4, a + 2.4), (32.6, 51.2, a + 2.7), (32.6, 51.2, a - .2))])
for k in range(-3, 4):
    line(BLACK, G(k * 1.5, 32.7, .3), G(k * 1.5, 31.2, .6))

# the picture: a TIE in the sight
pic = lambda x, y: O(x, 40.33 + y, .25)
ring(FAINT, [pic(x, y) for x, y in ((-7.65, -5.4), (7.65, -5.4), (7.65, 5.4), (-7.65, 5.4))])
yaw = .55
flat = lambda x, y, z: pic((x * math.cos(yaw) + z * math.sin(yaw)) * 2.1, y * 2.1 + .6)
for e in (-1, 1):
    wing = [(0, -1.25), (1.3, -.7), (1.3, .7), (0, 1.25), (-1.3, .7), (-1.3, -.7)]
    ring(GREEN, [flat(e * 1.9, a, b) for a, b in wing])
    line(GREEN, flat(e * .6, 0, 0), flat(e * 1.9, 0, 0))
ring(GREEN, [flat(.6 * math.cos(k * math.pi / 4), .6 * math.sin(k * math.pi / 4), 0) for k in range(8)])
for e in (-1, 1):
    line(RED, pic(e * 7.2, -5), pic(e * 1.6, -1))

# ---- the control panel and the yoke ----
bend = [(36.23, 16.72), (36.27, 19.27), (34.55, 21.67), (33.6, 29.35)]
arc = [0]
for a, b in zip(bend, bend[1:]):
    arc.append(arc[-1] + math.dist(a, b))


def on(x, s, lift=.3):
    i = max(k for k in range(3) if arc[k] <= s + 1e-6)
    (u0, v0), (u1, v1), k = bend[i], bend[i + 1], (s - arc[i]) / (arc[i + 1] - arc[i])
    d = math.dist((u0, v0), (u1, v1))
    return at(u0 + (u1 - u0) * k + (v1 - v0) / d * lift, v0 + (v1 - v0) * k - (u1 - u0) / d * lift, x - INNER)


shape = [(x, min(max(s, 0) * arc[-1] / tall, arc[-1])) for x, s in panel]
ring(PANEL, [on(*p) for p in shape])
for s, x0, x1 in ((arc[1], .1, 23.7), (arc[2], 4.6, 18.9)):
    line(PANEL, on(x0, s), on(x1, s))
fill([(0, 0), (23.75, 0), (23.75, arc[1]), (0, arc[1])], lambda x, s: on(x, s, 0))
fill([(0, arc[1]), (23.75, arc[1]), (18.9, arc[2]), (4.6, arc[2])], lambda x, s: on(x, min(max(s, arc[1]), arc[2]), 0))
fill([(4.6, arc[2]), (18.9, arc[2]), (18.9, arc[3]), (4.6, arc[3])], lambda x, s: on(x, min(s, arc[3]), 0))
for c, x, s, w, h in ((RED, 5.6, 8.4, 1, 1.2), (RED, 5.6, 4.6, 1, 1.2), (RED, 10.4, 4.8, 2.4, 1), (GREEN, 16.2, 4, 1.9, 2), (RED, 16.5, 8.8, 1.1, .8), (YELLOW, 1.6, 1.2, 1.2, .3), (RED, 6.2, 1.2, 1.4, .3), (WHITE, 19.6, .5, 2.4, 1.3)):
    ring(c, [on(a, b, .45) for a, b in ((x, s), (x + w, s), (x + w, s + h), (x, s + h))])
hub, up = on(INNER, 9 * arc[-1] / tall, 0), [p - q for p, q in zip(on(INNER, arc[3], 0), on(INNER, arc[2] + .01, 0))]
l = math.hypot(*up)
up = [k / l for k in up]
Y = lambda x, f, g: (hub[0] - x, hub[1] + up[1] * g + up[2] * f, hub[2] + up[2] * g - up[1] * f)      # mm: across, out of the panel, up along it
side = [(0, -58), (30, -58), (126, -44), (126, 44), (30, 58), (0, 58)]
for s in (-1, 1):
    ring(WHITE, [Y(s * 55, *p) for p in side])
    fill(side, lambda f, g: Y(s * 55, f, g))
    grip = [(68, 66), (100, 66), (108, -20), (96, -56), (76, -56), (72, 0)]
    for w in (-10, 10):
        ring(CANOPY, [Y(s * (107 + w - g * .27), f, g) for f, g in grip])
    fill(grip, lambda f, g: Y(s * (107 - g * .27), f, g))
    for g in (-14, 14):
        line(CANOPY, Y(s * 57, 84, g), Y(s * 96, 84, g))
for a, b in zip(side, side[1:]):
    quad(Y(-55, *a), Y(55, *a), Y(55, *b), Y(-55, *b))
    line(WHITE, Y(-55, *b), Y(55, *b))

with open(sys.argv[3], 'w') as f:
    f.write("/* cabinet_lines.h - made by c_src/tools/cabinet_lines.py: the cockpit cabinet in millimetres (x left, y up, z to the screen).\n"
            " * cabinet_lines, and the back sign's title for each game: colour, number of points, x y z ... ; cabinet_solid: triangles that hide what is behind them */\n")
    for name, part in (('lines', lines), ('title_sw', titles['sw']), ('title_esb', titles['esb'])):
        f.write('static const short cabinet_%s[] = {\n' % name)
        for c, p in part:
            f.write('    %d,%d, %s\n' % (c, len(p), ' '.join('%d,%d,%d,' % q for q in p)))
        f.write('    -1\n};\n')
    f.write('static const short cabinet_solid[][9] = {\n')
    for t in solid:
        f.write('    { %s },\n' % ', '.join('%d,%d,%d' % p for p in t))
    f.write('};\n')
print(len(lines), 'lines', sum(len(p) - 1 for c, p in lines), 'strokes', len(solid), 'triangles')
