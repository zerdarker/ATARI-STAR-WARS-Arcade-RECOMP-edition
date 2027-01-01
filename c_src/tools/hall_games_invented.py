"""The hall's 24 games, all invented: no real title, marquee or screen. This is the version to publish; same outputs as hall_games.py.
usage: python hall_games_invented.py art_dir ecrans.bin      (then build_room.py and make_cabin.py)"""
import math, os, pickle, random, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from hall_games import COLS, FPS, H, LEVELS, ROWS, W, bc1

N, TAU = 60, 2 * math.pi                             # a loop of six seconds
NAMES = ['NEON RIFT', 'ASTRO DRIFT', 'LASER MAZE', 'HYPER LANE', 'ROBO RIOT', 'DEEP COMET', 'CRATER RUN', 'PIXEL KEEP', 'BRICK STORM', 'GLOW WORM', 'GRID HUNTER', 'TOWER DROP',
         'VOID SPIRAL', 'ROCK SWARM', 'GHOST ALLEY', 'NIGHT CIRCUIT', 'BEETLE WAR', 'SOLAR TAIL', 'DUNE HOPPER', 'LADDER KING', 'WALL BUSTER', 'CYBER EEL', 'ZONE PATROL', 'BLOCK RAIN']
HUES = [(255, 60, 190), (70, 200, 255), (255, 210, 50), (255, 110, 50), (110, 255, 120), (120, 120, 255), (255, 80, 70), (90, 255, 220)]


