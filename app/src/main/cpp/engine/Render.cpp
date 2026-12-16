// HIND ENGINE - OpenGL ES 3.0 renderer (GameObject hierarchy): meshes, glTF models, PBR (textures, normal maps), point/spot/sun lights,
// shadow mapping (PCF), sky, grid, gizmos.
#include "Engine.h"
#include <android/log.h>
#include <cstring>

#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "HindEngine", __VA_ARGS__)

// ============================================================ shaders
static const char* kObjVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNor;
layout(location=2) in vec2 aUv;
uniform mat4 uVP;
uniform mat4 uModel;
uniform mat3 uNrm;
out vec3 vW;
out vec3 vN;
out vec2 vUv;
void main(){
  vec4 w = uModel * vec4(aPos, 1.0);
  vW = w.xyz;
  vN = uNrm * aNor;
  vUv = aUv;
  gl_Position = uVP * w;
}
)";

static const char* kObjFS = R"(#version 300 es
precision highp float;
precision highp sampler2DShadow;
in vec3 vW;
in vec3 vN;
in vec2 vUv;
uniform vec3 uCam;
uniform vec4 uAlbedo;
uniform float uMetal;
uniform float uRough;
uniform vec3 uLightDir;
uniform vec3 uLightCol;
uniform vec3 uSkyTop;
uniform float uExposure;
uniform float uAmbient;
uniform vec3 uSkyBot;
uniform float uSel;
uniform float uFogDen;
uniform vec3 uFogCol;
uniform float uChecker;
uniform float uUnlit;
uniform float uAlpha;
uniform vec4 uHasTex;      // base, normal, metal-rough, occlusion
uniform float uHasE;       // emissive texture
uniform float uNormScale;
uniform vec3 uEmis;
uniform int uNL;
uniform vec4 uLPos[4];     // xyz position, w type (1 point, 2 spot)
uniform vec4 uLCol[4];     // rgb color*intensity, a range
uniform vec4 uLDir[4];     // xyz direction light travels, w cos(outer)
uniform float uLInner[4];  // cos(inner)
uniform mat4 uLightVP;
uniform float uShadowOn;
uniform float uShadowTexel;
uniform sampler2D uTexBase;
uniform sampler2D uTexNorm;
uniform sampler2D uTexMR;
uniform sampler2D uTexAO;
uniform sampler2D uTexEmis;
uniform sampler2DShadow uShadow;
out vec4 oColor;
const float PI = 3.14159265;
float distGGX(float nh, float a){ float a2=a*a; float d=nh*nh*(a2-1.0)+1.0; return a2/(PI*d*d+1e-5); }
float geoS(float x, float k){ return x/(x*(1.0-k)+k); }
vec3 aces(vec3 x){ return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14),0.0,1.0); }
vec3 brdf(vec3 N, vec3 V, vec3 L, vec3 alb, vec3 f0, float metal, float rough, float nv){
  vec3 H = normalize(V + L);
  float nl = max(dot(N,L),0.0);
  float nh = max(dot(N,H),0.0);
  float vh = max(dot(V,H),0.0);
  float a = rough*rough;
  float k = (rough+1.0)*(rough+1.0)/8.0;
  vec3 F = f0 + (1.0-f0)*pow(1.0-vh, 5.0);
  vec3 spec = distGGX(nh,a) * geoS(nl,k) * geoS(nv,k) * F / (4.0*nl*nv + 1e-4);
  vec3 kd = (1.0 - F) * (1.0 - metal);
  return (kd*alb/PI + spec) * nl;
}
vec3 perturbNormal(vec3 N){
  vec3 dp1 = dFdx(vW), dp2 = dFdy(vW);
  vec2 du1 = dFdx(vUv), du2 = dFdy(vUv);
  vec3 dp2perp = cross(dp2, N);
  vec3 dp1perp = cross(N, dp1);
  vec3 T = dp2perp*du1.x + dp1perp*du2.x;
  vec3 B = dp2perp*du1.y + dp1perp*du2.y;
  float inv = inversesqrt(max(max(dot(T,T), dot(B,B)), 1e-12));
  vec3 tn = texture(uTexNorm, vUv).xyz*2.0 - 1.0;
  tn.xy *= uNormScale;
  return normalize(mat3(T*inv, B*inv, N) * tn);
}
float shadowFactor(vec3 N){
  if(uShadowOn < 0.5) return 1.0;
  vec3 L = normalize(-uLightDir);
  float nl = max(dot(N,L), 0.0);
  vec4 sp = uLightVP * vec4(vW + N*(0.02 + 0.06*(1.0-nl)), 1.0);
  vec3 pc = sp.xyz/sp.w*0.5 + 0.5;
  if(pc.x<0.0 || pc.x>1.0 || pc.y<0.0 || pc.y>1.0 || pc.z>1.0) return 1.0;
  float s = 0.0;
  for(int x=-1; x<=1; x++){
    for(int y=-1; y<=1; y++){
      s += texture(uShadow, vec3(pc.xy + vec2(float(x),float(y))*uShadowTexel, pc.z - 0.0008));
    }
  }
  return s/9.0;
}
void main(){
  if(uUnlit > 0.5){ oColor = vec4(uAlbedo.rgb, 1.0); return; }
  vec4 base = uAlbedo;
  if(uHasTex.x > 0.5) base *= texture(uTexBase, vUv);
  if(uAlpha > 0.0 && base.a < uAlpha) discard;
  vec3 alb = base.rgb;
  if(uChecker > 0.5){ vec2 g = floor(vW.xz); alb *= mix(0.78, 1.0, mod(g.x+g.y, 2.0)); }
  float metal = uMetal, rough = uRough;
  if(uHasTex.z > 0.5){ vec3 mr = texture(uTexMR, vUv).rgb; rough *= mr.g; metal *= mr.b; }
  metal = clamp(metal, 0.0, 1.0);
  rough = clamp(rough, 0.05, 1.0);
  vec3 N = normalize(vN);
  if(!gl_FrontFacing) N = -N;
  if(uHasTex.y > 0.5) N = perturbNormal(N);
  float ao = (uHasTex.w > 0.5) ? texture(uTexAO, vUv).r : 1.0;
  vec3 V = normalize(uCam - vW);
  float nv = max(dot(N,V), 1e-3);
  vec3 f0 = mix(vec3(0.04), alb, metal);
  vec3 L = normalize(-uLightDir);
  vec3 col = brdf(N,V,L,alb,f0,metal,rough,nv) * uLightCol * shadowFactor(N);
  for(int i=0; i<4; i++){
    if(i >= uNL) break;
    vec3 d = uLPos[i].xyz - vW;
    float dist = length(d);
    vec3 Ld = d / max(dist, 1e-4);
    float range = uLCol[i].a;
    float q = clamp(1.0 - pow(dist/range, 4.0), 0.0, 1.0);
    float att = q*q / (dist*dist + 1.0);
    float spot = 1.0;
    if(uLPos[i].w > 1.5) spot = smoothstep(uLDir[i].w, uLInner[i], dot(-Ld, normalize(uLDir[i].xyz)));
    col += brdf(N,V,Ld,alb,f0,metal,rough,nv) * uLCol[i].rgb * att * spot;
  }
  vec3 kd = (1.0 - (f0 + (1.0-f0)*pow(1.0-nv,5.0))) * (1.0 - metal);
  vec3 amb = mix(uSkyBot, uSkyTop, N.y*0.5+0.5);
  vec3 R = reflect(-V, N);
  vec3 env = mix(uSkyBot, uSkyTop, clamp(R.y*0.5+0.5, 0.0, 1.0));
  vec3 fAmb = f0 + (max(vec3(1.0-rough), f0) - f0) * pow(1.0-nv, 5.0);
  col += (kd*alb*amb*uAmbient + env*fAmb*(1.0 - rough*0.8)) * ao;
  vec3 em = uEmis;
  if(uHasE > 0.5) em *= texture(uTexEmis, vUv).rgb;
  col += em;
  col += vec3(1.0,0.5,0.08) * pow(1.0-nv, 3.0) * uSel * 1.2;
  col = mix(col, vec3(1.0,0.5,0.08)*0.8, uSel*0.18);
  col = pow(aces(col*uExposure), vec3(1.0/2.2));
  float dd = length(uCam - vW);
  float fg = 1.0 - exp(-(dd*uFogDen)*(dd*uFogDen));
  col = mix(col, uFogCol, clamp(fg,0.0,1.0));
  oColor = vec4(col, 1.0);
}
)";

