"""Run the part 7 model (p7_model.py) from snaps/part_6b3a4.snap with the event order of a run_texts.py probe log
(callbacks, the main loop's palette, DAC write, plasma, render start / end, and the registers at every record) and
compare every record of the part with the capture full.frames: indices (including frames the capture shows half
drawn, because the part draws straight into video memory) and the DAC.

usage: compare_p7.py PROBE [--from K] [--to K] [--save-states FILE]
"""
import argparse
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
RE = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, RE)
import snap  # noqa: E402
import p7_model as P  # noqa: E402
from sheet import open_frames  # noqa: E402

VBASE = 0xa0000 - 0x8fc0          # video memory as a code32 offset ([0x18] = code32a = 0x8fc0)


def first_k(path):
    for line in open(path):
        if line.startswith('R '):
            return int(line.split()[1])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('probe')
    ap.add_argument('--to', type=int, default=1 << 30)
    a = ap.parse_args()
    s7 = snap.Mem(snap.load('part_6b3a4.snap'))
    lm = P.lightmap()[0]
    T = P.costab(s7)
    logo = P.logo_height(s7)
    pal = np.frombuffer(s7.b(0x6ce3e, 768), np.uint8)
    st = P.State(s7)
    st.vol = 0x3f                                            # 0x6b3a4: [0x3d99c] = 0x3f
    raw, W, H, rec, hdr, n = open_frames(os.path.join(RE, 'full.frames'))

    def record(k):
        o = hdr + k * rec
        p = np.frombuffer(bytes(raw[o + 8:o + 776]), np.uint8)
        idx = np.asarray(raw[o + 776:o + 776 + W * H]).reshape(H, W)[:200, :320]
        return idx, p

    vram = np.zeros((200, 320), np.uint8)
    dac = record(first_k(a.probe) - 1)[1]                    # the previous part's last DAC
    pend = None                                              # the frame being rendered
    ncb = 0
    st_pal = st_plasma = None
    cur = {}
    stats = dict(rec=0, idx=0, dac=0, partial=0, unknown=0, split=0)
    bad = []
    cbbad = 0
    first_rec = None
    for line in open(a.probe):
        f = line.split()
        if f[0] == 'P':
            ad, fr = f[1], int(f[2])
            v = {k: int(x, 16) for k, x in (y.split('=') for y in f[4:])}
            if ad == '6b67e':                                # callback entry: check, then step
                got = (v['[6cc36]'], v['[6c8c2]'], v['[6c8c6]'], v['[3d99c]'])
                exp = (st.fade & 0xffffffff, st.c2, st.c6, st.vol)
                if got != exp:
                    cbbad += 1
                    if cbbad < 4:
                        print('callback %d: probe %s model %s' % (ncb + 1, got, exp))
                st.step(v['[3d983]'] >> 24)
                ncb += 1
            elif ad == '6b3de':                              # after 0x6b3ca: index byte 0x6ce3e, then 0x6ce3f..
                dac = np.concatenate([pal[1:], np.frombuffer(s7.b(0x6d13e, 1), np.uint8)]).astype(np.uint8)
            elif ad == '6b42c':
                st_pal = (dict(st.pal), st.ba, st.fade)
            elif ad == '6b581':
                sv = (dict(st.pal), st.ba, st.fade)
                st.pal, st.ba, st.fade = st_pal
                dac = P.palette(st, pal)[0]
                st.pal, st.ba, st.fade = sv
            elif ad == '6b5b4':
                st_plasma = (list(st.p), st.slope)
            elif ad == '6b5de':
                sp, ss = st_plasma
                class Q: pass
                q = Q(); q.p = sp
                h = P.plasma(q, T, logo, ss)
                gx, gy = P.normals(h)
                img = P.render(st, gx, gy, lm)
                pend = np.zeros((200, 320), np.uint8)
                pend[:, 36:284] = img
            elif ad == '6b64d':
                vram[:, 36:284] = pend[:, 36:284]
                pend = None
        elif f[0] == 'R':
            k = int(f[1])
            if k > a.to:
                break
            if first_rec is None:
                first_rec = k
            eip = int(f[2], 16)
            regs = {x.split('=')[0]: int(x.split('=')[1], 16) for x in f[3:]}
            shown = vram
            if pend is not None:
                if 0x6b603 <= eip < 0x6b64d:
                    off = regs['edi'] - VBASE + (4 if eip in (0x6b631, 0x6b635) else 0)
                    shown = vram.copy().reshape(-1)
                    q = np.arange(64000)
                    m = (q < off) & ((q % 320) >= 36) & ((q % 320) < 284)
                    shown[m] = pend.reshape(-1)[m]
                    shown = shown.reshape(200, 320)
                    stats['partial'] += 1
                else:
                    # the main line is interrupted (the GUS handler): find a split that explains the record
                    idx, _ = record(k)
                    win = np.zeros((200, 320), bool); win[:, 36:284] = True
                    eqn = (idx == pend)[win]
                    eqo = (idx == vram)[win]
                    A = int(np.argmin(eqn)) if not eqn.all() else eqn.size
                    B = int(np.nonzero(~eqo)[0][-1]) + 1 if not eqo.all() else 0
                    if B <= A and (idx[~win] == vram[~win]).all():
                        sh = vram.copy(); w = sh[win]; w[:A] = pend[win][:A]; sh[win] = w
                        shown = sh
                        stats['split'] += 1
                    stats['unknown'] += 1
            idx, p = record(k)
            ei = np.array_equal(idx, shown)
            ep = np.array_equal(p, dac)
            stats['rec'] += 1
            stats['idx'] += ei
            stats['dac'] += ep
            if not (ei and ep):
                bad.append((k, int((idx != shown).sum()), int((p != dac).sum()), '%05x' % eip))
    print('callbacks: %d, model state differs at %d' % (ncb, cbbad))
    print('records %d..%d: %d; indices equal in %d, DAC equal in %d; %d records show a frame half drawn '
          '(position from EDI), %d half drawn while the main line was interrupted (%d of them explained by a '
          'split point found by search)' % (
              first_rec, k, stats['rec'], stats['idx'], stats['dac'], stats['partial'], stats['unknown'],
              stats['split']))
    if bad:
        print('differences (record, pixels, dac bytes, eip):', bad[:30], len(bad))


if __name__ == '__main__':
    main()
