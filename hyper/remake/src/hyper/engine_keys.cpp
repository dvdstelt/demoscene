// The engine's maths and keyframe tracks (hyper/re/notes-engine.md 6, the model models/engine/tracks.py): matrix
// product 0x413040, 3x3 . vector 0x413170, quaternion product 0x413474, quaternion to matrix 0x4135e4, slerp 0x41371c,
// the tangents of the finaliser 0x41b0c8 (0x41b3c8 vectors, 0x41b8dc / 0x41bb58 scalars, 0x41bdd4 control
// quaternions) and the evaluators 0x41bfc0 (position), 0x41c430 (roll), 0x41c658 (FOV), 0x41c880 (rotation) and the
// morph's segment 0x41cc10. Frames are fractional: the parts pass their exact clock.
#include <cmath>

#include "hyper/engine.h"
#include "hyper/engine_impl.h"

namespace hyper::eng {

// ------------------------------------------------------------------------------------------------ matrices
Vec3 M3::operator*(const Vec3& v) const {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}

M3 M3::operator*(const M3& b) const {
    M3 o;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) o.m[i][j] = m[i][0] * b.m[0][j] + m[i][1] * b.m[1][j] + m[i][2] * b.m[2][j];
    return o;
}

M3 M3::transposed() const {
    M3 o;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) o.m[i][j] = m[j][i];
    return o;
}

Xform Xform::operator*(const Xform& b) const { return {r * b.r, r * b.t + t}; }

Xform Xform::inverse() const {
    M3 rt = r.transposed();
    return {rt, (rt * t) * -1.0f};
}

// ----------------------------------------------------------------------------------------------- quaternions
Quat qmul(const Quat& a, const Quat& b) {
    return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y + a.y * b.w + a.z * b.x - a.x * b.z, a.w * b.z + a.z * b.w + a.x * b.y - a.y * b.x};
}

M3 qmatrix(const Quat& q) {
    float w = q.w, x = q.x, y = q.y, z = q.z;
    M3 r;
    r.m[0][0] = 1 - 2 * y * y - 2 * z * z;
    r.m[0][1] = 2 * x * y - 2 * w * z;
    r.m[0][2] = 2 * x * z + 2 * w * y;
    r.m[1][0] = 2 * x * y + 2 * w * z;
    r.m[1][1] = 1 - 2 * x * x - 2 * z * z;
    r.m[1][2] = 2 * y * z - 2 * w * x;
    r.m[2][0] = 2 * x * z - 2 * w * y;
    r.m[2][1] = 2 * y * z + 2 * w * x;
    r.m[2][2] = 1 - 2 * x * x - 2 * y * y;
    return r;
}

Quat slerp(const Quat& a, const Quat& b, float t) {
    double d = double(a.w) * b.w + double(a.x) * b.x + double(a.y) * b.y + double(a.z) * b.z;
    double s0, s1;
    if (1.0 - std::fabs(d) < 1e-7) {
        s0 = 1.0 - t;
        s1 = t;
    } else {
        double th = std::acos(std::fmax(-1.0, std::fmin(1.0, d)));
        double s = std::sin(th);
        s0 = std::sin(th - th * t) / s;
        s1 = std::sin(th * t) / s;
    }
    return {float(s0 * a.w + s1 * b.w), float(s0 * a.x + s1 * b.x), float(s0 * a.y + s1 * b.y),
            float(s0 * a.z + s1 * b.z)};
}

static Quat quatOf(const float* v) { return {v[0], v[1], v[2], v[3]}; }
static void store(float* v, const Quat& q) {
    v[0] = q.w;
    v[1] = q.x;
    v[2] = q.y;
    v[3] = q.z;
}