static const char* kShadowVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
uniform mat4 uLVP;
uniform mat4 uModel;
void main(){ gl_Position = uLVP * uModel * vec4(aPos, 1.0); }
)";
static const char* kShadowFS = R"(#version 300 es
precision mediump float;
void main(){}
)";

static const char* kLineVS = R"(#version 300 es
layout(location=0) in vec3 aPos;
uniform mat4 uVP;
void main(){ gl_Position = uVP * vec4(aPos, 1.0); }
)";
static const char* kLineFS = R"(#version 300 es
precision mediump float;
uniform vec4 uCol;
out vec4 oColor;
void main(){ oColor = uCol; }
)";

static const char* kSkyVS = R"(#version 300 es
out vec2 vN;
void main(){
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  vN = p * 2.0 - 1.0;
  gl_Position = vec4(vN, 1.0, 1.0);
}
)";
static const char* kSkyFS = R"(#version 300 es
precision highp float;
in vec2 vN;
uniform vec3 uF; uniform vec3 uR; uniform vec3 uU;
uniform float uTH; uniform float uAsp;
uniform vec3 uTop; uniform vec3 uBot; uniform vec3 uSun;
out vec4 oColor;
void main(){
  vec3 d = normalize(uF + uR*(vN.x*uTH*uAsp) + uU*(vN.y*uTH));
  float t = clamp(d.y*0.5+0.5, 0.0, 1.0);
  vec3 c = mix(uBot, uTop, pow(t, 0.7));
  float s = max(dot(d, uSun), 0.0);
  c += vec3(1.0,0.85,0.6) * (pow(s, 800.0)*4.0 + pow(s, 10.0)*0.18);
  c = clamp(c, 0.0, 1.0);
  oColor = vec4(pow(c, vec3(1.0/2.2)), 1.0);
}
)";

static GLuint compile(GLenum type, const char* src, std::string& err) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char buf[1024];
        glGetShaderInfoLog(s, sizeof(buf), nullptr, buf);
        err += std::string("Shader compile error: ") + buf + "\n";
        LOGE("%s", buf);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint link(const char* vs, const char* fs, std::string& err) {
    GLuint v = compile(GL_VERTEX_SHADER, vs, err);
    GLuint f = compile(GL_FRAGMENT_SHADER, fs, err);
    if (!v || !f) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char buf[1024];
        glGetProgramInfoLog(p, sizeof(buf), nullptr, buf);
        err += std::string("Program link error: ") + buf + "\n";
        LOGE("%s", buf);
        return 0;
    }
    return p;
}

// ============================================================ geometry
struct MeshData {
    std::vector<float> v;
    std::vector<uint16_t> idx;
    void vert(float px, float py, float pz, float nx, float ny, float nz, float u, float w) {
        float a[8] = {px, py, pz, nx, ny, nz, u, w};
        v.insert(v.end(), a, a + 8);
    }
    uint16_t base() const { return (uint16_t)(v.size() / 8); }
};

static void addQuad(MeshData& m, V3 n, V3 u, V3 vv, V3 center) {
    uint16_t b = m.base();
    const float su[4] = {-1, 1, 1, -1}, sv[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; i++) {
        V3 p = center + u * (0.5f * su[i]) + vv * (0.5f * sv[i]);
        m.vert(p.x, p.y, p.z, n.x, n.y, n.z, (su[i] + 1) * 0.5f, (sv[i] + 1) * 0.5f);
    }
    uint16_t id[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 6; i++) m.idx.push_back(b + id[i]);
}

