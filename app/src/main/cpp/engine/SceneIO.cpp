// HIND ENGINE - scene files (v2, with v1 migration), prefabs, hierarchy listing and component (inspector) access.
// No GL calls here either.
#include "Engine.h"
#include <sstream>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <unordered_set>

std::string engineCleanName(const std::string& s);   // Engine.cpp

// ------------------------------------------------------------ text helpers
static std::string esc(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string r;
    for (unsigned char c : s) {
        if (c == '%' || c == '\t' || c == '\n' || c == '\r' || c == '=' || c == ',') {
            r += '%'; r += hex[c >> 4]; r += hex[c & 15];
        } else r += (char)c;
    }
    return r;
}
static int hv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}
static std::string unesc(const std::string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size() + 0 && hv(s[i + 1]) >= 0 && hv(s[i + 2]) >= 0) {
            r += (char)(hv(s[i + 1]) * 16 + hv(s[i + 2]));
            i += 2;
        } else r += s[i];
    }
    return r;
}
static std::string fnum(float v) {
    if (!std::isfinite(v)) v = 0;
    char b[48];
    std::snprintf(b, sizeof b, "%.7g", v);
    return b;
}
static std::string v3s(const V3& v) { return fnum(v.x) + "," + fnum(v.y) + "," + fnum(v.z); }
static bool parseF(const std::string& s, float& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    double d = std::strtod(s.c_str(), &end);
    if (end == s.c_str() || !std::isfinite(d)) return false;
    out = (float)d;
    return true;
}
static bool parseV3(const std::string& s, V3& out) {
    size_t a = s.find(','), b = a == std::string::npos ? a : s.find(',', a + 1);
    if (a == std::string::npos || b == std::string::npos) return false;
    float x, y, z;
    if (!parseF(s.substr(0, a), x) || !parseF(s.substr(a + 1, b - a - 1), y) || !parseF(s.substr(b + 1), z)) return false;
    out = V3(x, y, z);
    return true;
}
static float clampf(float v, float a, float b) { return std::min(b, std::max(a, v)); }
static std::vector<std::string> splitTab(const std::string& s) {
    std::vector<std::string> r;
    size_t st = 0;
    while (true) {
        size_t p = s.find('\t', st);
        if (p == std::string::npos) { r.push_back(s.substr(st)); break; }
        r.push_back(s.substr(st, p - st));
        st = p + 1;
    }
    return r;
}
static int optCount(const char* o) { int n = 1; for (; *o; o++) if (*o == ',') n++; return n; }