// ------------------------------------------------------------------------------------------------- tangents
// 0x41b3c8 (vectors: n = 3, own count and loop flag) and 0x41b8dc / 0x41bb58 (scalars: n = 1; the last key is found
// with the position track's count and loop flag, and the general formula may read the value after the last key,
// which was 0 in the heap when the files were loaded).
void computeTangents(Track& tr, int dims, int posCount, bool posLoop, bool scalarRule) {
    std::vector<Key>& k = tr.keys;
    int n = int(k.size());
    if (n < 2) return;
    auto P = [&](int i, int d) -> double { return i < n ? double(k[size_t(i)].v[d]) : 0.0; };
    int last = scalarRule ? posCount - 1 : n - 1;
    bool lastLoop = scalarRule ? posLoop : tr.loop;
    // T(i, sign): sign +1 = incoming TS, -1 = outgoing TD; `depth` guards the end keys' mutual reference
    auto general = [&](int i, int prev, int next, double sign, double* out) {
        const Key& ki = k[size_t(i)];
        for (int d = 0; d < dims; d++) {
            double din = (P(i, d) - P(prev, d)) * (1 + ki.bias);
            double dout = (P(next, d) - P(i, d)) * (1 - ki.bias);
            out[d] = (din + (dout - din) * (0.5 + sign * 0.5 * ki.continuity)) * (1 - ki.tension);
        }
    };
    auto T = [&](auto&& self, int i, double sign, double* out, int depth) -> void {
        const Key& ki = k[size_t(i)];
        if (i == 0) {
            if (n == 2) {
                for (int d = 0; d < dims; d++) out[d] = (P(1, d) - P(0, d)) * (1 - ki.tension);
            } else if (tr.loop) {
                general(0, n - 2, 1, sign, out);
            } else {
                double t1[3] = {0, 0, 0};
                if (depth < 4) self(self, 1, 1.0, t1, depth + 1);
                for (int d = 0; d < dims; d++) out[d] = (1.5 * (P(1, d) - P(0, d)) - 0.5 * t1[d]) * (1 - ki.tension);
            }
            return;
        }
        if (i == last) {
            if (n == 2) {
                for (int d = 0; d < dims; d++) out[d] = (P(i, d) - P(i - 1, d)) * (1 - ki.tension);
            } else if (lastLoop) {
                general(i, i - 1, 1, sign, out);
            } else {
                double t0[3] = {0, 0, 0};
                if (depth < 4) self(self, i - 1, -1.0, t0, depth + 1);
                for (int d = 0; d < dims; d++)
                    out[d] = (1.5 * (P(i, d) - P(i - 1, d)) - 0.5 * t0[d]) * (1 - ki.tension);
            }
            return;
        }
        general(i, i - 1, i + 1, sign, out);
    };
    for (int i = 0; i < n; i++) {
        double ts[3] = {0, 0, 0}, td[3] = {0, 0, 0};
        T(T, i, 1.0, ts, 0);
        T(T, i, -1.0, td, 0);
        for (int d = 0; d < dims; d++) {
            k[size_t(i)].in[d] = float(ts[d]);
            k[size_t(i)].out[d] = float(td[d]);
        }
    }
}

// 0x41bdd4: the control quaternions of a rotation track (incoming +0x10, outgoing +0x20).
void computeControls(Track& tr) {
    std::vector<Key>& k = tr.keys;
    int n = int(k.size());
    if (n < 2) return;
    for (int i = 0; i < n; i++) {
        Key& ki = k[size_t(i)];
        Quat q = quatOf(ki.v);
        for (int which = 0; which < 2; which++) {
            float s = which == 0 ? 1.0f : -1.0f;
            Quat res;
            if ((i == 0 || i == n - 1) && !(n > 2 && tr.loop)) {
                float kk = (1 + ki.continuity * ki.bias) * (1 - ki.tension) / 3;
                Quat other = quatOf(k[size_t(i == 0 ? 1 : n - 2)].v);
                res = slerp(q, other, kk);
            } else {
                int prev = i > 0 ? i - 1 : n - 2;
                int next = i < n - 1 ? i + 1 : 1;
                Quat P = slerp(q, quatOf(k[size_t(prev)].v), -(1 + ki.bias) / 3);
                Quat N = slerp(q, quatOf(k[size_t(next)].v), -(1 + ki.bias) / 3);
                Quat M = slerp(P, N, 0.5f + 0.5f * s * ki.continuity);
                res = slerp(q, M, s * (ki.tension - 1));
            }
            store(which == 0 ? ki.in : ki.out, res);
        }
    }
}