static MeshData makeCube() {
    MeshData m;
    const float F[6][3][3] = {{{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},   {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
                              {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
                              {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},  {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}};
    for (int i = 0; i < 6; i++) {
        V3 n(F[i][0][0], F[i][0][1], F[i][0][2]);
        V3 u(F[i][1][0], F[i][1][1], F[i][1][2]);
        V3 v(F[i][2][0], F[i][2][1], F[i][2][2]);
        addQuad(m, n, u, v, n * 0.5f);
    }
    return m;
}

static MeshData makePlane() {
    MeshData m;
    addQuad(m, V3(0, 1, 0), V3(1, 0, 0), V3(0, 0, -1), V3(0, 0, 0));
    return m;
}

static MeshData makeSphere(int st = 16, int sl = 24) {
    MeshData m;
    for (int i = 0; i <= st; i++) {
        float th = kPi * i / st;
        for (int j = 0; j <= sl; j++) {
            float ph = 2 * kPi * j / sl;
            float x = std::sin(th) * std::cos(ph), y = std::cos(th), z = std::sin(th) * std::sin(ph);
            m.vert(x * 0.5f, y * 0.5f, z * 0.5f, x, y, z, (float)j / sl, (float)i / st);
        }
    }
    for (int i = 0; i < st; i++)
        for (int j = 0; j < sl; j++) {
            uint16_t a = (uint16_t)(i * (sl + 1) + j), b = (uint16_t)(a + sl + 1);
            m.idx.push_back(a); m.idx.push_back(a + 1); m.idx.push_back(b);
            m.idx.push_back(a + 1); m.idx.push_back(b + 1); m.idx.push_back(b);
        }
    return m;
}

static void addCap(MeshData& m, float y, float ny, int seg, bool top) {
    uint16_t c = m.base();
    m.vert(0, y, 0, 0, ny, 0, 0.5f, 0.5f);
    for (int j = 0; j <= seg; j++) {
        float ph = 2 * kPi * j / seg;
        m.vert(std::cos(ph) * 0.5f, y, std::sin(ph) * 0.5f, 0, ny, 0, 0.5f + std::cos(ph) * 0.5f,
               0.5f + std::sin(ph) * 0.5f);
    }
    for (int j = 0; j < seg; j++) {
        uint16_t r0 = (uint16_t)(c + 1 + j), r1 = (uint16_t)(c + 2 + j);
        if (top) { m.idx.push_back(c); m.idx.push_back(r1); m.idx.push_back(r0); }
        else { m.idx.push_back(c); m.idx.push_back(r0); m.idx.push_back(r1); }
    }
}

static MeshData makeCylinder(int seg = 32) {
    MeshData m;
    for (int j = 0; j <= seg; j++) {
        float ph = 2 * kPi * j / seg, cx = std::cos(ph), sz = std::sin(ph);
        m.vert(cx * 0.5f, 0.5f, sz * 0.5f, cx, 0, sz, (float)j / seg, 0);
        m.vert(cx * 0.5f, -0.5f, sz * 0.5f, cx, 0, sz, (float)j / seg, 1);
    }
    for (int j = 0; j < seg; j++) {
        uint16_t t0 = (uint16_t)(2 * j), b0 = (uint16_t)(2 * j + 1), t1 = (uint16_t)(2 * j + 2),
                 b1 = (uint16_t)(2 * j + 3);
        m.idx.push_back(t0); m.idx.push_back(t1); m.idx.push_back(b0);
        m.idx.push_back(t1); m.idx.push_back(b1); m.idx.push_back(b0);
    }
    addCap(m, 0.5f, 1, seg, true);
    addCap(m, -0.5f, -1, seg, false);
    return m;
}

static MeshData makeCone(int seg = 32) {
    MeshData m;
    for (int j = 0; j < seg; j++) {
        float p0 = 2 * kPi * j / seg, p1 = 2 * kPi * (j + 1) / seg, pm = (p0 + p1) * 0.5f;
        V3 na = vnorm(V3(std::cos(pm), 0.5f, std::sin(pm)));
        V3 n0 = vnorm(V3(std::cos(p0), 0.5f, std::sin(p0)));
        V3 n1 = vnorm(V3(std::cos(p1), 0.5f, std::sin(p1)));
        uint16_t b = m.base();
        m.vert(0, 0.5f, 0, na.x, na.y, na.z, 0.5f, 0);
        m.vert(std::cos(p0) * 0.5f, -0.5f, std::sin(p0) * 0.5f, n0.x, n0.y, n0.z, 0, 1);
        m.vert(std::cos(p1) * 0.5f, -0.5f, std::sin(p1) * 0.5f, n1.x, n1.y, n1.z, 1, 1);
        m.idx.push_back(b); m.idx.push_back(b + 2); m.idx.push_back(b + 1);
    }
    addCap(m, -0.5f, -1, seg, false);
    return m;
}

static Mesh upload(const MeshData& d) {
    Mesh m;
    glGenVertexArrays(1, &m.vao);
    glBindVertexArray(m.vao);
    glGenBuffers(1, &m.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, d.v.size() * sizeof(float), d.v.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &m.ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, d.idx.size() * sizeof(uint16_t), d.idx.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 32, (void*)12);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 32, (void*)24);
    m.count = (GLsizei)d.idx.size();
    glBindVertexArray(0);
    return m;
}

static LineBuf uploadLines(const std::vector<float>& v) {
    LineBuf b;
    glGenVertexArrays(1, &b.vao);
    glBindVertexArray(b.vao);
    glGenBuffers(1, &b.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(float), v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, (void*)0);
    b.n = (GLsizei)(v.size() / 3);
    glBindVertexArray(0);
    return b;
}

// ============================================================ models (GL side)
static GLuint makeTex(const ImageData& im, bool srgb) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, im.w, im.h, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, im.px.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return t;
}

static void uploadModel(ModelData& m) {
    for (auto& s : m.subs) {
        glGenVertexArrays(1, &s.vao);
        glBindVertexArray(s.vao);
        glGenBuffers(1, &s.vbo);
        glBindBuffer(GL_ARRAY_BUFFER, s.vbo);
        glBufferData(GL_ARRAY_BUFFER, s.v.size() * sizeof(float), s.v.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &s.ebo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, s.idx.size() * sizeof(uint32_t), s.idx.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 32, (void*)12);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 32, (void*)24);
        s.count = (GLsizei)s.idx.size();
        glBindVertexArray(0);
    }
    auto need = [&](int img, bool srgb) {
        if (img < 0 || img >= (int)m.imgs.size()) return;
        GLuint& slot = srgb ? m.texSRGB[img] : m.texLin[img];
        if (!slot) slot = makeTex(m.imgs[img], srgb);
    };
    for (auto& mt : m.mats) {
        need(mt.tBase, true); need(mt.tEmis, true);
        need(mt.tNorm, false); need(mt.tMR, false); need(mt.tAO, false);
    }
    m.uploaded = true;
}

static void freeModelGL(ModelData& m) {
    for (auto& s : m.subs) {
        if (s.vao) glDeleteVertexArrays(1, &s.vao);
        if (s.vbo) glDeleteBuffers(1, &s.vbo);
        if (s.ebo) glDeleteBuffers(1, &s.ebo);
        s.vao = s.vbo = s.ebo = 0;
    }
    for (auto& t : m.texSRGB) { if (t) glDeleteTextures(1, &t); t = 0; }
    for (auto& t : m.texLin) { if (t) glDeleteTextures(1, &t); t = 0; }
    m.uploaded = false;
}

static void forgetModelGL(ModelData& m) {   // GL context was lost: handles are invalid, CPU data is kept
    for (auto& s : m.subs) { s.vao = s.vbo = s.ebo = 0; }
    for (auto& t : m.texSRGB) t = 0;
    for (auto& t : m.texLin) t = 0;
    m.uploaded = false;
}

