// HIND ENGINE - glTF/GLB loader built on tinygltf (+ stb_image for PNG/JPG textures)
#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_STB_IMAGE_WRITE
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_EXTERNAL_IMAGE_DUMMY
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include "stb_image.h"
#include "tiny_gltf.h"
#include "Model.h"
#include <cmath>
#include <cstring>
#include <algorithm>

namespace {

struct ImgCtx { int maxTex; };

// Custom image decoder: stb_image -> RGBA8, box-downscaled to maxTex. Never fails the whole model.
bool decodeImage(tinygltf::Image* img, const int, std::string*, std::string* warn, int, int,
                 const unsigned char* bytes, int size, void* ud) {
    int maxTex = ud ? ((ImgCtx*)ud)->maxTex : 1024;
    int w = 0, h = 0, n = 0;
    unsigned char* d = bytes ? stbi_load_from_memory(bytes, size, &w, &h, &n, 4) : nullptr;
    std::vector<unsigned char> px;
    if (!d || w < 1 || h < 1) {
        if (warn) *warn += "image could not be decoded, using white\n";
        w = h = 1;
        px.assign(4, 255);
    } else {
        px.assign(d, d + (size_t)w * h * 4);
        stbi_image_free(d);
        while (w > maxTex || h > maxTex) {
            int nw = std::max(1, w / 2), nh = std::max(1, h / 2);
            std::vector<unsigned char> o((size_t)nw * nh * 4);
            for (int y = 0; y < nh; y++)
                for (int x = 0; x < nw; x++)
                    for (int c = 0; c < 4; c++) {
                        int x0 = std::min(w - 1, x * 2), x1 = std::min(w - 1, x * 2 + 1);
                        int y0 = std::min(h - 1, y * 2), y1 = std::min(h - 1, y * 2 + 1);
                        int s = px[((size_t)y0 * w + x0) * 4 + c] + px[((size_t)y0 * w + x1) * 4 + c] +
                                px[((size_t)y1 * w + x0) * 4 + c] + px[((size_t)y1 * w + x1) * 4 + c];
                        o[((size_t)y * nw + x) * 4 + c] = (unsigned char)(s / 4);
                    }
            px.swap(o);
            w = nw; h = nh;
        }
    }
    img->width = w; img->height = h; img->component = 4; img->bits = 8;
    img->pixel_type = TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE;
    img->image = std::move(px);
    return true;
}

struct Mat4d { double m[16]; };  // column-major
Mat4d ident() { Mat4d r; for (int i = 0; i < 16; i++) r.m[i] = (i % 5 == 0); return r; }
Mat4d mulD(const Mat4d& a, const Mat4d& b) {
    Mat4d r;
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++) {
            double s = 0;
            for (int k = 0; k < 4; k++) s += a.m[k * 4 + row] * b.m[c * 4 + k];
            r.m[c * 4 + row] = s;
        }
    return r;
}
Mat4d nodeMatrix(const tinygltf::Node& n) {
    if (n.matrix.size() == 16) {
        Mat4d r;
        for (int i = 0; i < 16; i++) r.m[i] = n.matrix[i];
        return r;
    }
    double t[3] = {0, 0, 0}, s[3] = {1, 1, 1}, q[4] = {0, 0, 0, 1};
    if (n.translation.size() == 3) for (int i = 0; i < 3; i++) t[i] = n.translation[i];
    if (n.scale.size() == 3) for (int i = 0; i < 3; i++) s[i] = n.scale[i];
    if (n.rotation.size() == 4) for (int i = 0; i < 4; i++) q[i] = n.rotation[i];
    double l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (l > 1e-12) for (int i = 0; i < 4; i++) q[i] /= l;
    double x = q[0], y = q[1], z = q[2], w = q[3];
    Mat4d r = ident();
    r.m[0] = (1 - 2 * (y * y + z * z)) * s[0]; r.m[1] = (2 * (x * y + z * w)) * s[0]; r.m[2] = (2 * (x * z - y * w)) * s[0];
    r.m[4] = (2 * (x * y - z * w)) * s[1]; r.m[5] = (1 - 2 * (x * x + z * z)) * s[1]; r.m[6] = (2 * (y * z + x * w)) * s[1];
    r.m[8] = (2 * (x * z + y * w)) * s[2]; r.m[9] = (2 * (y * z - x * w)) * s[2]; r.m[10] = (1 - 2 * (x * x + y * y)) * s[2];
    r.m[12] = t[0]; r.m[13] = t[1]; r.m[14] = t[2];
    return r;
}

