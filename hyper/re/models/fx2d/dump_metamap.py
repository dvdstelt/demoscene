# dumpspec for run_fx2d.py: the metamap part (field function 0x406ac0, emitter 0x406d48, frame 0x4069bc)
def iso(rd32):
    return rd32(0x4806d8)


def iso_hdr(rd32):
    return rd32(0x4806d8) + 0x160


def field(rd32):
    return rd32(rd32(0x4806d8) + 0x180)


def emitter(rd32):
    return rd32(0x48087c)


def head(rd32):
    """The newest particle: the emitter's list head +0x98 (0x44 bytes: next, prev, pos, vel, acc, B G R, life0,
    life, mass, 1/mass, size)."""
    return rd32(rd32(0x48087c) + 0x98) or 0x48087c


DUMP = {
    0x4069bc: [('n', 0x45db9c, 4), ('dtn', 0x498948, 4), ('dt', 0x498944, 4), ('seed', 0x4557f4, 4)],
    0x406ac0: [('balls_in', 0x48078c, 120), ('iso_hdr', iso_hdr, 0x80), ('seed_in', 0x4557f4, 4)],
    0x406cd8: [('balls_out', 0x48078c, 120), ('coef', 0x4806ec, 40), ('A', 0x480714, 40), ('B', 0x48073c, 40),
               ('C', 0x480764, 40), ('field', field, 17 * 17 * 17 * 4), ('seed_out', 0x4557f4, 4)],
    0x406d48: [('em_in', emitter, 0x110), ('seed_em_in', 0x4557f4, 4), ('dtn_em', 0x498948, 4)],
    0x406dbb: [('em_out', emitter, 0x110), ('seed_em_out', 0x4557f4, 4), ('head', head, 0x44)],
    0x40706b: [('em_out', emitter, 0x110), ('seed_em_out', 0x4557f4, 4), ('head', head, 0x44)],
}