// ---------------------------------------------------------------- post-processing (bloom)
static const char* kPostVS = R"(#version 300 es
out vec2 vUv;
void main(){ vec2 p = vec2(float((gl_VertexID<<1)&2), float(gl_VertexID&2)); vUv = p; gl_Position = vec4(p*2.0-1.0, 0.0, 1.0); }
)";
static const char* kBrightFS = R"(#version 300 es
precision mediump float;
in vec2 vUv; uniform sampler2D uTex; uniform float uThr; out vec4 o;
void main(){ vec3 c = texture(uTex, vUv).rgb; float l = dot(c, vec3(0.2126,0.7152,0.0722));
  float k = clamp((l-uThr)/max(1.0-uThr,0.001), 0.0, 1.0); o = vec4(c*k, 1.0); }
)";
static const char* kBlurFS = R"(#version 300 es
precision mediump float;
in vec2 vUv; uniform sampler2D uTex; uniform vec2 uDir; out vec4 o;
void main(){ vec3 c = texture(uTex, vUv).rgb*0.227027;
  c += texture(uTex, vUv+uDir*1.0).rgb*0.1945946 + texture(uTex, vUv-uDir*1.0).rgb*0.1945946;
  c += texture(uTex, vUv+uDir*2.0).rgb*0.1216216 + texture(uTex, vUv-uDir*2.0).rgb*0.1216216;
  c += texture(uTex, vUv+uDir*3.0).rgb*0.054054  + texture(uTex, vUv-uDir*3.0).rgb*0.054054;
  c += texture(uTex, vUv+uDir*4.0).rgb*0.016216  + texture(uTex, vUv-uDir*4.0).rgb*0.016216;
  o = vec4(c, 1.0); }
)";
static const char* kCompFS = R"(#version 300 es
precision mediump float;
in vec2 vUv; uniform sampler2D uScene; uniform sampler2D uBloom; uniform float uInt; out vec4 o;
void main(){ o = vec4(min(texture(uScene, vUv).rgb + texture(uBloom, vUv).rgb*uInt, vec3(1.0)), 1.0); }
)";

static void freePost(Engine& e) {
    if (e.sceneFbo) glDeleteFramebuffers(1, &e.sceneFbo);
    if (e.sceneTex) glDeleteTextures(1, &e.sceneTex);
    if (e.sceneDepth) glDeleteRenderbuffers(1, &e.sceneDepth);
    for (int i = 0; i < 2; i++) {
        if (e.bloomFbo[i]) glDeleteFramebuffers(1, &e.bloomFbo[i]);
        if (e.bloomTex[i]) glDeleteTextures(1, &e.bloomTex[i]);
        e.bloomFbo[i] = e.bloomTex[i] = 0;
    }
    e.sceneFbo = e.sceneTex = e.sceneDepth = 0;
    e.ppW = e.ppH = 0;
}

static GLuint colorTarget(GLuint& fbo, GLuint& tex, int w, int h) {
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    return fbo;
}

// (Re)creates the off-screen targets when the size changes. Returns false (and disables bloom) if the device refuses.
static bool ensurePost(Engine& e, int w, int h) {
    if (e.ppW == w && e.ppH == h && e.sceneFbo) return true;
    freePost(e);
    bool ok = true;
    colorTarget(e.sceneFbo, e.sceneTex, w, h);
    glGenRenderbuffers(1, &e.sceneDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, e.sceneDepth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, e.sceneDepth);
    ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    int bw = std::max(1, w / 2), bh = std::max(1, h / 2);
    for (int i = 0; i < 2; i++) {
        colorTarget(e.bloomFbo[i], e.bloomTex[i], bw, bh);
        ok = ok && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok || glGetError() != GL_NO_ERROR) {
        freePost(e);
        return false;
    }
    e.ppW = w; e.ppH = h;
    return true;
}

static void fullscreen(Engine& e) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(e.dummyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// bright pass -> separable blur -> add onto the default framebuffer
static void runBloom(Engine& e) {
    const int bw = std::max(1, e.ppW / 2), bh = std::max(1, e.ppH / 2);
    glViewport(0, 0, bw, bh);
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, e.bloomFbo[0]);
    glUseProgram(e.progBright);
    glBindTexture(GL_TEXTURE_2D, e.sceneTex);
    glUniform1i(e.brTex, 0);
    glUniform1f(e.brThr, e.env.bloomThreshold);
    fullscreen(e);
    glUseProgram(e.progBlur);
    glUniform1i(e.blTex, 0);
    for (int pass = 0; pass < 2; pass++) {          // two H+V rounds = wide, soft glow
        glBindFramebuffer(GL_FRAMEBUFFER, e.bloomFbo[1]);
        glBindTexture(GL_TEXTURE_2D, e.bloomTex[0]);
        glUniform2f(e.blDir, 1.6f / (float)bw, 0.0f);
        fullscreen(e);
        glBindFramebuffer(GL_FRAMEBUFFER, e.bloomFbo[0]);
        glBindTexture(GL_TEXTURE_2D, e.bloomTex[1]);
        glUniform2f(e.blDir, 0.0f, 1.6f / (float)bh);
        fullscreen(e);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, e.vw, e.vh);
    glUseProgram(e.progComp);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, e.sceneTex);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, e.bloomTex[0]);
    glUniform1i(e.coScene, 0);
    glUniform1i(e.coBloom, 1);
    glUniform1f(e.coInt, e.env.bloomIntensity);
    fullscreen(e);
    glActiveTexture(GL_TEXTURE0);
}

// ---------------------------------------------------------------- culling
struct Frustum {
    float p[6][4];
    explicit Frustum(const M4& m) {
        auto row = [&](int r, float* o) { o[0] = m.m[r]; o[1] = m.m[4 + r]; o[2] = m.m[8 + r]; o[3] = m.m[12 + r]; };
        float r0[4], r1[4], r2[4], r3[4];
        row(0, r0); row(1, r1); row(2, r2); row(3, r3);
        for (int i = 0; i < 4; i++) {
            p[0][i] = r3[i] + r0[i]; p[1][i] = r3[i] - r0[i];
            p[2][i] = r3[i] + r1[i]; p[3][i] = r3[i] - r1[i];
            p[4][i] = r3[i] + r2[i]; p[5][i] = r3[i] - r2[i];
        }
        for (auto& pl : p) {
            float l = std::sqrt(pl[0] * pl[0] + pl[1] * pl[1] + pl[2] * pl[2]);
            if (l > 1e-8f) for (float& v : pl) v /= l;
        }
    }
    bool sees(const V3& c, float r) const {
        for (auto& pl : p) if (pl[0] * c.x + pl[1] * c.y + pl[2] * c.z + pl[3] < -r) return false;
        return true;
    }
};

static bool allocShadow(Engine& e, int res) {
    if (e.shadowTex) { glDeleteTextures(1, &e.shadowTex); e.shadowTex = 0; }
    if (e.shadowFbo) { glDeleteFramebuffers(1, &e.shadowFbo); e.shadowFbo = 0; }
    e.shadowAlloc = 0;
    glGenTextures(1, &e.shadowTex);
    glBindTexture(GL_TEXTURE_2D, e.shadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, res, res, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &e.shadowFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, e.shadowFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, e.shadowTex, 0);
    GLenum none = GL_NONE;
    glDrawBuffers(1, &none);
    glReadBuffer(GL_NONE);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (ok) e.shadowAlloc = res;
    return ok;
}

