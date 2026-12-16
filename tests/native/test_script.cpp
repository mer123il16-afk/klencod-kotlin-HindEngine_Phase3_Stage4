// Tests of the Lua scripting host and of AI navigation (A* + NavAgent).
#include "Engine.h"
#include "test_common.h"
#include <fstream>
#include <cstdlib>
#include <sys/stat.h>

static V3 wp(Engine& e, int id) { return mtrans(e.worldOf((size_t)e.indexOf(id))); }
static bool has(const std::string& s, const std::string& sub) { return s.find(sub) != std::string::npos; }
static void steps(Engine& e, int n) { for (int i = 0; i < n; i++) e.updatePlay(1.0f / 60); }
static const char* kDir = "/tmp/hind_script_assets";

static void writeFile(const std::string& name, const std::string& text) {
    std::ofstream f(std::string(kDir) + "/" + name, std::ios::binary);
    f << text;
}
static int withScript(Engine& e, const std::string& file, V3 pos = V3(0, 0.5f, 0), const char* name = "Obj") {
    int id = e.addObject(T_CUBE, name);
    e.find(id)->pos = pos; e.touch();
    e.addComponent(id, "Script");
    e.setProp(id, 3, "file", file);                      // MeshRenderer(1) BoxCollider(2) Script(3)
    return id;
}

