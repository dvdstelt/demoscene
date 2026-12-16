# dumpspec for run_fx2d.py: mulju (frame routine 0x404f28) and mefis (frame routine 0x408d80)
def fb(rd32):
    e = rd32(0x45db60)
    return rd32(e + 0x3c + 4 * rd32(e + 0x50))


G = 26 * 41 * 8
DUMP = {
    # mulju: before the grids, after the grids, before the writer
    0x404f2d: [('n', 0x45db9c, 4)],
    0x404f32: [('g0', 0x476db4, G), ('g1', 0x478f04, G), ('shade', 0x475d0c, 26 * 41 * 4), ('n_after', 0x45db9c, 4)],
    0x404f89: [('fb', fb, 320 * 240 * 4)],
    # mefis: at the start (after the frame buffer call), after the grids, before the writer
    0x408d99: [('n', 0x45db9c, 4)],
    0x409191: [('g0', 0x487e9c, G), ('g1', 0x489fec, G), ('n_after', 0x45db9c, 4)],
    0x4092e9: [('fb', fb, 320 * 240 * 4), ('n_end', 0x45db9c, 4)],
}
