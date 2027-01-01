"""The hall's 24 games: marquee and video of each come from the same name, so they always match.
usage: python hall_games.py media_dir art_dir ecrans.bin      (media_dir holds marquee/ and video/, only read)
art_dir gets ecrans.png (first pictures), marquees.png and hall_games.pkl; ecrans.bin is what vr.c plays.
Personal use: the marquees and videos belong to their owners, keep them out of any published version."""
import glob, io, os, pickle, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from PIL import Image, ImageFilter

W, H, COLS, ROWS, FPS, LEVELS = 192, 176, 6, 4, 10, 3
# name: seconds of play before the title screen comes, 16 at most; the order is build_room.py's machines, back to front
GAMES = {'galaga': 16, 'joust': 16, 'gauntlet2p': 16, 'tron': 16, 'ikari': 16, 'timeplt': 16, 'trackfld': 12.5, 'gng': 10.5,
         'commandou': 16, 'elevator': 15.5, 'pacman': 13.5, 'spyhunt': 16, 'mspacman': 16, 'dkong': 16, 'polepos': 16, 'hangon': 16,
         'qbert': 16, 'xevious': 16, '1942': 16, 'mrdo': 16, 'punchout': 16, 'kungfum': 16, 'sharrier': 16, 'ssprint': 16}


def pick(media, kind, g):
    return sorted(glob.glob(os.path.join(glob.escape(media), kind, g + '.*')))[0]


def bc1(im):
    b = io.BytesIO()
    im.save(b, 'DDS', pixel_format='DXT1')
    return b.getvalue()[128:]


def frames(media, g):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', pick(media, 'video', g), '-t', str(GAMES[g]), '-vf',
                          f'fps={FPS},scale={W - 8}:{H - 8}:force_original_aspect_ratio=decrease:flags=area,pad={W}:{H}:-1:-1', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'],
                         stdout=subprocess.PIPE, check=True).stdout
    a = np.frombuffer(raw, np.uint8).reshape(-1, H, W, 3)
    out = []
    for f in a:
        im = Image.fromarray(f).transpose(Image.FLIP_TOP_BOTTOM)          # GL's first row is the bottom one
        mean = f.reshape(-1, 3).mean(0).round().astype(np.uint8)
        out.append(mean.tobytes() + b'\0' + b''.join(bc1(im.resize((W >> l, H >> l), Image.BOX) if l else im) for l in range(LEVELS)))
    return a[0], out


def marquee(media, g):
    m = Image.open(pick(media, 'marquee', g)).convert('RGB')
    if .8 < m.width / m.height / 3.75 < 1.25:
        return m.resize((480, 128), Image.LANCZOS)
    back = m.resize((480, 128)).filter(ImageFilter.GaussianBlur(14))
    m.thumbnail((480, 128), Image.LANCZOS)
    back.paste(m, ((480 - m.width) // 2, (128 - m.height) // 2))
    return back


if __name__ == '__main__':
    media, art, out_f = sys.argv[1:4]
    with ThreadPoolExecutor(8) as ex:
        got = list(ex.map(lambda g: frames(media, g), GAMES))
    size = len(got[0][1][0])
    assert size == 4 + sum((W >> l) * (H >> l) // 2 for l in range(LEVELS)), size
    with open(out_f, 'wb') as f:
        f.write(struct.pack('<4s8I', b'ECR1', len(got), W, H, COLS, ROWS, LEVELS, FPS, size))
        f.write(struct.pack(f'<{len(got)}I', *(len(p) for _, p in got)))
        for _, p in got:
            f.write(b''.join(p))
    first, marq, info = Image.new('RGB', (W * COLS, H * ROWS)), Image.new('RGB', (2048, 1024)), []
    for k, (g, (a, p)) in enumerate(zip(GAMES, got)):
        first.paste(Image.fromarray(a), (k % COLS * W, k // COLS * H))
        m = marquee(media, g)
        marq.paste(m, (8 + k % 4 * 512, 8 + k // 4 * 144))
        q = np.asarray(m, float).reshape(-1, 3)
        vivid = q[np.argsort(np.ptp(q, 1))[-len(q) // 5:]].mean(0) / 255          # its strongest colour, for the sides and the glow
        shown = np.mean([list(x[:3]) for x in p], 0) / 255
        info.append((g, vivid, shown))
    first.save(os.path.join(art, 'ecrans.png'))
    marq.save(os.path.join(art, 'marquees.png'))
    pickle.dump(info, open(os.path.join(art, 'hall_games.pkl'), 'wb'), protocol=4)
    print(len(got), 'games,', sum(len(p) for _, p in got), 'pictures,', os.path.getsize(out_f) >> 20, 'MB')