static void testScripts() {
    SECTION("scripting (Lua)");
    mkdir(kDir, 0755);
    {
        Engine e;
        e.setAssetRoot(kDir);
        writeFile("mover.lua", "local started = 0\nfunction onStart() started = 1; log('hello', 42) end\nfunction onUpdate(dt) self:translate(2*dt, 0, 0) end\n");
        int a = withScript(e, "mover.lua");
        std::string before = e.serialize();
        e.setPlay(true);
        steps(e, 60);
        CHECK(has(e.takeScriptLog(), "I:hello  42\n"));
        CHECK(e.takeScriptLog().empty());                // log is consumed
        CHECK_NEAR(wp(e, a).x, 2, 0.1);                   // 2 units/s for one second
        CHECK(e.serialize() == before);                   // saving during Play stores the original scene
        e.setPlay(false);
        CHECK_NEAR(wp(e, a).x, 0, 1e-5);
        CHECK(e.serialize() == before);
    }
    {   // world API: find, tags, distance, rotation, scale, active, velocity, Time, Input, Player
        Engine e;
        e.setAssetRoot(kDir);
        writeFile("api.lua", R"(
local t = find("Target")
log(t:getName(), t:getTag(), t:exists(), find("Nope") == nil)
log(self:distanceTo(t), self:distanceTo(0, 0.5, 5))
self:setRotation(0, 45, 0); self:setScale(2, 3, 4)
log(self:getRotation()); log(self:getScale())
t:setActive(false)
log(t:isActive(), findWithTag("Boss") ~= nil)
self:lookAt(10, 0, 0)
log(string.format("%.1f", select(2, self:getRotation())))
function onUpdate(dt) log(string.format("%.3f", Time.delta), Input.moveX, Input.moveY, Input.jump); log(Player.getPosition()); self:setVelocity(0, 9, 0) end
)");
        int a = withScript(e, "api.lua");
        int t = e.addObject(T_CUBE, "Target");
        e.find(t)->pos = V3(3, 0.5f, 4); e.setTag(t, "Boss"); e.touch();
        e.addComponent(a, "Rigidbody");
        e.setPlay(true);
        e.ppos = V3(1, 2, 3);
        e.moveInput(0.5f, -1); e.jump();
        steps(e, 1);
        std::string log = e.takeScriptLog();
        CHECK(has(log, "I:Target  Boss  true  true\n"));
        CHECK(has(log, "I:5.0  5.0\n"));                  // sqrt(3^2+4^2)=5 to Target, 5 to (0,0.5,5); Lua prints floats with .0
        CHECK(has(log, "I:0.0  45.0  0.0\n"));
        CHECK(has(log, "I:2.0  3.0  4.0\n"));
        CHECK(has(log, "I:false  false\n"));                // an inactive object can no longer be found
        CHECK(has(log, "I:-90.0\n"));                     // facing +X: yaw -90 with -Z forward
        CHECK(has(log, "I:1.0  2.0  3.0\n") || has(log, "I:1.0  2.0  "));   // Player position (y falls a little during the first frame)
        CHECK(has(log, "I:0.017  0.5  -1.0  true\n"));
        CHECK(e.find(t)->active == false);
        CHECK(e.find(a)->rigid()->vel.y > 5);             // setVelocity reached the Rigidbody
        e.setPlay(false);
        CHECK(e.find(t)->active);                         // restored
    }
    {   // destroy + instantiate + objects with scripts created at run time
        Engine e;
        e.setAssetRoot(kDir);
        writeFile("spawned.lua", "function onStart() log('spawned alive') end\n");
        int proto = withScript(e, "spawned.lua", V3(0, 0.5f, 0), "Proto");
        e.select(proto);
        std::string pf = e.savePrefab(proto);
        writeFile("Bullet.hprefab", pf);
        e.removeSelected();
        writeFile("spawner.lua", "local n = 0\nfunction onUpdate(dt) n = n + 1; if n == 2 then local b = instantiate('Bullet', 5, 1, 5); log('made', b:getName()) end\nif n == 4 then find('victim'):destroy() end end\n");
        int sp = withScript(e, "spawner.lua", V3(0, 0.5f, 0), "Spawner");
        int victim = e.addObject(T_CUBE, "victim");
        (void)sp; (void)victim;
        int before = e.count();
        e.setPlay(true);
        steps(e, 6);
        std::string log = e.takeScriptLog();
        CHECK(has(log, "I:made  Proto\n"));
        CHECK(has(log, "I:spawned alive\n"));             // onStart ran for the object created during Play
        CHECK(e.findByName("victim") < 0);
        CHECK(e.findByName("Proto") > 0);
        CHECK_NEAR(wp(e, e.findByName("Proto")).x, 5, 1e-3);
        e.setPlay(false);
        CHECK(e.count() == before);                       // spawned object gone, destroyed object back
        CHECK(e.findByName("victim") > 0 && e.findByName("Proto") < 0);
        // bad prefab names are refused
        writeFile("evil.lua", "function onStart() instantiate('../secret') end\n");
        withScript(e, "evil.lua", V3(1, 0.5f, 1), "Evil");
        e.setPlay(true); steps(e, 1);
        CHECK(has(e.takeScriptLog(), "E:Evil.onStart: "));
        e.setPlay(false);
    }
    {   // errors never crash the engine and never spam
        Engine e;
        e.setAssetRoot(kDir);
        writeFile("syntax.lua", "function onUpdate( \n");
        writeFile("runtime.lua", "function onUpdate(dt) local x = nil; x.y = 1 end\n");
        writeFile("good.lua", "function onUpdate(dt) self:translate(1,0,0) end\n");
        withScript(e, "syntax.lua", V3(0, 0.5f, 0), "S");
        withScript(e, "runtime.lua", V3(0, 0.5f, 3), "R");
        int g = withScript(e, "good.lua", V3(0, 0.5f, 6), "G");
        withScript(e, "missing.lua", V3(0, 0.5f, 9), "M");
        withScript(e, "../escape.lua", V3(0, 0.5f, 12), "X");
        e.setPlay(true);
        steps(e, 30);
        std::string log = e.takeScriptLog();
        CHECK(has(log, "E:syntax.lua:"));
        CHECK(has(log, "E:R.onUpdate: runtime.lua:1:"));
        CHECK(has(log, "E:Script not found: missing.lua"));
        CHECK(has(log, "E:Script name not allowed: ../escape.lua"));
        size_t count = 0, pos = 0;
        while ((pos = log.find("R.onUpdate", pos)) != std::string::npos) { count++; pos++; }
        CHECK(count == 1);                                 // a failing script is reported once, then skipped
        steps(e, 30);
        CHECK(e.takeScriptLog().empty());                  // not retried every frame
        CHECK_NEAR(wp(e, g).x, 60, 0.5);                  // the healthy script kept running: 1 unit per frame * 60 frames
        e.setPlay(false);
    }
    {   // sandbox + limits
        Engine e;
        e.setAssetRoot(kDir);
        writeFile("hack.lua", "log(os == nil, io == nil, require == nil, load == nil, loadfile == nil, debug == nil, package == nil, collectgarbage == nil)\nlocal ok, err = pcall(function() dofile('x') end)\nlog(ok, err)\n");
        withScript(e, "hack.lua", V3(0, 0.5f, 0), "H");
        e.setPlay(true); steps(e, 1);
        std::string log = e.takeScriptLog();
        CHECK(has(log, "I:true  true  true  true  true  true  true  true\n"));
        CHECK(has(log, "I:false  loading code from files is not allowed\n") || has(log, "loading code from files is not allowed"));
        e.setPlay(false);
        writeFile("loop.lua", "function onUpdate(dt) while true do end end\n");
        writeFile("fine.lua", "function onUpdate(dt) self:translate(0,0,1) end\n");
        withScript(e, "loop.lua", V3(0, 0.5f, 0), "L");
        int f = withScript(e, "fine.lua", V3(5, 0.5f, 5), "F");
        e.setPlay(true); steps(e, 3);
        CHECK(has(e.takeScriptLog(), "instruction limit"));
        CHECK(wp(e, f).z > 5.0f);                          // the engine survived the infinite loop and kept going
        e.setPlay(false);
        writeFile("mem.lua", "function onStart() local t = {} while true do t[#t+1] = string.rep('x', 1000000) end end\n");
        withScript(e, "mem.lua", V3(0, 0.5f, 9), "Mem");
        e.setPlay(true); steps(e, 1);
        CHECK(has(e.takeScriptLog(), "not enough memory"));
        e.setPlay(false);
    }
    {   // two objects sharing one script file keep separate state; save/load keeps the component
        Engine e;
        e.setAssetRoot(kDir);
        writeFile("counter.lua", "local n = 0\nfunction onUpdate(dt) n = n + 1; if n == 3 then log(self:getName(), n) end end\n");
        withScript(e, "counter.lua", V3(0, 0.5f, 0), "One");
        withScript(e, "counter.lua", V3(2, 0.5f, 0), "Two");
        Engine f;
        f.setAssetRoot(kDir);
        CHECK(f.deserialize(e.serialize(), false));
        CHECK(f.find(1)->script() && f.find(1)->script()->file == "counter.lua");
        f.setPlay(true); steps(f, 5);
        std::string log = f.takeScriptLog();
        CHECK(has(log, "I:One  3\n") && has(log, "I:Two  3\n"));
        f.setPlay(false);
        // inactive objects don't run
        f.setActive(1, false);
        f.setPlay(true); steps(f, 5);
        log = f.takeScriptLog();
        CHECK(!has(log, "One") && has(log, "Two"));
        f.setPlay(false);
    }
}

