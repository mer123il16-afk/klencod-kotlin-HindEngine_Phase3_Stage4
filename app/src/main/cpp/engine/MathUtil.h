#pragma once
#include <cmath>
#include <algorithm>

static const float kPi = 3.14159265358979f;
static const float kDeg = kPi / 180.0f;

struct V3 {
    float x = 0, y = 0, z = 0;
    V3() {}
    V3(float a, float b, float c) : x(a), y(b), z(c) {}
    V3 operator+(const V3& o) const { return V3(x + o.x, y + o.y, z + o.z); }
    V3 operator-(const V3& o) const { return V3(x - o.x, y - o.y, z - o.z); }
    V3 operator*(float s) const { return V3(x * s, y * s, z * s); }
};
inline float dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3& a, const V3& b) {
    return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline float vlen(const V3& a) { return std::sqrt(dot(a, a)); }
inline V3 vnorm(const V3& a) {
    float l = vlen(a);
    return l > 1e-8f ? a * (1.0f / l) : V3(0, 0, 0);
}

// Column-major 4x4 (OpenGL layout)
struct M4 {
    float m[16];
    M4() { for (int i = 0; i < 16; i++) m[i] = (i % 5 == 0) ? 1.0f : 0.0f; }
};

inline M4 mul(const M4& a, const M4& b) {
    M4 r;
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a.m[k * 4 + row] * b.m[c * 4 + k];
            r.m[c * 4 + row] = s;
        }
    return r;
}

inline M4 perspective(float fovyDeg, float aspect, float zn, float zf) {
    M4 r;
    for (int i = 0; i < 16; i++) r.m[i] = 0;
    float f = 1.0f / std::tan(fovyDeg * kDeg * 0.5f);
    r.m[0] = f / aspect;
    r.m[5] = f;
    r.m[10] = (zf + zn) / (zn - zf);
    r.m[11] = -1.0f;
    r.m[14] = (2.0f * zf * zn) / (zn - zf);
    return r;
}

inline M4 lookAt(const V3& eye, const V3& center, const V3& up) {
    V3 f = vnorm(center - eye);
    V3 s = vnorm(cross(f, up));
    V3 u = cross(s, f);
    M4 r;
    r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z;
    r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -dot(s, eye);
    r.m[13] = -dot(u, eye);
    r.m[14] = dot(f, eye);
    r.m[15] = 1.0f;
    return r;
}

// Row-major 3x3 rotation
struct R3 { float m[3][3]; };

inline R3 mul3(const R3& a, const R3& b) {
    R3 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            float s = 0;
            for (int k = 0; k < 3; k++) s += a.m[i][k] * b.m[k][j];
            r.m[i][j] = s;
        }
    return r;
}

// R = Ry * Rx * Rz  (degrees)
inline R3 rotMat(const V3& deg) {
    float cx = std::cos(deg.x * kDeg), sx = std::sin(deg.x * kDeg);
    float cy = std::cos(deg.y * kDeg), sy = std::sin(deg.y * kDeg);
    float cz = std::cos(deg.z * kDeg), sz = std::sin(deg.z * kDeg);
    R3 rx = {{{1, 0, 0}, {0, cx, -sx}, {0, sx, cx}}};
    R3 ry = {{{cy, 0, sy}, {0, 1, 0}, {-sy, 0, cy}}};
    R3 rz = {{{cz, -sz, 0}, {sz, cz, 0}, {0, 0, 1}}};
    return mul3(ry, mul3(rx, rz));
}
inline V3 rotApply(const R3& r, const V3& v) {
    return V3(r.m[0][0] * v.x + r.m[0][1] * v.y + r.m[0][2] * v.z,
              r.m[1][0] * v.x + r.m[1][1] * v.y + r.m[1][2] * v.z,
              r.m[2][0] * v.x + r.m[2][1] * v.y + r.m[2][2] * v.z);
}
inline V3 rotApplyT(const R3& r, const V3& v) {
    return V3(r.m[0][0] * v.x + r.m[1][0] * v.y + r.m[2][0] * v.z,
              r.m[0][1] * v.x + r.m[1][1] * v.y + r.m[2][1] * v.z,
              r.m[0][2] * v.x + r.m[1][2] * v.y + r.m[2][2] * v.z);
}

// Model matrix from basis columns + origin
inline M4 basisModel(const V3& o, const V3& ax, const V3& ay, const V3& az) {
    M4 r;
    r.m[0] = ax.x; r.m[1] = ax.y; r.m[2] = ax.z; r.m[3] = 0;
    r.m[4] = ay.x; r.m[5] = ay.y; r.m[6] = ay.z; r.m[7] = 0;
    r.m[8] = az.x; r.m[9] = az.y; r.m[10] = az.z; r.m[11] = 0;
    r.m[12] = o.x; r.m[13] = o.y; r.m[14] = o.z; r.m[15] = 1;
    return r;
}

inline M4 ortho(float l, float r, float b, float t, float n, float f) {
    M4 m;
    for (int i = 0; i < 16; i++) m.m[i] = 0;
    m.m[0] = 2.0f / (r - l);
    m.m[5] = 2.0f / (t - b);
    m.m[10] = -2.0f / (f - n);
    m.m[12] = -(r + l) / (r - l);
    m.m[13] = -(t + b) / (t - b);
    m.m[14] = -(f + n) / (f - n);
    m.m[15] = 1.0f;
    return m;
}
inline V3 xformPoint(const M4& a, const V3& p) {
    return V3(a.m[0] * p.x + a.m[4] * p.y + a.m[8] * p.z + a.m[12],
              a.m[1] * p.x + a.m[5] * p.y + a.m[9] * p.z + a.m[13],
              a.m[2] * p.x + a.m[6] * p.y + a.m[10] * p.z + a.m[14]);
}

