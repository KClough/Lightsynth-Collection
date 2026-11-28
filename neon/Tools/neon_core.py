r"""Cut dash.xex (Blades 2.0.1888) down to what the trimmed Neon reads: neon_core.xex.

Kept: the XEX headers, all of the image outside the code (data, imports, the PE header) and the "neon" resource
(presets + yak1.jpg). Zeroed: the code of every function the trimmed build leaves out (generated/trimmed/keep.txt
lists the kept ones; their bytes stay) and the dashboard's other 24 resources (its whole UI: skins, the
marketplace, sign-up, ...). The result is still a valid XEX: dash.xex is stored with "basic compression" as one
run of data; the core is a list of {data, zeros} runs, so the zeros take no room in the file. Its file format header
grows, so it moves to the end of the header area, which grows by a page.

This is the reference for the C++ version in neon.exe (src/neon_core.cpp): both must make the same bytes.

  python -I Tools/neon_core.py <dash.xex> <keep.txt> <out neon_core.xex>
"""
import hashlib, struct, sys

DASH_SHA256 = '38f9d594b923d2aaee0a0b79cc2a511172c6b8ed48d6ad4f243d8d05033f3ad1'
IMAGE_BASE = 0x92000000
CODE = (0x920A3000, 0x920A3000 + 0x3B2C4C)
KEEP_RESOURCE = b'neon'
MERGE = 64   # a gap shorter than this between kept runs is kept too (fewer runs)

def build(dash, keep_ranges):
    if hashlib.sha256(dash).hexdigest() != DASH_SHA256:
        raise ValueError('not the Blades 2.0.1888 dash.xex')
    flags, pe_off, _, sec_off, nhdr = struct.unpack_from('>IIIII', dash, 4)
    headers = {k: v for k, v in (struct.unpack_from('>II', dash, 0x18 + i * 8) for i in range(nhdr))}
    ff = headers[0x3FF]
    size, enc, comp = struct.unpack_from('>IHH', dash, ff)
    assert (enc, comp) == (0, 1) and size == 16, 'expected one uncompressed basic block'
    data_size, zero_size = struct.unpack_from('>II', dash, ff + 8)
    image = bytearray(dash[pe_off:pe_off + data_size]) + bytes(zero_size)

    # zero: left-out code, other resources
    zero = []
    pos = CODE[0]
    for a, e in sorted(keep_ranges):
        if a > pos: zero.append((pos, a))
        pos = max(pos, e)
    if pos < CODE[1]: zero.append((pos, CODE[1]))
    rsz = struct.unpack_from('>I', dash, headers[0x2FF])[0]
    for j in range((rsz - 4) // 16):
        o = headers[0x2FF] + 4 + j * 16
        name = dash[o:o + 8].rstrip(b'\0')
        a, l = struct.unpack_from('>II', dash, o + 8)
        if name != KEEP_RESOURCE: zero.append((a, a + l))
    for a, e in zero:
        image[a - IMAGE_BASE:e - IMAGE_BASE] = bytes(e - a)

    # runs of {data, zeros}: zero stretches of at least MERGE bytes become zeros
    runs = []   # (data_start, data_end, zero_end) as image offsets
    n = len(image); i = 0; start = 0
    while i < n:
        if image[i] == 0:
            j = i
            while j < n and image[j] == 0: j += 1
            if j - i >= MERGE or j == n:
                runs.append((start, i, j)); start = j
            i = j
        else:
            i += 1
    if start < n: runs.append((start, n, n))

    # new header: old headers + the file format info (moved) at the old pe_off, body at the next page
    blocks = b''.join(struct.pack('>II', e - s, z - e) for s, e, z in runs)
    new_ff = pe_off
    ff_info = struct.pack('>IHH', 8 + len(blocks), 0, 1) + blocks
    new_pe = (new_ff + len(ff_info) + 0xFFF) & ~0xFFF
    head = bytearray(dash[:pe_off]) + ff_info + bytes(new_pe - pe_off - len(ff_info))
    struct.pack_into('>I', head, 8, new_pe)
    for i in range(nhdr):
        if struct.unpack_from('>I', head, 0x18 + i * 8)[0] == 0x3FF:
            struct.pack_into('>I', head, 0x18 + i * 8 + 4, new_ff)
    body = b''.join(bytes(image[s:e]) for s, e, z in runs)
    return bytes(head) + body, runs

def read_keep(path):
    out = []
    for line in open(path):
        a, e, _ = line.split()
        out.append((int(a, 16), int(e, 16)))
    return out

if __name__ == '__main__':
    dash = open(sys.argv[1], 'rb').read()
    core, runs = build(dash, read_keep(sys.argv[2]))
    open(sys.argv[3], 'wb').write(core)
    kept = sum(e - s for s, e, z in runs)
    print(f'{sys.argv[3]}: {len(core)} bytes ({len(runs)} runs, {kept} of {0x7F5000} image bytes kept), '
          f'sha256 {hashlib.sha256(core).hexdigest()}')
