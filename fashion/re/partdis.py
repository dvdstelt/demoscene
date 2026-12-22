"""Like rep.py, for one overlay program ("LD" file): partdis.py NN <rep.py's arguments>.

An LD file has a 32-byte header: 'LD', the image's offset in the file (dword, 0x20), its entry point (dword). The
program runs with its own code and data selector, whose base is the image's first byte, so its near pointers are offsets
in the image (file offset - 0x20). Main's memory is out of its reach but for the pointers main passes.
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
nn = sys.argv.pop(1)
d = open(os.path.join(HERE, os.environ.get('FASHION_FILES', 'unpacked/files'), nn + '.bin'), 'rb').read()
assert d[:2] == b'LD'
off = int.from_bytes(d[2:6], 'little')
entry = int.from_bytes(d[6:10], 'little')
with tempfile.NamedTemporaryFile(suffix='.bin') as f:
    f.write(d[off:])
    f.flush()
    os.environ['FASHION_IMG'] = f.name
    sys.path.insert(0, HERE)
    if len(sys.argv) == 1:
        print('image offset %#x, entry %#x, %d bytes' % (off, entry, len(d) - off))
        sys.exit()
    exec(compile(open(os.path.join(HERE, 'rep.py')).read(), 'rep.py', 'exec'))
