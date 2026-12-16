// HIND ENGINE - component property descriptions and factory.
#include "Components.h"
#include <sstream>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

const char* meshNames() { return "Cube,Sphere,Plane,Cylinder,Cone"; }

void MeshRenderer::visit(PropVisitor& v) {
    v.e("mesh", mesh, "Cube,Sphere,Plane,Cylinder,Cone");
    v.c("color", color);
    v.f("metallic", metallic, 0.0f, 1.0f);
    v.f("roughness", roughness, 0.0f, 1.0f);
    v.b("castShadow", castShadow);
}

void ModelRenderer::visit(PropVisitor& v) {
    v.s("asset", asset, true);
    v.c("tint", tint);
    v.f("metallic", metallic, 0.0f, 1.0f);
    v.f("roughness", roughness, 0.0f, 1.0f);
    v.b("castShadow", castShadow);
}

void Light::visit(PropVisitor& v) {
    v.e("kind", kind, "Point,Spot,Sun");
    v.c("color", color);
    v.f("intensity", intensity, 0.0f, 100.0f);
    v.f("range", range, 0.1f, 500.0f);
    v.f("angle", angle, 1.0f, 89.0f);
}

void BoxCollider::visit(PropVisitor& v) {
    v.b("enabled", enabled);
    v.b("autoFit", autoFit);
    v.v3("center", center);
    v.v3("size", size);
}

void PlayerController::visit(PropVisitor& v) {
    v.f("speed", speed, 0.1f, 50.0f);
    v.f("jumpSpeed", jumpSpeed, 0.0f, 50.0f);
    v.f("gravity", gravity, 0.1f, 100.0f);
    v.f("eyeHeight", eyeHeight, 0.2f, 5.0f);
    v.f("radius", radius, 0.05f, 3.0f);
    v.f("height", height, 0.3f, 6.0f);
}

void Rigidbody::visit(PropVisitor& v) {
    v.f("mass", mass, 0.01f, 1000.0f);
    v.b("useGravity", useGravity);
    v.b("isKinematic", isKinematic);
    v.f("drag", drag, 0.0f, 10.0f);
    v.f("bounciness", bounciness, 0.0f, 1.0f);
    v.f("friction", friction, 0.0f, 1.0f);
}

std::string Animator::encode() const {
    std::string out;
    char b[200];
    for (size_t i = 0; i < keys.size(); i++) {
        const Key& k = keys[i];
        std::snprintf(b, sizeof b, "%.5g %.7g %.7g %.7g %.7g %.7g %.7g %.7g %.7g %.7g", k.t, k.pos.x, k.pos.y, k.pos.z, k.rot.x, k.rot.y, k.rot.z, k.scl.x, k.scl.y, k.scl.z);
        if (i) out += '|';
        out += b;
    }
    return out;
}

void Animator::decode(const std::string& s) {
    keys.clear();
    std::istringstream in(s);
    std::string part;
    while (std::getline(in, part, '|')) {
        Key k;
        float f[10];
        int n = std::sscanf(part.c_str(), "%f %f %f %f %f %f %f %f %f %f", &f[0], &f[1], &f[2], &f[3], &f[4], &f[5], &f[6], &f[7], &f[8], &f[9]);
        if (n != 10) continue;
        bool finite = true;
        for (float x : f) if (!(x == x) || x > 1e12f || x < -1e12f) finite = false;
        if (!finite || f[0] < 0) continue;
        k.t = f[0]; k.pos = V3(f[1], f[2], f[3]); k.rot = V3(f[4], f[5], f[6]);
        k.scl = V3(std::max(0.001f, f[7]), std::max(0.001f, f[8]), std::max(0.001f, f[9]));
        addKey(k);
    }
}

void Animator::addKey(const Key& k) {
    for (auto& e : keys) if (std::fabs(e.t - k.t) < 1e-3f) { e = k; e.t = k.t; return; }
    keys.push_back(k);
    std::sort(keys.begin(), keys.end(), [](const Key& a, const Key& b) { return a.t < b.t; });
}

