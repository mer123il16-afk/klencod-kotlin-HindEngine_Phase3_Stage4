#pragma once
// HIND ENGINE - Lua scripting host (Lua 5.4). Sandboxed: only base/table/string/math/utf8/coroutine libraries, no file or
// OS access, an instruction limit per call and a memory cap. Scripts see the engine through the small API in ScriptHost.cpp.
#include <string>
#include <vector>
#include <set>

class Engine;
struct lua_State;

class ScriptHost {
public:
    explicit ScriptHost(Engine& e);
    ~ScriptHost();
    ScriptHost(const ScriptHost&) = delete;
    ScriptHost& operator=(const ScriptHost&) = delete;

    void sync();               // attach scripts of objects that don't have an instance yet (runs onStart), drop dead ones
    void update(float dt);     // onUpdate(dt) on every running instance
    bool ok() const { return L != nullptr; }

private:
    struct Inst { int objId; int envRef; bool failed; };
    Engine& eng;
    lua_State* L = nullptr;
    std::vector<Inst> insts;
    std::set<int> failedIds;   // objects whose script failed to load: not retried every frame
    double clock = 0;
    size_t memUsed = 0;
    friend struct HostAccess;

    bool attach(int objId, const std::string& file);
    void call(Inst& in, const char* fn, bool withDt, float dt);
    void pushInput();
public:
    size_t* memCounter() { return &memUsed; }
};
