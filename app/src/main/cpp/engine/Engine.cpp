// HIND ENGINE - scene graph (GameObjects with parent/child hierarchy), picking, transform tools, play mode.
// No GL calls in this file (GL lives in Render.cpp) so it can be unit-tested on a PC.
#include "Engine.h"
#include <sstream>
#include <cstdlib>
#include <unordered_set>
#include <algorithm>
#include <cstring>
#include "ScriptHost.h"

Engine::Engine() {
    std::memset(&U, 0, sizeof(U));
}

Engine::~Engine() {}

// ------------------------------------------------------------ helpers
static std::string clean(const std::string& s) {
    std::string r;
    for (char c : s) if (c != '\t' && c != '\n' && c != '\r') r += c;
    if (r.size() > 60) {
        r.resize(60);
        // do not cut a UTF-8 sequence in half
        size_t i = r.size();
        while (i > 0 && (((unsigned char)r[i - 1]) & 0xC0) == 0x80) i--;
        if (i > 0 && ((unsigned char)r[i - 1]) >= 0xC0) r.resize(i - 1);
    }
    return r;
}
std::string engineCleanName(const std::string& s) { return clean(s); }

void Engine::resolveWorld(size_t i, std::vector<char>& st) const {
    if (st[i] == 2) return;
    st[i] = 1;
    const GameObject& o = objs[i];
    M4 local = trsMatrix(o.pos, o.rot, o.scl);
    int pi = -1;
    if (o.parent != 0) {
        auto it = idx.find(o.parent);
        if (it != idx.end() && it->second != i) pi = (int)it->second;
    }
    if (pi >= 0 && st[pi] == 1) pi = -1;          // cycle in a broken file: treat as root
    if (pi >= 0) {
        resolveWorld((size_t)pi, st);
        world[i] = mul(world[pi], local);
        live[i] = (o.active && live[pi]) ? 1 : 0;
    } else {
        world[i] = local;
        live[i] = o.active ? 1 : 0;
    }
    st[i] = 2;
}

void Engine::ensureWorld() const {
    if (!dirty) return;
    size_t n = objs.size();
    idx.clear();
    for (size_t i = 0; i < n; i++) idx[objs[i].id] = i;
    world.assign(n, M4());
    live.assign(n, 0);
    std::vector<char> st(n, 0);
    for (size_t i = 0; i < n; i++) resolveWorld(i, st);
    dirty = false;
}

int Engine::indexOf(int id) const {
    ensureWorld();
    auto it = idx.find(id);
    return it == idx.end() ? -1 : (int)it->second;
}
GameObject* Engine::find(int id) {
    int i = indexOf(id);
    return i < 0 ? nullptr : &objs[(size_t)i];
}
const GameObject* Engine::find(int id) const {
    int i = indexOf(id);
    return i < 0 ? nullptr : &objs[(size_t)i];
}

V3 Engine::halfOf(int meshKind) {
    if (meshKind == MK_PLANE) return V3(0.5f, 0.005f, 0.5f);
    return V3(0.5f, 0.5f, 0.5f);
}

bool Engine::localBounds(const GameObject& o, V3& c, V3& h) const {
    c = V3(0, 0, 0);
    if (const MeshRenderer* m = o.mesh()) { h = halfOf(m->mesh); return true; }
    if (const ModelRenderer* md = o.model()) {
        h = V3(0.5f, 0.5f, 0.5f);
        auto it = models.find(md->asset);
        if (it != models.end()) {
            c = (it->second->bmin + it->second->bmax) * 0.5f;
            V3 e = (it->second->bmax - it->second->bmin) * 0.5f;
            h = V3(std::max(0.01f, e.x), std::max(0.01f, e.y), std::max(0.01f, e.z));
        }
        return true;
    }
    if (o.light()) { h = V3(0.25f, 0.25f, 0.25f); return false; }
    h = V3(0.2f, 0.2f, 0.2f);
    return false;
}

