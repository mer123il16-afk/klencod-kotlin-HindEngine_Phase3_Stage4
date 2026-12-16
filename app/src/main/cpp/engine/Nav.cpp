// HIND ENGINE - AI navigation: grid A* around BoxColliders, and the NavAgent behaviour. No GL, unit-tested on a PC.
#include "Engine.h"
#include <queue>
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace {
struct Grid {
    float x0 = 0, z0 = 0, cs = 0.5f;
    int w = 0, h = 0;
    std::vector<char> blocked;
    bool in(int x, int z) const { return x >= 0 && z >= 0 && x < w && z < h; }
    bool free(int x, int z) const { return in(x, z) && !blocked[(size_t)z * (size_t)w + (size_t)x]; }
    int cx(float x) const { return (int)std::floor((x - x0) / cs); }
    int cz(float z) const { return (int)std::floor((z - z0) / cs); }
    V3 center(int x, int z, float y) const { return V3(x0 + ((float)x + 0.5f) * cs, y, z0 + ((float)z + 0.5f) * cs); }
};

// Exact grid traversal (Amanatides-Woo): every cell the segment touches must be free.
bool lineFree(const Grid& g, const V3& a, const V3& b) {
    int x = g.cx(a.x), z = g.cz(a.z);
    const int ex = g.cx(b.x), ez = g.cz(b.z);
    const float dx = b.x - a.x, dz = b.z - a.z;
    const int sx = dx > 0 ? 1 : -1, sz = dz > 0 ? 1 : -1;
    const float inf = 1e30f;
    float tx = dx != 0 ? ((dx > 0 ? g.x0 + (float)(x + 1) * g.cs : g.x0 + (float)x * g.cs) - a.x) / dx : inf;
    float tz = dz != 0 ? ((dz > 0 ? g.z0 + (float)(z + 1) * g.cs : g.z0 + (float)z * g.cs) - a.z) / dz : inf;
    const float ddx = dx != 0 ? g.cs / std::fabs(dx) : inf, ddz = dz != 0 ? g.cs / std::fabs(dz) : inf;
    for (int guard = 0; guard < g.w + g.h + 8; guard++) {
        if (!g.free(x, z)) return false;
        if (x == ex && z == ez) return true;
        if (tx < tz) { x += sx; tx += ddx; } else { z += sz; tz += ddz; }
    }
    return false;
}
}  // namespace

bool Engine::findPath(const V3& from, const V3& to, float radius, const std::vector<int>& ignore, std::vector<V3>& out) const {
    out.clear();
    ensureWorld();
    std::unordered_set<int> skip(ignore.begin(), ignore.end());
    struct Box { V3 c, e; };
    std::vector<Box> obst;
    for (size_t i = 0; i < objs.size(); i++) {
        if (!live[i] || skip.count(objs[i].id)) continue;
        V3 c, e;
        if (!colliderBox(i, c, e)) continue;
        if (c.y - e.y > 1.2f || c.y + e.y < 0.35f) continue;           // too high to walk into / low enough to step over
        obst.push_back({c, e});
    }
    float mnx = std::min(from.x, to.x), mxx = std::max(from.x, to.x), mnz = std::min(from.z, to.z), mxz = std::max(from.z, to.z);
    for (auto& b : obst) {
        mnx = std::min(mnx, b.c.x - b.e.x); mxx = std::max(mxx, b.c.x + b.e.x);
        mnz = std::min(mnz, b.c.z - b.e.z); mxz = std::max(mxz, b.c.z + b.e.z);
    }
    float pad = 3.0f + radius;
    Grid g;
    g.cs = 0.5f;
    g.x0 = mnx - pad; g.z0 = mnz - pad;
    float spanX = mxx - mnx + 2 * pad, spanZ = mxz - mnz + 2 * pad;
    while ((spanX / g.cs) * (spanZ / g.cs) > 90000.0f) g.cs *= 1.5f;   // keep the grid small on huge maps
    g.w = (int)std::ceil(spanX / g.cs); g.h = (int)std::ceil(spanZ / g.cs);
    g.blocked.assign((size_t)g.w * (size_t)g.h, 0);
    for (auto& b : obst) {
        int ax = std::max(0, g.cx(b.c.x - b.e.x - radius)), bx = std::min(g.w - 1, g.cx(b.c.x + b.e.x + radius));
        int az = std::max(0, g.cz(b.c.z - b.e.z - radius)), bz = std::min(g.h - 1, g.cz(b.c.z + b.e.z + radius));
        for (int z = az; z <= bz; z++)
            for (int x = ax; x <= bx; x++) {
                // a cell is blocked when its square overlaps the inflated box (not just its centre), so free cells are fully clear
                float cx0 = g.x0 + (float)x * g.cs, cz0 = g.z0 + (float)z * g.cs;
                if (cx0 < b.c.x + b.e.x + radius - 1e-4f && cx0 + g.cs > b.c.x - b.e.x - radius + 1e-4f &&
                    cz0 < b.c.z + b.e.z + radius - 1e-4f && cz0 + g.cs > b.c.z - b.e.z - radius + 1e-4f)
                    g.blocked[(size_t)z * (size_t)g.w + (size_t)x] = 1;
            }
    }
    auto nearestFree = [&](int x, int z, int& ox, int& oz) {
        if (g.free(x, z)) { ox = x; oz = z; return true; }
        for (int r = 1; r <= 8; r++)
            for (int dz = -r; dz <= r; dz++)
                for (int dx = -r; dx <= r; dx++) {
                    if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                    if (g.free(x + dx, z + dz)) { ox = x + dx; oz = z + dz; return true; }
                }
        return false;
    };
    int sx, sz, tx, tz;
    if (!nearestFree(g.cx(from.x), g.cz(from.z), sx, sz) || !nearestFree(g.cx(to.x), g.cz(to.z), tx, tz)) return false;

    const size_t N = (size_t)g.w * (size_t)g.h;
    std::vector<float> gs(N, 1e30f);
    std::vector<int> parent(N, -1);
    std::vector<char> closed(N, 0);
    typedef std::pair<float, int> QE;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> open;
    auto id = [&](int x, int z) { return z * g.w + x; };
    auto hfun = [&](int x, int z) {
        float dx = (float)std::abs(x - tx), dz = (float)std::abs(z - tz);
        return (dx + dz) + (1.41421356f - 2.0f) * std::min(dx, dz);
    };
    gs[(size_t)id(sx, sz)] = 0;
    open.push({hfun(sx, sz), id(sx, sz)});
    bool found = false;
    while (!open.empty()) {
        int cur = open.top().second;
        open.pop();
        if (closed[(size_t)cur]) continue;
        closed[(size_t)cur] = 1;
        int cx = cur % g.w, cz = cur / g.w;
        if (cx == tx && cz == tz) { found = true; break; }
        for (int dz = -1; dz <= 1; dz++)
            for (int dx = -1; dx <= 1; dx++) {
                if (!dx && !dz) continue;
                int nx = cx + dx, nz = cz + dz;
                if (!g.free(nx, nz)) continue;
                if (dx && dz && (!g.free(cx + dx, cz) || !g.free(cx, cz + dz))) continue;   // no corner cutting
                float ng = gs[(size_t)cur] + ((dx && dz) ? 1.41421356f : 1.0f);
                int ni = id(nx, nz);
                if (ng < gs[(size_t)ni]) {
                    gs[(size_t)ni] = ng;
                    parent[(size_t)ni] = cur;
                    open.push({ng + hfun(nx, nz), ni});
                }
            }
    }
    if (!found) return false;
    std::vector<V3> cells;
    for (int c = id(tx, tz); c != -1; c = parent[(size_t)c]) cells.push_back(g.center(c % g.w, c / g.w, from.y));
    std::reverse(cells.begin(), cells.end());
    cells.front() = from;
    bool exactGoal = g.free(g.cx(to.x), g.cz(to.z));
    cells.back() = exactGoal ? V3(to.x, from.y, to.z) : cells.back();
    // string pulling: keep only the waypoints needed to avoid the obstacles
    out.push_back(cells.front());
    size_t anchor = 0;
    while (anchor + 1 < cells.size()) {
        size_t far = anchor + 1;
        for (size_t k = cells.size() - 1; k > anchor + 1; k--)
            if (lineFree(g, cells[anchor], cells[k])) { far = k; break; }
        out.push_back(cells[far]);
        anchor = far;
    }
    return true;
}

