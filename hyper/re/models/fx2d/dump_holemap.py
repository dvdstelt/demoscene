# dumpspec for run_fx2d.py: the holemap frame routine 0x403bc4
def fb(rd32):
    e = rd32(0x45db60)
    return rd32(e + 0x3c + 4 * rd32(e + 0x50))


def cam(rd32):
    return rd32(0x475c68)


DUMP = {
    # before the raytrace: camera, the part's globals, the counters
    0x403d05: [('cam', cam, 0xc8), ('yr', 0x454d7c, 8), ('aroll', 0x4708d8, 8), ('n', 0x45db9c, 4),
               ('dtn', 0x498948, 4), ('dt', 0x498944, 4)],
    # after the raytrace: shade grid, hole grid, sky grid
    0x403d0a: [('shade', 0x4708f0, 26 * 41 * 4), ('g0', 0x471998, 26 * 41 * 8), ('g1', 0x473ae8, 26 * 41 * 8)],
    # after the combine, before the writer: the frame buffer
    0x403d6b: [('fb', fb, 320 * 240 * 4)],
}