// ------------------------------------------------------------ property visitors
namespace {
struct SaveV : PropVisitor {
    std::vector<std::string> kv;
    void f(const char* k, float& v, float, float) override { kv.push_back(std::string(k) + "=" + fnum(v)); }
    void b(const char* k, bool& v) override { kv.push_back(std::string(k) + "=" + (v ? "1" : "0")); }
    void e(const char* k, int& v, const char*) override { kv.push_back(std::string(k) + "=" + std::to_string(v)); }
    void c(const char* k, V3& v) override { kv.push_back(std::string(k) + "=" + v3s(v)); }
    void v3(const char* k, V3& v) override { kv.push_back(std::string(k) + "=" + v3s(v)); }
    void s(const char* k, std::string& v, bool) override { kv.push_back(std::string(k) + "=" + esc(v)); }
};

struct LoadV : PropVisitor {
    std::map<std::string, std::string> m;
    const std::string* get(const char* k) const { auto it = m.find(k); return it == m.end() ? nullptr : &it->second; }
    void f(const char* k, float& v, float mn, float mx) override { float x; if (auto p = get(k)) if (parseF(*p, x)) v = clampf(x, mn, mx); }
    void b(const char* k, bool& v) override { if (auto p = get(k)) v = (*p == "1" || *p == "true"); }
    void e(const char* k, int& v, const char* o) override { float x; if (auto p = get(k)) if (parseF(*p, x)) v = (int)clampf(x, 0, (float)(optCount(o) - 1)); }
    void c(const char* k, V3& v) override { V3 x; if (auto p = get(k)) if (parseV3(*p, x)) v = V3(clampf(x.x, 0, 1), clampf(x.y, 0, 1), clampf(x.z, 0, 1)); }
    void v3(const char* k, V3& v) override { V3 x; if (auto p = get(k)) if (parseV3(*p, x)) v = x; }
    void s(const char* k, std::string& v, bool) override { if (auto p = get(k)) v = unesc(*p); }
};

struct ListV : PropVisitor {
    std::string out;
    void line(const char* k, char kind, const std::string& val, float mn, float mx, const std::string& extra) {
        if (k[0] == '_') return;                 // hidden data property (saved, not shown)
        out += std::string("P\t") + k + "\t" + kind + "\t" + val + "\t" + fnum(mn) + "\t" + fnum(mx) + "\t" + extra + "\n";
    }
    void f(const char* k, float& v, float mn, float mx) override { line(k, 'f', fnum(v), mn, mx, ""); }
    void b(const char* k, bool& v) override { line(k, 'b', v ? "1" : "0", 0, 1, ""); }
    void e(const char* k, int& v, const char* o) override { line(k, 'e', std::to_string(v), 0, (float)(optCount(o) - 1), o); }
    void c(const char* k, V3& v) override { line(k, 'c', v3s(v), 0, 1, ""); }
    void v3(const char* k, V3& v) override { line(k, 'v', v3s(v), 0, 0, ""); }
    void s(const char* k, std::string& v, bool ro) override {
        std::string t;
        for (char ch : v) t += (ch == '\t' || ch == '\n' || ch == '\r') ? ' ' : ch;
        line(k, 's', t, 0, 0, ro ? "ro" : "rw");
    }
};

struct SetV : PropVisitor {
    std::string key, val;
    bool hit = false, ok = false;
    SetV(const std::string& k, const std::string& v) : key(k), val(v) {}
    void f(const char* k, float& v, float mn, float mx) override {
        if (hit || key != k) return;
        hit = true; float x;
        if (parseF(val, x)) { v = clampf(x, mn, mx); ok = true; }
    }
    void b(const char* k, bool& v) override {
        if (hit || key != k) return;
        hit = true; ok = true;
        v = (val == "1" || val == "true");
    }
    void e(const char* k, int& v, const char* o) override {
        if (hit || key != k) return;
        hit = true; float x;
        if (parseF(val, x)) { v = (int)clampf(x, 0, (float)(optCount(o) - 1)); ok = true; }
    }
    void c(const char* k, V3& v) override {
        if (hit || key != k) return;
        hit = true; V3 x;
        if (parseV3(val, x)) { v = V3(clampf(x.x, 0, 1), clampf(x.y, 0, 1), clampf(x.z, 0, 1)); ok = true; }
    }
    void v3(const char* k, V3& v) override {
        if (hit || key != k) return;
        hit = true; V3 x;
        if (parseV3(val, x)) { v = x; ok = true; }
    }
    void s(const char* k, std::string& v, bool ro) override {
        if (hit || key != k) return;
        hit = true;
        if (ro) return;
        v = engineCleanName(val);
        ok = true;
    }
};
}  // namespace

// ------------------------------------------------------------ hierarchy listing
static int kindCode(const GameObject& o) {
    if (const Light* l = o.light()) return 3 + l->kind;      // 3 point, 4 spot, 5 sun
    if (o.model()) return 2;
    if (o.mesh()) return 1;
    if (o.player()) return 6;
    return 0;                                                  // empty
}

std::string Engine::tree() const {
    ensureWorld();
    size_t n = objs.size();
    std::unordered_map<int, std::vector<size_t>> ch;
    std::vector<size_t> roots;
    for (size_t i = 0; i < n; i++) {
        int p = objs[i].parent;
        if (p != 0 && idx.count(p) && idx.at(p) != i) ch[p].push_back(i);
        else roots.push_back(i);
    }
    std::ostringstream o;
    std::vector<char> seen(n, 0);
    struct Fr { size_t i; int d; };
    auto walk = [&](size_t r) {
        std::vector<Fr> st{{r, 0}};
        while (!st.empty()) {
            Fr f = st.back();
            st.pop_back();
            if (seen[f.i]) continue;
            seen[f.i] = 1;
            const GameObject& g = objs[f.i];
            auto it = ch.find(g.id);
            bool has = it != ch.end() && !it->second.empty();
            o << g.id << '\t' << f.d << '\t' << g.parent << '\t' << (g.active ? 1 : 0) << '\t' << kindCode(g) << '\t'
              << (has ? 1 : 0) << '\t' << g.name << '\n';
            if (has) for (size_t k = it->second.size(); k > 0; k--) st.push_back({it->second[k - 1], f.d + 1});
        }
    };
    for (size_t r : roots) walk(r);
    for (size_t i = 0; i < n; i++) if (!seen[i]) walk(i);   // objects stuck in a cycle: still listed
    return o.str();
}