static void aabbOfBox(const M4& w, const V3& c, const V3& h, V3& wc, V3& we) {
    wc = xformPoint(w, c);
    float A[3][3] = {{w.m[0], w.m[4], w.m[8]}, {w.m[1], w.m[5], w.m[9]}, {w.m[2], w.m[6], w.m[10]}};
    we = V3(std::fabs(A[0][0]) * h.x + std::fabs(A[0][1]) * h.y + std::fabs(A[0][2]) * h.z,
            std::fabs(A[1][0]) * h.x + std::fabs(A[1][1]) * h.y + std::fabs(A[1][2]) * h.z,
            std::fabs(A[2][0]) * h.x + std::fabs(A[2][1]) * h.y + std::fabs(A[2][2]) * h.z);
}

bool Engine::colliderBox(size_t i, V3& wc, V3& we) const {
    ensureWorld();
    const GameObject& o = objs[i];
    const BoxCollider* b = o.box();
    if (!b || !b->enabled) return false;
    V3 c = b->center, h = b->size * 0.5f;
    if (b->autoFit) {
        V3 lc, lh;
        if (localBounds(o, lc, lh) && (o.mesh() || o.model())) { c = lc; h = lh; }
    }
    aabbOfBox(world[i], c, h, wc, we);
    return true;
}

bool Engine::worldBounds(size_t i, V3& mn, V3& mx) const {
    ensureWorld();
    V3 c, h, wc, we;
    bool r = localBounds(objs[i], c, h);
    aabbOfBox(world[i], c, h, wc, we);
    mn = wc - we; mx = wc + we;
    return r;
}

// ------------------------------------------------------------ scene
int Engine::addObject(int type, const std::string& name) {
    if (type < 0 || type >= T_COUNT || type == T_MODEL) type = T_CUBE;
    GameObject o;
    o.id = nextId++;
    o.name = clean(name);
    if (o.name.empty()) o.name = "Object";
    o.pos = V3(target.x, 0.5f, target.z);
    if (type <= T_CONE) {
        MeshRenderer* m = o.add(new MeshRenderer());
        m->mesh = type;
        if (type == T_PLANE) { o.pos.y = 0.0f; o.scl = V3(4, 1, 4); m->castShadow = false; }
        else o.add(new BoxCollider());
    } else if (type >= T_LPOINT && type <= T_LSUN) {
        Light* l = o.add(new Light());
        l->kind = type - T_LPOINT;
        if (type == T_LPOINT) { o.pos.y = 3; l->color = V3(1.0f, 0.9f, 0.75f); l->intensity = 3; l->range = 12; }
        if (type == T_LSPOT) { o.pos.y = 4; l->color = V3(1.0f, 0.95f, 0.85f); l->intensity = 6; l->range = 15; l->angle = 35; }
        if (type == T_LSUN) { o.pos.y = 6; o.rot = V3(40, 30, 0); l->color = V3(1.0f, 0.94f, 0.85f); l->intensity = 1; }
    } else {   // T_EMPTY
        o.pos.y = 0.0f;
    }
    objs.push_back(std::move(o));
    dirty = true;
    sel = objs.back().id;
    return sel;
}

void Engine::setAssetRoot(const std::string& root) {
    if (root == assetRoot) return;
    for (auto& kv : models) trash.push_back(kv.second);
    models.clear();
    assetRoot = root;
}

void Engine::registerModel(const std::string& asset, std::shared_ptr<ModelData> md) {
    if (md) models[asset] = md;
}

std::vector<std::string> Engine::missingModels() const {
    std::vector<std::string> r;
    for (auto& o : objs) {
        const ModelRenderer* m = o.model();
        if (m && !m->asset.empty() && !models.count(m->asset) && std::find(r.begin(), r.end(), m->asset) == r.end())
            r.push_back(m->asset);
    }
    return r;
}

