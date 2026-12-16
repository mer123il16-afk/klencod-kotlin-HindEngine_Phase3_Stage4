// HIND ENGINE - Lua scripting host and the script API.
#include "ScriptHost.h"
#include "Engine.h"
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {
const char* kObjMeta = "HindObject";
const size_t kMemLimit = 32u * 1024u * 1024u;
const int kInstrLimit = 2000000;
char gHostKey;   // registry key: ScriptHost*

ScriptHost* host(lua_State* L) {
    lua_pushlightuserdata(L, &gHostKey);
    lua_rawget(L, LUA_REGISTRYINDEX);
    ScriptHost* h = static_cast<ScriptHost*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    return h;
}

void* limitedAlloc(void* ud, void* ptr, size_t osize, size_t nsize) {
    size_t* used = static_cast<size_t*>(ud);
    if (nsize == 0) {
        if (ptr) *used -= osize;
        std::free(ptr);
        return nullptr;
    }
    size_t base = ptr ? osize : 0;
    if (*used - base + nsize > kMemLimit) return nullptr;       // out of memory -> Lua raises a normal error
    void* p = std::realloc(ptr, nsize);
    if (p) *used = *used - base + nsize;
    return p;
}

void hook(lua_State* L, lua_Debug*) { luaL_error(L, "script exceeded the instruction limit (infinite loop?)"); }

void pushObj(lua_State* L, int id) {
    lua_newtable(L);
    lua_pushinteger(L, id);
    lua_setfield(L, -2, "id");
    luaL_setmetatable(L, kObjMeta);
}
}  // namespace

struct HostAccess {
    static Engine& eng(lua_State* L) { return host(L)->eng; }
};