std::string Engine::names() const {
    std::ostringstream o;
    for (auto& ob : objs) o << ob.id << '\t' << typeCode(ob.id) << '\t' << ob.name << '\n';
    return o.str();
}

// ------------------------------------------------------------ inspector access
std::string Engine::describe(int id) const {
    const GameObject* o = find(id);
    if (!o) return std::string();
    std::string out;
    const GameObject* par = o->parent ? find(o->parent) : nullptr;
    auto clean1 = [](const std::string& s) { std::string r; for (char c : s) r += (c == '\t' || c == '\n') ? ' ' : c; return r; };
    out += "GO\t" + std::to_string(o->id) + "\t" + clean1(o->name) + "\t" + clean1(o->tag) + "\t" + (o->active ? "1" : "0") +
           "\t" + std::to_string(o->parent) + "\t" + (par ? clean1(par->name) : std::string()) + "\n";
    out += "COMP\t0\tTransform\t0\n";
    out += "P\tpos\tv\t" + v3s(o->pos) + "\t0\t0\t\n";
    out += "P\trot\tv\t" + v3s(o->rot) + "\t0\t0\t\n";
    out += "P\tscl\tv\t" + v3s(o->scl) + "\t0\t0\t\n";
    int k = 1;
    for (auto& c : o->comps) {
        out += std::string("COMP\t") + std::to_string(k++) + "\t" + c->name() + "\t1\n";
        ListV lv;
        c->visit(lv);
        out += lv.out;
    }
    return out;
}

bool Engine::setProp(int id, int comp, const std::string& key, const std::string& value) {
    GameObject* o = find(id);
    if (!o) return false;
    if (comp == 0) {
        V3 v;
        if (!parseV3(value, v)) return false;
        if (key == "pos") o->pos = v;
        else if (key == "rot") o->rot = v;
        else if (key == "scl") o->scl = V3(std::max(0.001f, v.x), std::max(0.001f, v.y), std::max(0.001f, v.z));
        else return false;
        dirty = true;
        return true;
    }
    if (comp < 1 || comp > (int)o->comps.size()) return false;
    Component* c = o->comps[(size_t)comp - 1].get();
    SetV sv(key, value);
    c->visit(sv);
    if (sv.ok) { c->onChanged(key); dirty = true; }
    return sv.ok;
}

bool Engine::addComponent(int id, const std::string& typeName) {
    GameObject* o = find(id);
    if (!o) return false;
    std::unique_ptr<Component> c = makeComponent(typeName);
    if (!c || o->get(c->type())) return false;
    if ((c->type() == CT_MESH && o->model()) || (c->type() == CT_MODEL && o->mesh())) return false;   // one renderer only
    o->comps.push_back(std::move(c));
    dirty = true;
    return true;
}

bool Engine::removeComponent(int id, const std::string& typeName) {
    GameObject* o = find(id);
    if (!o) return false;
    for (size_t i = 0; i < o->comps.size(); i++)
        if (typeName == o->comps[i]->name()) {
            o->comps.erase(o->comps.begin() + (long)i);
            dirty = true;
            return true;
        }
    return false;
}

// Legacy 17-float view used by phase 1/2 callers: pos[3] rot[3] scl[3] color[3] metallic roughness intensity range angle
bool Engine::getProps(int id, float* p) const {
    const GameObject* o = find(id);
    if (!o) return false;
    p[0] = o->pos.x; p[1] = o->pos.y; p[2] = o->pos.z;
    p[3] = o->rot.x; p[4] = o->rot.y; p[5] = o->rot.z;
    p[6] = o->scl.x; p[7] = o->scl.y; p[8] = o->scl.z;
    V3 col(0.75f, 0.75f, 0.75f);
    float me = 0, ro = 0.5f, in = 1, ra = 10, an = 35;
    if (const MeshRenderer* m = o->mesh()) { col = m->color; me = m->metallic; ro = m->roughness; }
    if (const ModelRenderer* m = o->model()) { col = m->tint; me = m->metallic; ro = m->roughness; }
    if (const Light* l = o->light()) { col = l->color; in = l->intensity; ra = l->range; an = l->angle; }
    p[9] = col.x; p[10] = col.y; p[11] = col.z;
    p[12] = me; p[13] = ro; p[14] = in; p[15] = ra; p[16] = an;
    return true;
}

