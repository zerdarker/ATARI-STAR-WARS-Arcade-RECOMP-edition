"""The players of the arcade hall, from Blender Studio's Human Base Meshes 1.4.1 (public domain, CC0): dressed, combed and posed at their machine.
usage: blender -b --factory-startup --disable-autoexec human_base_meshes_bundle.blend -P build_people.py -- people.pkl [preview.png]
people.pkl, for build_room.py: per person, pieces of (points, normals, triangles, colour per triangle, arm 0/1 per point), metres,
x to their right, y up, z ahead, the origin on the floor between their feet."""
import bpy, math, pickle, sys
import numpy as np
from mathutils import Matrix, Vector, noise
from mathutils.bvhtree import BVHTree

out_f, *preview = sys.argv[sys.argv.index('--') + 1:]
DENIM, STONE, BLACK, KHAKI = (.16, .20, .34), (.26, .32, .46), (.07, .07, .09), (.38, .33, .22)
FAIR, TAN, DARK = (.75, .52, .40), (.60, .40, .29), (.33, .20, .14)
# sex, height, skin, top (colour, sleeves' colour, sleeves down to: 0 shoulder .. 1 elbow .. 2 wrist, stripe), trousers, hair (kind, colour), pose
PEOPLE = [
    ('m', 1.76, FAIR, ((.46, .10, .09), (.62, .60, .55), .95, None), DENIM, ('mullet', (.20, .12, .07)), 'plays'),
    ('m', 1.70, DARK, ((.13, .20, .46), (.13, .20, .46), .66, (.75, .62, .15)), STONE, ('afro', (.05, .04, .04)), 'plays'),
    ('m', 1.80, FAIR, ((.17, .21, .33), (.17, .21, .33), 1.95, None), BLACK, ('short', (.32, .22, .11)), 'watches'),
    ('m', 1.60, TAN, ((.52, .42, .10), (.52, .42, .10), .64, (.10, .10, .12)), DENIM, ('cap', (.45, .08, .08)), 'plays'),
    ('f', 1.67, FAIR, ((.50, .16, .34), (.50, .16, .34), 1.3, None), STONE, ('big', (.34, .20, .09)), 'plays'),
    ('m', 1.79, FAIR, ((.08, .08, .10), (.08, .08, .10), 1.95, None), DENIM, ('short', (.09, .06, .05)), 'plays'),
    ('f', 1.64, TAN, ((.12, .38, .36), (.60, .58, .52), .9, None), BLACK, ('tail', (.10, .06, .05)), 'plays')]
SRC = {s: bpy.data.objects['GEO-body_%s_realistic' % n] for s, n in (('m', 'male'), ('f', 'female'))}
SHOULDER = {'m': (.165, 1.365, 1.11, .855), 'f': (.140, 1.315, 1.065, .815)}      # x, z; z of the elbow, of the wrist
GAP = {'m': (.185, 1.16, .25), 'f': (.145, 1.13, .30)}
scene = bpy.context.scene
for c in list(scene.collection.children): scene.collection.children.unlink(c)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def new_object(name, P, F):
    me = bpy.data.meshes.new(name); me.from_pydata([tuple(p) for p in P], [], [tuple(f) for f in F]); me.update()
    o = bpy.data.objects.new(name, me); scene.collection.objects.link(o)
    return o


def active(o):
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active = o


LINE = (0, 38, 58, 74, 84, 92, 104, 128, 142, 180), (.034, .036, .022, .006, -.040, -.040, -.022, -.034, -.090, -.102)      # the hairline: degrees from the forehead, height from the skull's centre


