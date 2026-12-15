"""Lists main's port writes (main.lst) in order as port=value, with the index register writes folded into
'CRTC[i]=v' / 'SEQ[i]=v' / 'GC[i]=v', and the calls and loops in between (notes-core.md section 1)."""
import os, re
HERE = os.path.dirname(os.path.abspath(__file__))
dx = al = ah = None
idx = {}
names = {0x3d4: 'CRTC', 0x3c4: 'SEQ', 0x3ce: 'GC'}
line_out = []
for ln in open(os.path.join(HERE, 'main.lst')):
    m = re.match(r'([0-9a-f]+): (\S+)\s*(.*)', ln.strip())
    if not m:
        continue
    a, op, args = m.group(1), m.group(2), m.group(3)
    if int(a, 16) < 0x3a86d or int(a, 16) > 0x3b120:
        continue
    def val(s):
        s = s.strip()
        return int(s, 16) if s.startswith('0x') else int(s)
    if op == 'mov':
        d, s = [x.strip() for x in args.split(',', 1)]
        try:
            v = val(s)
        except ValueError:
            v = None
        if d == 'dx': dx = v
        elif d == 'al': al = v
        elif d == 'ax': al, ah = (None, None) if v is None else (v & 0xff, v >> 8)
        elif d == 'ah': ah = v
    elif op == 'inc' and args == 'dx':
        dx += 1
    elif op == 'dec' and args == 'dx':
        dx -= 1
    elif op == 'out':
        if args == 'dx, al':
            if dx in names:
                idx[dx] = al
            elif dx - 1 in names and dx - 1 in idx:
                line_out.append('%s[%02x]=%s' % (names[dx - 1], idx[dx - 1], '%02x' % al if al is not None else 'al'))
            else:
                line_out.append('port %x=%s' % (dx, '%02x' % al if al is not None else 'al'))
        elif args == 'dx, ax':
            line_out.append('%s[%s]=%s' % (names.get(dx, 'port %x' % dx), '%02x' % al if al is not None else 'al', '%02x' % ah if ah is not None else 'ah'))
    elif op in ('call', 'rep', 'in'):
        line_out.append('%s %s' % (op, args))
print('\n'.join(line_out))