bool readFloats(const tinygltf::Model& m, int accIdx, int comps, std::vector<float>& out) {
    if (accIdx < 0 || accIdx >= (int)m.accessors.size()) return false;
    const auto& a = m.accessors[accIdx];
    if (a.bufferView < 0 || a.bufferView >= (int)m.bufferViews.size()) return false;
    const auto& bv = m.bufferViews[a.bufferView];
    if (bv.buffer < 0 || bv.buffer >= (int)m.buffers.size()) return false;
    const auto& buf = m.buffers[bv.buffer];
    int nc = tinygltf::GetNumComponentsInType(a.type);
    int cs = tinygltf::GetComponentSizeInBytes(a.componentType);
    if (nc < comps || nc <= 0 || cs <= 0) return false;
    int st = a.ByteStride(bv);
    size_t stride = st > 0 ? (size_t)st : (size_t)nc * cs;
    size_t off = bv.byteOffset + a.byteOffset;
    if (a.count == 0) { out.clear(); return true; }
    if (off + (a.count - 1) * stride + (size_t)nc * cs > buf.data.size()) return false;
    out.assign(a.count * comps, 0.f);
    for (size_t i = 0; i < a.count; i++) {
        const unsigned char* p = buf.data.data() + off + i * stride;
        for (int c = 0; c < comps; c++) {
            const unsigned char* q = p + (size_t)c * cs;
            float v = 0;
            switch (a.componentType) {
                case TINYGLTF_COMPONENT_TYPE_FLOAT: { float f; std::memcpy(&f, q, 4); v = f; break; }
                case TINYGLTF_COMPONENT_TYPE_BYTE: v = a.normalized ? std::max(-1.f, *(const int8_t*)q / 127.f) : (float)*(const int8_t*)q; break;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: v = a.normalized ? *q / 255.f : (float)*q; break;
                case TINYGLTF_COMPONENT_TYPE_SHORT: { int16_t s; std::memcpy(&s, q, 2); v = a.normalized ? std::max(-1.f, s / 32767.f) : (float)s; break; }
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: { uint16_t s; std::memcpy(&s, q, 2); v = a.normalized ? s / 65535.f : (float)s; break; }
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: { uint32_t s; std::memcpy(&s, q, 4); v = (float)s; break; }
                default: return false;
            }
            out[i * comps + c] = v;
        }
    }
    return true;
}

bool readIndices(const tinygltf::Model& m, int accIdx, std::vector<uint32_t>& out) {
    if (accIdx < 0 || accIdx >= (int)m.accessors.size()) return false;
    const auto& a = m.accessors[accIdx];
    if (a.bufferView < 0 || a.bufferView >= (int)m.bufferViews.size()) return false;
    const auto& bv = m.bufferViews[a.bufferView];
    if (bv.buffer < 0 || bv.buffer >= (int)m.buffers.size()) return false;
    const auto& buf = m.buffers[bv.buffer];
    int cs = tinygltf::GetComponentSizeInBytes(a.componentType);
    if (cs <= 0) return false;
    int st = a.ByteStride(bv);
    size_t stride = st > 0 ? (size_t)st : (size_t)cs;
    size_t off = bv.byteOffset + a.byteOffset;
    if (a.count == 0) { out.clear(); return true; }
    if (off + (a.count - 1) * stride + cs > buf.data.size()) return false;
    out.resize(a.count);
    for (size_t i = 0; i < a.count; i++) {
        const unsigned char* p = buf.data.data() + off + i * stride;
        switch (a.componentType) {
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: out[i] = *p; break;
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: { uint16_t s; std::memcpy(&s, p, 2); out[i] = s; break; }
            case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: { uint32_t s; std::memcpy(&s, p, 4); out[i] = s; break; }
            default: return false;
        }
    }
    return true;
}

int texImage(const tinygltf::Model& m, int texIndex) {
    if (texIndex < 0 || texIndex >= (int)m.textures.size()) return -1;
    int s = m.textures[texIndex].source;
    return (s >= 0 && s < (int)m.images.size()) ? s : -1;
}

struct Ctx {
    const tinygltf::Model* gm;
    ModelData* md;
    bool first = true;
    std::string err;
};