int Engine::addModelObject(const std::string& asset, const std::string& name) {
    auto it = models.find(asset);
    if (it == models.end()) return -1;
    const ModelData& m = *it->second;
    GameObject o;
    o.id = nextId++;
    o.name = clean(name);
    if (o.name.empty()) o.name = "Model";
    ModelRenderer* r = o.add(new ModelRenderer());
    r->asset = clean(asset);
    V3 ext = m.bmax - m.bmin;
    float mx = std::max(ext.x, std::max(ext.y, ext.z));
    float s = (mx > 20.f || mx < 0.2f) ? 2.0f / std::max(mx, 1e-4f) : 1.0f;   // unit auto-fit
    o.scl = V3(s, s, s);
    o.pos = V3(target.x, -m.bmin.y * s, target.z);
    o.add(new BoxCollider());
    objs.push_back(std::move(o));
    dirty = true;
    sel = objs.back().id;
    return sel;
}

std::vector<int> Engine::subtree(int id) const {
    std::vector<int> out;
    if (indexOf(id) < 0) return out;
    std::unordered_map<int, std::vector<int>> ch;
    for (auto& o : objs) if (o.parent != 0) ch[o.parent].push_back(o.id);
    std::unordered_set<int> seen;
    std::vector<int> st{id};
    while (!st.empty()) {
        int c = st.back();
        st.pop_back();
        if (!seen.insert(c).second) continue;
        out.push_back(c);
        auto it = ch.find(c);
        if (it != ch.end()) for (size_t k = it->second.size(); k > 0; k--) st.push_back(it->second[k - 1]);
    }
    return out;
}

bool Engine::isDescendant(int id, int ancestor) const {
    int cur = id;
    for (size_t guard = 0; guard <= objs.size(); guard++) {
        int i = indexOf(cur);
        if (i < 0) return false;
        cur = objs[(size_t)i].parent;
        if (cur == 0) return false;
        if (cur == ancestor) return true;
    }
    return false;
}

int Engine::parentOf(int id) const {
    int i = indexOf(id);
    return i < 0 ? -1 : objs[(size_t)i].parent;
}

bool Engine::setParent(int id, int np) {
    int i = indexOf(id);
    if (i < 0 || id == np) return false;
    int pi = -1;
    if (np != 0) {
        pi = indexOf(np);
        if (pi < 0 || isDescendant(np, id)) return false;
    }
    M4 W = world[(size_t)i];
    M4 nl = pi >= 0 ? mul(affineInverse(world[(size_t)pi]), W) : W;
    GameObject& o = objs[(size_t)i];
    decomposeTRS(nl, o.pos, o.rot, o.scl);
    o.parent = np;
    dirty = true;
    return true;
}

bool Engine::setActive(int id, bool on) {
    GameObject* o = find(id);
    if (!o) return false;
    o->active = on;
    dirty = true;
    return true;
}
bool Engine::isActive(int id) const {
    const GameObject* o = find(id);
    return o && o->active;
}
void Engine::setTag(int id, const std::string& tag) {
    GameObject* o = find(id);
    if (o) { o->tag = clean(tag); if (o->tag.empty()) o->tag = "Untagged"; }
}

void Engine::removeSelected() {
    std::vector<int> ids = subtree(sel);
    if (ids.empty()) { sel = -1; return; }
    std::unordered_set<int> kill(ids.begin(), ids.end());
    objs.erase(std::remove_if(objs.begin(), objs.end(), [&](const GameObject& o) { return kill.count(o.id) > 0; }), objs.end());
    sel = -1;
    dirty = true;
}

int Engine::cloneSubtree(int root, int newParent, std::map<int, int>& idMap) {
    std::vector<int> ids = subtree(root);
    if (ids.empty()) return -1;
    for (int id : ids) idMap[id] = nextId++;
    std::vector<GameObject> made;
    for (int id : ids) {
        GameObject c = find(id)->clone();
        c.id = idMap[id];
        c.parent = (id == root) ? newParent : idMap[c.parent];
        made.push_back(std::move(c));
    }
    for (auto& c : made) objs.push_back(std::move(c));
    dirty = true;
    return idMap[root];
}

