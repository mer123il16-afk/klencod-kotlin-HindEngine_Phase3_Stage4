// HIND ENGINE - play-mode physics (rigid bodies as axis-aligned boxes), keyframe animation and 3D audio gains.
// No GL here, so everything is unit-tested on a PC.
#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <sstream>

void Engine::setWorldPos(size_t i, const V3& wp) {
    ensureWorld();
    GameObject& o = objs[i];
    int pi = o.parent != 0 ? indexOf(o.parent) : -1;
    o.pos = pi >= 0 ? xformPoint(affineInverse(world[(size_t)pi]), wp) : wp;
    dirty = true;
}

// ------------------------------------------------------------ animation
void Engine::updateAnimators(float dt) {
    ensureWorld();
    bool moved = false;
    for (size_t i = 0; i < objs.size(); i++) {
        if (!live[i]) continue;
        Animator* a = objs[i].anim();
        if (!a || !a->playing || a->keys.empty()) continue;
        const float dur = a->duration();
        a->time += dt * a->speed * (float)a->dir;
        if (dur <= 0) {
            a->time = 0;
            a->playing = false;
        } else if (a->pingPong) {
            if (a->time >= dur) { a->time = dur; a->dir = -1; }
            else if (a->time <= 0) { a->time = 0; a->dir = 1; if (!a->loop) a->playing = false; }
        } else if (a->time >= dur) {
            if (a->loop) a->time = std::fmod(a->time, dur);
            else { a->time = dur; a->playing = false; }
        }
        a->sample(a->time, objs[i].pos, objs[i].rot, objs[i].scl);
        moved = true;
    }
    if (moved) dirty = true;
}

bool Engine::animAddKey(int id, float t) {
    GameObject* o = find(id);
    if (!o || !(t >= 0.0f) || t > 3600.0f) return false;
    Animator* a = o->anim();
    if (!a) return false;
    Animator::Key k;
    k.t = t; k.pos = o->pos; k.rot = o->rot; k.scl = o->scl;
    a->addKey(k);
    return true;
}

bool Engine::animClear(int id) {
    GameObject* o = find(id);
    if (!o || !o->anim()) return false;
    o->anim()->keys.clear();
    return true;
}

// ------------------------------------------------------------ physics
namespace {
struct Body {
    size_t idx;
    Rigidbody* rb;     // null for static colliders
    V3 c, e;           // world AABB centre / half extents
    V3 off;            // object position minus AABB centre (kept constant)
    float invMass;
    bool dyn() const { return rb != nullptr; }
};
float comp(const V3& v, int a) { return a == 0 ? v.x : (a == 1 ? v.y : v.z); }
void addc(V3& v, int a, float d) { if (a == 0) v.x += d; else if (a == 1) v.y += d; else v.z += d; }
}  // namespace

