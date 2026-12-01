// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Braden Bowdish
// NVSE's vector and quaternion commands (its "Algohol" set: V3Length, V3Normalize, V3Crossproduct, QFromEuler,
// QFromAxisAngle, QNormalize, QMultQuatQuat, QMultQuatVector3, QInterpolate, QToEuler, and the ...Ex forms of each).
// What each one computes, its conventions and its single-precision arithmetic follow xNVSE's source (Algohol, MIT,
// see CREDITS.md); the code is written here. The older forms name their output variables as strings, looked up by
// exact name among the calling script's variables; the Ex forms take the variables themselves.
// The formulas and conventions below follow Algohol closely enough to count as derived from it, so its notice is kept:
//
//   Copyright (c) 2007 by entim.
//   MIT License
//
//   Permission is hereby granted, free of charge, to any person
//   obtaining a copy of this software and associated documentation
//   files (the "Software"), to deal in the Software without
//   restriction, including without limitation the rights to use,
//   copy, modify, merge, publish, distribute, sublicense, and/or sell
//   copies of the Software, and to permit persons to whom the
//   Software is furnished to do so, subject to the following
//   conditions:
//
//   The above copyright notice and this permission notice shall be
//   included in all copies or substantial portions of the Software.
//
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
//   EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
//   OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
//   NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
//   HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
//   WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
//   FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
//   OTHER DEALINGS IN THE SOFTWARE.
//
#include <math.h>
#include <string.h>
#include "rt32.h"
#include "fme.h"

const FMEInterface *fme_api(void);
static const FMEInterface *fx;
#define D2R 0.01745329252f
#define R2D 57.2957795131f
typedef struct {
    float w, x, y, z;
} Q;
typedef struct {
    float x, y, z;
} V;

static float fl(const FMEArg *a) {
    return a->type == FME_PARAM_FLOAT ? a->f : (float)(int32_t)a->u;
}
// output i of a command: a script variable (Ex forms) or a variable's name (older forms)
static void out(const FMECall *c, const FMEArg *a, float v) {
    if (a->type != FME_PARAM_STRING) {
        if (a->u) wrsd(a->u + 8, (double)v);
        return;
    }
    if (!c->script || !c->locals) return;
    for (uint32_t n = c->script + 0x4c; n; n = rds32(n + 4)) {
        uint32_t vi = rds32(n), name = vi ? rds32(vi + 0x18) : 0;
        if (!name) continue;
        int same = 1;
        for (uint32_t i = 0; same; i++) {
            uint8_t ch = rds8(name + i);
            if (ch != (uint8_t)a->s[i])
                same = 0;
            else if (!ch)
                break;
        }
        if (!same) continue;
        uint32_t id = rds32(vi);
        for (uint32_t m = rds32(c->locals + 0xc); m; m = rds32(m + 4)) {
            uint32_t var = rds32(m);
            if (var && rds32(var) == id) {
                wrsd(var + 8, (double)v);
                break;
            }
        }
        return;
    }
}
static void vnorm(V *v) {
    float l = sqrtf(v->x * v->x + v->y * v->y + v->z * v->z);
    l = l > 0 ? 1.0f / l : 0;
    v->x *= l;
    v->y *= l;
    v->z *= l;
}
static void qnorm(Q *q) {
    float l = sqrtf(q->w * q->w + q->x * q->x + q->y * q->y + q->z * q->z);
    l = l > 0 ? 1.0f / l : 0;
    q->w *= l;
    q->x *= l;
    q->y *= l;
    q->z *= l;
}
static float qdot(Q a, Q b) {
    return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
}
static Q qneg(Q q) {
    Q r = {-q.w, -q.x, -q.y, -q.z};
    return r;
}
static Q qmix(Q a, float sa, Q b, float sb) {
    Q r = {a.w * sa + b.w * sb, a.x * sa + b.x * sb, a.y * sa + b.y * sb, a.z * sa + b.z * sb};
    return r;
}

#define GET(n)                                                                                                         \
    FMEArg a[14];                                                                                                      \
    memset(a, 0, sizeof a);                                                                                            \
    *r = 0;                                                                                                            \
    if (!fx->extract_args(c, a, n)) return 1