void addPrimitive(Ctx& c, const tinygltf::Primitive& pr, const Mat4d& M) {
    const auto& gm = *c.gm;
    if (pr.mode != -1 && pr.mode != TINYGLTF_MODE_TRIANGLES) return;  // only triangle lists
    auto itp = pr.attributes.find("POSITION");
    if (itp == pr.attributes.end()) return;
    std::vector<float> P, N, UV;
    if (!readFloats(gm, itp->second, 3, P) || P.empty()) { c.err += "bad POSITION accessor\n"; return; }
    size_t nv = P.size() / 3;
    auto itn = pr.attributes.find("NORMAL");
    bool hasN = itn != pr.attributes.end() && readFloats(gm, itn->second, 3, N) && N.size() == nv * 3;
    auto itu = pr.attributes.find("TEXCOORD_0");
    bool hasUV = itu != pr.attributes.end() && readFloats(gm, itu->second, 2, UV) && UV.size() == nv * 2;

    std::vector<uint32_t> I;
    if (pr.indices >= 0) {
        if (!readIndices(gm, pr.indices, I)) { c.err += "bad index accessor\n"; return; }
    } else {
        I.resize(nv);
        for (size_t i = 0; i < nv; i++) I[i] = (uint32_t)i;
    }
    I.resize(I.size() / 3 * 3);
    for (uint32_t v : I) if (v >= nv) { c.err += "index out of range\n"; return; }

    // transform
    const double* m = M.m;
    V3 c0(m[0], m[1], m[2]), c1(m[4], m[5], m[6]), c2(m[8], m[9], m[10]);
    V3 k0 = cross(c1, c2), k1 = cross(c2, c0), k2 = cross(c0, c1);   // cofactor columns (inverse transpose)
    bool flip = dot(c0, k0) < 0;
    if (!hasN) {
        N.assign(nv * 3, 0.f);
        for (size_t t = 0; t + 2 < I.size(); t += 3) {
            V3 a(P[I[t] * 3], P[I[t] * 3 + 1], P[I[t] * 3 + 2]), b(P[I[t + 1] * 3], P[I[t + 1] * 3 + 1], P[I[t + 1] * 3 + 2]),
               d(P[I[t + 2] * 3], P[I[t + 2] * 3 + 1], P[I[t + 2] * 3 + 2]);
            V3 fn = cross(b - a, d - a);
            for (int k = 0; k < 3; k++) { N[I[t + k] * 3] += fn.x; N[I[t + k] * 3 + 1] += fn.y; N[I[t + k] * 3 + 2] += fn.z; }
        }
    }
    SubMesh sm;
    sm.v.resize(nv * 8);
    for (size_t i = 0; i < nv; i++) {
        double x = P[i * 3], y = P[i * 3 + 1], z = P[i * 3 + 2];
        float wx = (float)(m[0] * x + m[4] * y + m[8] * z + m[12]);
        float wy = (float)(m[1] * x + m[5] * y + m[9] * z + m[13]);
        float wz = (float)(m[2] * x + m[6] * y + m[10] * z + m[14]);
        V3 n = vnorm(k0 * N[i * 3] + k1 * N[i * 3 + 1] + k2 * N[i * 3 + 2]);
        float* o = &sm.v[i * 8];
        o[0] = wx; o[1] = wy; o[2] = wz; o[3] = n.x; o[4] = n.y; o[5] = n.z;
        o[6] = hasUV ? UV[i * 2] : 0.f; o[7] = hasUV ? UV[i * 2 + 1] : 0.f;
        if (c.first) { c.md->bmin = c.md->bmax = V3(wx, wy, wz); c.first = false; }
        c.md->bmin = V3(std::min(c.md->bmin.x, wx), std::min(c.md->bmin.y, wy), std::min(c.md->bmin.z, wz));
        c.md->bmax = V3(std::max(c.md->bmax.x, wx), std::max(c.md->bmax.y, wy), std::max(c.md->bmax.z, wz));
    }
    sm.idx = I;
    if (flip) for (size_t t = 0; t + 2 < sm.idx.size(); t += 3) std::swap(sm.idx[t + 1], sm.idx[t + 2]);
    sm.mat = (pr.material >= 0 && pr.material < (int)gm.materials.size()) ? pr.material : (int)c.md->mats.size() - 1;
    c.md->verts += nv;
    c.md->tris += sm.idx.size() / 3;
    c.md->subs.push_back(std::move(sm));
}