int Engine::duplicateSelected() {
    const GameObject* s = find(sel);
    if (!s) return -1;
    std::map<int, int> m;
    int nid = cloneSubtree(sel, s->parent, m);
    if (nid < 0) return -1;
    GameObject* n = find(nid);
    n->name = clean(n->name + " +");
    n->pos = n->pos + V3(0.6f, 0, 0.6f);
    dirty = true;
    sel = nid;
    return nid;
}

void Engine::select(int id) { sel = find(id) ? id : -1; }

std::string Engine::getName(int id) const {
    const GameObject* o = find(id);
    return o ? o->name : std::string();
}
void Engine::setName(int id, const std::string& n) {
    GameObject* o = find(id);
    if (o) o->name = clean(n);
}

int Engine::typeCode(int id) const {
    const GameObject* o = find(id);
    if (!o) return -1;
    if (const Light* l = o->light()) return T_LPOINT + l->kind;
    if (o->model()) return T_MODEL;
    if (const MeshRenderer* m = o->mesh()) return m->mesh;
    return T_EMPTY;
}

bool Engine::removeObject(int id) {
    std::vector<int> ids = subtree(id);
    if (ids.empty()) return false;
    std::unordered_set<int> kill(ids.begin(), ids.end());
    objs.erase(std::remove_if(objs.begin(), objs.end(), [&](const GameObject& o) { return kill.count(o.id) > 0; }), objs.end());
    if (kill.count(sel)) sel = -1;
    dirty = true;
    return true;
}

void Engine::flushDestroy() {
    for (int id : pendingDestroy) removeObject(id);
    pendingDestroy.clear();
}

int Engine::findByName(const std::string& name) const {
    ensureWorld();
    for (size_t i = 0; i < objs.size(); i++) if (live[i] && objs[i].name == name) return objs[i].id;
    return -1;
}

int Engine::findByTag(const std::string& tag) const {
    ensureWorld();
    for (size_t i = 0; i < objs.size(); i++) if (live[i] && objs[i].tag == tag) return objs[i].id;
    return -1;
}

void Engine::logScript(bool error, const std::string& msg) {
    if (scriptLog.size() > 20000) return;                 // a runaway script can't flood memory
    scriptLog += std::string(error ? "E:" : "I:") + msg + "\n";
}

std::string Engine::takeScriptLog() {
    std::string s;
    s.swap(scriptLog);
    return s;
}

void Engine::clear() {
    objs.clear();
    sel = -1;
    nextId = 1;
    dragging = false;
    dirty = true;
}

// ------------------------------------------------------------ camera / rays
void Engine::camBasis(V3& eye, V3& f, V3& r, V3& u) const {
    if (play) {
        eye = ppos + V3(0, pEye, 0);
        float cp = std::cos(ppitch * kDeg);
        f = V3(std::sin(pyaw * kDeg) * cp, std::sin(ppitch * kDeg), -std::cos(pyaw * kDeg) * cp);
    } else {
        float yr = yaw * kDeg, pr = pitch * kDeg;
        eye = target + V3(std::cos(pr) * std::sin(yr), std::sin(pr), std::cos(pr) * std::cos(yr)) * dist;
        f = vnorm(target - eye);
    }
    r = vnorm(cross(f, V3(0, 1, 0)));
    u = cross(r, f);
}

bool Engine::rayFromScreen(float x, float y, V3& o, V3& d) const {
    if (vw < 1 || vh < 1) return false;
    V3 eye, f, r, u;
    camBasis(eye, f, r, u);
    float th = std::tan(fov * kDeg * 0.5f);
    float asp = (float)vw / (float)vh;
    float nx = 2.0f * x / vw - 1.0f;
    float ny = 1.0f - 2.0f * y / vh;
    o = eye;
    d = vnorm(f + r * (nx * th * asp) + u * (ny * th));
    return true;
}