static int c_v3len(const FMECall *c, double *r) {
    GET(3);
    float x = fl(&a[0]), y = fl(&a[1]), z = fl(&a[2]);
    *r = sqrtf(x * x + y * y + z * z);
    return 1;
}
static int c_v3norm(const FMECall *c, double *r) {
    GET(6);
    V v = {fl(&a[3]), fl(&a[4]), fl(&a[5])};
    vnorm(&v);
    out(c, &a[0], v.x);
    out(c, &a[1], v.y);
    out(c, &a[2], v.z);
    return 1;
}
// the cross product as NVSE computes it: b x a
static int c_v3cross(const FMECall *c, double *r) {
    GET(9);
    V p = {fl(&a[3]), fl(&a[4]), fl(&a[5])}, q = {fl(&a[6]), fl(&a[7]), fl(&a[8])};
    out(c, &a[0], q.y * p.z - q.z * p.y);
    out(c, &a[1], q.z * p.x - q.x * p.z);
    out(c, &a[2], q.x * p.y - q.y * p.x);
    return 1;
}
static void outq(const FMECall *c, const FMEArg *a, Q q) {
    out(c, &a[0], q.w);
    out(c, &a[1], q.x);
    out(c, &a[2], q.y);
    out(c, &a[3], q.z);
}
// QFromEuler w x y z elevation bank heading [actor]: degrees; with the actor flag the bank is left out
static int c_qfromeuler(const FMECall *c, double *r) {
    GET(8);
    float el = fl(&a[4]), bk = fl(&a[5]), hd = fl(&a[6]);
    int actor = a[7].type != FME_PARAM_ABSENT && a[7].u;
    float c1 = cosf(el * D2R / 2), c3 = cosf(hd * D2R / 2), s1 = sinf(el * D2R / 2), s3 = sinf(hd * D2R / 2);
    Q q;
    if (!actor) {
        float c2 = cosf(bk * D2R / 2), s2 = sinf(bk * D2R / 2), cc = c1 * c2, ss = s1 * s2;
        q.w = cc * c3 + ss * s3;
        q.x = s1 * c2 * c3 - c1 * s2 * s3;
        q.y = c1 * s2 * c3 + s1 * c2 * s3;
        q.z = cc * s3 - ss * c3;
    } else {
        q.w = c1 * c3;
        q.x = s1 * c3;
        q.y = -s1 * s3;
        q.z = c1 * s3;
    }
    outq(c, a, q);
    return 1;
}
// QFromAxisAngle w x y z axisX axisY axisZ angle: the axis is normalized, the angle is in degrees
static int c_qfromaa(const FMECall *c, double *r) {
    GET(8);
    V ax = {fl(&a[4]), fl(&a[5]), fl(&a[6])};
    float ang = fl(&a[7]);
    vnorm(&ax);
    ang /= 2 * R2D;
    float s = sinf(ang);
    Q q = {cosf(ang), ax.x * s, ax.y * s, ax.z * s};
    outq(c, a, q);
    return 1;
}
static int c_qnormalize(const FMECall *c, double *r) {
    GET(8);
    Q q = {fl(&a[4]), fl(&a[5]), fl(&a[6]), fl(&a[7])};
    qnorm(&q);
    outq(c, a, q);
    return 1;
}
static int c_qmultq(const FMECall *c, double *r) {
    GET(12);
    Q p = {fl(&a[4]), fl(&a[5]), fl(&a[6]), fl(&a[7])}, q = {fl(&a[8]), fl(&a[9]), fl(&a[10]), fl(&a[11])}, o;
    o.w = p.w * q.w - p.x * q.x - p.y * q.y - p.z * q.z;
    o.x = p.w * q.x + p.x * q.w - p.y * q.z + p.z * q.y;
    o.y = p.w * q.y + p.x * q.z + p.y * q.w - p.z * q.x;
    o.z = p.w * q.z - p.x * q.y + p.y * q.x + p.z * q.w;
    outq(c, a, o);
    return 1;
}
// QMultQuatVector3 x y z qw qx qy qz vx vy vz: the vector turned by the quaternion
static int c_qmultv(const FMECall *c, double *r) {
    GET(10);
    Q q = {fl(&a[3]), fl(&a[4]), fl(&a[5]), fl(&a[6])};
    V v = {fl(&a[7]), fl(&a[8]), fl(&a[9])};
    float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z, xx = -q.x * q.x, xy = q.x * q.y, xz = q.x * q.z,
          yy = -q.y * q.y, yz = q.y * q.z, zz = -q.z * q.z;
    out(c, &a[0], 2 * ((yy + zz) * v.x + (xy + wz) * v.y + (xz - wy) * v.z) + v.x);
    out(c, &a[1], 2 * ((xy - wz) * v.x + (xx + zz) * v.y + (yz + wx) * v.z) + v.y);
    out(c, &a[2], 2 * ((xz + wy) * v.x + (yz - wx) * v.y + (xx + yy) * v.z) + v.z);
    return 1;
}
// QInterpolate w x y z q1(4) q2(4) t [slerp]: normalized linear interpolation, or spherical with the flag
static int c_qinterp(const FMECall *c, double *r) {
    GET(14);
    Q p = {fl(&a[4]), fl(&a[5]), fl(&a[6]), fl(&a[7])}, q = {fl(&a[8]), fl(&a[9]), fl(&a[10]), fl(&a[11])}, o;
    float t = fl(&a[12]);
    int slerp = a[13].type != FME_PARAM_ABSENT && a[13].u;
    if (!slerp) {
        if (qdot(p, q) < 0) p = qneg(p);
        o = qmix(p, 1.0f - t, q, t);
        qnorm(&o);
    } else {
        qnorm(&p);
        qnorm(&q);
        float ch = qdot(p, q);
        if (fabsf(ch) >= 1.0f)
            o = p;
        else {
            if (ch < 0) p = qneg(p);
            float half = acosf(ch), sh = sqrtf(1.0f - ch * ch);
            if (fabsf(sh) < 0.001f)
                o = qmix(p, 0.5f, q, 0.5f);
            else
                o = qmix(p, sinf((1.0f - t) * half) / sh, q, sinf(t * half) / sh);
        }
    }
    outq(c, a, o);
    return 1;
}
// QToEuler elevation bank heading qw qx qy qz [actor]: degrees. The two forms differ only at gimbal lock.
static int qtoeuler(const FMECall *c, double *r, int ex) {
    GET(8);
    Q q = {fl(&a[3]), fl(&a[4]), fl(&a[5]), fl(&a[6])};
    int actor = a[7].type != FME_PARAM_ABSENT && a[7].u;
    float sw = q.w * q.w, sx = q.x * q.x, sy = q.y * q.y, sz = q.z * q.z, unit = sw + sx + sy + sz, el, bk, hd;
    if (actor) {
        el = -asinf(2.0f * q.y * q.z - 2.0f * q.w * q.x) * R2D;
        bk = 0;
        hd = -atan2f(2.0f * q.x * q.y - 2.0f * q.w * q.z, sw + sx - sy - sz) * R2D;
    } else {
        float test = q.x * q.z - q.w * q.y, eps = (ex ? 0.4999999f : 0.49992f) * unit;
        if (test > eps || test < -eps) {
            bk = test > eps ? -90.0f : 90.0f;
            if (ex) {
                el = 0;
                hd = 2.0f * atan2f(q.z, q.w) * R2D;
            } else {
                hd = 0;
                el = test > eps ? -atan2f(2.0f * q.x * q.y - 2.0f * q.w * q.z, sw - sx + sy - sz) * R2D
                                : -atan2f(2.0f * q.w * q.z - 2.0f * q.x * q.y, sw - sx + sy - sz) * R2D;
            }
        } else {
            el = -atan2f(-2.0f * q.x * q.w - 2.0f * q.y * q.z, sw - sx - sy + sz) * R2D;
            bk = -asinf((2.0f * test) / unit) * R2D;
            hd = -atan2f(-2.0f * q.x * q.y - 2.0f * q.w * q.z, sw + sx - sy - sz) * R2D;
        }
    }
    out(c, &a[0], el);
    out(c, &a[1], bk);
    out(c, &a[2], hd);
    return 1;
}
static int c_qtoeuler(const FMECall *c, double *r) {
    return qtoeuler(c, r, 0);
}
static int c_qtoeulerex(const FMECall *c, double *r) {
    return qtoeuler(c, r, 1);
}

FMEExecute nvse_math_lookup(const char *name) {
    fx = fme_api();
    static const struct {
        const char *n;
        FMEExecute f;
    } t[] = {
        {"V3Length", c_v3len},          {"V3Normalize", c_v3norm},       {"V3NormalizeEx", c_v3norm},
        {"V3Crossproduct", c_v3cross},  {"V3CrossproductEx", c_v3cross}, {"QFromEuler", c_qfromeuler},
        {"QFromEulerEx", c_qfromeuler}, {"QFromAxisAngle", c_qfromaa},   {"QFromAxisAngleEx", c_qfromaa},
        {"QNormalize", c_qnormalize},   {"QNormalizeEx", c_qnormalize},  {"QMultQuatQuat", c_qmultq},
        {"QMultQuatQuatEx", c_qmultq},  {"QMultQuatVector3", c_qmultv},  {"QMultQuatVector3Ex", c_qmultv},
        {"QInterpolate", c_qinterp},    {"QInterpolateEx", c_qinterp},   {"QToEuler", c_qtoeuler},
        {"QToEulerEx", c_qtoeulerex},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (!strcmp(t[i].n, name)) return t[i].f;
    return NULL;
}