namespace {
Engine& E(lua_State* L) { return HostAccess::eng(L); }

// object handle -> GameObject (nullptr when it was destroyed)
GameObject* obj(lua_State* L, int i = 1) {
    luaL_checktype(L, i, LUA_TTABLE);
    lua_getfield(L, i, "id");
    int id = (int)lua_tointeger(L, -1);
    lua_pop(L, 1);
    return E(L).find(id);
}
int objId(lua_State* L, int i = 1) {
    lua_getfield(L, i, "id");
    int id = (int)lua_tointeger(L, -1);
    lua_pop(L, 1);
    return id;
}
V3 num3(lua_State* L, int i) { return V3((float)luaL_checknumber(L, i), (float)luaL_checknumber(L, i + 1), (float)luaL_checknumber(L, i + 2)); }
int ret3(lua_State* L, const V3& v) { lua_pushnumber(L, v.x); lua_pushnumber(L, v.y); lua_pushnumber(L, v.z); return 3; }
bool finite3(const V3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

int l_getName(lua_State* L) { GameObject* o = obj(L); lua_pushstring(L, o ? o->name.c_str() : ""); return 1; }
int l_getTag(lua_State* L) { GameObject* o = obj(L); lua_pushstring(L, o ? o->tag.c_str() : ""); return 1; }
int l_isActive(lua_State* L) { GameObject* o = obj(L); lua_pushboolean(L, o && o->active); return 1; }
int l_exists(lua_State* L) { lua_pushboolean(L, obj(L) != nullptr); return 1; }
int l_setActive(lua_State* L) { int id = objId(L); luaL_checkany(L, 2); E(L).setActive(id, lua_toboolean(L, 2) != 0); return 0; }
int l_getPosition(lua_State* L) {
    GameObject* o = obj(L);
    if (!o) return 0;
    Engine& e = E(L);
    return ret3(L, mtrans(e.worldOf((size_t)e.indexOf(o->id))));
}
int l_setPosition(lua_State* L) {
    GameObject* o = obj(L);
    V3 p = num3(L, 2);
    if (o && finite3(p)) E(L).setWorldPos((size_t)E(L).indexOf(o->id), p);
    return 0;
}
int l_translate(lua_State* L) {
    GameObject* o = obj(L);
    V3 d = num3(L, 2);
    if (!o || !finite3(d)) return 0;
    Engine& e = E(L);
    size_t i = (size_t)e.indexOf(o->id);
    e.setWorldPos(i, mtrans(e.worldOf(i)) + d);
    return 0;
}
int l_getRotation(lua_State* L) { GameObject* o = obj(L); return o ? ret3(L, o->rot) : 0; }
int l_setRotation(lua_State* L) {
    GameObject* o = obj(L);
    V3 r = num3(L, 2);
    if (o && finite3(r)) { o->rot = r; E(L).touch(); }
    return 0;
}
int l_getScale(lua_State* L) { GameObject* o = obj(L); return o ? ret3(L, o->scl) : 0; }
int l_setScale(lua_State* L) {
    GameObject* o = obj(L);
    V3 s = num3(L, 2);
    if (o && finite3(s)) { o->scl = V3(std::max(0.001f, s.x), std::max(0.001f, s.y), std::max(0.001f, s.z)); E(L).touch(); }
    return 0;
}
// turns the object (around Y) so that its forward (-Z) faces a world point
int l_lookAt(lua_State* L) {
    GameObject* o = obj(L);
    V3 t = num3(L, 2);
    if (!o || !finite3(t)) return 0;
    Engine& e = E(L);
    V3 p = mtrans(e.worldOf((size_t)e.indexOf(o->id)));
    V3 f(t.x - p.x, 0, t.z - p.z);
    if (vlen(f) < 1e-5f) return 0;
    o->rot.y = std::atan2(-f.x, -f.z) / kDeg;
    e.touch();
    return 0;
}
int l_distanceTo(lua_State* L) {
    GameObject* a = obj(L);
    Engine& e = E(L);
    if (!a) { lua_pushnumber(L, -1); return 1; }
    V3 pa = mtrans(e.worldOf((size_t)e.indexOf(a->id))), pb;
    if (lua_istable(L, 2)) {
        GameObject* b = obj(L, 2);
        if (!b) { lua_pushnumber(L, -1); return 1; }
        pb = mtrans(e.worldOf((size_t)e.indexOf(b->id)));
    } else pb = num3(L, 2);
    lua_pushnumber(L, vlen(pa - pb));
    return 1;
}
int l_getVelocity(lua_State* L) { GameObject* o = obj(L); return (o && o->rigid()) ? ret3(L, o->rigid()->vel) : 0; }
int l_setVelocity(lua_State* L) {
    GameObject* o = obj(L);
    V3 v = num3(L, 2);
    if (o && o->rigid() && finite3(v)) o->rigid()->vel = v;
    return 0;
}
int l_destroy(lua_State* L) { E(L).pendingDestroy.push_back(objId(L)); return 0; }
int l_moveTo(lua_State* L) {
    GameObject* o = obj(L);
    float x = (float)luaL_checknumber(L, 2), z = (float)luaL_checknumber(L, 3);
    if (o && o->nav() && std::isfinite(x) && std::isfinite(z)) { NavAgent* n = o->nav(); n->hasDest = true; n->dest = V3(x, 0, z); n->arrived = false; n->repath = 0; }
    return 0;
}
int l_stopAgent(lua_State* L) {
    GameObject* o = obj(L);
    if (o && o->nav()) { o->nav()->hasDest = false; o->nav()->enabled = false; o->nav()->path.clear(); }
    return 0;
}
int l_resumeAgent(lua_State* L) { GameObject* o = obj(L); if (o && o->nav()) o->nav()->enabled = true; return 0; }
int l_arrived(lua_State* L) { GameObject* o = obj(L); lua_pushboolean(L, o && o->nav() && o->nav()->arrived); return 1; }

const luaL_Reg kMethods[] = {
    {"getName", l_getName}, {"getTag", l_getTag}, {"isActive", l_isActive}, {"exists", l_exists}, {"setActive", l_setActive},
    {"getPosition", l_getPosition}, {"setPosition", l_setPosition}, {"translate", l_translate},
    {"getRotation", l_getRotation}, {"setRotation", l_setRotation}, {"getScale", l_getScale}, {"setScale", l_setScale},
    {"lookAt", l_lookAt}, {"distanceTo", l_distanceTo}, {"getVelocity", l_getVelocity}, {"setVelocity", l_setVelocity},
    {"destroy", l_destroy}, {"moveTo", l_moveTo}, {"stopAgent", l_stopAgent}, {"resumeAgent", l_resumeAgent}, {"hasArrived", l_arrived},
    {nullptr, nullptr}};

// ---- globals
int g_find(lua_State* L) {
    int id = E(L).findByName(luaL_checkstring(L, 1));
    if (id < 0) { lua_pushnil(L); return 1; }
    pushObj(L, id);
    return 1;
}
int g_findWithTag(lua_State* L) {
    int id = E(L).findByTag(luaL_checkstring(L, 1));
    if (id < 0) { lua_pushnil(L); return 1; }
    pushObj(L, id);
    return 1;
}
int g_log(lua_State* L) {
    std::string msg;
    int n = lua_gettop(L);
    for (int i = 1; i <= n; i++) {
        size_t len;
        const char* s = luaL_tolstring(L, i, &len);
        if (i > 1) msg += "  ";
        msg.append(s, len);
        lua_pop(L, 1);
    }
    if (msg.size() > 500) msg.resize(500);
    for (char& c : msg) if (c == '\n' || c == '\r') c = ' ';
    E(L).logScript(false, msg);
    return 0;
}
int g_instantiate(lua_State* L) {
    Engine& e = E(L);
    std::string name = luaL_checkstring(L, 1);
    if (name.find("..") != std::string::npos || name.find('/') != std::string::npos || name.find('\\') != std::string::npos)
        return luaL_error(L, "instantiate: invalid prefab name");
    if (name.size() < 8 || name.compare(name.size() - 8, 8, ".hprefab") != 0) name += ".hprefab";
    std::ifstream in(e.fullPath(name), std::ios::binary);
    if (!in) return luaL_error(L, "instantiate: prefab not found: %s", name.c_str());
    std::stringstream ss;
    ss << in.rdbuf();
    int id = e.instantiatePrefab(ss.str());
    if (id < 0) return luaL_error(L, "instantiate: invalid prefab: %s", name.c_str());
    if (lua_gettop(L) >= 4) {
        V3 p = num3(L, 2);
        if (finite3(p)) e.setWorldPos((size_t)e.indexOf(id), p);
    }
    pushObj(L, id);
    return 1;
}
int g_playerPos(lua_State* L) { return ret3(L, E(L).ppos); }
int g_loadable(lua_State* L) { return luaL_error(L, "loading code from files is not allowed"); }
}  // namespace

// ------------------------------------------------------------ host
ScriptHost::ScriptHost(Engine& e) : eng(e) {
    L = lua_newstate(limitedAlloc, &memUsed);
    if (!L) { eng.logScript(true, "Lua could not be started"); return; }
    lua_pushlightuserdata(L, &gHostKey);
    lua_pushlightuserdata(L, this);
    lua_rawset(L, LUA_REGISTRYINDEX);

    const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base}, {LUA_TABLIBNAME, luaopen_table}, {LUA_STRLIBNAME, luaopen_string},
                             {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8}, {LUA_COLIBNAME, luaopen_coroutine},
                             {nullptr, nullptr}};
    for (const luaL_Reg* l = libs; l->func; l++) { luaL_requiref(L, l->name, l->func, 1); lua_pop(L, 1); }
    for (const char* bad : {"dofile", "loadfile", "load", "require", "collectgarbage"}) { lua_pushnil(L); lua_setglobal(L, bad); }
    lua_pushcfunction(L, g_loadable); lua_setglobal(L, "dofile");

    luaL_newmetatable(L, kObjMeta);
    lua_newtable(L);
    luaL_setfuncs(L, kMethods, 0);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);

    lua_register(L, "find", g_find);
    lua_register(L, "findWithTag", g_findWithTag);
    lua_register(L, "log", g_log);
    lua_register(L, "instantiate", g_instantiate);
    lua_newtable(L);                                   // Player.getPosition()
    lua_pushcfunction(L, g_playerPos); lua_setfield(L, -2, "getPosition");
    lua_setglobal(L, "Player");
    lua_newtable(L); lua_setglobal(L, "Time");
    lua_newtable(L); lua_setglobal(L, "Input");
}

