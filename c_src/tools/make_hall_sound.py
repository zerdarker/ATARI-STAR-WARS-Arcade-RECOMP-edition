"""The arcade heard around the cabinet: two minutes of a recording, looped without a seam.
usage: make_hall_sound.py Arcade_1983.mp3 salle.wav      (needs ffmpeg)
Recording: Arcade Ambience 1983, Andy Hofle (arcade.hofle.com), free for non-commercial use."""
import subprocess, sys, wave
import numpy as np
RATE, START, LOOP, FADE = 22050, 397, 120, 3
raw = subprocess.run(['ffmpeg', '-v', 'error', '-ss', str(START), '-t', str(LOOP + FADE), '-i', sys.argv[1], '-ar', str(RATE), '-ac', '2',
                      '-f', 's16le', '-'], stdout=subprocess.PIPE, check=True).stdout
a = np.frombuffer(raw, '<i2').reshape(-1, 2).astype(float)
n, f = LOOP * RATE, FADE * RATE
assert len(a) >= n + f, 'recording too short'
t = np.linspace(0, np.pi / 2, f)[:, None]
out = a[:n].copy()
out[:f] = a[:f] * np.sin(t) + a[n:n + f] * np.cos(t)          # the end runs on into the beginning
out *= 32767 * 10 ** (-20 / 20) / out.std()                   # a known level: -20 dB
with wave.open(sys.argv[2], 'wb') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(RATE); w.writeframes(np.clip(out, -32768, 32767).astype('<i2').tobytes())
print(LOOP, 's, peak %.2f, seam step %.0f, usual step %.0f' % (abs(out).max() / 32768, abs(out[0] - out[-1]).max(), abs(np.diff(out[:, 0])).mean()))