void Animator::sample(float t, V3& pos, V3& rot, V3& scl) const {
    if (keys.empty()) return;
    if (t <= keys.front().t || keys.size() == 1) { pos = keys.front().pos; rot = keys.front().rot; scl = keys.front().scl; return; }
    if (t >= keys.back().t) { pos = keys.back().pos; rot = keys.back().rot; scl = keys.back().scl; return; }
    size_t i = 1;
    while (i < keys.size() && keys[i].t < t) i++;
    const Key &a = keys[i - 1], &b = keys[i];
    float u = (t - a.t) / std::max(1e-6f, b.t - a.t);
    pos = a.pos + (b.pos - a.pos) * u;
    rot = a.rot + (b.rot - a.rot) * u;
    scl = a.scl + (b.scl - a.scl) * u;
}

void Animator::visit(PropVisitor& v) {
    v.b("loop", loop);
    v.b("pingPong", pingPong);
    v.b("playOnStart", playOnStart);
    v.f("speed", speed, 0.05f, 10.0f);
    char info[64];
    std::snprintf(info, sizeof info, "%d keys / %.2f s", (int)keys.size(), duration());
    std::string shown = info;
    v.s("keys", shown, true);
    std::string data = encode();               // hidden property ("_" prefix): the real data, saved with the scene
    std::string before = data;
    v.s("_keys", data, true);
    if (data != before) decode(data);
}

void AudioSource::visit(PropVisitor& v) {
    v.s("clip", clip, false);
    v.f("volume", volume, 0.0f, 1.0f);
    v.b("loop", loop);
    v.b("playOnStart", playOnStart);
    v.b("spatial", spatial);
    v.f("minDistance", minDistance, 0.1f, 100.0f);
    v.f("maxDistance", maxDistance, 1.0f, 500.0f);
}

void Script::visit(PropVisitor& v) { v.s("file", file, false); }

void NavAgent::visit(PropVisitor& v) {
    v.b("enabled", enabled);
    v.s("target", target, false);
    v.f("speed", speed, 0.1f, 30.0f);
    v.f("stoppingDistance", stoppingDistance, 0.05f, 20.0f);
    v.f("radius", radius, 0.05f, 3.0f);
}

std::unique_ptr<Component> makeComponent(const std::string& n) {
    if (n == "Script") return std::unique_ptr<Component>(new Script());
    if (n == "NavAgent") return std::unique_ptr<Component>(new NavAgent());
    if (n == "Rigidbody") return std::unique_ptr<Component>(new Rigidbody());
    if (n == "Animator") return std::unique_ptr<Component>(new Animator());
    if (n == "AudioSource") return std::unique_ptr<Component>(new AudioSource());
    if (n == "MeshRenderer") return std::unique_ptr<Component>(new MeshRenderer());
    if (n == "ModelRenderer") return std::unique_ptr<Component>(new ModelRenderer());
    if (n == "Light") return std::unique_ptr<Component>(new Light());
    if (n == "BoxCollider") return std::unique_ptr<Component>(new BoxCollider());
    if (n == "PlayerController") return std::unique_ptr<Component>(new PlayerController());
    return nullptr;
}

GameObject GameObject::clone() const {
    GameObject o;
    o.id = id; o.name = name; o.tag = tag; o.parent = parent; o.active = active;
    o.pos = pos; o.rot = rot; o.scl = scl;
    for (auto& c : comps) o.comps.push_back(c->clone());
    return o;
}

void Environment::visit(PropVisitor& v) {
    v.c("skyTop", skyTop);
    v.c("skyBottom", skyBottom);
    v.b("fog", fog);
    v.f("fogDensity", fogDensity, 0.0f, 0.2f);
    v.c("fogColor", fogColor);
    v.f("exposure", exposure, 0.2f, 4.0f);
    v.f("ambient", ambient, 0.0f, 3.0f);
    v.b("bloom", bloom);
    v.f("bloomThreshold", bloomThreshold, 0.0f, 1.0f);
    v.f("bloomIntensity", bloomIntensity, 0.0f, 2.0f);
}