def hair_mesh(kind, c, tree):
    """a shell let out from the skull, down to a hairline that goes round the ears; then the locks that hang. c: the skull's centre; y goes to the back of the head"""
    thick, crown = {'short': (.010, .018), 'mullet': (.012, .022), 'afro': (.056, .052), 'cap': (.006, .006), 'big': (.026, .036), 'tail': (.007, .010)}[kind]
    rough, lock = {'afro': (.012, 48), 'big': (.007, 30), 'cap': (0, 1)}.get(kind, (.004, 42))
    P, F, na, ne = [], [], 56, 15
    for k in range(na):
        a = 360 * k / na; side = min(a, 360 - a)       # 0 the forehead, 180 the nape
        line = np.interp(side, *LINE)
        d0 = math.atan2(line, .088)
        for e in range(ne):
            t = e / (ne - 1); el = d0 + (math.pi / 2 - .03 - d0) * t; b = math.radians(a)
            u = Vector((math.sin(b) * math.cos(el), -math.cos(b) * math.cos(el), math.sin(el))); hit = tree.ray_cast(Vector(c), u)[0]
            out = -.004 if e == 0 else (thick + (crown - thick) * t) * float(smoothstep(-.03, .16 if kind != 'afro' else .24, t)) + .003
            q = Vector((u.x * lock, u.y * lock, u.z * lock * (.25 if kind != 'afro' else 1))) * .09 * 10 / 9
            P.append(hit + u * (out + rough * noise.noise(q) * (e > 1)))
        F += [(k * ne + e, (k + 1) % na * ne + e, (k + 1) % na * ne + e + 1, k * ne + e + 1) for e in range(ne - 1)]
    P.append(sum((P[k * ne + ne - 1] for k in range(na)), Vector()) / na); F += [(k * ne + ne - 1, (k + 1) % na * ne + ne - 1, len(P) - 1) for k in range(na)]
    more = []
    B = {'mullet': [((0, .070, -.075), (.068, .034, .055)), ((0, .072, -.130), (.066, .030, .060))],
         'big': [((-.078, .040, -.055), (.034, .055, .085)), ((.078, .040, -.055), (.034, .055, .085)), ((0, .080, -.085), (.095, .042, .115))],
         'tail': [((0, .104, -.004), (.022, .026, .022)), ((0, .124, -.070), (.026, .022, .080))]}.get(kind)
    if B:
        parts = []
        for at, s in B:
            bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=16); o = bpy.context.active_object
            for v in o.data.vertices: v.co = Vector(c) + Vector(at) + Vector([v.co[i] * s[i] for i in range(3)])
            parts.append(o)
        bpy.ops.object.select_all(action='DESELECT')
        for o in parts: o.select_set(True)
        bpy.context.view_layer.objects.active = parts[0]; bpy.ops.object.join(); o = parts[0]
        q = o.modifiers.new('r', 'REMESH'); q.mode = 'VOXEL'; q.voxel_size = .006; q = o.modifiers.new('s', 'SMOOTH'); q.iterations = 5
        bpy.ops.object.modifier_apply(modifier='r'); bpy.ops.object.modifier_apply(modifier='s')
        for v in o.data.vertices: v.co += v.normal * .007 * noise.noise(Vector((v.co.x * 42, v.co.y * 42, v.co.z * 7)))
        more.append(([tuple(v.co) for v in o.data.vertices], [list(f.vertices) for f in o.data.polygons], 1, 420)); bpy.data.objects.remove(o)
    if kind == 'cap':                                  # the cap itself, and its peak
        Q, G, na, ne = [], [], 32, 9
        for k in range(na):
            b = 2 * math.pi * k / na
            for e in range(ne):
                el = math.pi / 2 * e / (ne - 1) * .97; q = Vector((math.sin(b) * .091 * math.cos(el), .004 - math.cos(b) * .110 * math.cos(el), .020 + .066 * math.sin(el) ** .8)); Q.append(Vector(c) + q)
            G += [(k * ne + e, (k + 1) % na * ne + e, (k + 1) % na * ne + e + 1, k * ne + e + 1) for e in range(ne - 1)]
        Q.append(Vector(c) + Vector((0, .004, .0865))); G += [(k * ne + ne - 1, (k + 1) % na * ne + ne - 1, len(Q) - 1) for k in range(na)]
        more.append(([tuple(q) for q in Q], G, 1, 400))
        Q, G, n = [], [], 11
        for up in (0, .005):
            for l in (.085, .168):
                for k in range(n):
                    a = math.radians(-66 + 132 * k / (n - 1)); Q.append((c[0] + math.sin(a) * .084, c[1] + .002 - math.cos(a) * l, c[2] + .026 + up - (l - .085) * .30 - .010 * math.sin(a) ** 2))
        for k in range(n - 1): G += [(k, k + 1, n + k + 1, n + k), (2 * n + k, 3 * n + k, 3 * n + k + 1, 2 * n + k + 1), (n + k, n + k + 1, 3 * n + k + 1, 3 * n + k)]
        more.append((Q, G, .8, 200))
    return ([tuple(q) for q in P], F), more


