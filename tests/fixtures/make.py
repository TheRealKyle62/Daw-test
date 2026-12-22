#!/usr/bin/env python3
"""Makes the video test clips. Each picture carries its frame number as a 16-bit barcode along the bottom.
The first frame at or after every whole second is white, with a 40 ms 1 kHz beep starting at that frame's exact time."""
import subprocess, sys, os, struct, wave, math
from fractions import Fraction as F
W, H, SR = 320, 180, 48000
here = os.path.dirname(os.path.abspath(__file__))
def frame(n, flash):
    scene = n // 60; bg = [70, 150, 40, 110, 180, 90][scene % 6]
    top = bytearray()
    for y in range(140): 
        v = 235 if flash else bg
        row = bytearray([v]) * W
        if not flash and y > 60 and y < 80: x = (n * 4) % (W - 20); row[x:x+20] = bytes([255 - bg]) * 20
        top += row
    row = bytearray()
    for b in range(20):  # 1 0 guard, 16 bits msb first, 0 1 guard; 16 px each
        bit = (1, 0)[b] if b < 2 else (0, 1)[b - 18] if b >= 18 else (n >> (15 - (b - 2))) & 1
        row += bytes([225 if bit else 25]) * 16
    return bytes(top + row * 40)
def beeps(path, rate, secs, delay=0.0, freq=1000):
    n = int(SR * secs); a = [0.0] * n
    for s in range(int(secs)):
        f = math.ceil(F(s) * rate); t = round(float(f / rate - F(delay).limit_denominator(1000)) * SR)
        for i in range(int(SR * .04)):
            if 0 <= t + i < n: a[t + i] = .5 * math.sin(2 * math.pi * freq * i / SR + math.pi / 2)
    with wave.open(path, 'wb') as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes(b''.join(struct.pack('<hh', int(x * 32767), int(x * 32767)) for x in a))
def make(out, rate, frames, vargs, aargs=None, delay=0.0, second=False):
    secs = float(F(frames) / rate); wav = '/tmp/fx_%d.wav' % os.getpid(); beeps(wav, rate, secs - delay, delay)
    cmd = ['ffmpeg', '-y', '-v', 'error', '-f', 'rawvideo', '-pix_fmt', 'gray', '-s', f'{W}x{H}', '-r', f'{rate.numerator}/{rate.denominator}', '-i', '-']
    if aargs is not None:
        if delay: cmd += ['-itsoffset', str(delay)]
        cmd += ['-i', wav]
        if second: w2 = wav + '2.wav'; beeps(w2, rate, secs, 0, 500); cmd += ['-i', w2]
    cmd += ['-map', '0:v'] + (['-map', '1:a'] if aargs is not None else []) + (['-map', '2:a'] if second else []) + vargs + ['-pix_fmt', 'yuv422p10le' if 'prores_ks' in vargs else 'yuv420p'] + (aargs or []) + [os.path.join(here, out)]
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE); prev = -1
    for n in range(frames):
        s = math.floor(F(n) / rate); p.stdin.write(frame(n, s != prev)); prev = s
    p.stdin.close(); assert p.wait() == 0; print(out, os.path.getsize(os.path.join(here, out)))
x264 = lambda g: ['-c:v', 'libx264', '-preset', 'veryfast', '-crf', '23', '-g', str(g), '-bf', '3']
if __name__ == '__main__':
    make('v25.mp4', F(25), 500, x264(250), ['-c:a', 'aac', '-b:a', '96k'])
    make('v2398.mp4', F(24000, 1001), 480, x264(48), ['-c:a', 'aac', '-b:a', '96k'])
    make('v2997.mov', F(30000, 1001), 600, x264(60), ['-c:a', 'pcm_s16le', '-ar', '8000', '-ac', '1'], second=True)
    make('v25_offset.mp4', F(25), 150, x264(50), ['-c:a', 'aac', '-b:a', '96k'], delay=0.5)
    make('v25.webm', F(25), 250, ['-c:v', 'libvpx-vp9', '-crf', '34', '-b:v', '0', '-g', '100', '-auto-alt-ref', '1', '-lag-in-frames', '16'], ['-c:a', 'libopus'])
    make('v2398.webm', F(24000, 1001), 240, ['-c:v', 'libvpx-vp9', '-crf', '34', '-b:v', '0', '-g', '100'], ['-c:a', 'libopus'])
    make('prores.mov', F(25), 12, ['-c:v', 'prores_ks', '-profile:v', '0'], ['-c:a', 'pcm_s16le'])
    # variable frame rate: drop frames unevenly, keep their real times
    subprocess.check_call(['ffmpeg', '-y', '-v', 'error', '-i', here + '/v25.mp4', '-an', '-t', '8', '-vf', "select='not(eq(mod(n,7),3)+eq(mod(n,7),4)+eq(mod(n,11),5))'", '-fps_mode', 'vfr', *x264(60), here + '/vfr.mp4']); print('vfr.mp4')