def draw(g, n):
    """picture n of game g; everything moves a whole number of turns in N pictures"""
    k, c, r, t = g % 12, HUES[(g * 3 + g // 8) % 8], random.Random(g), n / N
    i = Image.new('RGB', (W, H), (3, 3, 9))
    d = ImageDraw.Draw(i)
    dot = lambda x, y, q, f: d.ellipse((x - q, y - q, x + q, y + q), fill=f)
    white, red = (240, 240, 240), (255, 70, 60)
    if k in (1, 4, 5, 10):
        for _ in range(40):
            dot(r.randrange(W), (r.randrange(H) + t * H) % H, .7, (120, 120, 140))
    if k == 0:                                       # a tunnel
        for q in range(9):
            z = (q + t * 3) % 9
            d.polygon([(96 + z * z * 1.9 * math.cos(a * TAU / 8 + t * TAU / 8), 88 + z * z * 1.7 * math.sin(a * TAU / 8 + t * TAU / 8)) for a in range(8)], outline=c, width=1 + int(z / 4))
        d.polygon([(90, 150), (102, 150), (96, 138)], fill=white)
    elif k == 1:                                     # rocks
        for q in range(7):
            x, y, s, e = r.randrange(W), r.randrange(H), r.randrange(8, 22), r.choice((-1, 1))
            w = [r.uniform(.7, 1.1) for _ in range(9)]
            d.polygon([((x + e * t * W) % W + s * w[a] * math.cos(a * TAU / 9 + t * TAU * e), y + s * w[a] * math.sin(a * TAU / 9 + t * TAU * e)) for a in range(9)], outline=c, width=2)
        a = t * TAU
        d.polygon([(96 + 9 * math.cos(a + o), 88 + 9 * math.sin(a + o)) for o in (0, 2.5, 3.8)], outline=white, width=2)
        dot(96 + (n * 9 % 90) * math.cos(a), 88 + (n * 9 % 90) * math.sin(a), 1.5, white)
    elif k == 2:                                     # a maze of square rings
        for q in range(4):
            d.rectangle((14 + q * 20, 12 + q * 18, 178 - q * 20, 164 - q * 18), outline=c, width=2)
            d.rectangle((88, 8 + q * 18, 104, 18 + q * 18), fill=(3, 3, 9))
        for q, f in enumerate((white, red, (90, 220, 255))):
            p, L, Z = (t * (q + 1) + q / 3) % 1 * 4, 144 - q * 40, 134 - q * 36
            x, y = ((p, 0), (1, p - 1), (3 - p, 1), (0, 4 - p))[int(p)]
            dot(24 + q * 20 + x * L, 21 + q * 18 + y * Z, 5, f)
    elif k == 3:                                     # a road at dusk
        for y in range(80):
            d.line((0, y, W, y), fill=(30 + y, 8 + y // 4, 60 - y // 4))
        dot(96, 74, 24, (255, 190, 70)); d.rectangle((0, 80, W, H), fill=(12, 10, 24))
        bend = 40 * math.sin(t * TAU)
        for y in range(81, H, 2):
            z = 90 / (y - 78); m = 96 + bend * z * .12
            d.line((m - 300 / z / 4, y, m + 300 / z / 4, y), fill=(46, 46, 58) if int(z * 3 + t * 12) % 2 else (60, 60, 74), width=2)
            d.line((m - 320 / z / 4, y, m - 300 / z / 4, y), fill=c, width=2); d.line((m + 300 / z / 4, y, m + 320 / z / 4, y), fill=c, width=2)
        x = 96 + 22 * math.sin(t * TAU * 2)
        d.rectangle((x - 13, 150, x + 13, 162), fill=red); d.rectangle((x - 8, 143, x + 8, 150), fill=white)
    elif k == 4:                                     # ranks of little machines
        sx = 14 * math.sin(t * TAU)
        for y in range(4):
            for x in range(7):
                X, Y, f = 26 + x * 21 + sx, 22 + y * 19, (c, HUES[2], HUES[0])[y % 3]
                d.rectangle((X, Y, X + 12, Y + 7), fill=f)
                for o in (1, 9) if n // 5 % 2 else (3, 7):
                    d.rectangle((X + o, Y + 7, X + o + 2, Y + 10), fill=f)
        x = 96 + 60 * math.sin(t * TAU * 2)
        d.polygon([(x - 8, 164), (x + 8, 164), (x, 150)], fill=white); y = 150 - n * 10 % 130
        d.line((x, y, x, y - 8), fill=white, width=2)
    elif k == 5:                                     # a comet and its tail
        for q in range(40):
            a = (t - q / 130) * TAU
            dot(96 + 64 * math.cos(a), 84 + 50 * math.sin(a * 2), 9 - q * .21, tuple(int(v * (1 - q / 42)) for v in c))
        d.polygon([(88, 164), (104, 164), (96, 148)], fill=white)
    elif k == 6:                                     # hills and a buggy
        for L, f in ((1, .3), (2, .6)):
            d.polygon([(0, H)] + [(x, 150 - 34 / L - 16 * math.sin((x / W * L + t * L) * TAU) - 7 * math.sin((x / W * 3 + t * 3) * TAU)) for x in range(0, W + 4, 4)] + [(W, H)], fill=tuple(int(v * f) for v in c))
        y = 142 - 26 * abs(math.sin(t * TAU * 2)); d.rectangle((60, y, 84, y + 8), fill=white); dot(65, y + 11, 4, red); dot(79, y + 11, 4, red)
    elif k == 7:                                     # platforms and ladders
        for q in range(5):
            d.rectangle((10, 34 + q * 32, 182, 38 + q * 32), fill=c); x = 30 + (q * 67) % 130
            d.line((x, 38 + q * 32, x, 66 + q * 32), fill=(150, 150, 170), width=2); d.line((x + 8, 38 + q * 32, x + 8, 66 + q * 32), fill=(150, 150, 170), width=2)
            x = 96 + 76 * math.sin((t + q / 5) * TAU) * (-1) ** q
            dot(x, 29 + q * 32, 4, red if q != 3 else white)
    elif k == 8:                                     # bricks
        for y in range(5):
            for x in range(8):
                if (x * 7 + y * 5 + g) % 9 > 1:
                    d.rectangle((10 + x * 22, 20 + y * 10, 29 + x * 22, 27 + y * 10), fill=HUES[(y + g) % 8])
        tri = lambda u: abs(u % 2 - 1)
        x = 14 + 164 * tri(t * 6); dot(x, 78 + 74 * tri(t * 8), 3, white); d.rectangle((x - 16, 158, x + 16, 163), fill=c)
    elif k == 9:                                     # a worm
        for q in range(26):
            a = (t - q / 90) * TAU
            dot(96 + 70 * math.sin(a * 2), 88 + 62 * math.sin(a * 3), 5, c if q else white)
        dot(40, 50, 3, red); dot(150, 120, 3, red)
    elif k == 10:                                    # a grid and its hunters
        for x in range(-6, 7):
            d.line((96 + x * 6, 84, 96 + x * 60, H), fill=c)
        for q in range(8):
            z = (q + t * 8) % 8; y = 84 + z * z * 1.5; d.line((0, y, W, y), fill=c)
        for q in range(2):
            x, s = 96 + 60 * math.sin((t + q / 2) * TAU), 8 + 4 * math.cos((t + q / 2) * TAU); d.polygon([(x - s, 76), (x + s, 76), (x + s * .5, 76 - s), (x - s * .5, 76 - s)], outline=HUES[2], width=2)
        d.line((90, 88, 102, 88), fill=white); d.line((96, 82, 96, 94), fill=white)
    else:                                            # falling blocks
        d.rectangle((50, 8, 142, 168), outline=(150, 150, 170), width=2)
        for x in range(8):
            for y in range(2 + (x * 5 + g) % 4):
                d.rectangle((53 + x * 11, 156 - y * 11, 62 + x * 11, 165 - y * 11), fill=HUES[(x + y) % 8])
        for q in range(2):
            y = 12 + ((t * 2 + q / 2) % 1) * 90
            for o in ((0, 0), (1, 0), (2, 0), (1, 1)):
                d.rectangle((64 + q * 33 + o[0] * 11, y + o[1] * 11, 73 + q * 33 + o[0] * 11, y + 9 + o[1] * 11), fill=c)
    d.text((6, 2), '%05d' % (g * 730 + n // 6 * 50), fill=white)
    return i


def marquee(g):
    c = HUES[(g * 3 + g // 8) % 8]
    y, x = np.mgrid[0:128, 0:480]
    a = np.clip(1 - np.hypot((x - 240) / 300, (y - 64) / 90), 0, 1)[..., None] * np.array(c) * .45 + (10, 8, 24)
    m = Image.fromarray(a.astype('uint8')); d = ImageDraw.Draw(m)
    for q in range(6):
        d.line((q * 100 - 60, 128, q * 100 + 60, 0), fill=tuple(v // 3 for v in c), width=6)
    f = ImageFont.truetype('C:/Windows/Fonts/impact.ttf', 78)
    while d.textlength(NAMES[g], f) > 440:
        f = f.font_variant(size=f.size - 2)
    d.text((244, 68), NAMES[g], font=f, fill=tuple(v // 4 for v in c), anchor='mm')
    d.text((240, 64), NAMES[g], font=f, fill=white_hot(c), anchor='mm', stroke_width=2, stroke_fill=tuple(v // 2 for v in c))
    d.rectangle((3, 3, 476, 124), outline=c, width=4)
    return m


white_hot = lambda c: tuple(int(v * .5 + 127) for v in c)

if __name__ == '__main__':
    art, out_f = sys.argv[1:3]
    first, marq, info, data = Image.new('RGB', (W * COLS, H * ROWS)), Image.new('RGB', (2048, 1024)), [], []
    for g in range(24):
        means = []
        for n in range(N):
            im = draw(g, n)
            if not n:
                first.paste(im, (g % COLS * W, g // COLS * H))
            mean = np.asarray(im).reshape(-1, 3).mean(0).round().astype(np.uint8); means.append(mean)
            im = im.transpose(Image.FLIP_TOP_BOTTOM)          # GL's first row is the bottom one
            data.append(mean.tobytes() + b'\0' + b''.join(bc1(im.resize((W >> l, H >> l), Image.BOX) if l else im) for l in range(LEVELS)))
        marq.paste(marquee(g), (8 + g % 4 * 512, 8 + g // 4 * 144))
        info.append((NAMES[g], np.array(HUES[(g * 3 + g // 8) % 8]) / 255, np.mean(means, 0) / 255))
    size = len(data[0]); assert all(len(x) == size for x in data)
    with open(out_f, 'wb') as f:
        f.write(struct.pack('<4s8I', b'ECR1', 24, W, H, COLS, ROWS, LEVELS, FPS, size) + struct.pack('<24I', *[N] * 24) + b''.join(data))
    first.save(os.path.join(art, 'ecrans.png')); marq.save(os.path.join(art, 'marquees.png'))
    pickle.dump(info, open(os.path.join(art, 'hall_games.pkl'), 'wb'), protocol=4)
    print('24 invented games,', len(data), 'pictures,', os.path.getsize(out_f) >> 20, 'MB')
