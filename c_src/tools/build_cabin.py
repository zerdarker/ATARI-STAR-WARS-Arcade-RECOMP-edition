"""The cockpit cabinet, built in Blender. Outlines: the cut plan (swcockpit.dxf, inches). Placement: measured on
photos of a real one (fit.py). Artwork: art.py's straightened photos, plus the old model's small decals.
usage: blender -b -P build_cabin.py -- loops.pkl gozer.pkl old_model_folder art_folder out.blend out.pkl
Plan axes: u = inches from the screen end, v = inches up. Blender: x = the player's right, y = towards the screen, z up, metres."""
import math, os, pickle, random, sys
import bpy
from mathutils import Matrix, Vector, geometry
from mathutils.bvhtree import BVHTree

loops_f, old_f, tex_dir, art_dir, blend_f, out_f = sys.argv[sys.argv.index('--') + 1:]
loops = pickle.load(open(loops_f, 'rb'))           # closed outlines of the plan, made by dxf.py
old = pickle.load(open(old_f, 'rb'))
IN = 0.0254
LENGTH, FLOOR = 72.85, 0.3                         # walls end to end; the glides under them
INNER, WOOD = 23.75 * IN / 2, 0.75 * IN
ARCH = INNER - 2 * WOOD                            # two boards per arch, inside the walls: the marquee's notches say so
EYE = Vector((0, -.34, 1.12))
art = lambda n: os.path.join(art_dir, n)

BLACK, PLASTIC, SEAT, BROWN, METAL = (.12, .12, .135), (.135, .135, .15), (.13, .13, .15), (.20, .13, .10), (.30, .30, .33)
parts = {}                                         # name -> [(3 points, 3 uv, image, rgb, normal, lit from behind)]


def box(q):
    return min(a for a, b in q), min(b for a, b in q), max(a for a, b in q), max(b for a, b in q)


def simpler(q, tol=.03):
    """fewer points, never further than tol inches from the plan"""
    q = list(q)
    i = 0
    while i < len(q) and len(q) > 4:
        a, b, c = q[i - 1], q[i], q[(i + 1) % len(q)]
        d = math.dist(a, c)
        off = abs((c[0] - a[0]) * (b[1] - a[1]) - (c[1] - a[1]) * (b[0] - a[0])) / d if d else 0
        if off < tol and d < 40:
            del q[i]
            i += 1                                 # not two in a row: the error would add up
        else:
            i += 1
    return q


def outline(w, h):
    """the loop of the plan with this size (the two sides of a pair: the first one)"""
    for q in loops:
        b = box(q)
        if abs(b[2] - b[0] - w) < .05 and abs(b[3] - b[1] - h) < .05:
            return simpler(q[:-1])
    raise SystemExit('no part %sx%s in the plan' % (w, h))


def at(u, v, x):
    return Vector((x, (LENGTH / 2 - u) * IN, (v + FLOOR) * IN))


def tri(part, p, n, rgb, image=None, uv=((0, 0),) * 3, glow=False):
    n = n if isinstance(n, tuple) else (n, n, n)     # one normal per corner: round things look round
    if (p[1] - p[0]).cross(p[2] - p[0]).dot(n[0] + n[1] + n[2]) < 0:
        p, uv, n = (p[0], p[2], p[1]), (uv[0], uv[2], uv[1]), (n[0], n[2], n[1])
    parts.setdefault(part, []).append((p, uv, image, rgb, n, glow))


def face(part, pts, rgb=(1, 1, 1), image=None, uv=None, n=None, glow=False):
    """a flat outline seen from the seat, unless n says which way it looks"""
    a = geometry.normal(pts)
    if a.dot(n if n else EYE - pts[0]) < 0:
        a = -a
    for t in geometry.tessellate_polygon([pts]):
        tri(part, [pts[i] for i in t], a, rgb, image, [uv[i] for i in t] if uv else ((0, 0),) * 3, glow)


def prism(part, pts, depth, rgb, holes=()):
    """an outline with holes, given a thickness along `depth`"""
    d = depth.normalized()
    rings = []
    for k, r in enumerate([pts, *holes]):
        ccw = sum(((a - r[0]).cross(b - r[0]).dot(d) for a, b in zip(r, r[1:])), 0) > 0
        rings.append(r if ccw == (k == 0) else r[::-1])
    flat = [p for r in rings for p in r]
    for t in geometry.tessellate_polygon(rings):
        tri(part, [flat[i] for i in t], -d, rgb)
        tri(part, [flat[i] + depth for i in t], d, rgb)
    for r in rings:
        for a, b in zip(r, r[1:] + r[:1]):
            n = (b - a).cross(depth)
            if n.length > 1e-9:
                n.normalize()
                tri(part, [a, b, b + depth], n, rgb)
                tri(part, [a, b + depth, a + depth], n, rgb)


def board(part, uv, rgb, half=INNER):
    """a profile across the cabinet"""
    prism(part, [at(u, v, -half) for u, v in uv], Vector((2 * half, 0, 0)), rgb)


def tube(part, a, b, ra, rb, rgb, n=12):
    axis = (b - a).normalized()
    e = axis.orthogonal().normalized()
    f = axis.cross(e)
    ring = lambda c, r: [c + r * (math.cos(i * 2 * math.pi / n) * e + math.sin(i * 2 * math.pi / n) * f) for i in range(n)]
    p, q = ring(a, ra), ring(b, rb)
    for i in range(n):
        j = (i + 1) % n
        slope = axis * ((ra - rb) / (b - a).length)
        ni, nj = ((p[k] - a).normalized() + slope for k in (i, j))
        ni, nj = ni.normalized(), nj.normalized()
        tri(part, [p[i], p[j], q[j]], (ni, nj, nj), rgb)
        tri(part, [p[i], q[j], q[i]], (ni, nj, ni), rgb)
        tri(part, [a, p[i], p[j]], -axis, rgb)
        tri(part, [b, q[i], q[j]], axis, rgb)