// Ray vs the object's local bounding box (ray is moved into local space with the inverse world matrix).
bool Engine::rayObj(size_t i, const V3& ro, const V3& rd, float& tOut) const {
    ensureWorld();
    const GameObject& ob = objs[i];
    M4 inv = affineInverse(world[i]);
    V3 p = xformPoint(inv, ro);
    V3 d = xformDir(inv, rd);     // not re-normalised: t stays valid in world units
    V3 bc, h;
    localBounds(ob, bc, h);
    p = p - bc;
    float po[3] = {p.x, p.y, p.z}, dd[3] = {d.x, d.y, d.z}, hh[3] = {h.x, h.y, h.z};
    float tmin = -1e30f, tmax = 1e30f;
    for (int k = 0; k < 3; k++) {
        if (std::fabs(dd[k]) < 1e-9f) {
            if (po[k] < -hh[k] || po[k] > hh[k]) return false;
        } else {
            float t1 = (-hh[k] - po[k]) / dd[k], t2 = (hh[k] - po[k]) / dd[k];
            if (t1 > t2) std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return false;
        }
    }
    float t = tmin > 0 ? tmin : tmax;
    if (t < 0) return false;
    tOut = t;
    return true;
}

static bool rayPlane(const V3& o, const V3& d, const V3& n, const V3& p, V3& out) {
    float den = dot(n, d);
    if (std::fabs(den) < 1e-5f) return false;
    float t = dot(n, p - o) / den;
    if (t < 0) return false;
    out = o + d * t;
    return true;
}

int Engine::pick(float x, float y) {
    V3 o, d;
    if (play || !rayFromScreen(x, y, o, d)) return -1;
    ensureWorld();
    int best = -1;
    float bt = 1e30f;
    for (size_t i = 0; i < objs.size(); i++) {
        if (!live[i]) continue;
        float t;
        if (rayObj(i, o, d, t) && t < bt) {
            bt = t;
            best = objs[i].id;
        }
    }
    sel = best;
    return best;
}

void Engine::focusSelected() {
    int si = indexOf(sel);
    if (si < 0 || play) return;
    V3 mn(1e30f, 1e30f, 1e30f), mx(-1e30f, -1e30f, -1e30f);
    for (int id : subtree(sel)) {
        int i = indexOf(id);
        if (i < 0) continue;
        V3 a, b;
        worldBounds((size_t)i, a, b);
        mn = V3(std::min(mn.x, a.x), std::min(mn.y, a.y), std::min(mn.z, a.z));
        mx = V3(std::max(mx.x, b.x), std::max(mx.y, b.y), std::max(mx.z, b.z));
    }
    target = (mn + mx) * 0.5f;
    float radius = vlen(mx - mn) * 0.5f;
    dist = std::min(200.f, std::max(1.5f, radius * 2.6f));
}

// ------------------------------------------------------------ transform tools
bool Engine::beginDrag(float x, float y) {
    int si = indexOf(sel);
    if (si < 0 || play || tool == TOOL_SELECT) return false;
    V3 o, d;
    if (!rayFromScreen(x, y, o, d)) return false;
    float t;
    if (!rayObj((size_t)si, o, d, t)) return false;
    dragging = true;
    if (tool == TOOL_MOVE) {
        V3 eye, f, r, u;
        camBasis(eye, f, r, u);
        if (axis == 2) {
            dragN = vnorm(V3(f.x, 0, f.z));
            if (vlen(dragN) < 1e-4f) dragN = V3(0, 0, 1);
        } else {
            dragN = V3(0, 1, 0);
        }
        dragP = mtrans(world[(size_t)si]);
        if (!rayPlane(o, d, dragN, dragP, lastHit)) lastHit = dragP;
    }
    return true;
}