def person(n, sex, tall, skin, top, legs, hair, pose):
    src = SRC[sex]
    P = np.array([v.co for v in src.data.vertices]); F = [tuple(f.vertices) for f in src.data.polygons]
    H = P[:, 2].max(); X = abs(P[:, 0]); z = P[:, 2]
    gx, gz, gs = GAP[sex]
    arm = X > np.where(z < gz, gx + (gz - z) * gs, gx)
    arm &= z < SHOULDER[sex][1] + .08
    sx, sz, ez, wz = SHOULDER[sex]
    mid = lambda m: (P[m].min(0) + P[m].max(0)) / 2
    ring = lambda m, h, d=.012: mid(m & (abs(z - h) < d) & (P[:, 0] > 0))
    J = {'sh': np.array((sx, ring(arm, sz - .06, .02)[1], sz)), 'el': ring(arm, ez), 'wr': ring(arm, wz)}
    J['tip'] = mid(arm & (P[:, 0] > 0) & (z < z[arm].min() + .02))
    low = ~arm
    J['kn'] = ring(low, .275 * H); J['an'] = ring(low, .055 * H)
    J['hip'] = np.array((.085, J['kn'][1] * .3, .53 * H))
    J['toe'] = np.array((J['an'][0] + .02, P[low & (z < .04)][:, 1].min() + .03, .02))
    flip = lambda p, s: Vector((p[0] * s, p[1], p[2]))

    # ---- bones, and what each one moves
    body = new_object('body', P, F)
    ad = bpy.data.armatures.new('a'); A = bpy.data.objects.new('a', ad); scene.collection.objects.link(A); active(A)
    bpy.ops.object.mode_set(mode='EDIT')
    def bone(name, a, b, parent=None, roll=None):
        e = ad.edit_bones.new(name); e.head, e.tail = Vector(a), Vector(b)
        if parent: e.parent = ad.edit_bones[parent]
        return e
    ch = (0, .015, .74 * H); nk = (0, .02, .845 * H); hd = (0, -.005, .895 * H)
    bone('hips', (0, .01, .53 * H), (0, .005, .61 * H)); bone('spine', (0, .005, .61 * H), ch, 'hips'); bone('chest', ch, nk, 'spine')
    bone('neck', nk, hd, 'chest'); bone('head', hd, (0, -.01, H), 'neck')
    for s, k in ((1, 'L'), (-1, 'R')):
        bone('up' + k, flip(J['sh'], s), flip(J['el'], s), 'chest'); bone('fore' + k, flip(J['el'], s), flip(J['wr'], s), 'up' + k); bone('hand' + k, flip(J['wr'], s), flip(J['tip'], s), 'fore' + k)
        bone('thigh' + k, flip(J['hip'], s), flip(J['kn'], s), 'hips'); bone('shin' + k, flip(J['kn'], s), flip(J['an'], s), 'thigh' + k); bone('foot' + k, flip(J['an'], s), flip(J['toe'], s), 'shin' + k)
    bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.object.select_all(action='DESELECT'); body.select_set(True); A.select_set(True); bpy.context.view_layer.objects.active = A
    bpy.ops.object.parent_set(type='ARMATURE_AUTO')
    names = [g.name for g in body.vertex_groups]
    W = np.zeros((len(P), len(names)))
    for v in body.data.vertices:
        for g in v.groups: W[v.index, g.group] = g.weight
    assert (W.sum(1) > .01).mean() > .99, 'the bones do not move the whole body'

    # ---- clothes: the body's own surface, let out as cloth hangs
    N = np.array([v.normal for v in body.data.vertices])
    near = [[] for _ in P]
    for f in F:
        for a, b in zip(f, f[1:] + f[:1]): near[a].append(b); near[b].append(a)
    ptr = np.repeat(np.arange(len(P)), [len(q) for q in near]); idx = np.concatenate([np.array(q) for q in near]); cnt = np.bincount(ptr)
    def soft(Q, m, k):
        Q = Q.copy()
        for _ in range(k):
            S = np.stack([np.bincount(ptr, Q[idx, i]) for i in range(3)], 1) / cnt[:, None]; Q[m] = S[m]
        return Q
    def axis(p, a, b):                                 # how far along a-b, and the way out from it
        t = np.clip((p - a) @ (b - a) / ((b - a) @ (b - a)), 0, 1); d = p - (a + t[:, None] * (b - a)); r = np.linalg.norm(d, axis=1)
        return t, d / (r[:, None] + 1e-9), r
    along = np.zeros(len(P))                           # on the arm: 0 shoulder, 1 elbow, 2 wrist
    shirt, jeans = P.copy(), P.copy()
    shirt = soft(shirt + N * .012, low & (z < .84 * H) & (z > .45 * H), 14 if sex == 'm' else 34)
    c0 = np.array((0, .0)); q = shirt[:, :2] - c0; ang = np.arctan2(q[:, 0], q[:, 1]); rad = np.hypot(q[:, 0], q[:, 1])
    shirt[:, :2] += N[:, :2] * (.016 * (1 - smoothstep(.55 * H, .64 * H, z)) * low)[:, None]      # over the hips
    q = shirt[:, :2] - c0; ang = np.arctan2(q[:, 0], q[:, 1]); rad = np.hypot(q[:, 0], q[:, 1])
    trunk = low & (z > .46 * H) & (z < .80 * H); sector = ((ang + math.pi) / (2 * math.pi) * 36).astype(int) % 36; hang = rad.copy()
    for k in range(36):                                # below the chest it falls straight, or nearly
        i = np.flatnonzero(trunk & (sector == k)); i = i[np.argsort(-z[i])]
        if len(i): hang[i] = np.maximum(rad[i], np.maximum.accumulate(rad[i]) * (.93 if sex == 'm' else .90))
    shirt[trunk, :2] = c0 + q[trunk] * (hang / (rad + 1e-9))[trunk, None]
    fold = np.array([noise.noise(Vector((p[0] * 9, p[1] * 9, p[2] * 16 + n * 7))) for p in P])
    shirt[trunk] += N[trunk] * (fold * .012)[trunk, None]
    shirt = soft(shirt, trunk, 3)
    jeans = soft(jeans + N * .008, low & (z < .60 * H) & (z > .05 * H), 10)
    for s in (1, -1):
        side = arm & (P[:, 0] * s > 0)
        sh, el, wr = (np.array(flip(J[k], s)) for k in ('sh', 'el', 'wr'))
        t1, o1, r1 = axis(P, sh, el); t2, o2, r2 = axis(P, el, wr); fore = r2 < r1
        along[side] = np.where(fore, 1 + t2, t1)[side]
        r, o = np.where(fore, r2, r1), np.where(fore[:, None], o2, o1)
        width = (.066 if sex == 'm' else .056) - .008 * along
        grow = np.maximum(width, r + .008) + fold * .010
        w = smoothstep(.12, .45, along)
        shirt[side] = (P + o * ((grow - r) * w + .012 * (1 - w))[:, None])[side]
        leg = low & (P[:, 0] * s > 0) & (z < .47 * H)
        kn, an, hip = (np.array(flip(J[k], s)) for k in ('kn', 'an', 'hip'))
        _, a1, q1 = axis(jeans, hip, kn); _, a2, q2 = axis(jeans, kn, an); shin = q2 < q1
        r, o = np.where(shin, q2, q1), np.where(shin[:, None], a2, a1)
        width = np.where(shin, .068 if sex == 'm' else .056, .072)
        w = 1 - smoothstep(.40 * H, .47 * H, z)
        jeans[leg] += (o * ((np.maximum(width, r) - r + fold * .008) * w)[:, None])[leg]
    jeans = soft(jeans, low & (z < .50 * H), 2)
    skull = mid((z > .93 * H)); face = P[(z > .90 * H)][:, 1].min()

    A3 = A.matrix_world
    rig = A.pose.bones
    k = tall / H                                       # everything below is asked in metres for somebody 'tall'
    T = lambda x, y, zz: Vector((x / k, -y / k, zz / k))        # to their left, ahead, up
    def aim(bone_name, target, pole, angle):
        t = bpy.data.objects.new('t', None); q = bpy.data.objects.new('q', None); scene.collection.objects.link(t); scene.collection.objects.link(q); t.location, q.location = target, pole
        c = rig[bone_name].constraints.new('IK'); c.target, c.chain_count = t, 2
        # the elbow or the knee goes where the pole is: tried at every angle, the best is kept
        c.pole_target = q; best = None
        for a in range(-180, 180, 15):
            c.pole_angle = math.radians(a); bpy.context.view_layer.update()
            d = (rig[bone_name].head - pole).length + 9 * (rig[bone_name].tail - target).length
            if best is None or d < best[0]: best = (d, a)
        c.pole_angle = math.radians(best[1]); bpy.context.view_layer.update()
    def turn(name, x=0, y=0, zz=0):                    # degrees, about the world's axes: x bows ahead, y tilts to a side, z turns
        b = rig[name]; m = b.matrix.copy(); o = m.translation.copy()
        r = Matrix.Rotation(math.radians(zz), 4, 'Z') @ Matrix.Rotation(math.radians(y), 4, 'Y') @ Matrix.Rotation(math.radians(x), 4, 'X')
        b.matrix = Matrix.Translation(o) @ r @ Matrix.Translation(-o) @ m; bpy.context.view_layer.update()
    def twist(name, a):                                # degrees, about the bone itself
        b = rig[name]; m = b.matrix.copy(); b.matrix = m @ Matrix.Rotation(math.radians(a), 4, 'Y'); bpy.context.view_layer.update()
    even = 1 if n % 2 else -1
    if pose == 'plays':
        turn('hips', 3, 3 * even); turn('spine', 5, -3 * even); turn('chest', 5, -2 * even, 4 * even); turn('neck', 6); turn('head', 6, 3 * even, -3 * even)
        for s, side in ((1, 'L'), (-1, 'R')):
            aim('fore' + side, T(s * .13, .36, 1.115), T(s * .55, -.25, .85), 0)
            twist('fore' + side, s * 35); twist('hand' + side, s * 50); turn('hand' + side, 14)
            aim('shin' + side, T(s * .12 + .02 * even, (.13 if s == even else -.07), .095 * k), T(s * .14, 1.5, .5), 0)
    else:
        turn('hips', 0, 4, 6); turn('spine', -2, -4); turn('neck', 6); turn('head', 6, 0, 8)
        for s, side in ((1, 'L'), (-1, 'R')):
            aim('fore' + side, T(s * .235, .05 if s > 0 else -.01, .86), T(s * .45, -.8, 1.1), 0)
            aim('shin' + side, T(s * .13 + .03, (.12 if s < 0 else 0), .095 * k), T(s * .22, 1.5, .5), 0)
    M = {b.name: np.array(b.matrix @ b.bone.matrix_local.inverted()) for b in rig}
    # the hands, flat on the panel or in the pockets: fingers the way the forearm goes, palm down
    G = np.stack([M[g] for g in names])
    def posed(Q, weights):
        weights = weights / weights.sum(1, keepdims=True); h = np.c_[Q, np.ones(len(Q))]
        return np.einsum('ij,jkl,il->ik', weights, G, h)[:, :3]
    pieces = []
    def edge(faces):                                   # the points along the open border of some faces
        n_ = {}
        for f in faces:
            for a, b in zip(f, f[1:] + f[:1]): n_[min(a, b), max(a, b)] = n_.get((min(a, b), max(a, b)), 0) + 1
        return np.unique([v for q, c in n_.items() if c == 1 for v in q])
    def piece(Q, faces, weights, colour, keep, moving=None, kinds=None):
        """keep: how many triangles are left; colour: one, or a function of a rest place, or one per kind of face; borders and lines between two kinds stay as they are"""
        used = np.unique(np.concatenate([np.array(f) for f in faces])); new = {v: i for i, v in enumerate(used)}
        o = new_object('p', posed(Q[used], weights[used]), [[new[v] for v in f] for f in faces]); o.vertex_groups.new(name='m'); o.vertex_groups.new(name='k')
        if moving is not None:
            for i, v in enumerate(used): o.vertex_groups[0].add([i], float(moving[v]), 'REPLACE')
        fixed = edge(faces) if kinds is None else np.unique(np.concatenate([edge([f for f, g in zip(faces, kinds) if g == h]) for h in set(kinds)]))
        o.vertex_groups[1].add([i for i in range(len(used))], 1, 'REPLACE'); o.vertex_groups[1].add([new[v] for v in fixed], .02, 'REPLACE')
        if kinds is not None:
            for h in range(max(kinds) + 1): o.data.materials.append(bpy.data.materials.new('k'))
            o.data.polygons.foreach_set('material_index', kinds)
        rest = o.data.attributes.new('rest', 'FLOAT_VECTOR', 'POINT')
        rest.data.foreach_set('vector', Q[used].ravel().astype('f'))
        active(o); m = o.modifiers.new('t', 'TRIANGULATE'); bpy.ops.object.modifier_apply(modifier='t')
        if len(o.data.polygons) > keep:
            m = o.modifiers.new('d', 'DECIMATE'); m.ratio = keep / len(o.data.polygons); m.vertex_group = 'k'; m.vertex_group_factor = 4; bpy.ops.object.modifier_apply(modifier='d')
        me = o.data; V = np.array([v.co for v in me.vertices]) * k; NN = np.array([v.normal for v in me.vertices])
        R = np.zeros(len(V) * 3, 'f'); me.attributes['rest'].data.foreach_get('vector', R); R = R.reshape(-1, 3)
        tri = np.array([tuple(f.vertices) for f in me.polygons])
        C = np.array(colour)[[f.material_index for f in me.polygons]] if kinds is not None else np.array([colour(R[t].mean(0)) for t in tri]) if callable(colour) else np.tile(colour, (len(tri), 1))
        mv = np.array([max([g.weight for g in v.groups if g.group == 0] or [0]) > .5 for v in me.vertices]) if moving is not None else np.zeros(len(V), bool)
        flip3 = lambda q: np.stack([-q[:, 0], q[:, 2], -q[:, 1]], 1)       # Blender's axes to theirs
        pieces.append((flip3(V), flip3(NN), tri, C, mv.astype(int))); bpy.data.objects.remove(o)
    pick = lambda m, every=True: [f for f in F if (all if every else any)(m[v] for v in f)]
    moving = along > .75
    # skin: the head, the neck, the forearms, a little way into the clothes
    sleeve = top[2]
    bare = (z > .80 * H) & low | arm & (along > sleeve - .38)
    flesh = P.copy(); d = P - skull; side_ = np.degrees(np.arctan2(abs(d[:, 0]), -d[:, 1])); hairy = low * smoothstep(.004, .022, d[:, 2] - np.interp(side_, *LINE)) * (z > .86 * H)
    flesh -= N * (hairy * .007)[:, None]
    base = np.hypot(P[:, 0], P[:, 1] - .015); i = low & (z < .87 * H); flesh[i] -= N[i] * (.022 * smoothstep(.066, .092, base[i]))[:, None]
    piece(flesh, pick(bare & (z > .795 * H) & low & (base < np.where(z < .86 * H, .108, 9))), W, lambda p: np.array(skin) * (.62 if p[1] < face + .05 and .935 * H < p[2] < .950 * H else 1), 700)
    piece(P, pick(arm & (along > sleeve - .38)), W, np.array(skin), 620, moving)
    stripe = top[3]
    neck = np.hypot(P[:, 0], P[:, 1] - .015)
    hem, collar = .515 * H, .082 if sex == 'm' else .076
    out_ = low & ((z > .80 * H) & (neck < collar) | (z >= .86 * H)); hole, todo = {int(z.argmax())}, [int(z.argmax())]
    while todo:                                        # one hole for the neck: not another in the hollow of the throat
        for w in near[todo.pop()]:
            if out_[w] and w not in hole: hole.add(w); todo.append(w)
    whole = pick((low & (z > hem) & ~np.isin(np.arange(len(P)), list(hole))) | arm & (along < sleeve))
    rim = edge(whole)
    for v in rim:                                      # a straight hem, straight cuffs, a round collar lower in front
        if arm[v] and along[v] > .3:
            s = 1 if P[v, 0] > 0 else -1; sh, el, wr = (np.array(flip(J[q], s)) for q in ('sh', 'el', 'wr'))
            a, b, t = (sh, el, sleeve) if sleeve < 1 else (el, wr, sleeve - 1)
            u = (b - a) / np.linalg.norm(b - a); shirt[v] += u * ((a + (b - a) * t - shirt[v]) @ u)
        elif z[v] < .65 * H: shirt[v, 2] = hem
        else:
            q = np.array((P[v, 0], P[v, 1] - .015)); q *= collar * .93 / np.linalg.norm(q)
            shirt[v] = q[0], q[1] + .015, .842 * H + .28 * q[1] - (.012 if sex == 'f' else 0)
    held = np.zeros(len(P), bool); held[rim] = True; border = set(rim)
    for _ in range(14):
        new_ = {v: np.mean([shirt[w] for w in near[v] if held[w]] + [shirt[v]], 0) for v in border}
        for v, q in new_.items(): shirt[v] = q
    for v in rim:                                      # the collar: a true round again
        if low[v] and z[v] > .7 * H:
            q = shirt[v, :2] - (0, .015); q *= collar * .93 / np.linalg.norm(q); shirt[v] = q[0], q[1] + .015, .842 * H + .28 * q[1] - (.012 if sex == 'f' else 0)
    def clear(Q):                                      # never nearer to the skin than this
        d_ = ((Q - P) * N).sum(1); need = np.where(low, .010 + .012 * (1 - smoothstep(.56 * H, .66 * H, z)), .011); i = (neck > collar + .012) | (z < .78 * H)
        need = need * np.where(z > .78 * H, smoothstep(collar + .004, collar + .055, neck), 1); Q = Q.copy(); Q[i] += N[i] * np.maximum(0, need - d_)[i, None]
        return Q
    shirt = clear(shirt)
    # round the hips: over the widest there is under the cloth in every direction, so that it hangs straight across
    polar = lambda Q: (np.degrees(np.arctan2(Q[:, 0], Q[:, 1])) % 360, np.hypot(Q[:, 0], Q[:, 1]))
    b = low & (z > hem - .03 * H) & (z < .60 * H); a_, r_ = polar(np.maximum(-9, jeans[b])); wide = np.array([r_[np.abs((a_ - k + 180) % 360 - 180) < 14].max() for k in range(0, 360, 5)])
    wide = np.convolve(np.r_[wide[-4:], wide, wide[:4]], np.ones(5) / 5, 'same')[4:-4] + .014
    def over_hips(Q):
        Q = Q.copy(); i = low & (z > hem - .01) & (z < .64 * H); a_, r_ = polar(Q[i]); w = 1 - smoothstep(.57 * H, .64 * H, z[i])
        Q[i, :2] *= (1 + w * (np.interp(a_, np.arange(0, 361, 5), np.r_[wide, wide[0]]) / (r_ + 1e-9) - 1))[:, None]
        return Q
    shirt = soft(shirt, low & (z > .45 * H) & (z < .66 * H) & ~held, 12)
    for s in (1, -1):                                  # nothing of a sleeve goes past its cuff
        sh, el, wr = (np.array(flip(J[q], s)) for q in ('sh', 'el', 'wr')); a, b, t = (sh, el, sleeve) if sleeve < 1 else (el, wr, sleeve - 1)
        u = (b - a) / np.linalg.norm(b - a); i = np.flatnonzero(arm & (P[:, 0] * s > 0) & (along > .3) & (along < sleeve)); over = np.maximum(0, (shirt[i] - (a + (b - a) * t)) @ u + .004 * ~held[i]); shirt[i] -= np.outer(over, u)
    i = low & ~held & (z > .45 * H) & (z < .65 * H); shirt[i, 2] = np.maximum(shirt[i, 2], hem + .003)
    top_ = (low & (z > .70 * H) & (z < .87 * H) | arm & (along < .45)) & ~held        # the shoulders: a sleeve and the chest melt into each other
    shirt = soft(shirt, top_, 10)
    away = ((shirt - P) * N).sum(1); i = top_ & (neck > collar + .012); shirt[i] += N[i] * np.maximum(0, .009 - away[i])[:, None]
    shirt = over_hips(clear(soft(shirt, top_, 2))); i = held & low & (z < .65 * H); shirt[i, 2] = hem
    group = lambda f: 1 if np.mean([arm[v] for v in f]) > .5 and top[0] != top[1] else 2 if stripe and .700 * H < z[list(f)].mean() < .738 * H and low[list(f)].all() else 0
    kinds = [group(f) for f in whole]
    if stripe:                                         # the stripe's two edges, level
        for v in edge([f for f, g in zip(whole, kinds) if g == 2]): shirt[v, 2] = .700 * H if abs(z[v] - .700 * H) < abs(z[v] - .738 * H) else .738 * H
    if 1 in kinds:                                     # where a sleeve of another colour is sewn on: an even line
        seam = set(edge([f for f, g in zip(whole, kinds) if g == 1])) - set(rim)
        for _ in range(12):
            new_ = {v: np.mean([shirt[w] for w in near[v] if w in seam] + [shirt[v]], 0) for v in seam}
            for v, q in new_.items(): shirt[v] = q
        away = ((shirt - P) * N).sum(1)
        for v in seam: shirt[v] += N[v] * max(0, .010 - away[v])
    Wc, hips = W.copy(), names.index('hips')           # the cloth goes with the hips, not with either leg
    for g in ('thighL', 'thighR'): Wc[:, hips] += Wc[:, names.index(g)]; Wc[:, names.index(g)] = 0
    piece(shirt, whole, Wc, (top[0], top[1], stripe or top[0]), 1500, moving, kinds)
    cut = pick(low & (z > .045 * H) & (z < .555 * H))
    for v in edge(cut):
        if z[v] < .2 * H: jeans[v, 2] = .040 * H
    piece(jeans, cut, W, np.array(legs), 900)
    # shoes: what holds the foot, on a white sole
    import bmesh
    for s, side in ((1, 'L'), (-1, 'R')):
        i = np.flatnonzero(low & (P[:, 0] * s > 0) & (z < .062 * H)); Q = P[i].copy(); c = Q.mean(0)
        Q[:, :2] = c[:2] + (Q[:, :2] - c[:2]) * (1.07, 1.05); Q[:, 2] = np.where(Q[:, 2] < .02, -.012, Q[:, 2] + .006)
        bm = bmesh.new(); [bm.verts.new(q) for q in Q]; h = bmesh.ops.convex_hull(bm, input=bm.verts)
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS'); bm.verts.index_update()
        SP = np.array([v.co for v in bm.verts]); SF = [[v.index for v in f.verts] for f in bm.faces]; bm.free()
        o = new_object('shoe', SP, SF); active(o); q = o.modifiers.new('r', 'REMESH'); q.mode = 'VOXEL'; q.voxel_size = .008; q = o.modifiers.new('s', 'SMOOTH'); q.iterations = 5
        bpy.ops.object.modifier_apply(modifier='r'); bpy.ops.object.modifier_apply(modifier='s')
        SP = np.array([v.co for v in o.data.vertices]); SF = [list(f.vertices) for f in o.data.polygons]; bpy.data.objects.remove(o)
        w = np.zeros((len(SP), len(names))); w[:, names.index('foot' + side)] = 1
        i = abs(SP[:, 2] - .012) < .0042; SP[i, 2] = .012
        piece(SP, SF, w, ((.40, .39, .37) if n % 3 else (.10, .10, .13), (.55, .54, .50)), 420, None, [int(SP[f, 2].mean() < .012) for f in SF])
    (hp, hf), more = hair_mesh(hair[0], skull, BVHTree.FromPolygons([tuple(q) for q in P], F))
    under = np.array((.12, .08, .06)) if hair[0] == 'cap' else np.array(hair[1])
    for Q, faces, shade, keep in [(hp, hf, None, 700)] + more:
        w = np.zeros((len(Q), len(names))); w[:, names.index('head')] = 1
        tone = under if shade is None else np.array(hair[1]) * shade
        locks = lambda p, tone=tone: tone * (1 + .32 * noise.noise(Vector((p[0] * 70, p[1] * 70, p[2] * 16))))
        piece(np.array(Q), faces, w, tone if hair[0] == 'cap' and shade is not None else locks, keep)
    for o in list(scene.collection.objects): bpy.data.objects.remove(o)
    lowest = min(q[0][:, 1].min() for q in pieces)
    return [(a - (0, lowest, 0), b, c, d, e) for a, b, c, d, e in pieces]


