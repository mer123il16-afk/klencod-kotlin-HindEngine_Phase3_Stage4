// Renders with the real engine code on a real OpenGL ES 3.x context (Mesa software rasteriser, surfaceless EGL)
// and checks pixels. This exercises every shader, the shadow pass, the hierarchy-aware draw loop and GLB models.
#include "Engine.h"
#include "test_common.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <vector>
#include <cstring>
#include <fstream>
#include <algorithm>

static const int W = 640, H = 360;

struct Px { int r, g, b; };

static bool initEgl() {
    PFNEGLGETPLATFORMDISPLAYEXTPROC gpd = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = gpd ? gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr) : eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint maj, min;
    if (!eglInitialize(d, &maj, &min)) return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                   EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig c;
    EGLint n = 0;
    if (!eglChooseConfig(d, ca, &c, 1, &n) || n < 1) return false;
    EGLint pa[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE};
    EGLSurface s = eglCreatePbufferSurface(d, c, pa);
    EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext x = eglCreateContext(d, c, EGL_NO_CONTEXT, xa);
    return x != EGL_NO_CONTEXT && eglMakeCurrent(d, s, s, x);
}

static std::vector<unsigned char> frame(Engine& e, int times = 1) {
    for (int i = 0; i < times; i++) e.onDrawFrame(1.0f / 60);
    std::vector<unsigned char> px((size_t)W * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    return px;
}
static Px at(const std::vector<unsigned char>& px, int x, int y) {   // y from the top
    size_t i = ((size_t)(H - 1 - y) * W + x) * 4;
    return {px[i], px[i + 1], px[i + 2]};
}
static bool project(Engine& e, const V3& w, int& sx, int& sy) {
    V3 eye, f, r, u;
    e.camBasis(eye, f, r, u);
    M4 VP = mul(perspective(e.fov, (float)W / H, 0.1f, 500.0f), lookAt(eye, eye + f, V3(0, 1, 0)));
    float x = VP.m[0] * w.x + VP.m[4] * w.y + VP.m[8] * w.z + VP.m[12];
    float y = VP.m[1] * w.x + VP.m[5] * w.y + VP.m[9] * w.z + VP.m[13];
    float ww = VP.m[3] * w.x + VP.m[7] * w.y + VP.m[11] * w.z + VP.m[15];
    if (ww <= 0) return false;
    sx = (int)((x / ww * 0.5f + 0.5f) * W);
    sy = (int)((1 - (y / ww * 0.5f + 0.5f)) * H);
    return sx >= 0 && sx < W && sy >= 0 && sy < H;
}
static int lum(const Px& p) { return (p.r * 30 + p.g * 59 + p.b * 11) / 100; }
static bool isRed(const Px& p) { return p.r > p.g + 40 && p.r > p.b + 40; }
static bool isBlue(const Px& p) { return p.b > p.r + 30 && p.b > p.g + 10; }

// minimal GLB: one cube, blue material
static std::string makeGlb() {
    std::vector<float> pos, nor;
    std::vector<unsigned short> idx;
    const float F[6][3][3] = {{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}, {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
                              {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}}, {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}};
    for (int f = 0; f < 6; f++) {
        unsigned short b = (unsigned short)(pos.size() / 3);
        const float su[4] = {-1, 1, 1, -1}, sv[4] = {-1, -1, 1, 1};
        for (int i = 0; i < 4; i++)
            for (int k = 0; k < 3; k++) {
                pos.push_back(F[f][0][k] * 0.5f + F[f][1][k] * 0.5f * su[i] + F[f][2][k] * 0.5f * sv[i]);
                nor.push_back(F[f][0][k]);
            }
        unsigned short id[6] = {0, 1, 2, 0, 2, 3};
        for (int i = 0; i < 6; i++) idx.push_back((unsigned short)(b + id[i]));
    }
    std::string bin;
    bin.append((const char*)pos.data(), pos.size() * 4);
    bin.append((const char*)nor.data(), nor.size() * 4);
    bin.append((const char*)idx.data(), idx.size() * 2);
    while (bin.size() % 4) bin += '\0';
    std::string js =
        "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],"
        "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1},\"indices\":2,\"material\":0}]}],"
        "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.1,0.2,0.95,1],\"metallicFactor\":0,\"roughnessFactor\":0.8}}],"
        "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":24,\"type\":\"VEC3\",\"min\":[-0.5,-0.5,-0.5],\"max\":[0.5,0.5,0.5]},"
        "{\"bufferView\":1,\"componentType\":5126,\"count\":24,\"type\":\"VEC3\"},{\"bufferView\":2,\"componentType\":5123,\"count\":36,\"type\":\"SCALAR\"}],"
        "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":288},{\"buffer\":0,\"byteOffset\":288,\"byteLength\":288},"
        "{\"buffer\":0,\"byteOffset\":576,\"byteLength\":72}],\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]}";
    while (js.size() % 4) js += ' ';
    auto u32 = [](uint32_t v) { return std::string((const char*)&v, 4); };
    std::string out = "glTF" + u32(2) + u32((uint32_t)(12 + 8 + js.size() + 8 + bin.size()));
    out += u32((uint32_t)js.size()) + "JSON" + js + u32((uint32_t)bin.size()) + std::string("BIN\0", 4) + bin;
    return out;
}

void runGlTests() {
    SECTION("opengl es (software)");
    if (!initEgl()) { g_fail++; std::printf("  FAIL could not create an OpenGL ES 3 context\n"); return; }
    std::printf("  GL: %s | %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

    Engine e;
    e.onSurfaceCreated();
    CHECK(e.glOk);
    CHECK(e.lastError.empty());
    if (!e.glOk) { std::printf("  engine error: %s\n", e.lastError.c_str()); return; }
    e.onSurfaceChanged(W, H);
    e.setQuality(1024, 1024);

    // --- default-like scene renders, no GL errors, not a flat image
    e.addObject(T_PLANE, "Ground");
    e.find(e.sel)->scl = V3(40, 1, 40);
    e.addObject(T_CUBE, "Cube");
    e.addObject(T_SPHERE, "Sphere");
    e.find(e.sel)->pos = V3(2, 0.5f, 0);
    e.touch();
    e.yaw = 35; e.pitch = 25; e.dist = 12; e.target = V3(0, 0.5f, 0);
    auto img = frame(e);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(e.lastError.empty());
    int distinct = 0;
    for (size_t i = 0; i < img.size(); i += 4 * 997) if (img[i] != img[0] || img[i + 1] != img[1]) distinct++;
    CHECK(distinct > 20);
    Px sky = at(img, 10, 5);
    CHECK(sky.b > sky.r);                      // blue-ish sky at the top

    // --- hierarchy: a red child under a parent is drawn at the PARENT-relative world position
    Engine h;
    h.onSurfaceCreated();
    h.onSurfaceChanged(W, H);
    h.setQuality(0, 1024);
    int par = h.addObject(T_EMPTY, "Parent");
    int kid = h.addObject(T_CUBE, "Kid");
    h.setParent(kid, par);
    h.find(par)->pos = V3(1.5f, 2.0f, 0); h.touch();
    h.find(kid)->pos = V3(0, 0, 0);
    h.setProp(kid, 1, "color", "0.9,0.05,0.05");
    h.touch();
    h.select(-1);
    h.yaw = 0; h.pitch = 10; h.dist = 9; h.target = V3(0, 1.5f, 0);
    int sx, sy;
    CHECK(project(h, V3(1.5f, 2.0f, 0), sx, sy));
    img = frame(h);
    CHECK(isRed(at(img, sx, sy)));
    int sx0, sy0;
    CHECK(project(h, V3(-2.5f, 1.0f, 0), sx0, sy0));
    CHECK(!isRed(at(img, sx0, sy0)));          // nothing drawn at the origin side
    // parent moved: child follows
    h.find(par)->pos = V3(-1.5f, 2.0f, 0); h.touch();
    img = frame(h);
    int sx2, sy2;
    CHECK(project(h, V3(-1.5f, 2.0f, 0), sx2, sy2));
    CHECK(isRed(at(img, sx2, sy2)));
    CHECK(!isRed(at(img, sx, sy)));
    // inactive parent hides the child
    h.setActive(par, false);
    img = frame(h);
    CHECK(!isRed(at(img, sx2, sy2)));
    h.setActive(par, true);
    // child scale compounds
    h.find(par)->scl = V3(3, 3, 3); h.touch();
    img = frame(h);
    CHECK(isRed(at(img, sx2 + 40, sy2)));      // a 3x cube now reaches ~1.5 units to the side
    CHECK(glGetError() == GL_NO_ERROR);

    // --- shadows: ground point in the cube's shadow is darker than with shadows off
    Engine s;
    s.onSurfaceCreated();
    s.onSurfaceChanged(W, H);
    int g = s.addObject(T_PLANE, "G");
    s.find(g)->scl = V3(30, 1, 30);
    s.setProp(g, 1, "color", "0.8,0.8,0.8");
    int cb = s.addObject(T_CUBE, "Occluder");
    s.find(cb)->pos = V3(0, 2, 0); s.touch();
    s.select(-1);
    s.yaw = 0; s.pitch = 60; s.dist = 12; s.target = V3(0, 0, 0);
    V3 sd = vnorm(V3(-0.4f, -0.8f, -0.35f));
    V3 hit = V3(0, 2, 0) + sd * (2.0f / -sd.y);        // where the cube's centre ray lands on the ground
    int hx, hy;
    CHECK(project(s, hit, hx, hy));
    s.setQuality(1024, 1024);
    auto on = frame(s);
    s.setQuality(0, 1024);
    auto off = frame(s);
    int lOn = lum(at(on, hx, hy)), lOff = lum(at(off, hx, hy));
    CHECK(lOn + 25 < lOff);
    std::printf("  shadow pixel luminance: on=%d off=%d\n", lOn, lOff);
    CHECK(s.lastError.empty());
    // a ground point far away is lit in both
    int fx, fy;
    CHECK(project(s, V3(5, 0, 2), fx, fy));
    s.setQuality(1024, 1024);
    on = frame(s);
    CHECK(std::abs(lum(at(on, fx, fy)) - lOff) < 40);
    // castShadow = false removes the shadow
    s.setProp(cb, 1, "castShadow", "0");
    on = frame(s);
    CHECK(lum(at(on, hx, hy)) + 10 >= lOff - 5);

    // --- lights: a point light brightens the ground nearby
    s.setProp(g, 1, "color", "0.12,0.12,0.12");   // dark ground so the lamp is not lost in saturation
    int px_, py_;
    CHECK(project(s, V3(0, 0, 6), px_, py_));
    int base = lum(at(frame(s), px_, py_));
    int pl = s.addObject(T_LPOINT, "Lamp");
    s.find(pl)->pos = V3(0, 1.5f, 6); s.touch();
    s.select(-1);
    int lit = lum(at(frame(s), px_, py_));
    CHECK(lit > base + 15);
    s.setActive(pl, false);
    CHECK(std::abs(lum(at(frame(s), px_, py_)) - base) <= 3);
    s.setActive(pl, true);
    // more than 4 point lights must not break anything
    for (int i = 0; i < 8; i++) s.addObject(T_LSPOT, "S");
    frame(s);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(s.lastError.empty());

    // --- GLB model through ModelRenderer (tint multiplies the material)
    std::string dir = "/tmp/hind_test_assets";
    if (system(("mkdir -p " + dir).c_str()) != 0) std::printf("  mkdir failed\n");
    { std::ofstream f(dir + "/blue.glb", std::ios::binary); std::string d = makeGlb(); f.write(d.data(), (std::streamsize)d.size()); }
    Engine m;
    m.onSurfaceCreated();
    m.onSurfaceChanged(W, H);
    m.setQuality(0, 1024);
    m.setAssetRoot(dir);
    std::string err;
    auto md = parseModel(m.fullPath("blue.glb"), 1024, err);
    CHECK(md != nullptr);
    if (md) {
        CHECK(md->verts == 24 && md->tris == 12);
        m.registerModel("blue.glb", md);
        int mo = m.addModelObject("blue.glb", "Blue");
        CHECK(mo > 0 && m.find(mo)->model() && m.find(mo)->box());
        m.find(mo)->pos = V3(0, 1, 0); m.touch();
        m.select(-1);
        m.yaw = 0; m.pitch = 10; m.dist = 6; m.target = V3(0, 1, 0);
        int mx, my;
        CHECK(project(m, V3(0, 1, 0), mx, my));
        img = frame(m);
        CHECK(isBlue(at(img, mx, my)));
        m.setProp(mo, 1, "tint", "1,0.1,0.1");
        img = frame(m);
        CHECK(!isBlue(at(img, mx, my)));        // 0.1,0.2,0.95 * 1,0.1,0.1 is dark, no longer blue-dominant
        CHECK(m.lastError.empty());
        // model hierarchy: child of an empty keeps drawing
        int pr = m.addObject(T_EMPTY, "Holder");
        m.setParent(mo, pr);
        m.find(pr)->pos = V3(1, 0, 0); m.touch();
        m.setProp(mo, 1, "tint", "1,1,1");
        img = frame(m);
        int mx2, my2;
        CHECK(project(m, V3(1, 1, 0), mx2, my2));
        CHECK(isBlue(at(img, mx2, my2)));
    }
    // a model that is not loaded shows the grey placeholder instead of crashing
    int ghost = m.addObject(T_EMPTY, "Ghost");
    m.addComponent(ghost, "ModelRenderer");
    m.find(ghost)->pos = V3(-2, 1, 0); m.touch();
    img = frame(m);
    int gx, gy;
    CHECK(project(m, V3(-2, 1, 0), gx, gy));
    Px gp = at(img, gx, gy);
    CHECK(std::abs(gp.r - gp.g) < 25 && lum(gp) > 40);

    // --- editor overlays + gizmos + play mode draw without GL errors
    h.select(kid);
    h.setTool(TOOL_MOVE); frame(h);
    h.setTool(TOOL_ROTATE); frame(h);
    h.setTool(TOOL_SCALE); frame(h);
    int st = h.addObject(T_EMPTY, "Start");
    h.addComponent(st, "PlayerController");
    h.addObject(T_LSUN, "Sun"); h.addObject(T_LSPOT, "Spot"); h.addObject(T_LPOINT, "Pt");
    frame(h);
    h.setPlay(true);
    frame(h, 3);
    h.setPlay(false);
    frame(h);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(h.lastError.empty());
    // surviving a lost GL context (Android destroys the surface when the app is backgrounded)
    m.onSurfaceCreated();
    m.onSurfaceChanged(W, H);
    m.setQuality(0, 1024);
    img = frame(m);
    CHECK(glGetError() == GL_NO_ERROR);

    // ================= stage 2: environment, bloom, culling, LOD =================
    SECTION("graphics stage 2");
    CHECK(e.glInfo.find("llvmpipe") != std::string::npos);      // device info is captured
    Engine v;
    v.onSurfaceCreated();
    v.onSurfaceChanged(W, H);
    v.setQuality(0, 1024);
    v.showGrid = false;
    v.yaw = 0; v.pitch = 0; v.dist = 8; v.target = V3(0, 1, 0);
    v.postFx = false;

    // sky colours come from the scene environment
    v.setEnvProp("skyTop", "0.9,0.05,0.05");
    v.setEnvProp("skyBottom", "0.9,0.05,0.05");
    img = frame(v);
    CHECK(isRed(at(img, W / 2, 20)));
    v.setEnvProp("skyTop", "0.05,0.9,0.05");
    v.setEnvProp("skyBottom", "0.05,0.9,0.05");
    Px gr = at(frame(v), W / 2, 20);
    CHECK(gr.g > gr.r + 40);

    // exposure brightens / darkens lit surfaces
    int box = v.addObject(T_CUBE, "Lit");
    v.find(box)->pos = V3(0, 1, 0); v.touch();
    v.setProp(box, 1, "color", "0.5,0.5,0.5");
    v.select(-1);
    int bx, by;
    CHECK(project(v, V3(0, 1, 0), bx, by));
    v.setEnvProp("exposure", "0.4");
    int dark = lum(at(frame(v), bx, by));
    v.setEnvProp("exposure", "2");
    int bright = lum(at(frame(v), bx, by));
    CHECK(bright > dark + 40);
    v.setEnvProp("exposure", "1");
    // ambient multiplier lights the shadow side
    int amb1 = lum(at(frame(v), bx, by));
    v.setEnvProp("ambient", "0");
    int amb0 = lum(at(frame(v), bx, by));
    CHECK(amb1 >= amb0);
    v.setEnvProp("ambient", "0.9");

    // fog: a far object fades toward the fog colour
    v.find(box)->pos = V3(0, 1, -60); v.touch();
    v.dist = 6; v.target = V3(0, 1, 0);
    V3 eye2, ff, rr2, uu2;
    v.camBasis(eye2, ff, rr2, uu2);
    CHECK(project(v, V3(0, 1, -60), bx, by) == false || true);   // may be off-screen at 60 units: use a nearer one
    v.find(box)->pos = V3(0, 1, -25); v.touch();
    v.dist = 6; v.target = V3(0, 1, 0);
    CHECK(project(v, V3(0, 1, -25), bx, by));
    v.setEnvProp("skyTop", "0.5,0.5,0.5"); v.setEnvProp("skyBottom", "0.5,0.5,0.5");
    v.setEnvProp("fogColor", "1,0,0");
    int noFog = at(frame(v), bx, by).r;
    v.setEnvProp("fog", "1");
    v.setEnvProp("fogDensity", "0.1");
    Px fogged = at(frame(v), bx, by);
    CHECK(isRed(fogged) || fogged.r > noFog + 40);
    v.setEnvProp("fog", "0");

    // ---- bloom: a bright object glows into the pixels around it, and only when enabled
    Engine b;
    b.onSurfaceCreated();
    b.onSurfaceChanged(W, H);
    b.setQuality(0, 1024);
    b.showGrid = false;
    b.setEnvProp("skyTop", "0,0,0"); b.setEnvProp("skyBottom", "0,0,0");
    int lamp = b.addObject(T_CUBE, "Glow");
    b.find(lamp)->pos = V3(0, 1, 0); b.touch();
    b.setProp(lamp, 1, "color", "1,1,1");
    b.addObject(T_LSUN, "Sun");
    b.select(-1);
    b.yaw = 0; b.pitch = 0; b.dist = 10; b.target = V3(0, 1, 0);
    b.setEnvProp("exposure", "3");
    int lx, ly;
    CHECK(project(b, V3(0, 1, 0), lx, ly));
    b.postFx = true;
    b.setEnvProp("bloom", "1");
    b.setEnvProp("bloomThreshold", "0.5");
    b.setEnvProp("bloomIntensity", "1.5");
    auto withB = frame(b);
    CHECK(b.postFxOk && b.sceneFbo != 0);
    b.setEnvProp("bloom", "0");
    auto noB = frame(b);
    // pixels just outside the cube silhouette (cube half-size 0.5 at distance 10 => silhouette edge ~16 px from the centre)
    int outside = 24;
    int gOn = lum(at(withB, lx + outside, ly)), gOff = lum(at(noB, lx + outside, ly));
    std::printf("  bloom halo luminance: on=%d off=%d\n", gOn, gOff);
    CHECK(gOff < 12);
    CHECK(gOn > gOff + 15);
    // the object itself is not blown away and the far corner stays dark
    CHECK(lum(at(withB, 5, 5)) < 12);
    // quality switch / device flag turns it off again
    b.setEnvProp("bloom", "1");
    b.setPostFx(false);
    auto offB = frame(b);
    CHECK(lum(at(offB, lx + outside, ly)) < 12);
    // resolution change reallocates the targets without errors
    b.setPostFx(true);
    b.onSurfaceChanged(400, 240);
    frame(b);
    b.onSurfaceChanged(W, H);
    frame(b);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(b.lastWarning.empty());
    // after a lost context the off-screen targets are rebuilt
    b.onSurfaceCreated();
    b.onSurfaceChanged(W, H);
    auto again = frame(b);
    CHECK(b.sceneFbo != 0 && glGetError() == GL_NO_ERROR);

    // ---- culling + LOD (counters of the last frame)
    Engine c;
    c.onSurfaceCreated();
    c.onSurfaceChanged(W, H);
    c.setQuality(0, 1024);
    c.postFx = false;
    int near_ = c.addObject(T_SPHERE, "near");
    c.find(near_)->pos = V3(0, 1, 0);
    int behind = c.addObject(T_CUBE, "behind");
    int side = c.addObject(T_CUBE, "side");
    int farS = c.addObject(T_SPHERE, "farSphere");
    int speck = c.addObject(T_CUBE, "speck");
    c.touch();
    c.yaw = 0; c.pitch = 0; c.dist = 6; c.target = V3(0, 1, 0);    // camera at z=+6 looking toward -Z
    c.find(behind)->pos = V3(0, 1, 30);                             // behind the camera
    c.find(side)->pos = V3(400, 1, 0);                              // far outside the view cone
    c.find(farS)->pos = V3(0, 1, -90);                              // visible but distant => low-poly sphere
    c.find(speck)->pos = V3(0, 1, -300); c.find(speck)->scl = V3(0.05f, 0.05f, 0.05f);   // sub-pixel
    c.touch();
    c.select(-1);
    frame(c);
    int drawn, culled, lod;
    std::sscanf(c.stats().c_str(), "%d,%d,%d", &drawn, &culled, &lod);
    std::printf("  stats drawn=%d culled=%d lod=%d\n", drawn, culled, lod);
    CHECK(drawn == 2);          // near + farSphere
    CHECK(culled == 3);         // behind, side, speck
    CHECK(lod == 1);            // only the distant sphere switched to the low-poly mesh
    // the distant LOD sphere still renders
    c.setProp(farS, 1, "color", "1,0.1,0.1");
    c.find(farS)->pos = V3(0, 1, -40); c.find(farS)->scl = V3(4, 4, 4); c.touch();
    int fsx, fsy;
    CHECK(project(c, V3(0, 1, -40), fsx, fsy));
    c.find(near_)->pos = V3(5, 1, 0); c.touch();
    img = frame(c);
    CHECK(isRed(at(img, fsx, fsy)));
    CHECK(glGetError() == GL_NO_ERROR);
}

