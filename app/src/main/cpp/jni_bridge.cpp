// JNI bridge: Kotlin object com.hindstudio.hindengine.Native  <->  Engine
// All entry points take the engine lock, so they are safe to call from the UI thread, the GL thread and workers.
#include <jni.h>
#include <mutex>
#include <string>
#include <vector>
#include "Engine.h"

static Engine* G = nullptr;
static std::mutex M;
#define LOCK std::lock_guard<std::mutex> lk(M); if (!G) G = new Engine();
#define FN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_hindstudio_hindengine_Native_##name

static jbyteArray toBytes(JNIEnv* e, const std::string& s) {
    jbyteArray a = e->NewByteArray((jsize)s.size());
    if (a && !s.empty()) e->SetByteArrayRegion(a, 0, (jsize)s.size(), (const jbyte*)s.data());
    return a;
}
static std::string fromBytes(JNIEnv* e, jbyteArray a) {
    if (!a) return std::string();
    jsize n = e->GetArrayLength(a);
    std::string s((size_t)n, '\0');
    if (n) e->GetByteArrayRegion(a, 0, n, (jbyte*)&s[0]);
    return s;
}

FN(void, create)(JNIEnv*, jobject) { LOCK }
FN(void, surfaceCreated)(JNIEnv*, jobject) { LOCK G->onSurfaceCreated(); }
FN(void, surfaceChanged)(JNIEnv*, jobject, jint w, jint h) { LOCK G->onSurfaceChanged(w, h); }
FN(void, draw)(JNIEnv*, jobject, jfloat dt) { LOCK G->onDrawFrame(dt); }
FN(jbyteArray, getError)(JNIEnv* e, jobject) { LOCK return toBytes(e, G->lastError); }

FN(jint, add)(JNIEnv* e, jobject, jint type, jbyteArray name) { LOCK return G->addObject(type, fromBytes(e, name)); }
FN(void, removeSelected)(JNIEnv*, jobject) { LOCK G->removeSelected(); }
FN(jint, duplicateSelected)(JNIEnv*, jobject) { LOCK return G->duplicateSelected(); }
FN(void, select)(JNIEnv*, jobject, jint id) { LOCK G->select(id); }
FN(jint, getSelected)(JNIEnv*, jobject) { LOCK return G->selected(); }
FN(jint, count)(JNIEnv*, jobject) { LOCK return G->count(); }
FN(jbyteArray, getNames)(JNIEnv* e, jobject) { LOCK return toBytes(e, G->names()); }
FN(jbyteArray, getName)(JNIEnv* e, jobject, jint id) { LOCK return toBytes(e, G->getName(id)); }
FN(void, setName)(JNIEnv* e, jobject, jint id, jbyteArray n) { LOCK G->setName(id, fromBytes(e, n)); }

FN(jfloatArray, getProps)(JNIEnv* e, jobject, jint id) {
    LOCK
    float p[17];
    if (!G->getProps(id, p)) return nullptr;
    jfloatArray a = e->NewFloatArray(17);
    if (a) e->SetFloatArrayRegion(a, 0, 17, p);
    return a;
}
FN(void, setProps)(JNIEnv* e, jobject, jint id, jfloatArray arr) {
    LOCK
    if (!arr || e->GetArrayLength(arr) < 17) return;
    float p[17];
    e->GetFloatArrayRegion(arr, 0, 17, p);
    G->setProps(id, p);
}