// ======================================================================
// Phase 3 / stage 1 helpers: hierarchy transforms (TRS, inverse, normal matrix, decomposition)
// ======================================================================

// Local transform matrix: T * R * S with R = Ry * Rx * Rz (same convention as rotMat).
inline M4 trsMatrix(const V3& pos, const V3& rotDeg, const V3& scl) {
    R3 R = rotMat(rotDeg);
    V3 cx(R.m[0][0], R.m[1][0], R.m[2][0]), cy(R.m[0][1], R.m[1][1], R.m[2][1]),
        cz(R.m[0][2], R.m[1][2], R.m[2][2]);
    return basisModel(pos, cx * scl.x, cy * scl.y, cz * scl.z);
}
inline V3 xformDir(const M4& a, const V3& d) {
    return V3(a.m[0] * d.x + a.m[4] * d.y + a.m[8] * d.z, a.m[1] * d.x + a.m[5] * d.y + a.m[9] * d.z,
              a.m[2] * d.x + a.m[6] * d.y + a.m[10] * d.z);
}
inline V3 mtrans(const M4& a) { return V3(a.m[12], a.m[13], a.m[14]); }

// Inverse of the upper 3x3 (row-major out[3][3]); returns false if singular.
inline bool inv3(const M4& a, float o[3][3]) {
    float a00 = a.m[0], a10 = a.m[1], a20 = a.m[2];
    float a01 = a.m[4], a11 = a.m[5], a21 = a.m[6];
    float a02 = a.m[8], a12 = a.m[9], a22 = a.m[10];
    float det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) + a02 * (a10 * a21 - a11 * a20);
    if (std::fabs(det) < 1e-20f) return false;
    float id = 1.0f / det;
    o[0][0] = (a11 * a22 - a12 * a21) * id; o[0][1] = (a02 * a21 - a01 * a22) * id; o[0][2] = (a01 * a12 - a02 * a11) * id;
    o[1][0] = (a12 * a20 - a10 * a22) * id; o[1][1] = (a00 * a22 - a02 * a20) * id; o[1][2] = (a02 * a10 - a00 * a12) * id;
    o[2][0] = (a10 * a21 - a11 * a20) * id; o[2][1] = (a01 * a20 - a00 * a21) * id; o[2][2] = (a00 * a11 - a01 * a10) * id;
    return true;
}

// Inverse of an affine matrix (rotation/scale/translation). Singular input returns identity.
inline M4 affineInverse(const M4& a) {
    float i[3][3];
    M4 r;
    if (!inv3(a, i)) return r;
    for (int row = 0; row < 3; row++)
        for (int col = 0; col < 3; col++) r.m[col * 4 + row] = i[row][col];
    float tx = a.m[12], ty = a.m[13], tz = a.m[14];
    for (int row = 0; row < 3; row++) r.m[12 + row] = -(i[row][0] * tx + i[row][1] * ty + i[row][2] * tz);
    return r;
}

// Normal matrix = transpose(inverse(upper 3x3)), written column-major for glUniformMatrix3fv.
inline void normalMat3(const M4& a, float out[9]) {
    float i[3][3];
    if (!inv3(a, i)) {
        for (int k = 0; k < 9; k++) out[k] = (k % 4 == 0) ? 1.0f : 0.0f;
        return;
    }
    for (int col = 0; col < 3; col++)
        for (int row = 0; row < 3; row++) out[col * 3 + row] = i[col][row];
}

// Splits a matrix into position / euler degrees (rotMat convention) / scale.
inline void decomposeTRS(const M4& m, V3& pos, V3& rotDeg, V3& scl) {
    pos = V3(m.m[12], m.m[13], m.m[14]);
    V3 c0(m.m[0], m.m[1], m.m[2]), c1(m.m[4], m.m[5], m.m[6]), c2(m.m[8], m.m[9], m.m[10]);
    float sx = vlen(c0), sy = vlen(c1), sz = vlen(c2);
    if (dot(cross(c0, c1), c2) < 0) sx = -sx;   // mirrored
    auto nz = [](float s) { return std::fabs(s) < 1e-6f ? (s < 0 ? -1e-6f : 1e-6f) : s; };
    sx = nz(sx); sy = nz(sy); sz = nz(sz);
    scl = V3(sx, sy, sz);
    V3 r0 = c0 * (1.0f / sx), r1 = c1 * (1.0f / sy), r2 = c2 * (1.0f / sz);
    float R[3][3] = {{r0.x, r1.x, r2.x}, {r0.y, r1.y, r2.y}, {r0.z, r1.z, r2.z}};
    float sxn = std::max(-1.0f, std::min(1.0f, -R[1][2]));
    float ex = std::asin(sxn);
    float cx = std::cos(ex), ey, ez;
    if (cx > 1e-4f) {
        ez = std::atan2(R[1][0], R[1][1]);
        ey = std::atan2(R[0][2], R[2][2]);
    } else {
        ez = 0;
        ey = std::atan2(-R[2][0], R[0][0]);
    }
    rotDeg = V3(ex / kDeg, ey / kDeg, ez / kDeg);
}