void Engine::updateAgents(float dt) {
    ensureWorld();
    for (size_t i = 0; i < objs.size(); i++) {
        NavAgent* na = objs[i].nav();
        if (!na || !na->enabled || !live[i] || objs[i].id == pObjId) continue;
        V3 pos = mtrans(world[i]);
        V3 goal;
        int targetId = -1;
        if (na->hasDest) goal = na->dest;
        else if (na->target == "Player") goal = ppos;
        else {
            targetId = findByName(na->target);
            if (targetId < 0) continue;
            goal = mtrans(world[(size_t)indexOf(targetId)]);
        }
        float flat = std::sqrt((goal.x - pos.x) * (goal.x - pos.x) + (goal.z - pos.z) * (goal.z - pos.z));
        Rigidbody* rb = objs[i].rigid();
        bool driven = rb && !rb->isKinematic;
        if (flat <= na->stoppingDistance) {
            na->arrived = true;
            na->path.clear();
            if (driven) { rb->vel.x = 0; rb->vel.z = 0; }
            continue;
        }
        na->arrived = false;
        na->repath -= dt;
        if (na->repath <= 0 || na->path.empty()) {
            na->repath = 0.5f;
            std::vector<int> ign{objs[i].id, targetId, pObjId};
            if (!findPath(pos, goal, na->radius, ign, na->path)) na->path.clear();
            na->pi = na->path.size() > 1 ? 1 : 0;
        }
        V3 wp = na->path.empty() ? goal : na->path[std::min(na->pi, na->path.size() - 1)];
        float wd = std::sqrt((wp.x - pos.x) * (wp.x - pos.x) + (wp.z - pos.z) * (wp.z - pos.z));
        while (wd < 0.15f && na->pi + 1 < na->path.size()) {
            na->pi++;
            wp = na->path[na->pi];
            wd = std::sqrt((wp.x - pos.x) * (wp.x - pos.x) + (wp.z - pos.z) * (wp.z - pos.z));
        }
        if (wd < 1e-4f) continue;
        V3 dir((wp.x - pos.x) / wd, 0, (wp.z - pos.z) / wd);
        objs[i].rot.y = std::atan2(-dir.x, -dir.z) / kDeg;
        if (driven) {
            rb->vel.x = dir.x * na->speed;
            rb->vel.z = dir.z * na->speed;
            dirty = true;
        } else {
            float step = std::min(na->speed * dt, wd);
            setWorldPos(i, pos + dir * step);
        }
    }
    ensureWorld();
}