void visit(Ctx& c, int ni, const Mat4d& parent, int depth) {
    const auto& gm = *c.gm;
    if (ni < 0 || ni >= (int)gm.nodes.size() || depth > 64) return;
    const auto& n = gm.nodes[ni];
    Mat4d M = mulD(parent, nodeMatrix(n));
    if (n.mesh >= 0 && n.mesh < (int)gm.meshes.size())
        for (const auto& pr : gm.meshes[n.mesh].primitives) addPrimitive(c, pr, M);
    for (int ch : n.children) visit(c, ch, M, depth + 1);
}

}  // namespace

std::shared_ptr<ModelData> parseModel(const std::string& path, int maxTex, std::string& err) {
    tinygltf::TinyGLTF loader;
    tinygltf::Model gm;
    std::string e, w;
    ImgCtx ictx{maxTex};
    loader.SetImageLoader(decodeImage, &ictx);
    std::string low = path;
    for (auto& ch : low) ch = (char)std::tolower((unsigned char)ch);
    bool glb = low.size() >= 4 && low.compare(low.size() - 4, 4, ".glb") == 0;
    bool ok = glb ? loader.LoadBinaryFromFile(&gm, &e, &w, path) : loader.LoadASCIIFromFile(&gm, &e, &w, path);
    if (!ok) {
        err = "Cannot load model: " + (e.empty() ? std::string("unknown error") : e);
        return nullptr;
    }
    auto md = std::make_shared<ModelData>();
    md->path = path;
    for (const auto& im : gm.images) {
        ImageData d;
        d.w = std::max(1, im.width); d.h = std::max(1, im.height);
        d.px = im.image;
        if (d.px.size() < (size_t)d.w * d.h * 4) { d.w = d.h = 1; d.px.assign(4, 255); }
        md->imgs.push_back(std::move(d));
    }
    for (const auto& m : gm.materials) {
        MatData r;
        const auto& pb = m.pbrMetallicRoughness;
        for (int i = 0; i < 4 && i < (int)pb.baseColorFactor.size(); i++) r.base[i] = (float)pb.baseColorFactor[i];
        r.metal = (float)pb.metallicFactor;
        r.rough = (float)pb.roughnessFactor;
        for (int i = 0; i < 3 && i < (int)m.emissiveFactor.size(); i++) r.emis[i] = (float)m.emissiveFactor[i];
        r.tBase = texImage(gm, pb.baseColorTexture.index);
        r.tMR = texImage(gm, pb.metallicRoughnessTexture.index);
        r.tNorm = texImage(gm, m.normalTexture.index);
        r.normScale = (float)m.normalTexture.scale;
        r.tAO = texImage(gm, m.occlusionTexture.index);
        r.tEmis = texImage(gm, m.emissiveTexture.index);
        r.dbl = m.doubleSided;
        if (m.alphaMode == "MASK") r.alphaCut = (float)std::max(0.01, m.alphaCutoff);
        else if (m.alphaMode == "BLEND") r.alphaCut = 0.4f;
        md->mats.push_back(r);
    }
    md->mats.push_back(MatData());  // default material (index = last)

    Ctx c{&gm, md.get()};
    std::vector<int> roots;
    if (!gm.scenes.empty()) {
        int si = (gm.defaultScene >= 0 && gm.defaultScene < (int)gm.scenes.size()) ? gm.defaultScene : 0;
        roots = gm.scenes[si].nodes;
    } else {
        std::vector<char> child(gm.nodes.size(), 0);
        for (const auto& n : gm.nodes) for (int ch : n.children) if (ch >= 0 && ch < (int)child.size()) child[ch] = 1;
        for (size_t i = 0; i < gm.nodes.size(); i++) if (!child[i]) roots.push_back((int)i);
    }
    for (int r : roots) visit(c, r, ident(), 0);
    if (md->subs.empty()) {
        err = "Model has no triangle meshes" + (c.err.empty() ? std::string() : (": " + c.err));
        return nullptr;
    }
    if (md->verts > 2000000) {
        err = "Model is too heavy for this device (" + std::to_string(md->verts) + " vertices, limit 2,000,000)";
        return nullptr;
    }
    md->texSRGB.assign(md->imgs.size(), 0);
    md->texLin.assign(md->imgs.size(), 0);
    return md;
}
