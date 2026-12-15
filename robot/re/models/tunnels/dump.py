"""hex dump of religion.bin at code32 addresses: dump.py ADDR N"""
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__))
img = open(os.path.join(HERE, '..', '..', 'unpacked', 'religion.bin'), 'rb').read()
a = int(sys.argv[1], 16); n = int(sys.argv[2], 0)
for o in range(a, a + n, 16):
    b = img[0xec0 + o:0xec0 + min(o + 16, a + n)]
    print('%05x: %-48s %s' % (o, b.hex(' '), ''.join(chr(c) if 32 <= c < 127 else '.' for c in b)))
