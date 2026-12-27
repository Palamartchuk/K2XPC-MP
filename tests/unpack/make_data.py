# Streams of all kinds for tests/unpack: {count}, then {size, packed size, bytes, packed}. usage: make_data.py OUT [SEED]
import random, struct, sys, zlib
r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 1); out = []
def data(k, n):
    if k == 0: return bytes(n)
    if k == 1: return r.randbytes(n)
    if k == 2: return bytes(r.choice(b'abcd') for _ in range(n))
    if k == 3: w = [r.randbytes(r.randrange(1, 40)) for _ in range(50)]; b = b''.join(r.choice(w) for _ in range(n // 4 + 1)); return b[:n]
    if k == 4: p = r.randbytes(r.randrange(1, 20)); return (p * (n // len(p) + 1))[:n]
    if k == 5: return b''.join(struct.pack('>f', r.gauss(0, 100)) for _ in range(n // 4 + 1))[:n]
    if k == 6: return bytes(min(255, int(r.expovariate(.05))) for _ in range(n))
    b = bytearray(); # long and short distances mixed
    while len(b) < n:
        if len(b) > 40 and r.random() < .7: d = r.choice([1, 2, 3, 7, 8, 9, 15, 16, 17, r.randrange(1, min(len(b), 32768) + 1)]); d = min(d, len(b)); l = r.choice([3, 4, 8, 16, 17, 31, 258, r.randrange(3, 259)]); s = len(b) - d; [b.append(b[s + i]) for i in range(l)]
        else: b += r.randbytes(r.randrange(1, 12))
    return bytes(b[:n])
for i in range(1600):
    n = r.choice([0, 1, 2, 3, 15, 16, 17, 100, r.randrange(1, 3000), 65535, 65536, r.randrange(1, 65537)]) if i % 4 else r.randrange(20000, 65537); d = data(i % 8, n)
    c = zlib.compressobj(i % 10, zlib.DEFLATED, -r.choice([9, 12, 15, 15]), r.choice([1, 8, 9]), r.choice([zlib.Z_DEFAULT_STRATEGY] * 3 + [zlib.Z_FIXED, zlib.Z_HUFFMAN_ONLY, zlib.Z_RLE, zlib.Z_FILTERED]))
    p = b''; at = 0
    while at < len(d): k = r.choice([len(d), r.randrange(1, len(d) + 1)]); p += c.compress(d[at:at + k]); at += k; p += c.flush(r.choice([zlib.Z_NO_FLUSH, zlib.Z_SYNC_FLUSH, zlib.Z_FULL_FLUSH])) if at < len(d) else b''
    out.append((d, p + c.flush()))
with open(sys.argv[1], 'wb') as f:
    f.write(struct.pack('<I', len(out)))
    for d, p in out: f.write(struct.pack('<II', len(d), len(p)) + d + p)
