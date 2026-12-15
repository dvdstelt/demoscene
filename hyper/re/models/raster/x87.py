"""x87 arithmetic as Hyperventilation runs it: control word 0x1c7f, so every fadd/fsub/fmul/fdiv result is
rounded to a 24-bit mantissa (precision control = single) toward zero (rounding control = chop), and every
fist/fistp truncates toward zero.  fld/fild load exactly.  Values are kept as Python floats (float64), which
hold any 24-bit-mantissa value exactly; products of two such values are exact in float64, and sums and
quotients are corrected where float64 rounding could cross a float32 boundary.

mode 'chop24' is the demo's; 'near24' (round to nearest single), 'near64' (plain float64) and 'chop53' (float64
mantissa, truncated: close to a 64-bit precision chop without float32 stores) are for comparison."""
import math
from fractions import Fraction

MODE = 'chop24'


def _chop(x):
    if x == 0.0 or not math.isfinite(x):
        return x
    m, e = math.frexp(x)
    return math.ldexp(math.trunc(m * 16777216.0) / 16777216.0, e)


def _down(x):
    """The next 24-bit value toward zero from x, which is itself on the 24-bit grid."""
    m, e = math.frexp(x)
    mi = int(abs(m) * 16777216.0) - 1
    if mi < 8388608:                       # crossed a power of two
        mi = 16777215
        e -= 1
    return math.copysign(math.ldexp(mi / 16777216.0, e), x)


def _round(exact_f64, exact_frac):
    """Chop the exact value whose float64 rounding is exact_f64; exact_frac() gives it as a Fraction."""
    c = _chop(exact_f64)
    if c != exact_f64:
        return c
    ex = exact_frac()
    if ex == Fraction(exact_f64):
        return c
    # exact_f64 sits on the 24-bit grid but the exact value does not: chop goes toward zero
    if (ex > Fraction(exact_f64)) == (exact_f64 > 0):
        return c
    return _down(c)


def _chop53(ex):
    f = float(ex)
    if Fraction(f) != ex and (Fraction(f) > ex) == (f > 0):
        f = math.nextafter(f, 0.0)
    return f


def add(a, b):
    if MODE == 'chop53':
        return _chop53(Fraction(a) + Fraction(b))
    if MODE == 'near64':
        return a + b
    if MODE == 'near24':
        import numpy as np
        return float(np.float32(a + b))
    return _round(a + b, lambda: Fraction(a) + Fraction(b))


def sub(a, b):
    return add(a, -b)


def mul(a, b):
    if MODE == 'chop53':
        return _chop53(Fraction(a) * Fraction(b))
    if MODE == 'near64':
        return a * b
    if MODE == 'near24':
        import numpy as np
        return float(np.float32(a * b))
    return _round(a * b, lambda: Fraction(a) * Fraction(b))


def div(a, b):
    if MODE == 'chop53':
        return _chop53(Fraction(a) / Fraction(b))
    if MODE == 'near64':
        return a / b
    if MODE == 'near24':
        import numpy as np
        return float(np.float32(a / b))
    return _round(a / b, lambda: Fraction(a) / Fraction(b))


def fist(x):
    """fist/fistp with rounding control = chop, as a signed 32-bit int (overflow gives 0x80000000)."""
    if not math.isfinite(x) or abs(x) >= 2147483648.0:
        return -2147483648
    return math.trunc(x)