// ============================================================ Engine GL
void Engine::onSurfaceCreated() {
    lastError.clear();
    glOk = false;
    // the old context (if any) is gone: forget every GL handle, keep CPU data
    for (auto& kv : models) forgetModelGL(*kv.second);
    trash.clear();
    shadowFbo = shadowTex = 0;
    shadowAlloc = 0;
    sceneFbo = sceneTex = sceneDepth = 0;       // handles died with the old context
    bloomFbo[0] = bloomFbo[1] = bloomTex[0] = bloomTex[1] = 0;
    ppW = ppH = 0;
    postFxOk = true;
    lastWarning.clear();
    {
        const char* r = (const char*)glGetString(GL_RENDERER);
        const char* v = (const char*)glGetString(GL_VERSION);
        GLint mt = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mt);
        glInfo = std::string(r ? r : "?") + " | " + (v ? v : "?") + " | maxTex " + std::to_string(mt);
    }

    progObj = link(kObjVS, kObjFS, lastError);
    progLine = link(kLineVS, kLineFS, lastError);
    progSky = link(kSkyVS, kSkyFS, lastError);
    progShadow = link(kShadowVS, kShadowFS, lastError);
    if (!progObj || !progLine || !progSky || !progShadow) return;

    auto L = [&](const char* n) { return glGetUniformLocation(progObj, n); };
    U.vp = L("uVP"); U.model = L("uModel"); U.nrm = L("uNrm"); U.cam = L("uCam");
    U.albedo = L("uAlbedo"); U.metal = L("uMetal"); U.rough = L("uRough");
    U.lightDir = L("uLightDir"); U.lightCol = L("uLightCol"); U.skyTop = L("uSkyTop");
    U.skyBot = L("uSkyBot"); U.sel = L("uSel"); U.fogDen = L("uFogDen"); U.fogCol = L("uFogCol");
    U.checker = L("uChecker"); U.unlit = L("uUnlit"); U.alpha = L("uAlpha"); U.hasTex = L("uHasTex");
    U.baseA = L("uHasE"); U.normScale = L("uNormScale"); U.emis = L("uEmis"); U.nL = L("uNL");
    U.lPos = L("uLPos"); U.lCol = L("uLCol"); U.lDir = L("uLDir"); U.lInner = L("uLInner");
    U.exposure = L("uExposure"); U.ambient = L("uAmbient");
    U.lightVP = L("uLightVP"); U.shadowOn = L("uShadowOn"); U.shadowTexel = L("uShadowTexel");
    glUseProgram(progObj);
    glUniform1i(L("uTexBase"), 0); glUniform1i(L("uTexNorm"), 1); glUniform1i(L("uTexMR"), 2);
    glUniform1i(L("uTexAO"), 3); glUniform1i(L("uTexEmis"), 4); glUniform1i(L("uShadow"), 5);
    shVP = glGetUniformLocation(progShadow, "uLVP");
    shModel = glGetUniformLocation(progShadow, "uModel");
    lineVP = glGetUniformLocation(progLine, "uVP");
    lineCol = glGetUniformLocation(progLine, "uCol");
    skyF = glGetUniformLocation(progSky, "uF"); skyR = glGetUniformLocation(progSky, "uR");
    skyU = glGetUniformLocation(progSky, "uU"); skyTH = glGetUniformLocation(progSky, "uTH");
    skyAsp = glGetUniformLocation(progSky, "uAsp"); skyTop = glGetUniformLocation(progSky, "uTop");
    skyBot = glGetUniformLocation(progSky, "uBot"); skySun = glGetUniformLocation(progSky, "uSun");

    meshes[T_CUBE] = upload(makeCube());
    meshes[T_SPHERE] = upload(makeSphere());
    meshes[T_PLANE] = upload(makePlane());
    meshes[T_CYLINDER] = upload(makeCylinder());
    meshes[T_CONE] = upload(makeCone());
    lodMeshes[T_CUBE] = meshes[T_CUBE];             // cube / plane are already minimal
    lodMeshes[T_PLANE] = meshes[T_PLANE];
    lodMeshes[T_SPHERE] = upload(makeSphere(6, 10));
    lodMeshes[T_CYLINDER] = upload(makeCylinder(10));
    lodMeshes[T_CONE] = upload(makeCone(10));
    glGenVertexArrays(1, &dummyVao);
    {   // post-processing programs; if they fail the engine keeps working without bloom
        std::string perr;
        progBright = link(kPostVS, kBrightFS, perr);
        progBlur = link(kPostVS, kBlurFS, perr);
        progComp = link(kPostVS, kCompFS, perr);
        if (!progBright || !progBlur || !progComp) {
            postFxOk = false;
            lastWarning += "Bloom shaders are not supported on this device; bloom disabled. " + perr + "\n";
        } else {
            brTex = glGetUniformLocation(progBright, "uTex"); brThr = glGetUniformLocation(progBright, "uThr");
            blTex = glGetUniformLocation(progBlur, "uTex"); blDir = glGetUniformLocation(progBlur, "uDir");
            coScene = glGetUniformLocation(progComp, "uScene"); coBloom = glGetUniformLocation(progComp, "uBloom");
            coInt = glGetUniformLocation(progComp, "uInt");
        }
    }

    // 1x1 white fallback texture for unused sampler units
    glGenTextures(1, &whiteTex);
    glBindTexture(GL_TEXTURE_2D, whiteTex);
    const unsigned char white[4] = {255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    std::vector<float> minor, major;
    for (int i = -50; i <= 50; i++) {
        std::vector<float>& t = (i % 5 == 0) ? major : minor;
        if (i == 0) continue;
        float a[12] = {(float)i, 0.01f, -50.f, (float)i, 0.01f, 50.f, -50.f, 0.01f, (float)i, 50.f, 0.01f, (float)i};
        t.insert(t.end(), a, a + 12);
    }
    gridMinor = uploadLines(minor);
    gridMajor = uploadLines(major);
    axisX = uploadLines({-50.f, 0.012f, 0.f, 50.f, 0.012f, 0.f});
    axisZ = uploadLines({0.f, 0.012f, -50.f, 0.f, 0.012f, 50.f});
    glOk = glGetError() == GL_NO_ERROR;
    if (!glOk) lastError += "GL error while creating resources\n";
}

void Engine::onSurfaceChanged(int w, int h) {
    vw = std::max(1, w);
    vh = std::max(1, h);
}

static void drawLines(const Engine& e, const LineBuf& b, const float* c) {
    glBindVertexArray(b.vao);
    glUniform4fv(e.lineCol, 1, c);
    glDrawArrays(GL_LINES, 0, b.n);
}

