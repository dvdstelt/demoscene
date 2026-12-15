"""Python model of the particle emitters and updaters of hallu (0x4018e8 / 0x401c24) and piikit2 (0x402544 /
0x402858), checked against a dump made with hooks_particles.py: for every emission/update pair the model starts
from the dumped state before the emission (particle list, rand seed, dt) and must give the dumped state after the
update.

usage: python3 particles.py runs/hallu1.particles.pkl"""
import math, pickle, struct, sys

import numpy as np

f32 = np.float32


def rand(seed):
    seed = (seed * 0x41c64e6d + 0x3039) & 0xffffffff
    return seed, (seed >> 16) & 0x7fff


HALLU = dict(n_per_refresh=1.0, base=(100.0, 40.0, 25.0), spread=0.4, life=200, s0=4.1, size0=3.0, grow=1.02,
             pos='emitter')
PIIKIT2 = dict(n_per_refresh=2.0, base=(25.0, 45.0, 28.0), spread=0.01, life=900, s0=1.1, size0=8.0, grow=1.14,
               pos='square')


def emit(cfg, ps_pos, parts, count, maxn, dt, seed):
    """parts: list of dicts, newest first. Returns new list, count, seed."""
    n = int(dt * cfg['n_per_refresh'])
    for _ in range(n):
        if count >= maxn:
            break
        rs = []
        for _k in range(3):
            seed, r = rand(seed)
            rs.append((r % 1000) * cfg['spread'] * 0.002 - cfg['spread'])
        col = []
        for r, b in zip(rs, cfg['base']):
            v = math.trunc(r * 128 + b)
            col.append(min(255, max(0, v)))
        if cfg['pos'] == 'emitter':
            pos = list(ps_pos)
        else:
            seed, r = rand(seed); x = (r % 1000) - 500.0
            seed, r = rand(seed); z = (r % 1000) - 500.0
            pos = [x, -1000.0, z]
        vel = []
        for _k in range(3):
            seed, r = rand(seed)
            vel.append((r % 1000) * 0.01 - 5)
        seed, r = rand(seed)
        s = (r & 0xffff) * (1 / 65536) + cfg['s0']
        seed, r = rand(seed)
        size = (r % 1000) * 0.005 + cfg['size0']
        parts.insert(0, dict(pos=[float(f32(v)) for v in pos], vel=[float(f32(v)) for v in vel], acc=[0.0, 0.0, 0.0],
                             col=tuple(col), left=cfg['life'], s=float(f32(s)), inv=float(f32(1 / f32(s))),
                             size=float(f32(size))))
        count += 1
    return parts, count, seed


def update(cfg, parts, dt, dtf, grav, k, target):
    damp = cfg['grow'] ** dtf
    out = []
    for p in parts:
        p['left'] -= dt
        if p['left'] <= 0:
            continue
        a = [grav[i] + p['acc'][i] for i in range(3)]
        p['vel'] = [p['vel'][i] + a[i] * dtf for i in range(3)]
        p['vel'] = [p['vel'][i] + (target[i] - p['vel'][i]) * k * p['inv'] for i in range(3)]
        p['pos'] = [p['pos'][i] + p['vel'][i] * dtf for i in range(3)]
        h = dtf * dtf * 0.5
        p['pos'] = [p['pos'][i] + a[i] * h for i in range(3)]
        p['size'] = p['size'] * damp
        out.append(p)
    return out


def parse(raw):
    v = struct.unpack('<II3f3f3fBBBBii3f', raw)
    return dict(pos=list(v[2:5]), vel=list(v[5:8]), acc=list(v[8:11]), col=(v[13], v[12], v[11]), left=v[16],
                s=v[17], inv=v[18], size=v[19])


def main():
    recs = pickle.load(open(sys.argv[1], 'rb'))
    pend = {}
    worst = 0.0
    checked = 0
    for r in recs:
        if r['kind'] == 'emit':
            pend[r['ps']] = r
        elif r['kind'] == 'upd' and r['ps'] in pend:
            e = pend.pop(r['ps'])
            cfg = HALLU if r['ps'] in hallu_ps(recs) else PIIKIT2
            ps = e['ps_raw']
            count = struct.unpack_from('<I', ps, 0x9c)[0]
            maxn = struct.unpack_from('<I', ps, 0xa0)[0]
            light = struct.unpack_from('<I', ps, 0x88)[0]
            ps_pos = struct.unpack_from('<3f', ps, 0x2c)
            if light:      # the emitter copies the light's position first; the dump has the system's old copy
                ps_pos = struct.unpack_from('<3f', r['ps_raw'], 0x2c)
            parts = [parse(raw) for _, raw in e['parts']]
            dtf = struct.unpack('<f', e['dtf'])[0]
            g = struct.unpack('<7f', e['glob'])
            k, target, grav = g[0], g[1:4], g[4:7]
            parts, count, seed = emit(cfg, ps_pos, parts, count, maxn, e['dt'], e['seed'])
            parts = update(cfg, parts, e['dt'], dtf, grav, k, target)
            got = [parse(raw) for _, raw in r['parts']]
            assert seed == r['seed'], ('seed', hex(seed), hex(r['seed']))
            assert len(got) == len(parts), (len(got), len(parts))
            for a, b in zip(parts, got):
                assert a['col'] == b['col'] and a['left'] == b['left'], (a, b)
                for key in ('pos', 'vel'):
                    for i in range(3):
                        d = abs(a[key][i] - b[key][i]) / max(1.0, abs(b[key][i]))
                        worst = max(worst, d)
                worst = max(worst, abs(a['size'] - b['size']) / b['size'])
            checked += 1
    print('checked %d emission/update pairs, worst relative difference %.3g' % (checked, worst))


_hp = None


def hallu_ps(recs):
    """The systems whose emitter is hallu's: they have a light (+0x88)."""
    global _hp
    if _hp is None:
        _hp = {r['ps'] for r in recs if r['kind'] != 'cam' and struct.unpack_from('<I', r['ps_raw'], 0x88)[0]}
    return _hp


if __name__ == '__main__':
    main()