bool Engine::setProps(int id, const float* p) {
    GameObject* o = find(id);
    if (!o) return false;
    o->pos = V3(p[0], p[1], p[2]);
    o->rot = V3(p[3], p[4], p[5]);
    o->scl = V3(std::max(0.001f, p[6]), std::max(0.001f, p[7]), std::max(0.001f, p[8]));
    V3 col(clampf(p[9], 0, 1), clampf(p[10], 0, 1), clampf(p[11], 0, 1));
    if (MeshRenderer* m = o->mesh()) { m->color = col; m->metallic = clampf(p[12], 0, 1); m->roughness = clampf(p[13], 0, 1); }
    if (ModelRenderer* m = o->model()) { m->tint = col; m->metallic = clampf(p[12], 0, 1); m->roughness = clampf(p[13], 0, 1); }
    if (Light* l = o->light()) {
        l->color = col;
        l->intensity = clampf(p[14], 0, 100);
        l->range = clampf(p[15], 0.1f, 500);
        l->angle = clampf(p[16], 1, 89);
    }
    dirty = true;
    return true;
}

// ------------------------------------------------------------ environment
std::string Engine::describeEnv() const {
    ListV lv;
    Environment copy = env;
    copy.visit(lv);
    return lv.out;
}

bool Engine::setEnvProp(const std::string& key, const std::string& value) {
    SetV sv(key, value);
    env.visit(sv);
    return sv.ok;
}

// ------------------------------------------------------------ scene files
static void writeObject(std::ostringstream& o, const GameObject& b, const V3& pos, const V3& rot, const V3& scl, int parent) {
    o << "G\t" << b.id << '\t' << parent << '\t' << (b.active ? 1 : 0) << '\t' << v3s(pos) << '\t' << v3s(rot) << '\t'
      << v3s(scl) << '\t' << esc(b.name) << '\t' << esc(b.tag) << '\n';
    for (auto& c : b.comps) {
        SaveV sv;
        c->visit(sv);
        o << "C\t" << b.id << '\t' << c->name();
        for (auto& kv : sv.kv) o << '\t' << kv;
        o << '\n';
    }
}

// "G" line: G id parent active pos(x,y,z) rot scl name tag   (vectors are comma separated)
static bool parseG(const std::vector<std::string>& f, GameObject& o) {
    if (f.size() < 8) return false;
    o.id = std::atoi(f[1].c_str());
    o.parent = std::atoi(f[2].c_str());
    o.active = f[3] != "0";
    V3 p, r, s(1, 1, 1);
    if (parseV3(f[4], p)) o.pos = p;
    if (parseV3(f[5], r)) o.rot = r;
    if (parseV3(f[6], s)) o.scl = V3(std::max(0.001f, s.x), std::max(0.001f, s.y), std::max(0.001f, s.z));
    o.name = engineCleanName(unesc(f[7]));
    if (f.size() > 8) o.tag = engineCleanName(unesc(f[8]));
    if (o.tag.empty()) o.tag = "Untagged";
    return true;
}

static float Fv(const std::string& s) { return (float)std::strtod(s.c_str(), nullptr); }

