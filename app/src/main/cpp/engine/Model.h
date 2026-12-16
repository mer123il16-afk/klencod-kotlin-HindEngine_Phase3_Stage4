#pragma once
// glTF 2.0 / GLB model data (CPU side) + GL handles filled in by Render.cpp
#include <string>
#include <vector>
#include <memory>
#include <cstdint>
#include <GLES3/gl3.h>
#include "MathUtil.h"

struct ImageData {
    int w = 1, h = 1;
    std::vector<unsigned char> px;   // RGBA8
};

struct MatData {
    float base[4] = {1, 1, 1, 1};
    float metal = 0.0f, rough = 0.8f;
    float emis[3] = {0, 0, 0};
    float normScale = 1.0f;
    float alphaCut = 0.0f;           // >0 => alpha-tested
    bool dbl = false;
    int tBase = -1, tNorm = -1, tMR = -1, tAO = -1, tEmis = -1;   // image indices
};

struct SubMesh {
    std::vector<float> v;            // pos3 nrm3 uv2
    std::vector<uint32_t> idx;
    int mat = 0;
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei count = 0;
};

struct ModelData {
    std::string path;
    std::vector<SubMesh> subs;
    std::vector<MatData> mats;
    std::vector<ImageData> imgs;
    V3 bmin, bmax;
    size_t verts = 0, tris = 0;
    // GL side
    bool uploaded = false;
    std::vector<GLuint> texSRGB, texLin;   // per image (0 = not created)
};

// Parses .glb / .gltf (meshes with baked node transforms, PBR materials, textures).
// Returns nullptr and fills err on failure. Safe to call from any thread (no GL calls).
std::shared_ptr<ModelData> parseModel(const std::string& path, int maxTex, std::string& err);