void Engine::stepPhysics(float dt) {
    ensureWorld();
    std::vector<Body> bodies;
    for (size_t i = 0; i < objs.size(); i++) {
        if (!live[i] || objs[i].id == pObjId) continue;
        Rigidbody* rb = objs[i].rigid();
        bool dynamic = rb && !rb->isKinematic;
        V3 c, e;
        if (!colliderBox(i, c, e)) {
            if (!dynamic) continue;                              // a body without a collider is a point
            c = mtrans(world[i]);
            e = V3(0.01f, 0.01f, 0.01f);
        }
        Body b;
        b.idx = i; b.rb = dynamic ? rb : nullptr; b.c = c; b.e = e;
        b.off = mtrans(world[i]) - c;
        b.invMass = dynamic ? 1.0f / std::max(0.01f, rb->mass) : 0.0f;
        bodies.push_back(b);
    }
    bool any = false;
    for (auto& b : bodies) if (b.dyn()) { any = true; break; }
    if (!any) return;

    for (auto& b : bodies) {
        if (!b.dyn()) continue;
        Rigidbody* rb = b.rb;
        if (rb->useGravity) rb->vel.y -= 9.81f * dt;
        float damp = 1.0f / (1.0f + rb->drag * dt);
        rb->vel = rb->vel * damp;
        b.c = b.c + rb->vel * dt;
    }
    for (int it = 0; it < 4; it++) {
        for (auto& a : bodies) {
            if (!a.dyn()) continue;
            Rigidbody* ra = a.rb;
            // infinite ground at y = 0 (same ground the player stands on)
            if (a.c.y - a.e.y < 0.0f) {
                a.c.y = a.e.y;
                if (ra->vel.y < 0) ra->vel.y = (-ra->vel.y > 1.0f) ? -ra->vel.y * ra->bounciness : 0.0f;
                float k = std::max(0.0f, 1.0f - ra->friction * 10.0f * dt);
                ra->vel.x *= k; ra->vel.z *= k;
            }
            for (auto& b : bodies) {
                if (&a == &b) continue;
                if (b.dyn() && b.idx < a.idx) continue;          // each dynamic pair is solved once
                float ov[3];
                int axis = -1;
                float best = 1e30f;
                bool hit = true;
                for (int k = 0; k < 3; k++) {
                    ov[k] = (comp(a.e, k) + comp(b.e, k)) - std::fabs(comp(a.c, k) - comp(b.c, k));
                    if (ov[k] <= 0) { hit = false; break; }
                    if (ov[k] < best) { best = ov[k]; axis = k; }
                }
                if (!hit) continue;
                float sgn = comp(a.c, axis) >= comp(b.c, axis) ? 1.0f : -1.0f;
                float ia = a.invMass, ib = b.invMass, sum = ia + ib;
                if (sum <= 0) continue;
                addc(a.c, axis, sgn * best * (ia / sum));
                if (b.dyn()) addc(b.c, axis, -sgn * best * (ib / sum));
                V3 vb = b.dyn() ? b.rb->vel : V3(0, 0, 0);
                float vn = (comp(ra->vel, axis) - comp(vb, axis)) * sgn;      // closing speed along the contact normal
                if (vn < 0) {
                    float rest = std::max(ra->bounciness, b.dyn() ? b.rb->bounciness : 0.0f);
                    if (-vn < 1.0f) rest = 0;
                    float j = -(1.0f + rest) * vn / sum;
                    addc(ra->vel, axis, sgn * j * ia);
                    if (b.dyn()) addc(b.rb->vel, axis, -sgn * j * ib);
                    if (axis == 1) {                                          // resting contact on top: friction
                        float fr = std::max(0.0f, 1.0f - (ra->friction) * 10.0f * dt);
                        ra->vel.x *= fr; ra->vel.z *= fr;
                    }
                }
            }
        }
    }
    for (auto& b : bodies) if (b.dyn()) setWorldPos(b.idx, b.c + b.off);
    ensureWorld();
}

// ------------------------------------------------------------ audio
std::vector<Engine::AudioVoice> Engine::audioVoices() const {
    std::vector<AudioVoice> out;
    if (!play) return out;
    ensureWorld();
    V3 eye, f, r, u;
    camBasis(eye, f, r, u);
    for (size_t i = 0; i < objs.size(); i++) {
        const AudioSource* a = objs[i].audio();
        if (!live[i] || !a || a->clip.empty() || a->volume <= 0.0f || !a->playOnStart) continue;
        float gain = a->volume, l, rr;
        if (a->spatial) {
            V3 d = mtrans(world[i]) - eye;
            float dist = vlen(d);
            float mn = a->minDistance, mx = std::max(a->maxDistance, mn + 0.01f);
            float att = dist <= mn ? 1.0f : (dist >= mx ? 0.0f : 1.0f - (dist - mn) / (mx - mn));
            gain *= att;
            float pan = dist > 1e-4f ? std::max(-1.0f, std::min(1.0f, dot(d * (1.0f / dist), r))) : 0.0f;
            float ang = (pan + 1.0f) * kPi * 0.25f;
            l = std::min(1.0f, gain * std::cos(ang) * 1.41421356f);
            rr = std::min(1.0f, gain * std::sin(ang) * 1.41421356f);
        } else {
            l = rr = gain;
        }
        out.push_back({objs[i].id, a->clip, l, rr, a->loop});
    }
    return out;
}

std::string Engine::audioState() const {
    std::ostringstream o;
    for (auto& v : audioVoices()) o << v.id << '\t' << v.clip << '\t' << v.left << '\t' << v.right << '\t' << (v.loop ? 1 : 0) << '\n';
    return o.str();
}
