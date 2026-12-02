#!/usr/bin/env python3
"""audio-peaks.py <dump.raw> [--channels N] [--rate 48000] [--window 0.1]: peak and RMS per window of a KARTRECOMP_AUDIO_DUMP file,
and the windows that clip (|sample| >= 32000) or jump in level (a sudden loud burst). Prints times in seconds from the dump's start."""
import array, math, sys
args = sys.argv[1:]
path = args.pop(0)
def opt(name, default):
    if name in args:
        i = args.index(name); v = args[i + 1]; del args[i:i + 2]; return type(default)(v)
    return default
ch, rate, win = opt('--channels', 2), opt('--rate', 48000), opt('--window', 0.1)
data = array.array('h'); data.frombytes(open(path, 'rb').read()[:])
n = len(data) // ch
step = int(rate * win)
prev = 0.0
print(f'{n / rate:.1f} s of audio, {ch} channels')
for start in range(0, n - step, step):
    chunk = data[start * ch:(start + step) * ch]
    peak = max(abs(x) for x in chunk)
    rms = math.sqrt(sum(x * x for x in chunk) / len(chunk))
    clipped = sum(1 for x in chunk if abs(x) >= 32000)
    flag = ''
    if clipped > 8: flag += f' CLIPPED({clipped})'
    if rms > 3000 and rms > 3 * max(prev, 300): flag += ' BURST'
    if flag: print(f'{start / rate:8.2f}s peak {peak:6d} rms {rms:7.0f}{flag}')
    prev = rms