ScriptHost::~ScriptHost() {
    if (L) lua_close(L);
}

void ScriptHost::pushInput() {
    lua_getglobal(L, "Time");
    lua_pushnumber(L, clock); lua_setfield(L, -2, "time");
    lua_pop(L, 1);
    lua_getglobal(L, "Input");
    lua_pushnumber(L, eng.mvx); lua_setfield(L, -2, "moveX");
    lua_pushnumber(L, eng.mvy); lua_setfield(L, -2, "moveY");
    lua_pushboolean(L, eng.jumpReq); lua_setfield(L, -2, "jump");
    lua_pop(L, 1);
}

bool ScriptHost::attach(int objId, const std::string& file) {
    std::string name = file;
    if (name.empty()) return false;
    if (name.find("..") != std::string::npos || name.find('/') != std::string::npos || name.find('\\') != std::string::npos) {
        eng.logScript(true, "Script name not allowed: " + name);
        return false;
    }
    std::ifstream in(eng.fullPath(name), std::ios::binary);
    if (!in) { eng.logScript(true, "Script not found: " + name); return false; }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string src = ss.str();
    if (luaL_loadbufferx(L, src.data(), src.size(), ("@" + name).c_str(), "t") != LUA_OK) {
        eng.logScript(true, lua_tostring(L, -1) ? lua_tostring(L, -1) : "syntax error");
        lua_pop(L, 1);
        return false;
    }
    // each script instance runs in its own environment table that falls back to the shared globals
    lua_newtable(L);                                   // env
    lua_newtable(L);                                   // metatable
    lua_pushglobaltable(L);
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
    pushObj(L, objId);
    lua_setfield(L, -2, "self");
    lua_pushvalue(L, -1);
    int envRef = luaL_ref(L, LUA_REGISTRYINDEX);       // keeps env alive; stack: chunk env
    lua_setupvalue(L, -2, 1);                          // chunk's _ENV = env
    lua_sethook(L, hook, LUA_MASKCOUNT, kInstrLimit);
    int rc = lua_pcall(L, 0, 0, 0);
    lua_sethook(L, nullptr, 0, 0);
    if (rc != LUA_OK) {
        eng.logScript(true, std::string(name) + ": " + (lua_tostring(L, -1) ? lua_tostring(L, -1) : "error"));
        lua_pop(L, 1);
        luaL_unref(L, LUA_REGISTRYINDEX, envRef);
        return false;
    }
    insts.push_back({objId, envRef, false});
    return true;
}

