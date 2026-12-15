"""Check post.py's models against the buffer dumps of scene_hooks.py.

usage: python3 check_post.py runs/dump/*.npz
  distort_p<part>_f<refresh>.npz: distort(src, amp, p0, p1) against the program's result (and its tables)
  wire_f<refresh>.npz: the lines 0x145f4 drew (model line() on the buffer before 0x1421c, against the buffer after
                       it), then feedback() of that buffer against the program's result of 0x169b0
"""
import sys

import numpy as np

import post


def check_distort(d):
    S = post.sine_table()
    ok_tab = (d['sin'].view('<i2') == S).all() and (d['ty'] == post.tab_y()).all() and (d['tx'] == post.tab_x()).all()
    out = post.distort(d['src'], int(d['amp']), int(d['p0']), int(d['p1']))
    diff = int((out.reshape(-1) != d['dst']).sum())
    moved = int((out.reshape(-1) != d['src']).sum())
    return 'amp %2d p0 %3d p1 %3d: tables %s, %d pixels different (%d pixels moved)' % (
        d['amp'], d['p0'], d['p1'], 'identical' if ok_tab else 'DIFFERENT', diff, moved)


def check_wire(d):
    buf = d['pre'].copy()
    for x0, y0, x1, y1, col in d['lines']:
        post.line(buf, int(x0), int(y0), int(x1), int(y1), int(col))
    dl = int((buf != d['post']).sum())
    drawn = int((d['post'] != d['pre']).sum())
    tabs = (d['blocks'].view('<i4') == post.feedback_blocks()).all() and \
        (d['table'].view('<u2')[:32768] == post.fade_table()).all()   # the table fills half its 0x20000 bytes
    fb = post.feedback(d['post'], dst=d['dst'])
    # 0x169b0 writes rows 0..199 of the new buffer; compare those
    o = post.ORG
    df = int((fb[o:o + 64000] != d['dst'][o:o + 64000]).sum())
    return '%d lines (%d pixels changed): %d pixels different; tables %s; feedback: %d pixels different' % (
        len(d['lines']), drawn, dl, 'identical' if tabs else 'DIFFERENT', df)


for p in sys.argv[1:]:
    d = np.load(p)
    if 'distort' in p:
        print(p, check_distort(d))
    elif 'wire' in p:
        print(p, check_wire(d))