void Engine::drag(float x, float y, float dx, float dy) {
    if (!dragging) return;
    int si = indexOf(sel);
    if (si < 0) return;
    GameObject& s = objs[(size_t)si];
    if (tool == TOOL_MOVE) {
        V3 o, d, h;
        if (!rayFromScreen(x, y, o, d) || !rayPlane(o, d, dragN, dragP, h)) return;
        V3 dl = h - lastHit;
        lastHit = h;
        V3 wp = mtrans(world[(size_t)si]);
        if (axis == 0) { wp.x += dl.x; wp.z += dl.z; }
        else if (axis == 1) wp.x += dl.x;
        else if (axis == 2) wp.y += dl.y;
        else wp.z += dl.z;
        int pi = s.parent != 0 ? indexOf(s.parent) : -1;
        s.pos = pi >= 0 ? xformPoint(affineInverse(world[(size_t)pi]), wp) : wp;
    } else if (tool == TOOL_ROTATE) {
        float k = 0.5f;
        if (axis == 0) { s.rot.y += dx * k; s.rot.x += dy * k; }
        else if (axis == 1) s.rot.x += dy * k;
        else if (axis == 2) s.rot.y += dx * k;
        else s.rot.z += dx * k;
    } else if (tool == TOOL_SCALE) {
        float f = 1.0f + (dx - dy) * 0.004f;
        auto cl = [](float v) { return std::min(1000.f, std::max(0.01f, v)); };
        if (axis == 0) { s.scl.x = cl(s.scl.x * f); s.scl.y = cl(s.scl.y * f); s.scl.z = cl(s.scl.z * f); }
        else if (axis == 1) s.scl.x = cl(s.scl.x * f);
        else if (axis == 2) s.scl.y = cl(s.scl.y * f);
        else s.scl.z = cl(s.scl.z * f);
    }
    dirty = true;
}

void Engine::endDrag() { dragging = false; }

void Engine::orbit(float dx, float dy) {
    if (play) return;
    yaw -= dx * 0.35f;
    pitch = std::min(89.f, std::max(-89.f, pitch + dy * 0.35f));
}

void Engine::pan(float dx, float dy) {
    if (play) return;
    V3 eye, f, r, u;
    camBasis(eye, f, r, u);
    float k = 2.0f * dist * std::tan(fov * kDeg * 0.5f) / (float)std::max(1, vh);
    target = target + (r * (-dx) + u * dy) * k;
}

void Engine::zoom(float f) {
    if (play || f <= 0.01f) return;
    dist = std::min(200.f, std::max(0.5f, dist / f));
}

// ------------------------------------------------------------ play mode
int Engine::playerIndex() const {
    ensureWorld();
    for (size_t i = 0; i < objs.size(); i++)
        if (live[i] && objs[i].player()) return (int)i;
    return -1;
}

void Engine::setPlay(bool on) {
    if (on == play) return;
    if (on) {
        int pi = playerIndex();
        pSpeed = 4.5f; pJump = 5.5f; pGrav = 14.0f; pEye = 1.65f; pRadius = 0.3f; pHeight = 1.8f;
        pObjId = -1;
        if (pi >= 0) {
            const PlayerController* pc = objs[(size_t)pi].player();
            pSpeed = pc->speed; pJump = pc->jumpSpeed; pGrav = pc->gravity;
            pEye = pc->eyeHeight; pRadius = pc->radius; pHeight = pc->height;
            pObjId = objs[(size_t)pi].id;
            V3 fwd = xformDir(world[(size_t)pi], V3(0, 0, -1));
            pyaw = std::atan2(fwd.x, -fwd.z) / kDeg;
            ppitch = 0;
            ppos = mtrans(world[(size_t)pi]);
        } else {
            V3 eye, f, r, u;
            camBasis(eye, f, r, u);
            pyaw = std::atan2(f.x, -f.z) / kDeg;
            ppitch = -8;
            ppos = V3(eye.x, 5.0f, eye.z);
        }
        pvy = 0; mvx = mvy = 0; jumpReq = false; onGround = false;
        sel = -1; dragging = false;
        playBackup = serialize();               // taken before `play` is set: this is the saved state
        physAcc = 0;
        pendingDestroy.clear();
        scriptLog.clear();
        for (auto& o : objs) {
            if (Rigidbody* rb = o.rigid()) rb->vel = V3(0, 0, 0);
            if (Animator* an = o.anim()) { an->time = 0; an->dir = 1; an->playing = an->playOnStart && !an->keys.empty(); }
            if (NavAgent* na = o.nav()) { na->path.clear(); na->pi = 0; na->repath = 0; na->hasDest = false; na->arrived = false; }
        }
        play = true;
        scripts.reset(new ScriptHost(*this));
        scripts->sync();                        // loads the scripts and runs onStart()
        flushDestroy();
    } else {
        play = false;
        pObjId = -1;
        mvx = mvy = 0;
        scripts.reset();
        pendingDestroy.clear();
        if (!playBackup.empty()) {              // undo everything the game did: moved, spawned or destroyed objects
            int keep = sel;
            deserialize(playBackup, false);
            sel = find(keep) ? keep : -1;
        }
        playBackup.clear();
        dirty = true;
    }
}

