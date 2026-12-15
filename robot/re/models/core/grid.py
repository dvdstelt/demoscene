"""The refresh grid of the capture (notes-core.md section 4): refresh k + 1 starts one refresh of record k's mode
after refresh k (the refresh in which main changes the CRTC timing takes the new mode's whole length, as the
emulator computes it). Checks every record time of full.ticks against that recursion from record 211, and lists
the mode switches."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from capture import ticks

DOT = 25.175e6
LEN = {'320x200c4': 808 * 524 / DOT, '320x240x': 800 * 527 / DOT, 'text': 900 * 449 / 28.322e6}
T = ticks()
# mode 13h (320x200 chain-4 with 449 lines) shows as 320x200c4 too: tell it by the record lengths before 211
t = T[211]['t']
err = 0.0
for k in range(211, len(T) - 1):
    t += LEN[T[k]['mode']]
    err = max(err, abs(t - T[k + 1]['t']))
print('records 212..%d: start times from the recursion, largest difference %.3g s' % (len(T) - 1, err))
print('mode A %.6f ms (%.4f Hz), mode B %.6f ms (%.4f Hz), mode 13h %.6f ms (%.4f Hz)' % (
    LEN['320x200c4'] * 1e3, 1 / LEN['320x200c4'], LEN['320x240x'] * 1e3, 1 / LEN['320x240x'],
    800 * 449 / DOT * 1e3, DOT / 800 / 449))
for k in range(1, len(T)):
    if T[k]['mode'] != T[k - 1]['mode'] or k in (13, 211):
        print('record %5d: %s -> %s, record length %.6f ms' % (k, T[k - 1]['mode'], T[k]['mode'],
                                                             ((T[k + 1]['t'] if k + 1 < len(T) else 0) - T[k]['t']) * 1e3))
