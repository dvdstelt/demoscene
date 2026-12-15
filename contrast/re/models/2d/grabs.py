"""Read the --grab records of the scope's run_contrast.py copy: (frame, counter, bytes) per record."""
import struct


def read(path, size):
    d = open(path, 'rb').read()
    rec = 8 + size
    out = []
    for o in range(0, len(d) - rec + 1, rec):
        f, c = struct.unpack_from('<ii', d, o)
        out.append((f, c, d[o + 8:o + rec]))
    return out


def p6vars(b):
    """0x696b0 .. 0x69720 (scope 2d, part 6) -> dict."""
    g = lambda o: struct.unpack_from('<i', b, o)[0]
    h = lambda o: struct.unpack_from('<h', b, o)[0]
    return dict(D=g(0), k=g(0xc), cy=g(0x14), cx=g(0x18), N=g(0x1c), frames=g(0x4c), ptr=g(0x54), amp=h(0x6c),
                phase=h(0x6e))
