"""model.dae (SketchUp) -> cabine.bin for vr.c. Coordinates are relative to the seated player's eye:
metres, x right, y up, -z ahead, lit once here.
usage: python make_cabin.py model.dae cabine.bin [eye_height eye_forward]
room.pkl beside a .pkl model (build_room.py) is the hall around it"""
import os, struct, sys
import xml.etree.ElementTree as ET
import numpy as np
from PIL import Image

NS = '{http://www.collada.org/2005/11/COLLADASchema}'
SCREEN_IMAGE = 'texture_3.png'          # the face that carries the game picture
BUILT = sys.argv[1].endswith('.pkl')        # build_cabin.py's triangles instead of a model
r = ET.parse(sys.argv[1]).getroot() if not BUILT else ET.Element('none')
base = os.path.dirname(sys.argv[1])
DIM = .80                               # the cabinet's own light, in a dark hall
SCALE = 1.0                             # checked against the Atari manual: 25.25 x 73.5 x 59.5 in
eye_h, eye_z = (float(a) for a in sys.argv[3:5]) if len(sys.argv) > 4 else (1.12, -0.34)
unit = 0 if BUILT else float(r.find(f'{NS}asset/{NS}unit').get('meter'))
ids = {e.get('id'): e for e in r.iter() if e.get('id')}
ref = lambda u: ids[u[1:]]


def material(mid):
    """(image file name or None, rgb, alpha)"""
    eff = ref(ref('#' + mid).find(f'{NS}instance_effect').get('url'))
    tex = eff.find(f'.//{NS}diffuse/{NS}texture')
    if tex is not None:
        params = {p.get('sid'): p for p in eff.iter(f'{NS}newparam')}
        surf = params[tex.get('texture')].find(f'.//{NS}source').text
        image = params[surf].find(f'.//{NS}init_from').text
        path = ref('#' + image).find(f'{NS}init_from').text
        return path, (1, 1, 1), 1.0
    col = eff.find(f'.//{NS}diffuse/{NS}color')
    rgb = tuple(float(v) for v in col.text.split()[:3]) if col is not None else (.5, .5, .5)
    a = eff.find(f'.//{NS}transparency/{NS}float')
    return None, rgb, float(a.text) if a is not None and eff.find(f'.//{NS}transparent') is not None else 1.0


def source(s):
    a = s.find(f'{NS}technique_common/{NS}accessor')
    return np.array(s.find(f'{NS}float_array').text.split(), float).reshape(-1, int(a.get('stride')))


tris = {}                                 # image -> list of (3 positions, 3 uv, colour)


def geometry(g, m, binds):
    mesh = g.find(f'{NS}mesh')
    for t in mesh.findall(f'{NS}triangles'):
        image, rgb, alpha = material(binds[t.get('material')])
        if alpha < .6:
            continue                       # shortcut: glass is left out, draw it blended if it is missed
        inputs = {i.get('semantic'): (int(i.get('offset')), ref(i.get('source'))) for i in t.findall(f'{NS}input')}
        stride = 1 + max(o for o, _ in inputs.values())
        p = np.array(t.find(f'{NS}p').text.split(), int).reshape(-1, stride)
        voff, verts = inputs['VERTEX']
        pos = source(ref(verts.find(f'{NS}input[@semantic="POSITION"]').get('source')))[p[:, voff]]
        uv = source(inputs['TEXCOORD'][1])[p[:, inputs['TEXCOORD'][0]], :2] if image and 'TEXCOORD' in inputs else np.zeros((len(p), 2))
        pos = (pos @ m[:3, :3].T + m[:3, 3]) * unit
        pos = pos[:, [0, 2, 1]] * (1, 1, -1)                     # Z up -> Y up
        for k in range(0, len(p) - 2, 3):
            tris.setdefault(image, []).append((pos[k:k + 3], uv[k:k + 3], rgb, 0))


def node(n, m):
    for c in n:
        if c.tag == NS + 'matrix':
            m = m @ np.array(c.text.split(), float).reshape(4, 4)
    for c in n:
        if c.tag == NS + 'node':
            node(c, m)
        elif c.tag == NS + 'instance_node':
            node(ref(c.get('url')), m)
        elif c.tag == NS + 'instance_geometry':
            binds = {i.get('symbol'): i.get('target')[1:] for i in c.iter(f'{NS}instance_material')}
            geometry(ref(c.get('url')), m, binds)


for n in [] if BUILT else ref(r.find(f'{NS}scene/{NS}instance_visual_scene').get('url')).findall(f'{NS}node'):
    node(n, np.eye(4))

if BUILT:
    import pickle
    tris, yoke = pickle.load(open(sys.argv[1], 'rb'))
    tris = {k: [(np.array(p), np.array(uv), np.array(c) * DIM, part) for p, uv, c, part in v] for k, v in tris.items()}
else:
    yoke = dict.fromkeys(('hole', 'shaft', 'axle'), (0, 0, 1))