// Phase 1/2 flat object line -> GameObject with the equivalent components.
static bool migrateV1(const std::vector<std::string>& f, GameObject& o) {
    if (f.size() < 18) return false;
    o.id = std::atoi(f[1].c_str());
    int type = std::atoi(f[2].c_str());
    if (type < 0 || type > T_LSUN) type = T_CUBE;
    o.pos = V3(Fv(f[3]), Fv(f[4]), Fv(f[5]));
    o.rot = V3(Fv(f[6]), Fv(f[7]), Fv(f[8]));
    o.scl = V3(Fv(f[9]), Fv(f[10]), Fv(f[11]));
    V3 col(Fv(f[12]), Fv(f[13]), Fv(f[14]));
    float me = clampf(Fv(f[15]), 0, 1), ro = clampf(Fv(f[16]), 0, 1);
    o.name = engineCleanName(f[17]);
    std::string asset = f.size() >= 19 ? f[18] : std::string();
    float in = 1, ra = 10, an = 35;
    if (f.size() >= 22) { in = Fv(f[19]); ra = Fv(f[20]); an = Fv(f[21]); }
    if (type <= T_CONE) {
        MeshRenderer* m = o.add(new MeshRenderer());
        m->mesh = type; m->color = col; m->metallic = me; m->roughness = ro; m->castShadow = type != T_PLANE;
        if (type != T_PLANE) o.add(new BoxCollider());
    } else if (type == T_MODEL) {
        ModelRenderer* m = o.add(new ModelRenderer());
        m->asset = engineCleanName(asset); m->tint = col; m->metallic = me; m->roughness = ro;
        o.add(new BoxCollider());
    } else {
        Light* l = o.add(new Light());
        l->kind = type - T_LPOINT; l->color = col;
        l->intensity = clampf(in, 0, 100); l->range = clampf(ra, 0.1f, 500); l->angle = clampf(an, 1, 89);
    }
    return true;
}

std::string Engine::serialize() const {
    if (play && !playBackup.empty()) return playBackup;   // never save the simulated state
    std::ostringstream o;
    o << "HIND_SCENE\t2\n";
    o << "CAM\t" << fnum(yaw) << '\t' << fnum(pitch) << '\t' << fnum(dist) << '\t' << fnum(target.x) << '\t'
      << fnum(target.y) << '\t' << fnum(target.z) << '\n';
    {
        SaveV sv;
        Environment copy = env;
        copy.visit(sv);
        o << "ENV";
        for (auto& kv : sv.kv) o << '\t' << kv;
        o << '\n';
    }
    for (auto& b : objs) writeObject(o, b, b.pos, b.rot, b.scl, b.parent);
    return o.str();
}

// Shared parser for scenes (v1 / v2) and prefabs. `cam` receives the CAM line values when present.
static bool parseObjects(const std::string& s, std::vector<GameObject>& out, float* cam, bool* hasCam, int version, Environment* env = nullptr) {
    std::map<int, size_t> byId;
    std::istringstream in(s);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto f = splitTab(line);
        if (f.empty()) continue;
        if (f[0] == "CAM" && f.size() >= 7 && cam) {
            for (int i = 0; i < 6; i++) cam[i] = Fv(f[i + 1]);
            if (hasCam) *hasCam = true;
        } else if (f[0] == "ENV" && env) {
            LoadV lv;
            for (size_t k = 1; k < f.size(); k++) {
                size_t eq = f[k].find('=');
                if (eq != std::string::npos) lv.m[f[k].substr(0, eq)] = f[k].substr(eq + 1);
            }
            env->visit(lv);
        } else if (version == 1 && f[0] == "O") {
            GameObject o;
            if (migrateV1(f, o)) out.push_back(std::move(o));
        } else if (version >= 2 && f[0] == "G") {
            GameObject o;
            if (parseG(f, o)) out.push_back(std::move(o));
        } else if (version >= 2 && f[0] == "C" && f.size() >= 3) {
            if (byId.size() != out.size()) {
                byId.clear();
                for (size_t i = 0; i < out.size(); i++) byId[out[i].id] = i;
            }
            auto it = byId.find(std::atoi(f[1].c_str()));
            if (it == byId.end()) continue;
            std::unique_ptr<Component> c = makeComponent(f[2]);
            GameObject& go = out[it->second];
            if (!c || go.get(c->type())) continue;           // unknown (newer) component or duplicate: skip
            LoadV lv;
            for (size_t k = 3; k < f.size(); k++) {
                size_t eq = f[k].find('=');
                if (eq != std::string::npos) lv.m[f[k].substr(0, eq)] = f[k].substr(eq + 1);
            }
            c->visit(lv);
            go.comps.push_back(std::move(c));
        }
    }
    return true;
}

