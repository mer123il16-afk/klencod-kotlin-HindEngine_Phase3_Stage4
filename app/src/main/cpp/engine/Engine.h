#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <memory>
#include <GLES3/gl3.h>
#include "MathUtil.h"
#include "Model.h"
#include "Components.h"

class ScriptHost;

// Object "kinds" used by Engine::addObject() / getType() (kept from phase 1/2 so old callers keep working)
enum { T_CUBE = 0, T_SPHERE = 1, T_PLANE = 2, T_CYLINDER = 3, T_CONE = 4, T_MODEL = 5, T_LPOINT = 6, T_LSPOT = 7,
       T_LSUN = 8, T_EMPTY = 9, T_COUNT = 10, T_PRIM = 5 };
// Tools
enum { TOOL_SELECT = 0, TOOL_MOVE = 1, TOOL_ROTATE = 2, TOOL_SCALE = 3 };
// Axis lock: 0 free, 1 X, 2 Y, 3 Z

struct Mesh {
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei count = 0;
};

struct LineBuf {
    GLuint vao = 0, vbo = 0;
    GLsizei n = 0;
};

class Engine {
public:
    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // ---------- GL (Render.cpp) ----------
    void onSurfaceCreated();
    void onSurfaceChanged(int w, int h);
    void onDrawFrame(float dt);
    std::string lastError;

    // ---------- Scene / hierarchy (Engine.cpp) ----------
    int addObject(int type, const std::string& name);              // primitives, lights, empty
    int addModelObject(const std::string& asset, const std::string& name);
    void setAssetRoot(const std::string& root);
    std::string fullPath(const std::string& asset) const { return assetRoot + "/" + asset; }
    std::vector<std::string> missingModels() const;
    void registerModel(const std::string& asset, std::shared_ptr<ModelData> md);
    void removeSelected();                                          // removes the whole subtree
    int duplicateSelected();                                        // duplicates the whole subtree
    void select(int id);
    int selected() const { return sel; }
    int count() const { return (int)objs.size(); }
    bool setParent(int id, int newParent);                          // keeps the world transform
    int parentOf(int id) const;
    bool setActive(int id, bool on);
    bool isActive(int id) const;
    void setTag(int id, const std::string& tag);
    std::string getName(int id) const;
    void setName(int id, const std::string& n);
    int typeCode(int id) const;                                     // legacy T_* code, -1 if missing
    std::vector<int> subtree(int id) const;                         // id + all descendants (depth first)
    bool isDescendant(int id, int ancestor) const;
    void clear();
    bool removeObject(int id);                                      // removes id and its children
    int findByName(const std::string& name) const;                  // first active object with this name, -1 if none
    int findByTag(const std::string& tag) const;

    // ---------- Components / inspector (SceneIO.cpp) ----------
    std::string tree() const;                                       // hierarchy lines for the UI
    std::string names() const;                                      // legacy flat list: id \t type \t name
    std::string describe(int id) const;                             // inspector description
    bool setProp(int id, int comp, const std::string& key, const std::string& value);
    bool addComponent(int id, const std::string& typeName);
    bool removeComponent(int id, const std::string& typeName);
    bool getProps(int id, float* out17) const;                      // legacy 17-float view
    bool setProps(int id, const float* in17);

    // ---------- Environment (sky / fog / exposure / bloom) ----------
    std::string describeEnv() const;
    bool setEnvProp(const std::string& key, const std::string& value);
    void setPostFx(bool on) { postFx = on; }
    std::string stats() const;                                      // "drawn,culled,lod" of the last frame

    // ---------- Scene files / prefabs (SceneIO.cpp) ----------
    std::string serialize() const;
    bool deserialize(const std::string& s, bool applyCam);
    std::string savePrefab(int id) const;
    int instantiatePrefab(const std::string& data);

    // ---------- Interaction ----------
    int pick(float x, float y);
    bool beginDrag(float x, float y);
    void drag(float x, float y, float dx, float dy);
    void endDrag();
    void orbit(float dx, float dy);
    void pan(float dx, float dy);
    void zoom(float f);
    void focusSelected();
    void setTool(int t) { tool = t; }
    void setAxis(int a) { axis = a; }
    void setOptions(bool g, bool f) { showGrid = g; fogOn = f; }
    void setQuality(int shadowRes, int maxTex) { shadowRes_ = shadowRes; maxTexSize = maxTex; }

    // ---------- Physics / animation / audio (Physics.cpp) - all run in Play mode ----------
    struct AudioVoice { int id; std::string clip; float left, right; bool loop; };
    std::vector<AudioVoice> audioVoices() const;                    // gain + stereo pan per AudioSource (3D attenuation)
    std::string audioState() const;                                 // "id \t clip \t left \t right \t loop" lines
    bool animAddKey(int id, float t);                               // records the object's current transform as a key
    bool animClear(int id);
    // AI / navigation (Nav.cpp): grid A* around colliders. Positions are world space, path is on the XZ plane.
    bool findPath(const V3& from, const V3& to, float radius, const std::vector<int>& ignore, std::vector<V3>& out) const;
    void updateAgents(float dt);
    // scripting (ScriptHost.cpp)
    void logScript(bool error, const std::string& msg);
    std::string takeScriptLog();                                    // "I:msg" / "E:msg" lines since the last call
    void flushDestroy();
    std::vector<int> pendingDestroy;
    std::string scriptLog;
    std::unique_ptr<ScriptHost> scripts;
    void stepPhysics(float dt);
    void updateAnimators(float dt);
    void setWorldPos(size_t i, const V3& wp);