# centre on the floor, then turn the cabin so the seated player looks down -z
all_pos = np.concatenate([t[0] for v in tris.values() for t in v])
lo, hi = all_pos.min(0), all_pos.max(0)
mid = np.array([(lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2])
if BUILT:
    mid = np.zeros(3)                        # already centred, and seated looks towards +z like the model


def seated(p):
    q = (p - mid) * SCALE
    return np.stack([-q[:, 0], q[:, 1] - eye_h, -(q[:, 2] - eye_z)], 1)


tris = {k: [(seated(p), uv, c, part) for p, uv, c, part in v] for k, v in tris.items()}

spots = []                               # the hall's screens: where, which way they face; the order of ecrans.bin
if BUILT and os.path.exists(os.path.join(base, 'room.pkl')):
    room, spot = pickle.load(open(os.path.join(base, 'room.pkl'), 'rb'))
    if os.path.exists(os.path.join(base, 'art', 'ecrans.png')):
        spots = [np.concatenate([seated(np.array([s[:3]]))[0], (-s[3], s[4], -s[5])]) for s in spot]
    for k, v in room.items():
        tris.setdefault(k, []).extend((seated(np.array(p)), np.array(uv), np.array(c), part) for p, uv, c, part in v)

# the screen: corners of its faces (bottom left, bottom right, top right, top left), nearest to the player
sp = np.concatenate([p for k, v in tris.items() if k and k.endswith(SCREEN_IMAGE) for p, _, _, _ in v])
x0, x1 = sp[:, 0].min(), sp[:, 0].max()
y0, y1 = sp[:, 1].min(), sp[:, 1].max()
slope, z_at = np.polyfit(sp[:, 1], sp[:, 2], 1) if np.ptp(sp[:, 1]) > .01 else (0, sp[:, 2].max())
screen = [(x, y, slope * y + z_at + .004) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
print('cabin %.2f x %.2f x %.2f m' % tuple((hi - lo) * SCALE))
print('screen %.2f x %.2f m, x %.2f..%.2f y %.2f..%.2f, ahead %.2f..%.2f' %
      (x1 - x0, y1 - y0, x0, x1, y0, y1, -screen[0][2], -screen[3][2]))

light = np.array([.3, .8, .5]); light /= np.linalg.norm(light)
SCREENS, screens = 'ecrans.png', 0             # the hall's screens: vr.c plays ecrans.bin on this texture
textures = [Image.new('RGBA', (4, 4), (255, 255, 255, 255))]
batches = []
GLASS, glass = 9999, None
for image, v in tris.items():
    if image and image.endswith(SCREEN_IMAGE):
        continue
    out = np.zeros((len(v) * 3, 9), np.float32)
    for i, (p, uv, rgb, part) in enumerate(v):
        n = np.cross(p[1] - p[0], p[2] - p[0])
        ln = np.linalg.norm(n)
        lambert = abs(n @ light) / ln if ln > 0 else 0       # SketchUp faces have no reliable side
        if BUILT:
            col = rgb                        # already lit, corner by corner
        elif image:
            col = np.ones(3) * (.40 + .45 * lambert)
        else:
            c = np.array(rgb)
            if c.sum() < .1 or c.min() > .9:       # unpainted SketchUp faces are white: black too
                c = np.array([.075, .075, .09])              # a black that still shows its edges
            col = c * (.45 + .75 * lambert)
        out[i * 3:i * 3 + 3] = np.hstack([p, uv, np.broadcast_to(col, (3, 3)), np.broadcast_to(np.reshape(part, (-1, 1)), (3, 1))])
    ti = 0
    if image == 'glass':
        ti = GLASS                           # smoked, two soft reflections across it; drawn last, see through
        y, x = np.mgrid[0:128, 0:128] / 128
        shine = np.exp(-((x + y * .5 - .55) / .10) ** 2) + .6 * np.exp(-((x + y * .5 - .95) / .05) ** 2)
        smoke = np.dstack([.16 + .30 * shine, .17 + .31 * shine, .20 + .33 * shine, .28 + .10 * shine])
        glass = Image.fromarray((smoke * 255).astype('uint8'), 'RGBA')
    elif image:
        ti = len(textures)
        if image.endswith(SCREENS):
            screens = ti
        textures.append(Image.open(os.path.join(base, image)).convert('RGB').convert('RGBA'))
    batches.append((ti, out))

if glass:
    textures.append(glass)
    batches = [(len(textures) - 1 if ti == GLASS else ti, o) for ti, o in batches]
batches.sort(key=lambda b: b[0])                             # vr.c expects the untextured faces first
with open(sys.argv[2], 'wb') as f:
    f.write(struct.pack('<4sII', b'CAB3', len(textures), len(batches)))
    f.write(np.array(screen, np.float32).tobytes())
    x, y, z = yoke['shaft']                                  # the hole in the panel, the shaft's direction, a point of the grips' axle
    f.write(np.array([seated(np.array([yoke['hole']]))[0], (-x, y, -z), seated(np.array([yoke['axle']]))[0]], np.float32).tobytes())
    f.write(struct.pack('<II', screens, len(spots)) + np.array(spots, np.float32).tobytes())
    for t in textures:
        t = t.transpose(Image.FLIP_TOP_BOTTOM)               # GL's v = 0 is the bottom row
        f.write(struct.pack('<II', *t.size) + t.tobytes())
    for ti, out in batches:
        f.write(struct.pack('<II', ti, len(out)) + out.tobytes())
print(len(textures), 'textures,', sum(len(o) for _, o in batches) // 3, 'triangles')

if os.environ.get("CAB_DUMP"):                              # the old triangles, floor coordinates, for build_cabin.py
    import pickle
    pickle.dump({k: [(np.stack([-p[:, 0], p[:, 1] + eye_h, -p[:, 2] + eye_z], 1), uv, c) for p, uv, c, _ in v] for k, v in tris.items()},
                open(os.environ["CAB_DUMP"], "wb"))