void Engine::onDrawFrame(float dt) {
    if (play) updatePlay(dt);
    glViewport(0, 0, vw, vh);
    if (!glOk) {
        glClearColor(0.35f, 0.05f, 0.05f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
    // release models removed from the registry
    for (auto& m : trash) if (m->uploaded) freeModelGL(*m);
    trash.clear();

    ensureWorld();
    const size_t n = objs.size();
    // objects that are drawn: active in the hierarchy, and (in play mode) not the PlayerController's own object
    std::vector<char> vis(live);
    if (play && pObjId >= 0)
        for (size_t i = 0; i < n; i++)
            if (objs[i].id == pObjId || isDescendant(objs[i].id, pObjId)) vis[i] = 0;

    // bloom renders the whole frame into an off-screen target first; any failure just turns bloom off
    bool useBloom = postFx && env.bloom && postFxOk && progComp != 0;
    if (useBloom && !ensurePost(*this, vw, vh)) {
        postFxOk = false;
        lastWarning += "Off-screen render targets are not supported on this device; bloom disabled.\n";
        useBloom = false;
    }
    const GLuint targetFbo = useBloom ? sceneFbo : 0;
    statDrawn = statCulled = statLod = 0;
    auto finishFrame = [&]() {
        glBindVertexArray(0);
        if (useBloom) { runBloom(*this); glBindVertexArray(0); }
    };
    glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
    glClearColor(0.05f, 0.05f, 0.06f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    V3 eye, f, r, u;
    camBasis(eye, f, r, u);
    float asp = (float)vw / (float)vh;
    float th = std::tan(fov * kDeg * 0.5f);
    M4 VP = mul(perspective(fov, asp, 0.1f, 500.0f), lookAt(eye, eye + f, V3(0, 1, 0)));

    // ---- lights (position / direction come from the world matrix of the owning GameObject)
    struct LInfo { V3 pos, dir; const Light* l; };
    const Light* sunL = nullptr;
    V3 sunDirW(-0.4f, -0.8f, -0.35f);
    std::vector<LInfo> pls;
    for (size_t i = 0; i < n; i++) {
        if (!vis[i]) continue;
        const Light* l = objs[i].light();
        if (!l) continue;
        if (l->kind == LK_SUN) {
            if (!sunL) { sunL = l; sunDirW = lightDirOf(world[i]); }
        } else if (pls.size() < 4) {
            pls.push_back({mtrans(world[i]), lightDirOf(world[i]), l});
        }
    }
    V3 sunDir = sunL ? vnorm(sunDirW) : vnorm(V3(-0.4f, -0.8f, -0.35f));
    V3 sunCol = sunL ? sunL->color * (sunL->intensity * 3.2f) : V3(3.2f, 3.0f, 2.7f);
    const V3 skyTopC = env.skyTop, skyBotC = env.skyBottom;
    const Frustum frustum(VP);

    // ---- shadow pass
    bool shadowsOn = false;
    M4 lightVP;
    if (shadowRes_ > 0) {
        if (shadowAlloc != shadowRes_ && !allocShadow(*this, shadowRes_)) {
            lastError += "Shadow map is not supported on this device; shadows disabled\n";
            shadowRes_ = 0;
        }
    }
    if (shadowRes_ > 0 && shadowAlloc == shadowRes_) {
        shadowsOn = true;
        V3 center = play ? ppos : target;
        float R = play ? 30.f : std::min(45.f, std::max(10.f, dist * 0.9f + 6.f));
        V3 up = std::fabs(sunDir.y) > 0.99f ? V3(0, 0, 1) : V3(0, 1, 0);
        float texel = 2.0f * R / (float)shadowRes_;
        V3 rr = vnorm(cross(sunDir, up));
        V3 uu = cross(rr, sunDir);
        float cx = dot(center, rr), cy = dot(center, uu);
        center = center - rr * (cx - std::floor(cx / texel) * texel) - uu * (cy - std::floor(cy / texel) * texel);
        lightVP = mul(ortho(-R, R, -R, R, 0.1f, R * 4.0f), lookAt(center - sunDir * (R * 2.0f), center, up));

        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
        glViewport(0, 0, shadowRes_, shadowRes_);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(2.0f, 4.0f);
        glUseProgram(progShadow);
        glUniformMatrix4fv(shVP, 1, GL_FALSE, lightVP.m);
        for (size_t i = 0; i < n; i++) {
            if (!vis[i]) continue;
            const GameObject& o = objs[i];
            const MeshRenderer* mr = o.mesh();
            const ModelRenderer* md_ = o.model();
            if (!((mr && mr->castShadow) || (md_ && md_->castShadow))) continue;
            glUniformMatrix4fv(shModel, 1, GL_FALSE, world[i].m);
            if (md_) {
                auto it = models.find(md_->asset);
                if (it == models.end()) continue;
                ModelData& md = *it->second;
                if (!md.uploaded) uploadModel(md);
                for (auto& s : md.subs) {
                    glBindVertexArray(s.vao);
                    glDrawElements(GL_TRIANGLES, s.count, GL_UNSIGNED_INT, 0);
                }
            } else if (mr->mesh >= 0 && mr->mesh < T_PRIM) {
                const Mesh& m = meshes[mr->mesh];
                glBindVertexArray(m.vao);
                glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_SHORT, 0);
            }
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, targetFbo);
        glViewport(0, 0, vw, vh);
    }

    // ---- sky
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glUseProgram(progSky);
    glUniform3f(skyF, f.x, f.y, f.z);
    glUniform3f(skyR, r.x, r.y, r.z);
    glUniform3f(skyU, u.x, u.y, u.z);
    glUniform1f(skyTH, th);
    glUniform1f(skyAsp, asp);
    glUniform3f(skyTop, skyTopC.x, skyTopC.y, skyTopC.z);
    glUniform3f(skyBot, skyBotC.x, skyBotC.y, skyBotC.z);
    glUniform3f(skySun, -sunDir.x, -sunDir.y, -sunDir.z);
    glBindVertexArray(dummyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // ---- objects
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glUseProgram(progObj);
    glUniformMatrix4fv(U.vp, 1, GL_FALSE, VP.m);
    glUniform3f(U.cam, eye.x, eye.y, eye.z);
    glUniform3f(U.lightDir, sunDir.x, sunDir.y, sunDir.z);
    glUniform3f(U.lightCol, sunCol.x, sunCol.y, sunCol.z);
    glUniform3f(U.skyTop, skyTopC.x, skyTopC.y, skyTopC.z);
    glUniform3f(U.skyBot, skyBotC.x, skyBotC.y, skyBotC.z);
    glUniform1f(U.fogDen, (fogOn || env.fog) ? env.fogDensity : 0.0f);
    glUniform3f(U.fogCol, env.fogColor.x, env.fogColor.y, env.fogColor.z);
    glUniform1f(U.exposure, env.exposure);
    glUniform1f(U.ambient, env.ambient);
    glUniform1f(U.unlit, 0.0f);
    glUniform1f(U.shadowOn, shadowsOn ? 1.0f : 0.0f);
    glUniformMatrix4fv(U.lightVP, 1, GL_FALSE, lightVP.m);
    glUniform1f(U.shadowTexel, shadowsOn ? 1.0f / (float)shadowRes_ : 0.0f);
    {
        float lp[16] = {0}, lc[16] = {0}, ld[16] = {0}, li[4] = {0};
        for (size_t i = 0; i < pls.size(); i++) {
            const Light& l = *pls[i].l;
            bool spot = l.kind == LK_SPOT;
            const V3& d = pls[i].dir;
            lp[i * 4] = pls[i].pos.x; lp[i * 4 + 1] = pls[i].pos.y; lp[i * 4 + 2] = pls[i].pos.z; lp[i * 4 + 3] = spot ? 2.f : 1.f;
            V3 c = l.color * (l.intensity * 10.0f);
            lc[i * 4] = c.x; lc[i * 4 + 1] = c.y; lc[i * 4 + 2] = c.z; lc[i * 4 + 3] = std::max(0.1f, l.range);
            ld[i * 4] = d.x; ld[i * 4 + 1] = d.y; ld[i * 4 + 2] = d.z;
            ld[i * 4 + 3] = std::cos(l.angle * kDeg);
            li[i] = std::cos(l.angle * 0.7f * kDeg);
        }
        glUniform1i(U.nL, (GLint)pls.size());
        glUniform4fv(U.lPos, 4, lp);
        glUniform4fv(U.lCol, 4, lc);
        glUniform4fv(U.lDir, 4, ld);
        glUniform1fv(U.lInner, 4, li);
    }
    for (int i = 0; i < 5; i++) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, whiteTex);
    }
    if (shadowsOn) {
        glActiveTexture(GL_TEXTURE5);
        glBindTexture(GL_TEXTURE_2D, shadowTex);
    }
    glActiveTexture(GL_TEXTURE0);

    auto setSimple = [&](const V3& col, float metal, float rough, float selv, bool checker) {
        glUniform4f(U.albedo, col.x, col.y, col.z, 1.0f);
        glUniform1f(U.metal, metal);
        glUniform1f(U.rough, rough);
        glUniform1f(U.sel, selv);
        glUniform1f(U.checker, checker ? 1.0f : 0.0f);
        glUniform4f(U.hasTex, 0, 0, 0, 0);
        glUniform1f(U.baseA, 0.0f);
        glUniform3f(U.emis, 0, 0, 0);
        glUniform1f(U.alpha, 0.0f);
    };

    for (size_t i = 0; i < n; i++) {
        if (!vis[i]) continue;
        const GameObject& o = objs[i];
        const MeshRenderer* mr = o.mesh();
        const ModelRenderer* mdr = o.model();
        if (!mr && !mdr) continue;
        // frustum + tiny-object culling, primitive LOD
        V3 bmn, bmx;
        worldBounds(i, bmn, bmx);
        const V3 bc = (bmn + bmx) * 0.5f;
        const float br = vlen(bmx - bmn) * 0.5f;
        if (!frustum.sees(bc, br)) { statCulled++; continue; }
        const float dd = vlen(bc - eye);
        if (dd > br && br * (float)vh / (2.0f * th) / dd < 0.75f) { statCulled++; continue; }
        const bool farAway = dd > br * 14.0f;
        statDrawn++;
        float nm[9];
        normalMat3(world[i], nm);
        glUniformMatrix4fv(U.model, 1, GL_FALSE, world[i].m);
        glUniformMatrix3fv(U.nrm, 1, GL_FALSE, nm);
        float selv = (!play && o.id == sel) ? 1.0f : 0.0f;
        if (mdr) {
            auto it = models.find(mdr->asset);
            if (it != models.end()) {
                ModelData& md = *it->second;
                if (!md.uploaded) uploadModel(md);
                for (auto& s : md.subs) {
                    const MatData& mt = md.mats[std::min<size_t>((size_t)std::max(0, s.mat), md.mats.size() - 1)];
                    glUniform4f(U.albedo, mt.base[0] * mdr->tint.x, mt.base[1] * mdr->tint.y, mt.base[2] * mdr->tint.z, mt.base[3]);
                    glUniform1f(U.metal, mt.metal * mdr->metallic);
                    glUniform1f(U.rough, mt.rough * mdr->roughness);
                    glUniform1f(U.sel, selv);
                    glUniform1f(U.checker, 0.0f);
                    auto bind = [&](int unit, int img, bool srgb) -> float {
                        glActiveTexture(GL_TEXTURE0 + unit);
                        GLuint t = 0;
                        if (img >= 0 && img < (int)md.imgs.size()) t = srgb ? md.texSRGB[img] : md.texLin[img];
                        glBindTexture(GL_TEXTURE_2D, t ? t : whiteTex);
                        return t ? 1.0f : 0.0f;
                    };
                    float hb = bind(0, mt.tBase, true), hn = bind(1, mt.tNorm, false), hm = bind(2, mt.tMR, false),
                          ha = bind(3, mt.tAO, false), he = bind(4, mt.tEmis, true);
                    glActiveTexture(GL_TEXTURE0);
                    glUniform4f(U.hasTex, hb, hn, hm, ha);
                    glUniform1f(U.baseA, he);
                    glUniform1f(U.normScale, mt.normScale);
                    glUniform3f(U.emis, mt.emis[0], mt.emis[1], mt.emis[2]);
                    glUniform1f(U.alpha, mt.alphaCut);
                    if (mt.dbl) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
                    glBindVertexArray(s.vao);
                    glDrawElements(GL_TRIANGLES, s.count, GL_UNSIGNED_INT, 0);
                }
                glEnable(GL_CULL_FACE);
                for (int k = 0; k < 5; k++) { glActiveTexture(GL_TEXTURE0 + k); glBindTexture(GL_TEXTURE_2D, whiteTex); }
                glActiveTexture(GL_TEXTURE0);
                glUniform4f(U.hasTex, 0, 0, 0, 0);
                glUniform1f(U.baseA, 0.0f);
                glUniform1f(U.alpha, 0.0f);
                continue;
            }
            // model not loaded yet (or failed): grey placeholder box
            setSimple(V3(0.5f, 0.5f, 0.55f), 0, 0.8f, selv, false);
            glUniform1f(U.normScale, 1.0f);
            glBindVertexArray(meshes[T_CUBE].vao);
            glDrawElements(GL_TRIANGLES, meshes[T_CUBE].count, GL_UNSIGNED_SHORT, 0);
            continue;
        }
        if (mr->mesh < 0 || mr->mesh >= T_PRIM) continue;
        setSimple(mr->color, mr->metallic, mr->roughness, selv, mr->mesh == MK_PLANE);
        glUniform1f(U.normScale, 1.0f);
        const Mesh& m = (farAway ? lodMeshes : meshes)[mr->mesh];
        if (farAway && m.vao != meshes[mr->mesh].vao) statLod++;
        glBindVertexArray(m.vao);
        glDrawElements(GL_TRIANGLES, m.count, GL_UNSIGNED_SHORT, 0);
    }

    if (play) {
        finishFrame();
        return;
    }

    // ---- grid + world axes
    if (showGrid) {
        glUseProgram(progLine);
        glUniformMatrix4fv(lineVP, 1, GL_FALSE, VP.m);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        const float cMinor[4] = {0.55f, 0.55f, 0.6f, 0.18f}, cMajor[4] = {0.75f, 0.75f, 0.8f, 0.35f},
                    cX[4] = {0.95f, 0.25f, 0.25f, 0.9f}, cZ[4] = {0.25f, 0.45f, 1.0f, 0.9f};
        drawLines(*this, gridMinor, cMinor);
        drawLines(*this, gridMajor, cMajor);
        drawLines(*this, axisX, cX);
        drawLines(*this, axisZ, cZ);
        glDisable(GL_BLEND);
    }

    // ---- editor-only helpers (unlit): light icons, empty / player markers, transform gizmo
    glUseProgram(progObj);
    glUniform1f(U.unlit, 1.0f);
    glUniform1f(U.sel, 0.0f);

    auto drawMeshAt = [&](int meshIdx, const M4& m, const V3& c) {
        glUniformMatrix4fv(U.model, 1, GL_FALSE, m.m);
        glUniform4f(U.albedo, c.x, c.y, c.z, 1.0f);
        glBindVertexArray(meshes[meshIdx].vao);
        glDrawElements(GL_TRIANGLES, meshes[meshIdx].count, GL_UNSIGNED_SHORT, 0);
    };
    auto perp = [](const V3& d, V3& p, V3& q) {
        V3 h = std::fabs(d.y) > 0.9f ? V3(1, 0, 0) : V3(0, 1, 0);
        p = vnorm(cross(d, h));
        q = cross(d, p);
    };
    glDisable(GL_CULL_FACE);
    for (size_t i = 0; i < n; i++) {
        if (!vis[i]) continue;
        const GameObject& o = objs[i];
        const Light* l = o.light();
        bool isSel = o.id == sel;
        V3 wp = mtrans(world[i]);
        if (l) {
            V3 c = isSel ? V3(1.0f, 0.55f, 0.1f) : l->color;
            drawMeshAt(T_SPHERE, basisModel(wp, V3(0.35f, 0, 0), V3(0, 0.35f, 0), V3(0, 0, 0.35f)), c);
            if (l->kind != LK_POINT) {
                V3 d = lightDirOf(world[i]), p, q;
                perp(d, p, q);
                float len = l->kind == LK_SUN ? 2.0f : 1.4f;
                drawMeshAt(T_CYLINDER, basisModel(wp + d * (len * 0.5f), p * 0.05f, d * len, q * 0.05f), c);
                drawMeshAt(T_CONE, basisModel(wp + d * (len + 0.2f), p * 0.2f, d * 0.4f, q * 0.2f), c);
            }
        } else if (!o.mesh() && !o.model()) {
            // empty GameObject / player start: three small axes along its local directions
            V3 ax = vnorm(xformDir(world[i], V3(1, 0, 0))), ay = vnorm(xformDir(world[i], V3(0, 1, 0))),
               az = vnorm(xformDir(world[i], V3(0, 0, 1)));
            float L = o.player() ? 0.5f : 0.3f;
            V3 cx = isSel ? V3(1.0f, 0.55f, 0.1f) : V3(0.95f, 0.3f, 0.3f), cy = isSel ? cx : V3(0.3f, 0.9f, 0.3f),
               cz = isSel ? cx : V3(0.35f, 0.5f, 1.0f);
            drawMeshAt(T_CYLINDER, basisModel(wp + ax * (L * 0.5f), ay * 0.02f, ax * L, az * 0.02f), cx);
            drawMeshAt(T_CYLINDER, basisModel(wp + ay * (L * 0.5f), ax * 0.02f, ay * L, az * 0.02f), cy);
            drawMeshAt(T_CYLINDER, basisModel(wp + az * (L * 0.5f), ax * 0.02f, az * L, ay * 0.02f), cz);
            if (o.player()) {
                // forward arrow (-Z) so the spawn direction is visible
                V3 fw = vnorm(xformDir(world[i], V3(0, 0, -1)));
                drawMeshAt(T_CONE, basisModel(wp + fw * 0.75f, ax * 0.18f, fw * 0.4f, ay * 0.18f), V3(1.0f, 0.8f, 0.2f));
            }
        }
    }

    int si = indexOf(sel);
    if (si >= 0 && vis[(size_t)si] && tool != TOOL_SELECT) {
        glDisable(GL_DEPTH_TEST);
        V3 sp = mtrans(world[(size_t)si]);
        float L = vlen(sp - eye) * 0.16f;
        float w = L * 0.05f, tip = L * 0.28f;
        const V3 dirs[3] = {V3(1, 0, 0), V3(0, 1, 0), V3(0, 0, 1)};
        const V3 ps[3] = {V3(0, 1, 0), V3(1, 0, 0), V3(1, 0, 0)};
        const V3 qs[3] = {V3(0, 0, 1), V3(0, 0, 1), V3(0, 1, 0)};
        const V3 cols[3] = {V3(0.95f, 0.25f, 0.25f), V3(0.3f, 0.9f, 0.3f), V3(0.3f, 0.5f, 1.0f)};
        for (int i = 0; i < 3; i++) {
            bool active = (axis == 0) || (axis == i + 1);
            V3 c = active ? cols[i] : cols[i] * 0.35f;
            drawMeshAt(T_CYLINDER, basisModel(sp + dirs[i] * (L * 0.5f), ps[i] * w, dirs[i] * L, qs[i] * w), c);
            int tm = (tool == TOOL_SCALE) ? T_CUBE : T_CONE;
            float tw = (tool == TOOL_SCALE) ? tip * 0.9f : w * 3.5f;
            float th2 = (tool == TOOL_SCALE) ? tip * 0.9f : tip;
            drawMeshAt(tm, basisModel(sp + dirs[i] * (L + th2 * 0.5f), ps[i] * tw, dirs[i] * th2, qs[i] * tw), c);
        }
        glEnable(GL_DEPTH_TEST);
    }
    glEnable(GL_CULL_FACE);
    glUniform1f(U.unlit, 0.0f);
    finishFrame();
}

std::string Engine::stats() const {
    return std::to_string(statDrawn) + "," + std::to_string(statCulled) + "," + std::to_string(statLod);
}