void Engine::look(float dx, float dy) {
    if (!play) return;
    pyaw += dx * 0.2f;
    ppitch = std::min(85.f, std::max(-85.f, ppitch - dy * 0.2f));
}

void Engine::updatePlay(float dt) {
    if (dt > 0.05f) dt = 0.05f;
    if (scripts) { scripts->sync(); scripts->update(dt); flushDestroy(); }
    updateAgents(dt);
    updateAnimators(dt);
    physAcc += dt;
    for (int n = 0; physAcc >= 1.0f / 60.0f && n < 4; n++) { stepPhysics(1.0f / 60.0f); physAcc -= 1.0f / 60.0f; }
    if (physAcc > 1.0f / 60.0f) physAcc = 0;
    ensureWorld();
    const float radius = pRadius, height = pHeight, speed = pSpeed;
    float yr = pyaw * kDeg;
    V3 fwd(std::sin(yr), 0, -std::cos(yr)), right(std::cos(yr), 0, std::sin(yr));
    V3 mv = fwd * mvy + right * mvx;
    float ml = vlen(mv);
    if (ml > 1.0f) mv = mv * (1.0f / ml);
    ppos = ppos + mv * (speed * dt);

    // horizontal push-out from solid boxes (axis-aligned approximation of every active BoxCollider)
    float ground = 0.0f;
    for (size_t i = 0; i < objs.size(); i++) {
        if (!live[i] || objs[i].id == pObjId) continue;
        V3 cw, e;
        if (!colliderBox(i, cw, e)) continue;
        float minX = cw.x - e.x - radius, maxX = cw.x + e.x + radius;
        float minZ = cw.z - e.z - radius, maxZ = cw.z + e.z + radius;
        float top = cw.y + e.y, bottom = cw.y - e.y;
        if (ppos.x > minX && ppos.x < maxX && ppos.z > minZ && ppos.z < maxZ) {
            if (ppos.y >= top - 0.35f) {
                ground = std::max(ground, top);
            } else if (ppos.y < top && ppos.y + height > bottom) {
                float dl = ppos.x - minX, dr = maxX - ppos.x, dn = ppos.z - minZ, df = maxZ - ppos.z;
                float m = std::min(std::min(dl, dr), std::min(dn, df));
                if (m == dl) ppos.x = minX;
                else if (m == dr) ppos.x = maxX;
                else if (m == dn) ppos.z = minZ;
                else ppos.z = maxZ;
            }
        }
    }
    if (jumpReq && onGround) { pvy = pJump; onGround = false; }
    jumpReq = false;
    pvy -= pGrav * dt;
    ppos.y += pvy * dt;
    if (ppos.y <= ground) {
        ppos.y = ground;
        if (pvy < 0) pvy = 0;
        onGround = true;
    } else {
        onGround = false;
    }
}