FN(jbyteArray, serialize)(JNIEnv* e, jobject) { LOCK return toBytes(e, G->serialize()); }
FN(jboolean, deserialize)(JNIEnv* e, jobject, jbyteArray b, jboolean cam) {
    LOCK return G->deserialize(fromBytes(e, b), cam == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
FN(void, clear)(JNIEnv*, jobject) { LOCK G->clear(); }

FN(jint, pick)(JNIEnv*, jobject, jfloat x, jfloat y) { LOCK return G->pick(x, y); }
FN(jboolean, beginDrag)(JNIEnv*, jobject, jfloat x, jfloat y) { LOCK return G->beginDrag(x, y) ? JNI_TRUE : JNI_FALSE; }
FN(void, drag)(JNIEnv*, jobject, jfloat x, jfloat y, jfloat dx, jfloat dy) { LOCK G->drag(x, y, dx, dy); }
FN(void, endDrag)(JNIEnv*, jobject) { LOCK G->endDrag(); }
FN(void, orbit)(JNIEnv*, jobject, jfloat dx, jfloat dy) { LOCK G->orbit(dx, dy); }
FN(void, pan)(JNIEnv*, jobject, jfloat dx, jfloat dy) { LOCK G->pan(dx, dy); }
FN(void, zoom)(JNIEnv*, jobject, jfloat f) { LOCK G->zoom(f); }
FN(void, setTool)(JNIEnv*, jobject, jint t) { LOCK G->setTool(t); }
FN(void, setAxis)(JNIEnv*, jobject, jint a) { LOCK G->setAxis(a); }
FN(void, setOptions)(JNIEnv*, jobject, jboolean g, jboolean f) { LOCK G->setOptions(g == JNI_TRUE, f == JNI_TRUE); }

FN(void, setPlay)(JNIEnv*, jobject, jboolean on) { LOCK G->setPlay(on == JNI_TRUE); }
FN(void, moveInput)(JNIEnv*, jobject, jfloat x, jfloat y) { LOCK G->moveInput(x, y); }
FN(void, look)(JNIEnv*, jobject, jfloat dx, jfloat dy) { LOCK G->look(dx, dy); }
FN(void, jump)(JNIEnv*, jobject) { LOCK G->jump(); }

// ---------------- assets / models ----------------
FN(jint, getType)(JNIEnv*, jobject, jint id) { LOCK return G->typeCode(id); }
FN(void, setAssetRoot)(JNIEnv* e, jobject, jbyteArray root) { std::string r = fromBytes(e, root); LOCK G->setAssetRoot(r); }
FN(void, setQuality)(JNIEnv*, jobject, jint shadowRes, jint maxTex) { LOCK G->setQuality(shadowRes, maxTex); }
FN(jbyteArray, getModelError)(JNIEnv* e, jobject) { LOCK std::string s = G->modelError; G->modelError.clear(); return toBytes(e, s); }

// Parses a model WITHOUT holding the engine lock (the render thread keeps running), then registers it.
static bool loadModelKey(const std::string& asset) {
    std::string path; int maxTex;
    { LOCK if (G->models.count(asset)) return true; path = G->fullPath(asset); maxTex = G->maxTexSize; }
    std::string err;
    std::shared_ptr<ModelData> md = parseModel(path, maxTex, err);
    LOCK
    if (!md) { G->modelError += asset + ": " + err + "\n"; return false; }
    G->registerModel(asset, md);
    return true;
}

FN(jint, addModel)(JNIEnv* e, jobject, jbyteArray asset, jbyteArray name) {
    std::string a = fromBytes(e, asset), n = fromBytes(e, name);
    if (!loadModelKey(a)) return -1;
    LOCK return G->addModelObject(a, n);
}

// Loads every model referenced by the current scene that is not in memory. Returns number of failures.
FN(jint, preloadModels)(JNIEnv*, jobject) {
    std::vector<std::string> miss;
    { LOCK miss = G->missingModels(); }
    int bad = 0;
    for (auto& a : miss) if (!loadModelKey(a)) bad++;
    return bad;
}

// ---------------- stage 1 (phase 3): hierarchy, components, prefabs ----------------
FN(jbyteArray, getTree)(JNIEnv* e, jobject) { LOCK return toBytes(e, G->tree()); }
FN(jbyteArray, describe)(JNIEnv* e, jobject, jint id) { LOCK return toBytes(e, G->describe(id)); }
FN(jboolean, setProp)(JNIEnv* e, jobject, jint id, jint comp, jbyteArray key, jbyteArray val) {
    std::string k = fromBytes(e, key), v = fromBytes(e, val);
    LOCK return G->setProp(id, comp, k, v) ? JNI_TRUE : JNI_FALSE;
}
FN(jboolean, addComponent)(JNIEnv* e, jobject, jint id, jbyteArray type) {
    std::string t = fromBytes(e, type);
    LOCK return G->addComponent(id, t) ? JNI_TRUE : JNI_FALSE;
}
FN(jboolean, removeComponent)(JNIEnv* e, jobject, jint id, jbyteArray type) {
    std::string t = fromBytes(e, type);
    LOCK return G->removeComponent(id, t) ? JNI_TRUE : JNI_FALSE;
}
FN(jboolean, setActive)(JNIEnv*, jobject, jint id, jboolean on) { LOCK return G->setActive(id, on == JNI_TRUE) ? JNI_TRUE : JNI_FALSE; }
FN(jboolean, isActive)(JNIEnv*, jobject, jint id) { LOCK return G->isActive(id) ? JNI_TRUE : JNI_FALSE; }
FN(void, setTag)(JNIEnv* e, jobject, jint id, jbyteArray tag) { std::string t = fromBytes(e, tag); LOCK G->setTag(id, t); }
FN(jboolean, setParent)(JNIEnv*, jobject, jint id, jint parent) { LOCK return G->setParent(id, parent) ? JNI_TRUE : JNI_FALSE; }
FN(jint, getParent)(JNIEnv*, jobject, jint id) { LOCK return G->parentOf(id); }
FN(jbyteArray, savePrefab)(JNIEnv* e, jobject, jint id) { LOCK return toBytes(e, G->savePrefab(id)); }
FN(jint, instantiatePrefab)(JNIEnv* e, jobject, jbyteArray data) {
    std::string d = fromBytes(e, data);
    LOCK return G->instantiatePrefab(d);
}
FN(void, focusSelected)(JNIEnv*, jobject) { LOCK G->focusSelected(); }

// ---------------- stage 2 (phase 3): environment, post-processing, device info ----------------
FN(jbyteArray, describeEnv)(JNIEnv* e, jobject) { LOCK return toBytes(e, G->describeEnv()); }
FN(jboolean, setEnvProp)(JNIEnv* e, jobject, jbyteArray key, jbyteArray val) {
    std::string k = fromBytes(e, key), v = fromBytes(e, val);
    LOCK return G->setEnvProp(k, v) ? JNI_TRUE : JNI_FALSE;
}
FN(void, setPostFx)(JNIEnv*, jobject, jboolean on) { LOCK G->setPostFx(on == JNI_TRUE); }
FN(jbyteArray, getGlInfo)(JNIEnv* e, jobject) { LOCK return toBytes(e, G->glInfo); }
FN(jbyteArray, getStats)(JNIEnv* e, jobject) { LOCK return toBytes(e, G->stats()); }
FN(jbyteArray, takeWarning)(JNIEnv* e, jobject) { LOCK std::string s = G->lastWarning; G->lastWarning.clear(); return toBytes(e, s); }

// ---------------- stage 3 (phase 3): animation + audio ----------------
FN(jboolean, animAddKey)(JNIEnv*, jobject, jint id, jfloat t) { LOCK return G->animAddKey(id, t) ? JNI_TRUE : JNI_FALSE; }
FN(jboolean, animClear)(JNIEnv*, jobject, jint id) { LOCK return G->animClear(id) ? JNI_TRUE : JNI_FALSE; }
FN(jbyteArray, getAudio)(JNIEnv* e, jobject) { LOCK return toBytes(e, G->audioState()); }

// ---------------- stage 4 (phase 3): scripting log ----------------
FN(jbyteArray, takeScriptLog)(JNIEnv* e, jobject) { LOCK return toBytes(e, G->takeScriptLog()); }