# ---- the walls, their artwork, the boards between them -------------------------------------------------
front, rear = outline(38.98, 54.77), outline(33.87, 41.84)
fb, rb = box(front), box(rear)
front = [(a - fb[0], b - fb[1]) for a, b in front]
rear = [(LENGTH - (a - rb[0]), b - rb[1]) for a, b in rear]
for side, name in ((-1, 'left'), (1, 'right')):
    for q, part, u0, w, h in ((front, 'front', 0, 38.98, 54.77), (rear, 'rear', 38.98, 33.87, 41.84)):
        prism('wall', [at(u, v, side * INNER) for u, v in q], Vector((side * WOOD, 0, 0)), BLACK)
        face('side art', [at(u, v, side * (INNER + WOOD + .0006)) for u, v in q], (1, 1, 1), art('%s_%s.png' % (name, part)),
             [((u - u0) / w, v / h) for u, v in q], Vector((side, 0, 0)))

board('screen end', [(6.9, 1), (1, 24), (1, 38.6), (19.5, 51.9), (29.3, 53.95), (33.4, 52.0), (33.2, 51.75), (29.2, 53.4), (19.8, 51.2), (1.75, 38.2), (1.75, 24.2), (7.6, 1.2)], BLACK)
board('floor', [(6, 3.2), (63.4, 3.2), (63.4, 4), (6, 4)], BLACK)
face('floor cover', [at(u, 4.05, x * INNER) for u, x in ((25, -1), (48.3, -1), (48.3, 1), (25, 1))], (.8, .8, .85),
     os.path.join(tex_dir, 'model/Concrete_Scored_Jointless.jpg'), [(0, 0), (0, 3), (3, 3), (3, 0)])
board('seat', [(48.2, 4.5), (49, 4.4), (50.2, 11), (49.5, 11.1)], BLACK)
board('seat', [(49.4, 10.8), (62.9, 8.1), (63.3, 10.1), (50.6, 12.7), (49.7, 12.3)], SEAT)
board('seat', [(63.7, 1), (69.8, 39.3), (69.1, 39.4), (62.3, 1)], SEAT)
board('rear panel', [(63.8, 1), (67.6, 21), (67.2, 21), (63.2, 1)], BROWN)
board('light box', [(67.6, 21), (72.3, 23.9), (72.6, 26.3), (72.2, 26.3), (71.8, 24.4), (67.2, 21.7)], BLACK)