static int headerVersion(const std::string& s, const char* magic) {
    size_t n = std::string(magic).size();
    if (s.compare(0, n, magic) != 0) return 0;
    size_t nl = s.find('\n');
    std::string h = s.substr(0, nl == std::string::npos ? s.size() : nl);
    size_t t = h.find('\t');
    int v = t == std::string::npos ? 1 : std::atoi(h.c_str() + t + 1);
    return v < 1 ? 1 : v;
}

bool Engine::deserialize(const std::string& s, bool applyCam) {
    int ver = headerVersion(s, "HIND_SCENE");
    if (ver == 0) return false;
    std::vector<GameObject> out;
    float c[6] = {yaw, pitch, dist, target.x, target.y, target.z};
    Environment newEnv;                       // scenes without an ENV line get the defaults
    parseObjects(s, out, c, nullptr, ver >= 2 ? 2 : 1, &newEnv);
    int maxId = 0;
    for (auto& o : out) { if (o.id <= 0) o.id = ++maxId; maxId = std::max(maxId, o.id); }
    std::unordered_set<int> ids;
    for (auto& o : out) {
        if (!ids.insert(o.id).second) o.id = ++maxId;   // duplicate id in a damaged file
    }
    // sanitize hierarchy: unknown parents -> root, break cycles
    std::map<int, int> par;
    for (auto& o : out) par[o.id] = o.parent;
    for (auto& o : out) {
        if (o.parent != 0 && !par.count(o.parent)) { o.parent = 0; par[o.id] = 0; }
        if (o.parent == o.id) { o.parent = 0; par[o.id] = 0; }
    }
    for (auto& o : out) {
        int cur = o.parent;
        size_t steps = 0;
        while (cur != 0 && steps++ <= out.size()) {
            if (cur == o.id) { o.parent = 0; par[o.id] = 0; break; }
            cur = par.count(cur) ? par[cur] : 0;
        }
    }
    int keep = sel;
    env = newEnv;
    objs.swap(out);
    nextId = maxId + 1;
    dirty = true;
    sel = find(keep) ? keep : -1;
    dragging = false;
    if (applyCam) {
        yaw = c[0]; pitch = std::min(89.f, std::max(-89.f, c[1]));
        dist = std::min(200.f, std::max(0.5f, c[2]));
        target = V3(c[3], c[4], c[5]);
    }
    return true;
}

// ------------------------------------------------------------ prefabs
std::string Engine::savePrefab(int id) const {
    int ri = indexOf(id);
    if (ri < 0) return std::string();
    std::vector<int> ids = subtree(id);
    std::ostringstream o;
    o << "HIND_PREFAB\t1\n";
    for (int gid : ids) {
        const GameObject& b = objs[(size_t)indexOf(gid)];
        if (gid == id) {
            // the root is stored with its world rotation/scale; x/z are zeroed so it can be placed anywhere
            V3 p, r, s;
            decomposeTRS(world[(size_t)ri], p, r, s);
            s = V3(std::max(0.001f, std::fabs(s.x)), std::max(0.001f, std::fabs(s.y)), std::max(0.001f, std::fabs(s.z)));
            writeObject(o, b, V3(0, p.y, 0), r, s, 0);
        } else {
            writeObject(o, b, b.pos, b.rot, b.scl, b.parent);
        }
    }
    return o.str();
}

int Engine::instantiatePrefab(const std::string& data) {
    if (headerVersion(data, "HIND_PREFAB") == 0) return -1;
    std::vector<GameObject> in;
    parseObjects(data, in, nullptr, nullptr, 2);
    if (in.empty()) return -1;
    std::map<int, int> remap;
    for (auto& o : in) if (!remap.count(o.id)) remap[o.id] = nextId++;
    int first = -1;
    std::vector<GameObject> made;
    for (auto& o : in) {
        int oldParent = o.parent;
        bool root = oldParent == 0 || !remap.count(oldParent);
        o.id = remap[o.id];
        o.parent = root ? 0 : remap[oldParent];
        if (root) {
            o.pos = o.pos + V3(target.x, 0, target.z);
            if (first < 0) first = o.id;
        }
        made.push_back(std::move(o));
    }
    for (auto& o : made) objs.push_back(std::move(o));
    dirty = true;
    sel = first;
    return first;
}
