#!/usr/bin/python3
# The made WAVs tests/wav_test.cpp reads: /usr/bin/python3 wav_cases.py <dir>
import os, struct, sys
d = sys.argv[1]; os.makedirs(d, exist_ok=True)
def wav(name, fmt, ch, bits, frames, ext=False):
    data = b''.join(frames)
    if ext:
        fmtc = struct.pack('<HHIIHHHHI16s', 0xFFFE, ch, 48000, 48000*ch*bits//8, ch*bits//8, bits, 22, bits, 0,
                           struct.pack('<H', fmt) + b'\x00\x00\x00\x00\x10\x00\x80\x00\x00\xaa\x00\x38\x9b\x71')
    else:
        fmtc = struct.pack('<HHIIHH', fmt, ch, 48000, 48000*ch*bits//8, ch*bits//8, bits)
    body = b'WAVE' + b'fmt ' + struct.pack('<I', len(fmtc)) + fmtc + b'data' + struct.pack('<I', len(data)) + data
    open(os.path.join(d, name), 'wb').write(b'RIFF' + struct.pack('<I', len(body)) + body)
def i24(x): return struct.pack('<i', x)[:3]
wav('s16.wav', 1, 2, 16, [struct.pack('<hh', k*100, -k*50) for k in range(10)])              # L = 100k, R = -50k
wav('t24.wav', 1, 3, 24, [b''.join(i24((k+1)*1000*(c+1)) for c in range(3)) for k in range(6)])
wav('f32.wav', 3, 2, 32, [struct.pack('<ff', -0.0, 0.25), struct.pack('<ff', float('inf'), -5.0), struct.pack('<ff', 0.5, -0.5)])
wav('ext16.wav', 1, 2, 16, [struct.pack('<hh', 1000, 2000) for k in range(4)], ext=True)
wav('one.wav', 1, 2, 16, [struct.pack('<hh', 1, 2)])                                         # one frame: refused
wav('negz.wav', 3, 1, 32, [struct.pack('<f', -0.0), struct.pack('<f', 0.5)])                 # mono float, a -0 sample
print('wrote 6 WAVs to', d)