crowd = [person(n, *q) for n, q in enumerate(PEOPLE)]
pickle.dump(crowd, open(out_f, 'wb'), protocol=4)
print('built', len(crowd), 'people,', [sum(len(q[2]) for q in p) for p in crowd], 'triangles, heights', [round(max(q[0][:, 1].max() for q in p), 2) for p in crowd])

if preview:                                            # everybody in a row, from the front, the side and the back
    for n, p in enumerate(crowd):
        for turn_, row in ((200, 0), (90, 1), (20, 2)):
            for V, _, tri, C, _ in p:
                a = math.radians(turn_); x, y, zz = V.T
                q = np.stack([x * math.cos(a) + zz * math.sin(a) + n * 1.0, -x * math.sin(a) + zz * math.cos(a), y - row * 2.0], 1)
                o = new_object('v', q, tri); at = o.data.color_attributes.new('c', 'FLOAT_COLOR', 'CORNER')
                at.data.foreach_set('color', np.repeat(np.c_[C, np.ones(len(C))], 3, 0).ravel().astype('f'))
                for f in o.data.polygons: f.use_smooth = True
    scene.render.engine = 'BLENDER_WORKBENCH'; sh = scene.display.shading; sh.light, sh.color_type = 'STUDIO', 'VERTEX'; sh.show_cavity = True
    cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); scene.collection.objects.link(cam); cam.data.type = 'ORTHO'; cam.data.ortho_scale = 7.2
    cam.location, cam.rotation_euler = (3, -10, -1.05), (math.pi / 2, 0, 0); scene.camera = cam
    scene.render.resolution_x, scene.render.resolution_y, scene.render.filepath = 3200, 2740, preview[0]; scene.view_settings.view_transform = 'Standard'
    bpy.ops.render.render(write_still=True)