void ScriptHost::call(Inst& in, const char* fn, bool withDt, float dt) {
    if (in.failed || !L) return;
    lua_rawgeti(L, LUA_REGISTRYINDEX, in.envRef);
    lua_getfield(L, -1, fn);
    if (!lua_isfunction(L, -1)) { lua_pop(L, 2); return; }
    int nargs = 0;
    if (withDt) { lua_pushnumber(L, dt); nargs = 1; }
    lua_sethook(L, hook, LUA_MASKCOUNT, kInstrLimit);
    int rc = lua_pcall(L, nargs, 0, 0);
    lua_sethook(L, nullptr, 0, 0);
    if (rc != LUA_OK) {
        const GameObject* o = eng.find(in.objId);
        eng.logScript(true, std::string(o ? o->name : "?") + "." + fn + ": " + (lua_tostring(L, -1) ? lua_tostring(L, -1) : "error"));
        lua_pop(L, 1);
        in.failed = true;                              // stop calling a broken script: no log spam, the rest keeps running
    }
    lua_pop(L, 1);                                     // env
}

void ScriptHost::sync() {
    if (!L) return;
    // drop instances whose object is gone (destroyed) or no longer has a Script
    for (size_t i = 0; i < insts.size();) {
        const GameObject* o = eng.find(insts[i].objId);
        if (!o || !o->script()) { luaL_unref(L, LUA_REGISTRYINDEX, insts[i].envRef); insts.erase(insts.begin() + (long)i); }
        else i++;
    }
    std::vector<int> fresh;
    for (auto& o : eng.objs) {
        if (!o.script() || o.script()->file.empty()) continue;
        bool has = false;
        for (auto& in : insts) if (in.objId == o.id) { has = true; break; }
        if (!has && !failedIds.count(o.id)) fresh.push_back(o.id);
    }
    pushInput();
    for (int id : fresh) {
        const GameObject* o = eng.find(id);
        if (!o) continue;
        if (!attach(id, o->script()->file)) { failedIds.insert(id); continue; }
        call(insts.back(), "onStart", false, 0);
    }
}

void ScriptHost::update(float dt) {
    if (!L) return;
    clock += dt;
    lua_getglobal(L, "Time");
    lua_pushnumber(L, dt); lua_setfield(L, -2, "delta");
    lua_pop(L, 1);
    pushInput();
    for (size_t i = 0; i < insts.size(); i++) {       // instances may be appended by instantiate() during the loop: indexes stay valid
        const GameObject* o = eng.find(insts[i].objId);
        if (!o || !o->active) continue;
        call(insts[i], "onUpdate", true, dt);
    }
}