static bool insideInflated(const V3& p, const V3& c, const V3& e, float r) {
    return std::fabs(p.x - c.x) < e.x + r - 1e-3f && std::fabs(p.z - c.z) < e.z + r - 1e-3f;
}

static void testNav() {
    SECTION("navigation / AI");
    std::vector<V3> path;
    {
        Engine e;
        CHECK(e.findPath(V3(0, 0, 0), V3(10, 0, 0), 0.4f, {}, path));
        CHECK(path.size() == 2 && path.front().x == 0 && std::fabs(path.back().x - 10) < 1e-4);   // open ground: straight line
    }
    {   // a wall in the way
        Engine e;
        int w = e.addObject(T_CUBE, "Wall");
        e.find(w)->pos = V3(0, 1, 0); e.find(w)->scl = V3(10, 2, 0.5f); e.touch();
        CHECK(e.findPath(V3(0, 0, -4), V3(0, 0, 4), 0.4f, {}, path));
        CHECK(path.size() >= 3);
        bool bad = false;
        for (size_t i = 0; i + 1 < path.size(); i++)             // no segment may cross the (inflated) wall
            for (int k = 0; k <= 40; k++) {
                V3 p = path[i] + (path[i + 1] - path[i]) * (k / 40.0f);
                if (insideInflated(p, V3(0, 1, 0), V3(5, 1, 0.25f), 0.4f)) bad = true;
            }
        CHECK(!bad);
        float maxX = 0;
        for (auto& p : path) maxX = std::max(maxX, std::fabs(p.x));
        CHECK(maxX >= 5.3f);                                      // it walks round the end of the wall
        float len = 0;
        for (size_t i = 0; i + 1 < path.size(); i++) len += vlen(path[i + 1] - path[i]);
        CHECK(len < 8 + 2 * 6.5f);                                // and not an absurd detour
        // the target's own collider doesn't block reaching it
        int t = e.addObject(T_CUBE, "T");
        e.find(t)->pos = V3(0, 0.5f, 4); e.touch();
        CHECK(e.findPath(V3(0, 0, -4), V3(0, 0, 4), 0.4f, {t}, path));
        CHECK(std::fabs(path.back().z - 4) < 1e-3f);
        // low obstacles can be stepped over, tall ones block
        int low = e.addObject(T_CUBE, "Low");
        e.find(low)->pos = V3(20, 0.1f, 0); e.find(low)->scl = V3(1, 0.2f, 10); e.touch();
        CHECK(e.findPath(V3(15, 0, 0), V3(25, 0, 0), 0.4f, {}, path) && path.size() == 2);
    }
    {   // a fully enclosed goal cannot be reached
        Engine e;
        const V3 pos[4] = {V3(0, 1, 3), V3(0, 1, -3), V3(3, 1, 0), V3(-3, 1, 0)};
        const V3 scl[4] = {V3(7, 2, 1), V3(7, 2, 1), V3(1, 2, 7), V3(1, 2, 7)};
        for (int i = 0; i < 4; i++) { int w = e.addObject(T_CUBE, "W"); e.find(w)->pos = pos[i]; e.find(w)->scl = scl[i]; }
        e.touch();
        CHECK(!e.findPath(V3(10, 0, 10), V3(0, 0, 0), 0.4f, {}, path));
        CHECK(path.empty());
    }
    {   // agent walks to a named target around a wall, never entering the wall
        Engine e;
        int w = e.addObject(T_CUBE, "Wall");
        e.find(w)->pos = V3(0, 1, 0); e.find(w)->scl = V3(8, 2, 0.5f); e.touch();
        int goal = e.addObject(T_CUBE, "Goal");
        e.find(goal)->pos = V3(0, 0.5f, 5); e.touch();
        int ag = e.addObject(T_CUBE, "Agent");
        e.find(ag)->pos = V3(0, 0.5f, -5); e.find(ag)->scl = V3(0.6f, 1, 0.6f); e.touch();
        CHECK(e.addComponent(ag, "NavAgent"));
        CHECK(e.setProp(ag, 3, "target", "Goal"));
        CHECK(e.setProp(ag, 3, "speed", "4"));
        std::string d = e.describe(ag);
        CHECK(has(d, "COMP\t3\tNavAgent\t1") && has(d, "P\ttarget\ts\tGoal\t0\t0\trw"));
        e.setPlay(true);
        bool crossed = false;
        for (int i = 0; i < 60 * 8; i++) {
            e.updatePlay(1.0f / 60);
            V3 p = wp(e, ag);
            if (insideInflated(p, V3(0, 1, 0), V3(4, 1, 0.25f), 0.0f)) crossed = true;
        }
        CHECK(!crossed);
        V3 p = wp(e, ag);
        CHECK(std::sqrt((p.x) * (p.x) + (p.z - 5) * (p.z - 5)) <= 0.8f);   // within stopping distance (+ tolerance)
        CHECK(e.find(ag)->nav()->arrived);
        e.setPlay(false);
        CHECK_NEAR(wp(e, ag).z, -5, 1e-4);                                  // restored after Play
    }
    {   // chase the Player; stop/resume; missing target; Lua moveTo; physics-driven agent
        Engine e;
        e.setAssetRoot(kDir);
        int ag = e.addObject(T_CUBE, "Chaser");
        e.find(ag)->pos = V3(-6, 0.5f, 0); e.touch();
        e.addComponent(ag, "NavAgent");
        int ghost = e.addObject(T_CUBE, "Lost");
        e.find(ghost)->pos = V3(6, 0.5f, 6); e.touch();
        e.addComponent(ghost, "NavAgent");
        e.setProp(ghost, 3, "target", "Nobody");
        e.setPlay(true);
        e.ppos = V3(6, 0, 0);
        steps(e, 60 * 5);
        CHECK(wp(e, ag).x > 4);                            // followed the Player
        CHECK_NEAR(wp(e, ghost).x, 6, 1e-4);               // unknown target: stays
        e.ppos = V3(-6, 0, 0);
        steps(e, 60 * 5);
        CHECK(wp(e, ag).x < -4);                           // follows when the Player moves
        e.setPlay(false);
        e.setProp(ag, 3, "enabled", "0");
        e.setPlay(true); e.ppos = V3(6, 0, 0); steps(e, 60);
        CHECK_NEAR(wp(e, ag).x, -6, 1e-4);                 // disabled agents don't move
        e.setPlay(false);
        // Lua control
        e.setProp(ag, 3, "enabled", "1");
        writeFile("agent.lua", "function onStart() self:moveTo(0, 8) end\nfunction onUpdate(dt) if self:hasArrived() then log('arrived') self:stopAgent() end end\n");
        e.addComponent(ag, "Script");
        e.setProp(ag, 4, "file", "agent.lua");
        e.setPlay(true); e.ppos = V3(50, 0, 50);
        steps(e, 60 * 8);
        CHECK(has(e.takeScriptLog(), "I:arrived\n"));
        CHECK(std::fabs(wp(e, ag).z - 8) < 1.0f && std::fabs(wp(e, ag).x) < 1.0f);
        e.setPlay(false);
        // agent with a dynamic Rigidbody: velocity driven, gravity still applies, still arrives
        Engine r;
        int a2 = r.addObject(T_CUBE, "Rb");
        r.find(a2)->pos = V3(0, 0.5f, 0); r.touch();
        r.addComponent(a2, "NavAgent"); r.addComponent(a2, "Rigidbody");
        r.setPlay(true); r.ppos = V3(8, 0, 0);
        steps(r, 60 * 6);
        CHECK(wp(r, a2).x > 6 && std::fabs(wp(r, a2).y - 0.5f) < 0.05f);
        r.setPlay(false);
    }
}

void runScriptTests() {
    testScripts();
    testNav();
}