    // ---------- Play mode ----------
    void setPlay(bool on);
    void moveInput(float x, float y) { mvx = x; mvy = y; }
    void look(float dx, float dy);
    void jump() { jumpReq = true; }
    void updatePlay(float dt);

    // ---------- helpers ----------
    GameObject* find(int id);
    const GameObject* find(int id) const;
    int indexOf(int id) const;                  // -1 if missing
    void touch() { dirty = true; }              // call after editing objs / transforms directly
    void ensureWorld() const;                   // refresh world matrices + "active in hierarchy"
    const M4& worldOf(size_t i) const { ensureWorld(); return world[i]; }
    bool liveAt(size_t i) const { ensureWorld(); return live[i] != 0; }
    void camBasis(V3& eye, V3& f, V3& r, V3& u) const;
    bool rayFromScreen(float x, float y, V3& o, V3& d) const;
    bool rayObj(size_t i, const V3& o, const V3& d, float& t) const;
    bool localBounds(const GameObject& o, V3& c, V3& h) const;      // pick / render bounds in local space
    bool colliderBox(size_t i, V3& wc, V3& we) const;               // world AABB centre / half extents of the collider
    bool worldBounds(size_t i, V3& mn, V3& mx) const;
    int playerIndex() const;
    static V3 halfOf(int meshKind);
    static V3 lightDirOf(const M4& w) { return vnorm(xformDir(w, V3(0, -1, 0))); }

    // state
    std::vector<GameObject> objs;
    Environment env;
    bool postFx = true;                         // allowed by the quality level (bloom needs it)
    bool postFxOk = true;                       // false if the device could not create the off-screen targets
    std::string lastWarning, glInfo;
    int statDrawn = 0, statCulled = 0, statLod = 0;
    int sel = -1, nextId = 1;
    int tool = TOOL_SELECT, axis = 0;
    bool showGrid = true, fogOn = false;
    // editor camera
    float yaw = 35, pitch = 25, dist = 12, fov = 60;
    V3 target{0, 0.5f, 0};
    int vw = 1, vh = 1;
    // drag
    bool dragging = false;
    V3 dragN, dragP, lastHit;
    // play
    bool play = false, onGround = false, jumpReq = false;
    V3 ppos;
    float pyaw = 0, ppitch = 0, pvy = 0, mvx = 0, mvy = 0;
    float pSpeed = 4.5f, pJump = 5.5f, pGrav = 14.0f, pEye = 1.65f, pRadius = 0.3f, pHeight = 1.8f;
    std::string playBackup;                     // whole scene before Play: scripts / physics / AI never change the saved scene
    float physAcc = 0;
    int pObjId = -1;                            // object holding the PlayerController (hidden + not solid in play)

    // models / assets
    std::string assetRoot;
    std::map<std::string, std::shared_ptr<ModelData>> models;
    std::vector<std::shared_ptr<ModelData>> trash;   // freed on the GL thread
    std::string modelError;
    int maxTexSize = 1024;
    int shadowRes_ = 1024;

    // cached hierarchy data (rebuilt lazily)
    mutable bool dirty = true;
    mutable std::unordered_map<int, size_t> idx;
    mutable std::vector<M4> world;
    mutable std::vector<char> live;

    // GL resources
    bool glOk = false;
    Mesh meshes[T_PRIM], lodMeshes[T_PRIM];
    GLuint sceneFbo = 0, sceneTex = 0, sceneDepth = 0, bloomFbo[2] = {0, 0}, bloomTex[2] = {0, 0};
    int ppW = 0, ppH = 0;
    GLuint progBright = 0, progBlur = 0, progComp = 0;
    GLint brTex = -1, brThr = -1, blTex = -1, blDir = -1, coScene = -1, coBloom = -1, coInt = -1;
    GLuint progShadow = 0, shadowFbo = 0, shadowTex = 0, whiteTex = 0;
    int shadowAlloc = 0;
    GLint shVP = -1, shModel = -1;
    GLuint progObj = 0, progLine = 0, progSky = 0, dummyVao = 0;
    LineBuf gridMinor, gridMajor, axisX, axisZ;
    struct {
        GLint vp, model, nrm, cam, albedo, metal, rough, lightDir, lightCol, skyTop, skyBot,
            sel, fogDen, fogCol, checker, unlit, alpha, hasTex, normScale, emis, nL, lPos, lCol, lDir,
            lInner, lightVP, shadowOn, shadowTexel, baseA, exposure, ambient;
    } U;
    GLint lineVP = -1, lineCol = -1;
    GLint skyF = -1, skyR = -1, skyU = -1, skyTH = -1, skyAsp = -1, skyTop = -1, skyBot = -1,
          skySun = -1;

private:
    int cloneSubtree(int root, int newParent, std::map<int, int>& idMap);
    void resolveWorld(size_t i, std::vector<char>& state) const;
};