// 0x41b0c8: a node's tracks after its chunks are read.
void finishTracks(Tracks& t) {
    if (t.pos.keys.size() > 1) computeTangents(t.pos, 3, 0, false, false);
    if (t.scale.keys.size() > 1) computeTangents(t.scale, 3, 0, false, false);
    int pc = int(t.pos.keys.size());
    if (t.roll.keys.size() > 1) computeTangents(t.roll, 1, pc, t.pos.loop, true);
    if (t.fov.keys.size() > 1) computeTangents(t.fov, 1, pc, t.pos.loop, true);
    std::vector<Key>& r = t.rot.keys;
    // keys are relative: q[i] = q[i] * q[i-1] (the relative key on the left)
    for (size_t i = 1; i < r.size(); i++) store(r[i].v, qmul(quatOf(r[i].v), quatOf(r[i - 1].v)));
    computeControls(t.rot);
}

// ------------------------------------------------------------------------------------------------- evaluation
// 3D Studio's ease (0x41bfc0); where the original divides 0 by 0 (an ease from without an ease to at u = 1) the
// remake takes u = 1.
static double ease(double u, double a, double b) {
    double s = a + b;
    if (s == 0) return u;
    if (s > 1) {
        a /= s;
        b /= s;
    }
    double k = 1 / (2 - a - b);
    if (u < a) return k / a * u * u;
    if (u < 1 - b) return k * (2 * u - a);
    if (b == 0) return 1.0;
    return 1 - k / b * (1 - u) * (1 - u);
}

bool Track::segment(double frame, int& k0, double& u) const {
    int n = int(keys.size());
    k0 = 0;
    u = 0;
    if (n == 0) return false;
    if (frame <= 0 || n == 1) return false;
    double last = keys.back().frame;
    if (frame > last) {
        if (!loop) {
            k0 = n - 1;
            return false;
        }
        // the loop wraps at last + 1: frames between last and last + 1 hold the last key
        double w = std::fmod(frame, last + 1);
        if (w > last) {
            k0 = n - 1;
            return false;
        }
        frame = w;
        if (frame <= 0) return false;
    }
    int c = 0;
    while (c < n - 2 && frame > keys[size_t(c + 1)].frame) c++;
    const Key& a = keys[size_t(c)];
    const Key& b = keys[size_t(c + 1)];
    k0 = c;
    u = ease((frame - a.frame) / (b.frame - a.frame), a.easeFrom, b.easeTo);
    return true;
}

static double hermite(double p0, double p1, double t0, double t1, double u) {
    double u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * p0 + (u3 - 2 * u2 + u) * t0 + (3 * u2 - 2 * u3) * p1 + (u3 - u2) * t1;
}

Vec3 Track::vec(double frame) const {
    int k;
    double u;
    if (keys.empty()) return {};
    if (!segment(frame, k, u)) return {keys[size_t(k)].v[0], keys[size_t(k)].v[1], keys[size_t(k)].v[2]};
    const Key& a = keys[size_t(k)];
    const Key& b = keys[size_t(k + 1)];
    float o[3];
    for (int d = 0; d < 3; d++) o[d] = float(hermite(a.v[d], b.v[d], a.out[d], b.in[d], u));
    return {o[0], o[1], o[2]};
}

float Track::scalar(double frame) const {
    int k;
    double u;
    if (keys.empty()) return 0;
    if (!segment(frame, k, u)) return keys[size_t(k)].v[0];
    const Key& a = keys[size_t(k)];
    const Key& b = keys[size_t(k + 1)];
    return float(hermite(a.v[0], b.v[0], a.out[0], b.in[0], u));
}

Quat Track::rot(double frame) const {
    int k;
    double u;
    if (keys.empty()) return {};
    if (!segment(frame, k, u)) return quatOf(keys[size_t(k)].v);
    const Key& a = keys[size_t(k)];
    const Key& b = keys[size_t(k + 1)];
    float t = float(u);
    Quat q0 = quatOf(a.v), c0 = quatOf(a.out), c1 = quatOf(b.in), q1 = quatOf(b.v);
    Quat A = slerp(q0, c0, t), B = slerp(c0, c1, t), C = slerp(c1, q1, t);
    return slerp(slerp(A, B, t), slerp(B, C, t), t);
}

}  // namespace hyper::eng