def plate(part, c, along, w, h, rgb):
    """a grille screwed on a board"""
    along = along.normalized()
    n = along.cross(Vector((1, 0, 0)))
    n = n if n.dot(EYE - c) > 0 else -n
    q = [c + Vector((sx * w / 2, 0, 0)) + along * sy * h / 2 for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    prism(part, q, n * .004, rgb)
    for k in range(-3, 4):
        prism(part, [p + n * .004 for p in (lambda m: [m + Vector((s * w * .42, 0, 0)) + along * t for s, t in ((-1, -.0025), (1, -.0025), (1, .0025), (-1, .0025))])(c + along * k * h * .12)], n * .002, rgb)


back = at(69.1, 39.4, 0) - at(62.9, 4.4, 0)
for x in (-.15, .15):
    plate('speakers', at(68.05, 33.5, x), back, .20, .105, PLASTIC)
    plate('speakers', at(48.8, 7.8, x), at(49.5, 11.1, 0) - at(48.2, 4.5, 0), .20, .10, PLASTIC)

# ---- the canopy: on each side a frame with three windows on a solid board, both inside the walls -------
arch = outline(17.11, 46.01)
ab = box(outline(17.11, 46.01))
cut = [simpler(s[:-1]) for s in loops if (lambda b: b[0] > ab[0] and b[1] > ab[1] and b[2] < ab[2] and b[3] < ab[3] and b[3] - b[1] > 8)(box(s))]
T = math.radians(70)                               # fit.py: 5 px of error on a 1000 px photo
placed = lambda q: [(a * math.cos(T) - b * math.sin(T) + 39.24, a * math.sin(T) + b * math.cos(T) - 64.9) for a, b in q]
arch, cut = placed(arch), [placed(c) for c in cut]
glass = [(31.6, 54.2), (54.4, 58.3), (70.7, 49.2), (73.0, 40.6)]
for side in (-1, 1):
    prism('canopy', [at(u, v, side * INNER) for u, v in arch], Vector((-side * WOOD, 0, 0)), BLACK, [[at(u, v, side * INNER) for u, v in c] for c in cut])
    prism('canopy', [at(u, v, side * (INNER - WOOD)) for u, v in arch], Vector((-side * WOOD, 0, 0)), BLACK)
    for c in cut:
        face('canopy art', [at(u, v, side * (INNER - WOOD + .0006)) for u, v in c], (1.6, 1.6, 1.6), art('canopy.png'),
             [((u - 30.5) / 43.7, (v - 35) / 24.2) for u, v in c], Vector((side, 0, 0)))
    for (u0, v0), (u1, v1) in zip(glass, glass[1:]):      # the strips the windows are screwed to
        a, b = at(u0, v0, side * ARCH), at(u1, v1, side * ARCH)
        down = Vector((1, 0, 0)).cross(b - a).normalized()
        down = down if down.z < 0 or abs(down.z) < .3 and down.y > 0 else -down
        prism('window strips', [a, b, b + down * .016, a + down * .016], Vector((-side * .018, 0, 0)), METAL)
        for k in range(1, 6):
            c = a.lerp(b, k / 6) + down * .008 - Vector((side * .018, 0, 0))
            tube('window strips', c, c - Vector((side * .003, 0, 0)), .004, .003, BLACK, 8)
for a, b in zip(glass, glass[1:]):
    face('window', [at(*a, -ARCH), at(*b, -ARCH), at(*b, ARCH), at(*a, ARCH)], (1, 1, 1), 'glass', [(0, 0), (0, 1), (1, 1), (1, 0)])
board('window retainer', [(30.4, 53.5), (33.3, 52.05), (33.6, 52.5), (31.6, 54.4)], BLACK)
board('rear shelf', [(69, 41.3), (72.8, 40.7), (73.4, 39.2), (73.4, 38.6), (72.6, 38.6), (69.1, 39.4)], BLACK, ARCH)
sign = [(0, 0), (23.75, 0), (23.75, 8.2), (22.25, 8.2), (22.25, 12.4), (1.5, 12.4), (1.5, 8.2), (0, 8.2)]
face('marquee', [at(72.6, 26.3 + v, a * IN - INNER) for a, v in sign], (1, 1, 1), art('marquee.png'), [(a / 23.75, v / 12.4) for a, v in sign], Vector((0, -1, 0)), True)

# ---- the display housing: one black moulding. Measured on photo rr8 (releve.py), shape checked on uk1, where it stands alone
TRIM = (.095, .095, .105)                          # black plastic: its shape shows by its sheen
SHELL = (.088, .088, .097)
GREY = lambda a: (a, a, a * 1.06)
G = lambda x, v, d=0: at(33.5 + .12 * (33.6 - v) + d, v, x * IN)            # the lower front: legs and rail (inches, d towards the player)
O = lambda x, v, d=0: at(33.5 - .311 * (v - 33.6) + d, v, x * IN)           # the screen's surround, leaning back
flip = lambda q: [(-x, *rest) for x, *rest in reversed(q)]


def soft(q, times=2):
    """an open outline with its corners rounded off"""
    for _ in range(times):
        q = [q[0]] + [a.lerp(b, k) for a, b in zip(q, q[1:]) for k in (.25, .75)] + [q[-1]]
    return q


def loft(part, rings, middles, rgb):
    """a skin over outlines of the same length, shaded round; middles: a point inside each"""
    N, M = len(rings), len(rings[0])
    normals = []
    for i, (ring, c) in enumerate(zip(rings, middles)):
        row = []
        for j, p in enumerate(ring):
            s = ring[min(j + 1, M - 1)] - ring[max(j - 1, 0)]
            t = rings[min(i + 1, N - 1)][j] - rings[max(i - 1, 0)][j]
            n = s.cross(t).normalized()
            row.append(n if n.dot(p - c) > 0 else -n)
        normals.append(row)
    for i in range(N - 1):
        for j in range(M - 1):
            a, b, c, d = (i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j)
            for t in ((a, b, c), (a, c, d)):
                tri(part, [rings[k][l] for k, l in t], tuple(normals[k][l] for k, l in t), rgb)


def bead(part, pts, r, rgb):
    """a moulded edge that catches the light"""
    for a, b in zip(pts, pts[1:]):
        tube(part, a, b, r * IN, r * IN, rgb, 6)


# the picture: 4:3, as large as the opening's cut corners allow, on the tube's black glass
SW, SH, LEAN = 15.3 * IN, 11.475 * IN, .311
mid = at(30.75, 40.33, 0)
up = Vector((0, LEAN, 1)).normalized()
to_eye = Vector((0, -1, LEAN)).normalized()
SPOT = lambda x, y, a=0: mid + Vector((x, 0, 0)) + up * y + to_eye * a
screen = [SPOT(sx * SW / 2, sy * SH / 2) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
glass_ = [SPOT(sx * 9 * IN, sy * 8 * IN, -.001) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
prism('screen frame', glass_, -to_eye * .002, (.012, .012, .015), [[p - to_eye * .001 for p in [SPOT(sx * (SW / 2 - .001), sy * (SH / 2 - .001)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]]])
half = [(8.2, 35.3), (8.2, 45.05), (6.3, 47.06)]
hole8 = [(6.35, 33.7)] + half
hole8 = hole8 + flip(hole8)
rim8 = [(8.75, 33.7), (8.75, 46.2), (6.7, 48.65)]
rim8 = rim8 + flip(rim8)
prism('housing', [O(*p) for p in rim8], Vector((0, .75 * IN, 0)), SHELL, [[O(*p) for p in hole8]])
bead('housing', [O(x, v, .02) for x, v in hole8[1:7]], .10, GREY(.115))

# the lower front, notched for the control panel
notch, deep = [(8.75, 19.8), (8.6, 28.0), (6.45, 30.4)], [(8.15, 19.8), (8.05, 27.75), (6.2, 29.8)]
sill = [(6.35, 33.7), (8.3, 35.4), (8.75, 37.7), (11.875, 37.7), (11.875, 19.8)]
corner = [(8.3, 34.75), (6.2, 32.35), (6.35, 31.95), (8.35, 29.0), (8.5, 29.2), (8.5, 34.6)]             # the sunk triangles
plate_ = sill + notch
prism('housing', [G(*p) for p in plate_ + flip(plate_)], Vector((0, .75 * IN, 0)), SHELL, [[G(*p) for p in corner], [G(*p) for p in flip(corner)]])
for q in (corner, flip(corner)):
    face('housing', [G(x, v, -.16) for x, v in q], GREY(.115))
    c = (sum(x for x, _ in q) / len(q), sum(v for _, v in q) / len(q))
    for a, b in zip(q, q[1:] + q[:1]):
        inner = [(x + (c[0] - x) * .10, v + (c[1] - v) * .10) for x, v in (b, a)]
        face('housing', [G(*a), G(*b), *[G(x, v, -.15) for x, v in inner]], GREY(.08))
    bead('housing', [G(x, v, -.02) for x, v in q + q[:1]], .07, GREY(.10))
for s in (-1, 1):
    bead('housing', [G(s * x, v, .02) for x, v in ((0, 33.7), (6.35, 33.7), (8.3, 35.4), (8.75, 37.7))], .11, GREY(.115))
    for a, b, c, d in zip(notch, notch[1:], deep, deep[1:]):
        face('housing', [G(s * a[0], a[1]), G(s * b[0], b[1]), G(s * d[0], d[1], -.7), G(s * c[0], c[1], -.7)], GREY(.075))
    bead('housing', [G(s * x, v, .01) for x, v in notch], .09, GREY(.095))
    # the hood: its flank, the facet at the cut corner, the strip that carries the pipe, the flange above
    X = lambda u, v: 8.75 + .085 * (u - 33.5 + .311 * (v - 33.6))
    H = lambda u, v, dx=0: at(u, v, s * (X(u, v) - dx) * IN)
    E, LG, TP = (33.1, 37.8), (38.5, 47.1), (33.1, 51.7)
    face('housing', [O(s * 8.75, 37.7), O(s * 8.75, 46.2), H(*TP), H(39.0, 47.6), H(*LG), H(*E)], SHELL)
    face('housing', [O(s * 8.75, 46.2), O(s * 6.7, 48.65), H(*TP)], SHELL)
    face('housing', [H(*E), H(*LG), at(*LG, s * INNER), at(*E, s * INNER)], SHELL)
    prism('housing', [H(39.0, 47.6), H(*TP), at(*TP, s * INNER), at(39.0, 47.6, s * INNER)], (at(38.5, 47.1, 0) - at(39.0, 47.6, 0)) * .8, SHELL)
    bead('housing', [H(*E, .02), H(*LG, .02), H(39.0, 47.6, .02), H(*TP, .02)], .09, GREY(.11))
    for x in (9.9, 10.6, 11.3):                    # the ribs above the pipe
        tube('pipes', at(38.7, 47.85, s * x * IN), at(33.5, 51.2, s * x * IN), .30 * IN, .30 * IN, TRIM, 14)
    # its lit instruments, laid as on the photo
    key = os.path.join(tex_dir, 'model/Color_D23.JPG')
    face('instruments', [H(*q, .04) for q in ((37.9, 47.0), (32.9, 50.1), (31.1, 45.9), (32.6, 38.7))], (.36, .36, .36), key, [(.085, .445), (.085, .94), (.375, .82), (.68, .445)], None, True)
    # the pipes along both edges: the same moulding on both sides, not a mirrored one (photo rr8)
    cx = s * .2655
    hi, lo = ((38.3, 47.0), (33.1, 38.4)), ((33.25, 36.2), (34.8, 22.4))

    def along(seg, k, off, x):
        """k along the pipe's axis, off inches out of the wall"""
        (u0, v0), (u1, v1) = seg
        du, dv = u1 - u0, v1 - v0
        size = math.hypot(du, dv)
        return at(u0 + du * k - dv / size * off, v0 + dv * k + du / size * off, x)

    for seg, turned in ((hi, ((-.04, .0235), (-.02, .0255), (.24, .0255), (.27, .0185), (.42, .0185), (.43, .0225), (.47, .0225), (.48, .0205), (1.02, .0205))),
                        (lo, ((-.03, .0225), (.58, .0225), (.595, .0205), (.605, .0190), (.78, .0190), (.84, .0100), (.845, .0080), (.985, .0062), (1, .0040)))):
        for (k0, r0), (k1, r1) in zip(turned, turned[1:]):
            tube('pipes', along(seg, k0, 0, cx), along(seg, k1, 0, cx), r0, r1, TRIM, 24)
    c = at(33.3, 37.35, cx - .035)                 # the elbow's rings
    turned = [(0, .0325), (.0012, .0352), (.0035, .037), (.0060, .037), (.0085, .0352), (.0100, .0325), (.0115, .0318)]
    turned = [(a + k * .013, r) for k in range(3) for a, r in turned]
    for (a, ra), (b, rb) in zip(turned, turned[1:]):
        tube('pipes', c + Vector((a, 0, 0)), c + Vector((b, 0, 0)), ra, rb, TRIM, 32)
    # the stepped plate beside the pipe, over the elbow; a chamfer runs along its front
    for plate_, x, w in (([(hi, .46, .92), (hi, .62, .92), (hi, .64, 1.10), (hi, .84, 1.10), (hi, .86, 1.28), (hi, 1.0, 1.32), (lo, .02, 1.34), (lo, .17, 1.30), (lo, .24, 1.0), (lo, .27, 1.0)], cx + .017, .011),
                         ([(lo, .27, .96), (lo, .50, .96), (lo, .52, .80)], cx + .013, .007)):
        ribs = [soft([along(seg, k, a, x + b) for a, b in ((0, -w), (off - .10, -w), (off, -w + .003), (off, w - .003), (off - .10, w), (0, w))]) for seg, k, off in plate_]
        ribs = [ribs[0]] + [[p.lerp(q, k) for p, q in zip(a, b)] for a, b in zip(ribs, ribs[1:]) for k in (.12, .5, .88)] + [ribs[-1]]
        loft('pipes', ribs, [(q[0] + q[-1]) / 2 for q in ribs], TRIM)
        face('pipes', ribs[0], TRIM)
        face('pipes', ribs[-1], TRIM)

roof = [(6.7, 28.82, 48.65), (6.75, 29.4, 48.85), (6.8, 29.5, 49.1), (9.19, 33.1, 51.7)]                   # the hood's ceiling: (half width, u, v)
for (x0, u0, v0), (x1, u1, v1) in zip(roof, roof[1:]):
    face('housing', [at(u0, v0, -x0 * IN), at(u0, v0, x0 * IN), at(u1, v1, x1 * IN), at(u1, v1, -x1 * IN)], SHELL)
bead('housing', [at(33.1, 51.7, x * IN) for x in (-9.19, 9.19)], .08, GREY(.16))
face('instruments', [at(u, v, x * IN) for u, v, x in ((29.58, 49.1, -4.9), (29.58, 49.1, 4.9), (33.05, 51.6, 7.2), (33.05, 51.6, -7.2))], (.24, .24, .24),
     os.path.join(tex_dir, 'model/Color_F01.JPG'), [(.235, .31), (.74, .31), (.845, .735), (.11, .735)], None, True)
ROW = lambda x, v, out: G(x / IN, v + .82, out / IN)
for k in range(7):                                 # the row of studs under the screen: a roof sloping to the player, everything rounded (photo rr8)
    x = (k - 3) * .0384
    skin = [(30.86, .0074, .0040, .0010), (30.90, .0078, .0054, .0080), (30.98, .0080, .0058, .0135), (31.08, .0081, .0060, .0153), (31.52, .0081, .0060, .0155),
            (31.64, .0085, .0061, .0155), (31.78, .0097, .0064, .0155), (32.10, .0099, .0065, .0154), (32.18, .0099, .0065, .0147), (32.24, .0099, .0066, .0132), (32.32, .0099, .0068, .0100),
            (32.42, .0098, .0066, .0053), (32.49, .0096, .0070, .0018), (32.53, .0092, .0070, 0)]          # height, half width at the wall, at the front, depth
    rows = [soft([ROW(x + a, v, o) for a, o in ((-w, 0), (-(w * .55 + n * .45), d * .5), (-n, d), (n, d), (w * .55 + n * .45, d * .5), (w, 0))]) for v, w, n, d in skin]
    loft('studs', rows, [ROW(x, min(max(v, 31.1), 32.0), -.002) for v, *_ in skin], GREY(.075))
for x in (-.096, .096):                            # a round hole between the last two at each end
    tube('studs', ROW(x, 31.45, 0), ROW(x, 31.45, .0025), .0100, .0088, GREY(.13), 24)
    tube('studs', ROW(x, 31.45, .0025), ROW(x, 31.45, .0027), .0072, .0072, (.012, .012, .014), 24)
    tube('studs', ROW(x, 31.45, .0027), ROW(x, 31.45, .0034), .0032, .0028, GREY(.09), 16)
board('under the panel', [(36.0, 16.6), (36.0, 17.0), (27, 16.4), (25.3, 4), (24.6, 4), (26.4, 16)], BLACK)

# ---- the control panel: one bent sheet, panel.png laid along it ----------------------------------------
bend = [(36.23, 16.72), (36.27, 19.27), (34.55, 21.67), (33.6, 29.35)]        # (u, v), from the front edge up
shape, tall = pickle.load(open(art('panel.pkl'), 'rb'))                     # art.py: outline in inches (x, s), height of the picture
arc = [0]
for a, b in zip(bend, bend[1:]):
    arc.append(arc[-1] + math.dist(a, b))


def clip(q, s, keep_above):
    out = []
    for a, b in zip(q, q[1:] + q[:1]):
        ia, ib = (a[1] >= s) == keep_above, (b[1] >= s) == keep_above
        if ia:
            out.append(a)
        if ia != ib:
            out.append((a[0] + (b[0] - a[0]) * (s - a[1]) / (b[1] - a[1]), s))
    return out


def on_panel(x, s, lift=0.0):
    """x inches from the left edge, s inches along the sheet"""
    i = max(k for k in range(len(bend) - 1) if arc[k] <= s + 1e-6)
    k = (s - arc[i]) / (arc[i + 1] - arc[i])
    (u0, v0), (u1, v1) = bend[i], bend[i + 1]
    d = at(u1, v1, 0) - at(u0, v0, 0)
    n = Vector((1, 0, 0)).cross(d).normalized()
    return at(u0 + (u1 - u0) * k, v0 + (v1 - v0) * k, x * IN - INNER) + n * lift


shape = [(x, s * arc[-1] / tall) for x, s in shape]
for lo, hi in zip(arc, arc[1:]):
    q = clip(clip(shape, lo + 1e-5, True), hi - 1e-5, False)
    face('control panel', [on_panel(x, s, .004) for x, s in q], (1.25, 1.25, 1.25), art('panel.png'), [(x / 23.75, s / arc[-1]) for x, s in q])
rim = [on_panel(x, s, .0035) for x, s in shape]
for a, b in zip(rim, rim[1:] + rim[:1]):
    face('control panel', [a, b, b + Vector((0, .012, -.004)), a + Vector((0, .012, -.004))], BLACK)
for i, (x, s) in enumerate(((20.0, .75), (21.4, .75), (20.0, 1.45), (21.4, 1.45))):
    prism('buttons', [on_panel(x + dx, s + ds, .004) for dx, ds in ((-.6, -.27), (.6, -.27), (.6, .27), (-.6, .27))], Vector((0, -.004, .001)), (.75, .16, .10) if i == 1 else (.55, .55, .52))

# ---- the flight yoke: shapes from photos of real ones (photos/yoke), in the panel's own axes -------------
hole = on_panel(11.875, 9.0 * arc[-1] / tall)
rise = (at(*bend[3], 0) - at(*bend[2], 0)).normalized()                     # up along the panel
out_ = Vector((1, 0, 0)).cross(rise)
out_ = out_ if out_.y < 0 else -out_                                        # out of the panel, to the player
GAP = .008                                         # the box stops short of the panel
YK = lambda x, f, g: hole + Vector((x, 0, 0)) + out_ * (f + GAP) + rise * g
# measured on the GRS copy's drawing (photos/yoke/plan-cote-grs.webp, 2.07 px per mm): f from the box's back, g from its axle
D = lambda px, py: (.127 - (876 - px) / 2070, (283 - py) / 2070)
INK, W = (.085, .085, .095), .0548
cover = [(0, -.058), (.0304, -.058), (.126, -.0435), (.126, .0435), (.0304, .058), (0, .058)]
for (a, b), pic, v0, v1 in zip(zip(cover, cover[1:]), (None, None, 'yoke_front', 'yoke_top', 'yoke_top'), (0, 0, 0, 0, .763), (1, 1, 1, .763, 1)):
    n = (out_ * (b[1] - a[1]) - rise * (b[0] - a[0])).normalized()
    face('yoke', [YK(-W, *a), YK(W, *a), YK(W, *b), YK(-W, *b)], (1, 1, 1) if pic else INK, art(pic + '.png') if pic else None,
         [(0, v0), (1, v0), (1, v1), (0, v1)], n)
tube('yoke', YK(0, -GAP - .004, 0), YK(0, 0, 0), .034, .034, INK, 24)
for s in (-1, 1):                                  # the side plates stand a little proud of the cover
    rim = [(0, -.0595), (.031, -.0595), (.124, -.0455), (.1275, -.042), (.1275, .042), (.124, .0455), (.031, .0595), (0, .0595)]
    prism('yoke', [YK(s * W, *p) for p in rim], Vector((s * .002, 0, 0)), INK)

# the grip from its top to its bottom: height on the drawing, far edge, player's edge (all px), half thickness (m)
GRIP = [(134, 752, 818, .0065), (138, 746, 824, .0098), (146, 742, 829, .0120), (158, 742, 832, .0127), (172, 744, 834.5, .0128), (188, 745, 836.5, .0128),
        (203, 741, 838, .0128), (216, 734, 839, .0128), (232, 730.5, 839.5, .0128), (246, 735, 840, .0128), (262, 743, 840, .0128), (283, 748, 839.5, .0128),
        (305, 748.5, 838.5, .0128), (328, 746, 837, .0128), (350, 742.5, 835, .0128), (368, 741, 833.5, .0128), (380, 741.5, 832, .0120), (387, 745, 828, .0098), (391, 751, 822, .0065)]
TALL = .121
for s in (-1, 1):
    tilt = math.radians(15)                        # the bottoms spread outwards
    axis = (-rise * math.cos(tilt) + Vector((s, 0, 0)) * math.sin(tilt)).normalized()
    wide = axis.cross(out_).normalized()
    middle = YK(s * .1078, 0, .010)
    spot = lambda py: middle + axis * ((py - 134) / 257 - .5) * TALL
    rings, normals = [], []
    for py, far, near, half in GRIP:
        f0, f1 = D(near, 0)[0], D(far, 0)[0]
        r = min(.0085, half * .68)
        q, nq = [], []
        for w, d, a0 in ((half - r, f0 - r, 0), (-half + r, f0 - r, 90), (-half + r, f1 + r, 180), (half - r, f1 + r, 270)):
            for k in range(6):
                a = math.radians(a0 + k * 18)
                e = wide * math.cos(a) + out_ * math.sin(a)
                q.append(spot(py) + wide * w + out_ * d + e * r)
                nq.append(e)
            if a0 == 0:                            # the seam between the handle and its cover
                for w1, dip in ((.0009, 0), (.0004, .0020), (-.0004, .0020), (-.0009, 0)):
                    q.append(spot(py) + wide * w1 + out_ * (f0 - dip))
                    nq.append(out_ if not dip else (out_ * .2 - rise).normalized())
        rings.append(q)
        normals.append(nq)
    for k, nq in enumerate(normals):               # lean the normals over the rounded ends
        near_end = min(k, len(normals) - 1 - k)
        lean = (1.1, .7, .3, .1)[near_end] * (-1 if k < 5 else 1) if near_end < 4 else 0
        normals[k] = [(e + axis * lean).normalized() for e in nq]
    N = len(rings[0])
    for a, b, na, nb in zip(rings, rings[1:], normals, normals[1:]):
        for i in range(N):
            j = (i + 1) % N
            tri('grips', [a[i], a[j], b[j]], (na[i], na[j], nb[j]), INK)
            tri('grips', [a[i], b[j], b[i]], (na[i], nb[j], nb[i]), INK)
    for q, n in ((rings[0], -axis), (rings[-1], axis)):
        face('grips', q, INK, None, None, n)
    # bushing on the box, then the arm that flares into the grip
    axle = D(788, 283)[0]
    X = lambda mm: YK(s * mm / 1000, axle, 0)
    tube('grips', X(56.8), X(62.3), .0185, .0185, METAL, 28)
    for a, b, r0, r1 in ((62.3, 76, .0140, .0156), (76, 88, .0156, .0175), (88, 94, .0175, .0195), (94, 101, .0195, .0235)):
        tube('grips', X(a), X(b), r0, r1, INK, 28)
    thumb = spot(171) + out_ * D(834, 0)[0]
    tube('grips', thumb - out_ * .002, thumb + out_ * .0025, .0038, .0038, INK, 16)
    tube('grips', thumb + out_ * .0025, thumb + out_ * .0050, .0063, .0063, PLASTIC, 24)
    # the trigger, under the index finger
    prism('grips', [spot(py) + out_ * D(px, 0)[0] - wide * .005 for px, py in ((752, 160), (749, 178), (742, 193), (725, 207), (722, 214), (727, 219), (752, 219))], wide * .010, PLASTIC)


# ---- light, once: small triangles, open sky seen from each corner, a lamp above, the screen's own glow ---
def split(t, limit=.09):
    p, uv, n = t[0], t[1], t[4]
    e = [(p[(i + 1) % 3] - p[i]).length for i in range(3)]
    i = e.index(max(e))
    if e[i] <= limit:
        return [t]
    j, k = (i + 1) % 3, (i + 2) % 3
    m, um = (p[i] + p[j]) / 2, tuple((a + b) / 2 for a, b in zip(uv[i], uv[j]))
    nm = (n[i] + n[j]).normalized()
    return split(((p[i], m, p[k]), (uv[i], um, uv[k]), *t[2:4], (n[i], nm, n[k]), t[5]), limit) + split(((m, p[j], p[k]), (um, uv[j], uv[k]), *t[2:4], (nm, n[j], n[k]), t[5]), limit)


GLOSSY = ('yoke', 'grips', 'pipes', 'studs', 'housing')
OUTSIDE = ('side art', 'canopy art', 'marquee', 'rear panel', 'light box', 'screen end')
for name in parts:
    if name != 'window':
        parts[name] = [s for t in parts[name] for s in split(t, .35 if name in OUTSIDE else .16 if name in ('wall', 'canopy') else .11)]
solid = [t for name, q in parts.items() if name != 'window' for t in q]
tree = BVHTree.FromPolygons([p for t in solid for p in t[0]], [(i, i + 1, i + 2) for i in range(0, len(solid) * 3, 3)], all_triangles=True)
random.seed(1983)
rays = []
while len(rays) < 28:
    r = Vector([random.uniform(-1, 1) for _ in range(3)])
    if .1 < r.length < 1:
        rays.append(r.normalized())
lamp = Vector((-.25, -.45, .85)).normalized()
side_lamps = [Vector((x, -.45, .25)).normalized() for x in (-.85, .85)] + [Vector((x, -.6, -.65)).normalized() for x in (-.5, .5)]    # the last two: light thrown back up, for the parts leaning over the player
seen = {}


def light(p, n, inward):
    """how bright this corner is: (white light, the screen's blue)"""
    key = (*(round(a, 3) for a in p), *(round(a, 2) for a in n))
    if key not in seen:
        o = p + n * .003 + inward * .002
        sky = 0
        for r in rays:
            d = (n * 1.02 + r).normalized()        # cosine weighted
            hit = tree.ray_cast(o, d, .45)[3]
            sky += 1 if hit is None else hit / .45
        sky /= len(rays)
        to = mid - p
        far = to.length
        to.normalize()
        blue = max(0, n.dot(to)) * max(0, -to.dot(to_eye)) * .045 / (far * far + .03)
        view = (EYE - p).normalized()              # the sheen of black plastic, as seen from the seat
        gleam = lambda l, tight: max(0, n.dot((view + l).normalized())) ** tight
        shine = min(1, sky * 1.8) * (gleam(lamp, 30) * .42 + gleam(lamp, 8) * .07 + sum(gleam(l, 40) * k for l, k in zip(side_lamps, (.30, .30, .13, .13))))
        seen[key] = (sky * (.62 + .75 * max(0, n.dot(lamp))) + .10, blue, shine)
    return seen[key]


out = {}
colours = {}
for name, q in parts.items():
    for p, uv, image, rgb, n, glow in q:
        c = (p[0] + p[1] + p[2]) / 3
        if name == 'window' or glow:
            col = [list(rgb)] * 3
        else:
            col = []
            for a, na in zip(p, n):
                w, b, shine = light(a, na, (c - a).normalized())
                shine = 0 if image or name not in GLOSSY else shine * .5 if name == 'housing' else shine
                if name == 'studs':                # their gleam as on the photo: the roof's left edge, then the flanks
                    shine = sum(k * max(0, na.dot(Vector(d).normalized())) ** e for d, k, e in (((-.62, -.42, .66), 1.0, 20), ((-.80, -.60, .05), .17, 7), ((.90, -.42, 0), .13, 10)))
                w = max(w, .55) if name in ('housing', 'studs') and not image else w * (.80 if image else 1)     # no black smears on the moulding
                col.append([min(1, rgb[0] * (w + .5 * b) + shine), min(1, rgb[1] * (w + .65 * b) + shine), min(1, rgb[2] * (w + b) + shine)])
        colours.setdefault(name, []).append(col)
        # the player's coordinates of make_cabin.py: x to the left, height, towards the screen
        out.setdefault(image, []).append(([[-a.x, a.z, a.y] for a in p], [list(a) for a in uv], col, {'yoke': 1, 'grips': 2}.get(name, 0)))
q = [[-v.x, v.z, v.y] for v in screen]
out[os.path.join(tex_dir, 'model/texture_3.png')] = [([q[a], q[b], q[c]], [[0, 0]] * 3, (1, 1, 1), 0) for a, b, c in ((0, 1, 2), (0, 2, 3))]
flip = lambda a: [-a.x, a.z, a.y]
# the yoke turns like a steering wheel on its shaft, the grips rock on theirs (manual, figure 5-3)
pickle.dump((out, {'hole': flip(hole), 'shaft': flip(out_), 'axle': flip(YK(0, D(788, 283)[0], 0))}), open(out_f, 'wb'), protocol=4)

print({k: len(v) for k, v in parts.items()})
every = [a for t in solid for a in t[0]]
size = [max(a[i] for a in every) - min(a[i] for a in every) for i in range(3)]
print('built %d triangles, %.3f x %.3f x %.3f m (Atari: 0.641 x 1.867 x 1.511)' % (len(solid), size[0], size[1], max(a.z for a in every)))
assert abs(size[0] - .641) < .015 and abs(size[1] - 1.867) < .03 and abs(max(a.z for a in every) - 1.511) < .015, 'not the size in the manual'

# ---- the .blend: one object per part, showing exactly what the headset will ------------------------------
bpy.ops.wm.read_factory_settings(use_empty=True)
mats = {}


def material(image):
    if image in mats:
        return mats[image]
    m = mats[image] = bpy.data.materials.new(os.path.basename(image) if image else 'plain')
    m.use_nodes = True
    N, L = m.node_tree.nodes, m.node_tree.links
    N.clear()
    end, em, at_ = N.new('ShaderNodeOutputMaterial'), N.new('ShaderNodeEmission'), N.new('ShaderNodeAttribute')
    at_.attribute_name = 'light'
    L.new(at_.outputs['Color'], em.inputs['Color'])
    L.new(em.outputs[0], end.inputs['Surface'])
    if image == 'glass':
        mix, clear = N.new('ShaderNodeMixShader'), N.new('ShaderNodeBsdfTransparent')
        em.inputs['Color'].default_value = (.20, .22, .25, 1)
        L.remove(em.inputs['Color'].links[0])
        mix.inputs[0].default_value = .35
        L.new(clear.outputs[0], mix.inputs[1]); L.new(em.outputs[0], mix.inputs[2]); L.new(mix.outputs[0], end.inputs['Surface'])
    elif image:
        t, mul = N.new('ShaderNodeTexImage'), N.new('ShaderNodeVectorMath')
        t.image = bpy.data.images.load(image)
        t.image.colorspace_settings.name = 'Non-Color'
        mul.operation = 'MULTIPLY'
        L.new(t.outputs[0], mul.inputs[0]); L.new(at_.outputs['Color'], mul.inputs[1]); L.new(mul.outputs[0], em.inputs['Color'])
    return m


parts['screen'] = [((screen[a], screen[b], screen[c]), (((0, 0), (1, 0), (1, 1), (0, 1))[a], ((0, 0), (1, 0), (1, 1), (0, 1))[b], ((0, 0), (1, 0), (1, 1), (0, 1))[c]),
                    os.path.join(tex_dir, 'model/texture_3.png'), None, None, True) for a, b, c in ((0, 1, 2), (0, 2, 3))]
colours['screen'] = [[[1, 1, 1]] * 3] * 2
for name, q in parts.items():
    me = bpy.data.meshes.new(name)
    me.from_pydata([p for t in q for p in t[0]], [], [(i, i + 1, i + 2) for i in range(0, len(q) * 3, 3)])
    uvl = me.uv_layers.new()
    ca = me.color_attributes.new('light', 'FLOAT_COLOR', 'CORNER')
    images = []
    for i, t in enumerate(q):
        if t[2] not in images:
            images.append(t[2])
            me.materials.append(material(t[2]))
        me.polygons[i].material_index = images.index(t[2])
        for k in range(3):
            uvl.data[i * 3 + k].uv = t[1][k]
            ca.data[i * 3 + k].color = (*colours[name][i][k], 1)
    bpy.context.collection.objects.link(bpy.data.objects.new(name, me))

sc = bpy.context.scene
sc.render.engine = 'CYCLES'
sc.cycles.samples = 24
sc.cycles.use_denoising = False
sc.view_settings.view_transform = 'Raw'
sc.world = bpy.data.worlds.new('room')
sc.world.use_nodes = True
sc.world.node_tree.nodes['Background'].inputs[0].default_value = (.42, .42, .42, 1)
cam = bpy.data.objects.new('camera', bpy.data.cameras.new('camera'))
bpy.context.collection.objects.link(cam)
sc.camera = cam
bpy.ops.wm.save_as_mainfile(filepath=blend_f)
POSE = eval(open(art('pose.txt')).read())
for name, pos, look, roll, lens, size in (('vue-gauche', (-3.3, -.45, 1.25), (0, 0, .74), -14, 45, (1000, 874)),
                                          ('vue-droite', (3.3, -.45, 1.25), (0, 0, .74), 14, 45, (1000, 864)),
                                          ('vue-arriere', (-1.15, -2.0, 1.85), (-.05, -.55, 1.0), 0, 40, (750, 1000)),
                                          POSE,
                                          ('vue-manette', (-.20, -.30, 1.02), (0, .02, .705), 0, 38, (1200, 900)),
                                          ('vue-assis', EYE, (0, .3, .98), 0, 20, (1200, 900))):
    cam.location = pos
    cam.rotation_euler = ((Vector(look) - Vector(pos)).to_track_quat('-Z', 'Y') @ Matrix.Rotation(math.radians(roll), 3, 'Z').to_quaternion()).to_euler()
    cam.data.lens, cam.data.clip_start = lens, .42 if name == 'vue-poste' else .02    # that photo was taken through the doorway
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.render.filepath = os.path.join(os.path.dirname(blend_f), name + '.png')
    bpy.ops.render.render(write_still=True)
