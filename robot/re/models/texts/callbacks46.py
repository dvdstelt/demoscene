"""The callbacks of part 4 (0x6193d) and part 6 (0x6ac37) as functions of the music position, checked against the
values a run_texts.py probe log saw at every callback entry.

usage: callbacks46.py p4|p6 PROBE
"""
import sys

M32 = 0xffffffff


def ror(x, n):
    return ((x >> n) | (x << (32 - n))) & M32


def step_p4(st, order, row):
    """order = [0x3d986] (the player's copy of the order index), row = the row word [0x3d983]"""
    st['rnd'] = ror((st['rnd'] + 0x9d) & M32, 13) ^ 0x13e4c
    t = st['text']
    if 0x23 <= order < 0x25 and t < 0x100:
        t += 1
    if 0x25 <= order < 0x27 and t > 0:
        t -= 1
    if st['flag'] != 2 and order == 0x27:
        st['flag'] = 1
    if 0x27 <= order < 0x29 and t < 0x100:
        t += 1
    if 0x29 <= order < 0x2b and t > 0:
        t -= 1
    st['text'] = t
    b = st['bg']
    if order >= 0x2a and row > 0x2a and b > 0:
        b -= 4
    if order <= 0x28 and b < 0x100:
        b += 2
    st['bg'] = b


def step_p6(st, order, row):
    st['rnd'] = ror((st['rnd'] + 0x9d) & M32, 13) ^ 0x13e4c
    if order < 0x34:
        if st['text'] < 0x100:
            st['text'] += 1
        if st['bg'] < 0x100:
            st['bg'] += 1
    if order >= 0x36 and st['bg'] > 0:
        st['bg'] -= 1
        st['text'] -= 1


def main():
    part, path = sys.argv[1], sys.argv[2]
    cbaddr, keys = {'p4': ('6193d', ('[5eeac]', '[5eeb8]', '[5eedc]')),
                    'p6': ('6ac37', ('[68240]', '[6824c]', '[68270]'))}[part]
    step = step_p4 if part == 'p4' else step_p6
    entries = []
    for l in open(path):
        f = l.split()
        if f[0] == 'P' and f[1] == cbaddr:
            v = {k: int(x, 16) for k, x in (y.split('=') for y in f[4:])}
            entries.append((int(f[2]), v))
    st = {'rnd': 0, 'text': 0, 'bg': 0, 'flag': 0}
    bad = 0
    events = []
    prev = None
    for i, (fr, v) in enumerate(entries):
        got = (v[keys[0]], v[keys[1]], v[keys[2]])
        exp = (st['rnd'], st['text'] & M32, st['bg'] & M32)
        if got != exp:
            bad += 1
            if bad < 5:
                print('callback %d (refresh %d): probe %s model %s' % (i + 1, fr, [hex(x) for x in got],
                                                                      [hex(x) for x in exp]))
        pos = v['[3d983]']
        order, row = pos >> 24, pos & 0xffff
        step(st, order, row)
        cur = (st['text'], st['bg'])
        if prev is not None and (cur[0] - prev[0], cur[1] - prev[1]) != prev_d:
            events.append((i + 1, fr, '%02x:%02d' % (order, row), cur, (cur[0] - prev[0], cur[1] - prev[1])))
        prev_d = (cur[0] - prev[0], cur[1] - prev[1]) if prev is not None else None
        prev = cur
    print('%s: %d callbacks, model state differs from the probe at %d of them' % (part, len(entries), bad))
    for e in events:
        print('  callback %d refresh %d at %s: (text, bg) = %s, step %s' % e)


if __name__ == '__main__':
    main()
