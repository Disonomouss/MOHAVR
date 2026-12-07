#include "arms_ik.hpp"

#include <windows.h>

#include <safetyhook.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include "addresses.hpp"
#include "aim.hpp"
#include "bridge.hpp"
#include "config.hpp"
#include "log.hpp"
#include "names.hpp"
#include "offhand.hpp"
#include "offpistol.hpp"
#include "knife.hpp"
#include "rackround.hpp"
#include "pouchmag.hpp"
#include "reload.hpp"
#include "patch.hpp"
#include "viewmodel.hpp"
#include "vr_view.hpp"

namespace mohavr::armsik {
namespace {

// Unreal FMatrix: row vectors (p' = p * M), rows = X/Y/Z axes then the origin.
struct M4 { float m[4][4]; };
struct V3 { float x, y, z; };

const M4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

M4 Mul(const M4& a, const M4& b) {
    M4 r{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
    return r;
}
// Inverse of an affine matrix (a 3x3 block, possibly scaled, and a translation row).
M4 AffineInverse(const M4& a) {
    const float (&m)[4][4] = a.m;
    const float det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                      m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    M4 r{};
    if (std::fabs(det) < 1e-12f) return r;
    const float id = 1.0f / det;
    r.m[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) * id;
    r.m[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * id;
    r.m[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * id;
    r.m[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) * id;
    r.m[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * id;
    r.m[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * id;
    r.m[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) * id;
    r.m[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * id;
    r.m[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * id;
    for (int j = 0; j < 3; ++j) r.m[3][j] = -(m[3][0] * r.m[0][j] + m[3][1] * r.m[1][j] + m[3][2] * r.m[2][j]);
    r.m[3][3] = 1.0f;
    return r;
}
V3 Origin(const M4& a) { return {a.m[3][0], a.m[3][1], a.m[3][2]}; }
V3 Row(const M4& a, int i) { return {a.m[i][0], a.m[i][1], a.m[i][2]}; }
V3 Sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 Add(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 Scale(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float Len(V3 a) { return std::sqrt(Dot(a, a)); }
V3 Unit(V3 a) { const float l = Len(a); return l > 1e-6f ? Scale(a, 1.0f / l) : V3{0, 0, 0}; }

M4 Translate(V3 t) {
    M4 r = kIdentity;
    r.m[3][0] = t.x;
    r.m[3][1] = t.y;
    r.m[3][2] = t.z;
    return r;
}
// A row-vector matrix from a column-vector 3x3 rotation `rc`, about `pivotOld`, putting that pivot at `pivotNew`.
M4 FromColumnRotation(const float (&rc)[3][3], V3 pivotOld, V3 pivotNew) {
    M4 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = rc[j][i];
    const V3 po{pivotOld.x * r.m[0][0] + pivotOld.y * r.m[1][0] + pivotOld.z * r.m[2][0],
                pivotOld.x * r.m[0][1] + pivotOld.y * r.m[1][1] + pivotOld.z * r.m[2][1],
                pivotOld.x * r.m[0][2] + pivotOld.y * r.m[1][2] + pivotOld.z * r.m[2][2]};
    r.m[3][0] = pivotNew.x - po.x;
    r.m[3][1] = pivotNew.y - po.y;
    r.m[3][2] = pivotNew.z - po.z;
    r.m[3][3] = 1.0f;
    return r;
}
// The rigid move that turns direction `from` onto `to` about `pivotOld` and puts that pivot at `pivotNew`.
M4 SegmentMove(V3 pivotOld, V3 from, V3 pivotNew, V3 to) {
    const V3 a = Unit(from), b = Unit(to);
    const V3 v = Cross(a, b);
    const float c = Dot(a, b);
    float rc[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    if (c > -0.9999f) {
        const float k = 1.0f / (1.0f + c);
        const float vx[3][3] = {{0, -v.z, v.y}, {v.z, 0, -v.x}, {-v.y, v.x, 0}};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) {
                float vv = 0.0f;
                for (int t = 0; t < 3; ++t) vv += vx[i][t] * vx[t][j];
                rc[i][j] += vx[i][j] + vv * k;
            }
    }
    return FromColumnRotation(rc, pivotOld, pivotNew);
}
// A turn by `angle` about the line through `pivot` along `axis`.
// A segment turned onto a new direction AND a new hinge axis (the elbow's bend axis): the frame (dir, hinge,
// dir x hinge) old -> new, about `pivotOld`, which lands on `pivotNew`. The upper arm and the forearm share the hinge,
// so they meet at the elbow without a twist (round 20: each turned by its own shortest rotation, they didn't).
bool HingeMove(V3 pivotOld, V3 dirOld, V3 hingeOld, V3 pivotNew, V3 dirNew, V3 hingeNew, M4& out) {
    const V3 d0 = Unit(dirOld), d1 = Unit(dirNew);
    const V3 h0 = Unit(Sub(hingeOld, Scale(d0, Dot(hingeOld, d0)))), h1 = Unit(Sub(hingeNew, Scale(d1, Dot(hingeNew, d1))));
    if (Len(d0) < 0.5f || Len(d1) < 0.5f || Len(h0) < 0.5f || Len(h1) < 0.5f) return false;
    const V3 c0 = Cross(d0, h0), c1 = Cross(d1, h1);
    const V3 f0[3] = {d0, h0, c0}, f1[3] = {d1, h1, c1};
    float rc[3][3] = {};  // column-vector rotation: sum over k of f1[k] f0[k]^T
    for (int k = 0; k < 3; ++k) {
        const float a[3] = {f1[k].x, f1[k].y, f1[k].z}, b[3] = {f0[k].x, f0[k].y, f0[k].z};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) rc[i][j] += a[i] * b[j];
    }
    out = FromColumnRotation(rc, pivotOld, pivotNew);
    return true;
}
M4 AxisAngle(V3 pivot, V3 axis, float angle) {
    const V3 a = Unit(axis);
    const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
    const float rc[3][3] = {{c + t * a.x * a.x, t * a.x * a.y - s * a.z, t * a.x * a.z + s * a.y},
                            {t * a.x * a.y + s * a.z, c + t * a.y * a.y, t * a.y * a.z - s * a.x},
                            {t * a.x * a.z - s * a.y, t * a.y * a.z + s * a.x, c + t * a.z * a.z}};
    return FromColumnRotation(rc, pivot, pivot);
}
// A stretch by `k` along direction `axis` through `pivot`: x' = (x - p) S + p, S = I + (k-1) a^T a.
M4 Stretch(V3 pivot, V3 axis, float k) {
    const V3 a = Unit(axis);
    const float av[3] = {a.x, a.y, a.z};
    M4 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = (i == j ? 1.0f : 0.0f) + (k - 1.0f) * av[i] * av[j];
    const float p[3] = {pivot.x, pivot.y, pivot.z};
    for (int j = 0; j < 3; ++j) r.m[3][j] = p[j] - (p[0] * r.m[0][j] + p[1] * r.m[1][j] + p[2] * r.m[2][j]);
    r.m[3][3] = 1.0f;
    return r;
}

Config           g_cfg;
SafetyHookInline g_hook;  // UMOHASkeletalMeshComponent::UpdateTransform: puts the game's pose back afterwards
SafetyHookMid    g_mid;   // just before MeshObject->Update: bakes the move (and the IK)

// Bone indices of the arms mesh, found by name (once per mesh).
struct Side {
    int hand = -1, fore = -1, arm = -1, clav = -1;
    std::vector<int> rolls;      // the forearm roll bones (they take part of the wrist's twist)
    std::vector<int> armGroup;   // the upper arm and its roll bone
    std::vector<int> handGroup;  // the hand and its fingers
};
struct Rig {
    std::uintptr_t mesh = 0;
    bool ok = false;
    Side side[2];            // right (the gun hand's), left (the support hand)
    std::vector<int> body;   // root .. legs (moved with the shoulders)
    int camera = -1;         // the 'Camera' bone (the game's camera socket): never collapsed (D106)
} g_rig;

bool Resolve(std::uintptr_t mesh, int bones) {
    g_rig = Rig{};
    g_rig.mesh = mesh;
    const std::uintptr_t data = names::ReadPointer(mesh + addr::kSkelMeshRefSkeleton);
    const int num = static_cast<int>(names::ReadPointer(mesh + addr::kSkelMeshRefSkeleton + 4));
    if (!data || num != bones) return false;
    std::vector<std::string> n(num);
    for (int i = 0; i < num; ++i) n[i] = names::NameAt(data + static_cast<std::uintptr_t>(i) * addr::kMeshBoneStride);
    auto find = [&](const std::string& s) {
        for (int i = 0; i < num; ++i)
            if (n[i] == s) return i;
        return -1;
    };
    const char* prefix[2] = {"Right", "Left"};
    for (int s = 0; s < 2; ++s) {
        Side& sd = g_rig.side[s];
        const std::string p = prefix[s];
        sd.hand = find(p + "Hand");
        sd.fore = find(p + "ForeArm");
        sd.arm = find(p + "Arm");
        sd.clav = find(p + "Shoulder");
        if (sd.hand < 0 || sd.fore < 0 || sd.arm < 0 || sd.clav < 0) return false;
        sd.armGroup.push_back(sd.arm);
        for (int i = 0; i < num; ++i) {
            if (n[i].rfind(p + "ForeArmRoll", 0) == 0) sd.rolls.push_back(i);
            if (n[i] == p + "ArmRoll") sd.armGroup.push_back(i);
            if (n[i].rfind(p + "Hand", 0) == 0) sd.handGroup.push_back(i);  // the hand and its fingers
        }
    }
    // The body: everything that isn't a hand, a finger, an arm bone or a weapon prop.
    for (int i = 0; i < num; ++i) {
        const std::string& s = n[i];
        const bool handSide = s.find("Hand") != std::string::npos || s.find("Arm") != std::string::npos ||
                              s.find("Shoulder") != std::string::npos || s.find("Prop") != std::string::npos;
        if (!handSide) g_rig.body.push_back(i);
    }
    g_rig.camera = find("Camera");
    g_rig.ok = true;
    MLOG("armik: rig of %s -- %d bones; right hand %d (+%zu fingers) forearm %d (+%zu roll) arm %d (+%zu roll) clavicle %d, "
         "left %d %d %d %d, %zu body",
         names::Name(mesh).c_str(), num, g_rig.side[0].hand, g_rig.side[0].handGroup.size() - 1, g_rig.side[0].fore,
         g_rig.side[0].rolls.size(), g_rig.side[0].arm, g_rig.side[0].armGroup.size() - 1, g_rig.side[0].clav,
         g_rig.side[1].hand, g_rig.side[1].fore, g_rig.side[1].arm, g_rig.side[1].clav, g_rig.body.size());
    return true;
}

// The parts' own poses (restored after the render copy), per component (the arms, the gun).
struct Saved {
    std::uintptr_t comp = 0;
    std::vector<M4> bones;
};
constexpr int kBakeSlots = 8;  // the arms, the gun, a gun mid-switch, the off hand's item, one ageing out (+3 spare)
Saved g_saved[kBakeSlots];

// Render thread: which parts carry the move this frame.
std::atomic<std::uintptr_t> g_bakedComp[kBakeSlots];
std::atomic<DWORD> g_bakedTick[kBakeSlots];

// Game thread: the move each part was last baked with (after CatchUp) -- what the muzzle flash and the brass are moved by
// to sit on the drawn gun (muzzle.cpp).
struct BakedMoveRec {
    std::uintptr_t comp = 0;
    M4             d{};
    DWORD          tick = 0;
};
BakedMoveRec g_bakedMoves[4];

void NoteBakedMove(std::uintptr_t comp, const M4& d) {
    const DWORD now = GetTickCount();
    int slot = 0;
    for (int i = 0; i < 4; ++i) {
        if (g_bakedMoves[i].comp == comp) { slot = i; break; }
        if (now - g_bakedMoves[i].tick > now - g_bakedMoves[slot].tick) slot = i;
    }
    g_bakedMoves[slot] = BakedMoveRec{comp, d, now};
}

// D124 (left-hand mode): the mirror each baked part is drawn through. A part is solved in the mirror world of the view
// before it (M) and was drawn through the mirror of the view it is drawn in: for a walk or a stick turn that mirror is M
// carried by the body's move, and the two cancel; for anything else that moves the plane between the two views -- the
// soldier's turn after the head (D121), the head's own move -- the drawn part moved by twice as much (D123: 2.3 cm at a
// 3 deg step). Recorded at the bake instead: M carried by the carry the part got (drawn = P x M x W x inv(W) x M x W =
// P x W), or M itself for a part put in the real world through M. The render thread draws the frame of the last player
// view while the game thread bakes the next: the records are latched at the player view (NoteView), as the view's own
// state is. Uncapped (frame pacing off) about 1 view in 100 begins before the render thread has drawn the frame before
// (measured: 32 of 2624): the latch before is kept too, and the proxy takes the record whose LocalToWorld is its own --
// the proxy's transform and its bones are the render thread's, from the same update.
struct BakedMirrorRec {
    std::uintptr_t comp = 0;
    bool           mirrored = false;
    M4             m{};
    M4             l2w{};       // the component's LocalToWorld at the bake (the proxy's, for the frame that draws it)
    unsigned       serial = 0;  // (the arms': which solve, for the trace)
    DWORD          tick = 0;
};
BakedMirrorRec    g_mirrorPending[kBakeSlots];  // game thread: the bakes since the last player view
BakedMirrorRec    g_mirrorDrawn[kBakeSlots];    // latched; read on the render thread
BakedMirrorRec    g_mirrorBefore[kBakeSlots];   // the latch before
std::atomic<unsigned> g_drawsOwn{0}, g_drawsBefore{0}, g_drawsUnmatched{0};  // (render thread: which record a draw took)
SRWLOCK           g_mirrorLock = SRWLOCK_INIT;
std::atomic<int>  g_mirrorTest{0};              // "mohavr turn mirror bare|comp|ini": tests -- 1 the view's own mirror, as before
// The trace: the arms as solved, by serial, and what the render thread drew them through.
struct SolvedRec {
    unsigned serial = 0;
    float    elbow[2][3] = {}, wrist[2][3] = {};
};
SolvedRec g_solved[32];  // (a pawn sliding along a wall updates the arms several times a tick)
unsigned  g_solveSerial = 0;
struct DrawnRec {
    unsigned serial = 0;
    bool     mirrored = false;
    M4       m{};
};
DrawnRec g_drawnArms;       // (render thread, under g_mirrorLock)
unsigned g_latchedSerial = 0;  // the arms' solve the last player view latched (the trace: that view's eye)
float g_lastElbow[2][3] = {};
float g_lastWrist[2][3] = {};  // (the trace: the wrists as last solved)

void NoteMirror(std::uintptr_t comp, const M4* carry, bool arms, const M4& l2w) {
    BakedMirrorRec r;
    r.comp = comp;
    r.tick = GetTickCount();
    r.l2w = l2w;
    float mn[16];
    if (viewmodel::DrawMirror(mn)) {
        M4 M;
        std::memcpy(M.m, mn, sizeof(M.m));
        r.m = carry ? Mul(Mul(AffineInverse(*carry), M), *carry) : M;
        r.mirrored = true;
    }
    if (arms) {
        r.serial = ++g_solveSerial ? g_solveSerial : ++g_solveSerial;  // (never 0)
        SolvedRec& s = g_solved[r.serial % 32];
        s.serial = r.serial;
        std::memcpy(s.elbow, g_lastElbow, sizeof(s.elbow));
        std::memcpy(s.wrist, g_lastWrist, sizeof(s.wrist));
    }
    int slot = 0;
    for (int i = 0; i < kBakeSlots; ++i) {
        if (g_mirrorPending[i].comp == comp) { slot = i; break; }
        if (r.tick - g_mirrorPending[i].tick > r.tick - g_mirrorPending[slot].tick) slot = i;
    }
    g_mirrorPending[slot] = r;
}

void MarkBaked(std::uintptr_t comp) {
    const DWORD now = GetTickCount();
    int slot = 0;
    for (int i = 0; i < kBakeSlots; ++i) {
        if (g_bakedComp[i].load(std::memory_order_relaxed) == comp) { slot = i; break; }
        if (now - g_bakedTick[i].load(std::memory_order_relaxed) > now - g_bakedTick[slot].load(std::memory_order_relaxed)) slot = i;
    }
    g_bakedComp[slot].store(comp, std::memory_order_relaxed);
    g_bakedTick[slot].store(now, std::memory_order_relaxed);
}

// The arms' pose (bone -> component) from a long gun held still, taken with the free hand's grip: the free arm starts
// from it with a pistol or a grenade (round 20: the pistol's own left-arm pose, far from the hand, twisted and jittered).
std::vector<M4> g_longGunPose;
// Round 35: the free hand's hold (its grip and that pose) from the guns in [Weapon] FreeHandFrom only -- the rifles, whose
// grips agree within 2 degrees; the BAR's is 17 off with its support hand open, the SMGs' 19 off and a fist, the Comp B's
// 61 (the player: "off hand wrist twisted when BAR is equipped"). Once there is one, every weapon's free arm starts from
// its pose (long guns too), and it is kept between sessions (Weapon.FreeHandSave).
bool g_freeFromList = false;

bool FreeHandListed(const char* key) {
    const std::string& list = g_cfg.freeHandFrom;
    const size_t n = strnlen(key, 48);
    if (list.empty() || n == 0) return false;
    for (size_t p = list.find(key, 0, n); p != std::string::npos; p = list.find(key, p + n, n)) {
        const bool head = p == 0 || list[p - 1] == ' ' || list[p - 1] == ',';
        const bool tail = p + n == list.size() || list[p + n] == ' ' || list[p + n] == ',';
        if (head && tail) return true;
    }
    return false;
}

std::wstring FreeHandFile() {
    wchar_t base[MAX_PATH] = L"";
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    return std::wstring(base) + L"\\MOHAVR\\MOHAVR.freehand.bin";
}

constexpr std::uint32_t kFreeHandMagic = 0x3148464Du;  // "MFH1"
struct FreeHandHeader {
    std::uint32_t magic, version, bones;
    char          key[48];
    float         rel[16];
};

bool LoadFreeHand(std::size_t bones, M4& rel, std::vector<M4>& pose, char (&key)[48]) {
    const std::wstring path = FreeHandFile();
    FILE* f = nullptr;
    if (path.empty() || _wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
    FreeHandHeader h{};
    std::vector<M4> p(bones);
    const bool ok = std::fread(&h, sizeof(h), 1, f) == 1 && h.magic == kFreeHandMagic && h.version == 1 && h.bones == bones &&
                    std::fread(p.data(), sizeof(M4), bones, f) == bones;
    std::fclose(f);
    h.key[47] = 0;
    if (!ok || !FreeHandListed(h.key)) return false;
    std::memcpy(rel.m, h.rel, sizeof(h.rel));
    pose = std::move(p);
    std::memcpy(key, h.key, sizeof(key));
    return true;
}

void SaveFreeHand(const char* key, const M4& rel, const std::vector<M4>& pose) {
    const std::wstring path = FreeHandFile();
    if (path.empty()) return;
    CreateDirectoryW(path.substr(0, path.find_last_of(L'\\')).c_str(), nullptr);
    const std::wstring tmp = path + L".tmp";
    FILE* f = nullptr;
    if (_wfopen_s(&f, tmp.c_str(), L"wb") != 0 || !f) return;
    FreeHandHeader h{kFreeHandMagic, 1, static_cast<std::uint32_t>(pose.size()), {}, {}};
    strncpy_s(h.key, key, _TRUNCATE);
    std::memcpy(h.rel, rel.m, sizeof(h.rel));
    const bool ok = std::fwrite(&h, sizeof(h), 1, f) == 1 && std::fwrite(pose.data(), sizeof(M4), pose.size(), f) == pose.size();
    std::fclose(f);
    if (ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) MLOG("armik: free hand hold saved (from %.47s)", key);
    else DeleteFileW(tmp.c_str());
}

// The arms: body, shoulders and the two-bone solves on top of the baked move (bones already = saved * A * L2W^-1).
// `carry`: the body's move since the view the head and the hand frames come from (Weapon.CatchUp; else identity).
// Round 31: the free hand's last frame in its controller's, and the reload grip's fingers (reload.cpp's table).
M4                 g_freeRel{};
DWORD              g_freeRelTick = 0;
const float*       g_gripFingers = nullptr;
const char* const* g_gripNames = nullptr;
int FingerIndex(const char* name) {
    struct Entry { std::uintptr_t mesh; std::string name; int index; };
    static std::vector<Entry> cache;
    for (const Entry& e : cache)
        if (e.mesh == g_rig.mesh && e.name == name) return e.index;
    int idx = -1;
    const std::uintptr_t data = names::ReadPointer(g_rig.mesh + addr::kSkelMeshRefSkeleton);
    const int num = static_cast<int>(names::ReadPointer(g_rig.mesh + addr::kSkelMeshRefSkeleton + 4));
    for (int i = 0; i < num && data; ++i)
        if (names::NameAt(data + static_cast<std::uintptr_t>(i) * addr::kMeshBoneStride) == name) idx = i;
    // Only a finger of the support hand's group (never another bone by a stray name).
    if (std::find(g_rig.side[1].handGroup.begin(), g_rig.side[1].handGroup.end(), idx) == g_rig.side[1].handGroup.end()) idx = -1;
    cache.push_back({g_rig.mesh, name, idx});
    return idx;
}

// Research: "mohavr arm trace" -- each solve's torso turn and elbows for 3 s; and, per Draw (vr_view), the elbows as the
// last solve before it left them against that Draw's eye (D99: what is drawn).
DWORD g_armTraceUntil = 0;

// D93 (the player: physical turning "results in the arms twisting"): the torso's turn from the soldier's heading (radians;
// the soldier's heading itself, the stick's turns included, is not in it). D98 (a player: "the IK is completely bugged and
// flickering constantly when you turn"): following the head swung the shoulders with every glance, on a 16 ms clock (the
// torso moved on 89 of 249 frames) and with a hard limit that jumped (19 deg in a frame). Now it follows the hands -- where
// their midpoint is from the head, when it is 15 cm out (aiming, holding the gun) -- else the head; only past
// Weapon.BodyTurnDeadzone, smoothly over BodyTurnLag, on the performance counter.
// D121: the soldier's turns from the head not yet taken off the torso's turn (radians; the views have them).
std::atomic<int> g_soldierTurnPend{0};  // (micro-radians: an atomic add from the game thread's Draw)

float TorsoTurn(bool mirrored) {
    static float turn = 0.0f;
    // D121: the soldier turned with the head: the torso's turn is from his heading, so it is taken back by as much -- the
    // torso stays where it was in the world (without it, every glance turned the shoulders with the head).
    if (const int p = g_soldierTurnPend.exchange(0)) {
        turn -= static_cast<float>(p) * 1e-6f;
        while (turn > 3.14159265f) turn -= 6.2831853f;
        while (turn < -3.14159265f) turn += 6.2831853f;
    }
    static LONGLONG last = 0;
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&f);
    const float dt = last ? static_cast<float>(std::fmin(0.1, static_cast<double>(q.QuadPart - last) / static_cast<double>(f.QuadPart))) : 0.0f;
    last = q.QuadPart;
    float head[3], yaw = 0.0f, upm = 100.0f, fwd[3];
    if (!g_cfg.bodyTurn || !view::HeadInWorld(head, yaw, upm) || !view::HeadForwardInWorld(fwd)) return turn = 0.0f;
    auto wrap = [](float a) {
        while (a > 3.14159265f) a -= 6.2831853f;
        while (a < -3.14159265f) a += 6.2831853f;
        return a;
    };
    // The target, as a real-world turn from the soldier's heading.
    bool have = false;
    float want = 0.0f;
    const char* from = "the hands";
    {
        float gunF[16], offF[16];
        bool offValid = false, twoHanded = false;
        if (viewmodel::HandFrames(gunF, offF, offValid, twoHanded)) {
            // (In left-hand mode the frames are the mirror world's: the head sits on the mirror's plane, so a direction from it
            // is the real one mirrored -- turned back below.)
            const float mx = 0.5f * (gunF[12] + (offValid ? offF[12] : gunF[12])) - head[0];
            const float my = 0.5f * (gunF[13] + (offValid ? offF[13] : gunF[13])) - head[1];
            if (mx * mx + my * my > (0.15f * upm) * (0.15f * upm)) {
                const float rel = wrap(std::atan2(my, mx) - yaw);
                want = mirrored ? -rel : rel;
                have = true;
            }
        }
    }
    if (!have && fwd[0] * fwd[0] + fwd[1] * fwd[1] > 0.04f) {  // (looking straight down: kept)
        want = wrap(std::atan2(fwd[1], fwd[0]) - yaw);
        from = "the head";
        have = true;
    }
    if (have) {
        const float e = wrap(want - turn);
        const float dz = g_cfg.bodyTurnDeadzone * 0.0174533f;
        if (std::fabs(e) > dz) {
            const float goal = e > 0.0f ? e - dz : e + dz;  // just to the dead zone's edge
            const float k = g_cfg.bodyTurnLag > 0.0f ? 1.0f - std::exp(-dt / g_cfg.bodyTurnLag) : 1.0f;
            turn = wrap(turn + goal * k);
        }
    }
    static int logged = 0;
    static float loggedTurn = 0.0f;
    if (logged < 40 && std::fabs(turn - loggedTurn) > 0.35f) {  // (each 20 degrees)
        ++logged;
        loggedTurn = turn;
        MLOG("armik: the torso turned %.0f deg from the soldier's heading (following %s, at %.0f)", turn * 57.29578f, from,
             want * 57.29578f);
    }
    // The arms are solved in the mirror world in left-hand mode: a turn there is the other way.
    return mirrored ? -turn : turn;
}

// A turn about the vertical through `c` (Unreal yaw: +X toward +Y), as a row-vector transform.
M4 YawAbout(V3 c, float a) {
    const float co = std::cos(a), si = std::sin(a);
    M4 r = kIdentity;
    r.m[0][0] = co;
    r.m[0][1] = si;
    r.m[1][0] = -si;
    r.m[1][1] = co;
    r.m[3][0] = c.x - (c.x * co - c.y * si);
    r.m[3][1] = c.y - (c.x * si + c.y * co);
    return r;
}

// D106 (the player: "Add option for hands only and hands and forearms only"): [Hands] Arms / the menu's Hands tab. The
// parts not shown are scaled to nothing at the joint they end at, so their skin folds into it: the upper arm and the
// clavicle into the elbow (forearms), and the forearm too into the wrist (hands); the body into the gun hand's. The game's
// own pose comes back after the render copy, and the Camera bone (its camera socket) and the weapon props are left alone.
void CollapseArms(M4* bones) {
    const shared::Header* hdr = bridge::SharedHeader();
    const std::uint32_t m = hdr ? hdr->armsMode : 0u;
    const int mode = m >= 1u && m <= 3u ? static_cast<int>(m) - 1 : g_cfg.armsShown;
    static int loggedMode = -1;
    if (mode != loggedMode) {
        loggedMode = mode;
        MLOG("armik: arms drawn -- %s", mode == 2 ? "the hands only" : mode == 1 ? "the forearms and hands" : "full");
    }
    if (mode <= 0) return;
    auto collapse = [&](int i, const V3& p) {
        if (i < 0 || i == g_rig.camera) return;
        M4 z{};
        z.m[3][0] = p.x;
        z.m[3][1] = p.y;
        z.m[3][2] = p.z;
        z.m[3][3] = 1.0f;
        bones[i] = z;
    };
    V3 joint[2];
    for (int si = 0; si < 2; ++si) {
        const Side& s = g_rig.side[si];
        joint[si] = Origin(bones[mode == 2 ? s.hand : s.fore]);  // (component space, as the bones)
    }
    for (int si = 0; si < 2; ++si) {
        const Side& s = g_rig.side[si];
        collapse(s.clav, joint[si]);
        for (int i : s.armGroup) collapse(i, joint[si]);
        if (mode == 2) {
            collapse(s.fore, joint[si]);
            for (int i : s.rolls) collapse(i, joint[si]);
        }
    }
    for (int i : g_rig.body) collapse(i, joint[0]);
}

bool g_lastTwoHanded = false;  // (the trace: the last solve had the support hand on the gun)
// (the trace, D114: the gun's part and the gun hand as last drawn, and the gun hand's controller carried to now -- world)
M4   g_lastGunW = kIdentity, g_lastHandW = kIdentity, g_lastCtrlW = kIdentity;

void SolveArms(M4* bones, const std::vector<M4>& saved, const M4& l2wGame, const M4& A, const M4& invL2W, const M4& carry) {
    // The shoulders: anchored to the tracked head (Weapon.ShoulderWidth apart, ShoulderDrop below the eyes,
    // ShoulderBack behind, turned with the body) -- the game's rig has them at eye height behind the eye. The torso moves
    // with them (by their mean shift). D93: the body -- the torso, the shoulders and the pose the elbows bend from -- turned
    // with the head (TorsoTurn) about the vertical through it: `l2w` is the body's frame from here on (the hands' targets
    // stay where they are; `invL2W` still takes the result back to the mesh's own frame).
    float mirrorM[16];
    const float torso = TorsoTurn(viewmodel::DrawMirror(mirrorM));
    M4 l2w = l2wGame;
    {
        float hp[3], hy = 0.0f, hu = 100.0f;
        if (torso != 0.0f && view::HeadInWorld(hp, hy, hu)) {
            const V3 c = Origin(Mul(Translate(V3{hp[0], hp[1], hp[2]}), carry));
            l2w = Mul(l2wGame, YawAbout(c, torso));
        }
    }
    V3 bodyShoulder[2], anchor[2];
    for (int s = 0; s < 2; ++s) bodyShoulder[s] = anchor[s] = Origin(Mul(saved[g_rig.side[s].arm], l2w));
    float head[3], yaw = 0.0f, upm = 100.0f;
    if (view::HeadInWorld(head, yaw, upm)) {
        yaw += torso;
        const V3 h = Origin(Mul(Translate(V3{head[0], head[1], head[2]}), carry));
        head[0] = h.x;
        head[1] = h.y;
        head[2] = h.z;
        yaw += std::atan2(carry.m[0][1], carry.m[0][0]);
        const float k = upm / 100.0f;  // cm -> units
        // In left-hand mode (Weapon.LeftHandMirror) this is the mirror world, where the gun is in the rig's right hand on the
        // right: its shoulders are where they always are, and the mirror puts the gun arm's on the left when drawn (round
        // 26: flipping them here crossed the arms -- the right shoulder reached to the left hand and vice versa).
        const V3 fwd{std::cos(yaw), std::sin(yaw), 0.0f}, right{-std::sin(yaw), std::cos(yaw), 0.0f};
        const V3 base = Sub(Sub(V3{head[0], head[1], head[2]}, V3{0.0f, 0.0f, g_cfg.shoulderDrop * k}), Scale(fwd, g_cfg.shoulderBack * k));
        anchor[0] = Add(base, Scale(right, 0.5f * g_cfg.shoulderWidth * k));
        anchor[1] = Sub(base, Scale(right, 0.5f * g_cfg.shoulderWidth * k));
    }
    const V3 shift = Scale(Add(Sub(anchor[0], bodyShoulder[0]), Sub(anchor[1], bodyShoulder[1])), 0.5f);
    const M4 kBody = Mul(Mul(l2w, Translate(shift)), invL2W);
    for (int i : g_rig.body) bones[i] = Mul(saved[i], kBody);

    // The support hand off the foregrip: the mirror image of the gun hand's grip on its controller, put on the other
    // controller (round 17: following the game's animated left hand it sat wrong and, with the pistol, twisted).
    float gunF[16], offF[16];
    bool offValid = false, twoHanded = false;
    const bool framesOk = viewmodel::HandFrames(gunF, offF, offValid, twoHanded);
    g_lastTwoHanded = framesOk && twoHanded;
    // (The off-hand pistol drawn: the hand holds it whatever FreeOffHand says.)
    const bool freeHand = (g_cfg.freeOffHand || offpistol::CarrierComponent() || offhand::CarrierComponent() || knife::CarrierComponent() ||
                           knife::Pending()) &&
                          framesOk && offValid &&
                          !twoHanded;
    M4 supportDrawn{};  // saved support-side bone -> world
    const shared::Header* hdrK = bridge::SharedHeader();
    // How long the weapon has been in hand: its hold is taken only once it has settled (round 35: a still moment of the
    // StG44's draw was taken, the free hand 82 degrees off).
    static char heldKey[48] = "";
    static DWORD heldSince = 0;
    if (hdrK && std::strncmp(heldKey, hdrK->weaponKey, sizeof(heldKey)) != 0) {
        std::memcpy(heldKey, hdrK->weaponKey, sizeof(heldKey));
        heldKey[47] = 0;
        heldSince = GetTickCount();
    }
    const bool settled = GetTickCount() - heldSince > 2500;
    const bool longPose = freeHand && g_cfg.freeArmPose && hdrK && (hdrK->weaponKind != 0 || g_freeFromList) &&
                          g_longGunPose.size() == saved.size();
    bool gripOn = false;
    const std::vector<M4>& side1Pose = longPose ? g_longGunPose : saved;
    if (freeHand) {
        M4 gunCtrl, offCtrl;
        std::memcpy(gunCtrl.m, gunF, sizeof(gunCtrl.m));
        std::memcpy(offCtrl.m, offF, sizeof(offCtrl.m));
        gunCtrl = Mul(gunCtrl, carry);
        offCtrl = Mul(offCtrl, carry);
        // The gun hand in its controller's frame -- taken from a long gun held still and kept (round 18: mirroring the
        // grenade grip put the free hand wrong; round 19: a frame of the long gun's put-away animation, or the
        // parachute's, had been kept -- the hand bent back with the grenade).
        static M4 longGunRel;
        static bool haveLongGunRel = false;
        static V3 lastOrigin{};
        static int steady = 0;
        static char fromKey[48] = "";
        const shared::Header* hdr = bridge::SharedHeader();
        // The hold kept from an earlier session (Weapon.FreeHandSave), until a listed gun gives this session's.
        static bool triedFile = false;
        if (!triedFile && g_cfg.freeHandSave && !g_cfg.freeHandFrom.empty()) {
            triedFile = true;
            if (LoadFreeHand(saved.size(), longGunRel, g_longGunPose, fromKey)) {
                haveLongGunRel = true;
                g_freeFromList = true;
                MLOG("armik: free hand hold from the last session (%.47s)", fromKey);
            }
        }
        M4 rel = Mul(Mul(saved[g_rig.side[0].hand], A), AffineInverse(gunCtrl));
        const bool longGun = hdr && hdr->weaponKind == 0 && std::strncmp(hdr->weaponKey, "Attachment_", 11) == 0;
        const bool listed = longGun && FreeHandListed(hdr->weaponKey);
        const V3 o = Origin(rel);
        steady = longGun && Len(Sub(o, lastOrigin)) < 0.2f * upm / 100.0f ? steady + 1 : 0;
        lastOrigin = o;
        // A listed gun's hold replaces any; another long gun's only stands in until there is one (the old way when the
        // list is empty).
        if (steady >= 30 && settled && (listed || !g_freeFromList)) {
            if (!haveLongGunRel || std::strncmp(fromKey, hdr->weaponKey, sizeof(fromKey)) != 0) {
                // Per gun: how far its grip (and so the free hand's) turns from the last gun's (round 35: the BAR's wrist).
                float turnDeg = 0.0f;
                if (haveLongGunRel) {
                    float tr = 0.0f;
                    for (int i = 0; i < 3; ++i) {
                        const V3 a = Unit(Row(rel, i)), b = Unit(Row(longGunRel, i));
                        tr += Dot(a, b);
                    }
                    turnDeg = std::acos(std::fmax(-1.0f, std::fmin(1.0f, 0.5f * (tr - 1.0f)))) * 57.29578f;
                }
                const V3 o2 = Origin(rel), x = Unit(Row(rel, 0)), y = Unit(Row(rel, 1)), z = Unit(Row(rel, 2));
                MLOG("armik: free hand grip taken from %.47s (held still 30 frames; turned %.0f deg from %.47s's; at %.1f %.1f %.1f; "
                     "rows %.3f %.3f %.3f / %.3f %.3f %.3f / %.3f %.3f %.3f)",
                     hdr->weaponKey, turnDeg, haveLongGunRel ? fromKey : "none", o2.x, o2.y, o2.z, x.x, x.y, x.z, y.x, y.y, y.z,
                     z.x, z.y, z.z);
                strncpy_s(fromKey, hdr->weaponKey, _TRUNCATE);
            }
            // Saved once per session, and again when it moves (a new gun fit): 3 degrees or 1 cm, at most every 10 s.
            static bool savedOnce = false;
            static M4 savedRel{};
            static DWORD savedTick = 0;
            if (listed && g_cfg.freeHandSave) {
                float tr = 0.0f;
                for (int i = 0; i < 3; ++i) tr += Dot(Unit(Row(rel, i)), Unit(Row(savedRel, i)));
                const float turn = std::acos(std::fmax(-1.0f, std::fmin(1.0f, 0.5f * (tr - 1.0f)))) * 57.29578f;
                const bool moved = turn > 3.0f || Len(Sub(Origin(rel), Origin(savedRel))) > upm / 100.0f;
                if (!savedOnce || (moved && GetTickCount() - savedTick > 10000)) {
                    SaveFreeHand(hdr->weaponKey, rel, saved);
                    savedOnce = true;
                    savedRel = rel;
                    savedTick = GetTickCount();
                }
            }
            longGunRel = rel;
            haveLongGunRel = true;
            g_freeFromList = g_freeFromList || listed;
            g_longGunPose = saved;
        }
        if (haveLongGunRel) rel = longGunRel;
        M4 mirror = kIdentity;
        mirror.m[1][1] = -1.0f;  // left <-> right in the controller's frame
        M4 relM = Mul(Mul(mirror, rel), mirror);
        // The player's adjustment (the menu's Free hand): yaw, pitch, roll about the wrist, then forward -- in the
        // controller's frame (X forward, Y right, Z up). Round 18: the mirrored grip looked bent back.
        if (hdr) {
            const float k = 0.0174533f;
            const V3 w = Origin(relM);
            const M4 turn = Mul(Mul(AxisAngle(w, V3{0, 0, 1}, hdr->freeHand[1] * k), AxisAngle(w, V3{0, 1, 0}, hdr->freeHand[0] * k)),
                                AxisAngle(w, V3{1, 0, 0}, hdr->freeHand[2] * k));
            relM = Mul(Mul(relM, turn), Translate(V3{hdr->freeHand[3] * upm / 100.0f, 0.0f, 0.0f}));
        }
        g_freeRel = relM;
        g_freeRelTick = GetTickCount();
        M4 target = Mul(relM, offCtrl);
        // The off-hand pistol (OFFPISTOL-DESIGN 3.3): the hand on the drawn pistol, the game's pistol grip mirrored --
        // computed from the same off controller frame and catch-up as the pistol's bake, so they can't separate. Else,
        // round 31: the manual reload's grip (the game's reload animation's hand on the magazine / handle) takes over.
        float gt[16];
        if (offpistol::HandOnGun(gt, g_gripFingers, g_gripNames) || offhand::HandOnGrenade(gt, g_gripFingers, g_gripNames) ||
            knife::HandOnKnife(gt, g_gripFingers, g_gripNames)) {
            M4 onGun;
            std::memcpy(onGun.m, gt, sizeof(onGun.m));
            target = Mul(onGun, offCtrl);
            gripOn = true;
        } else if (reload::GripNow(gt, g_gripFingers, g_gripNames)) {
            std::memcpy(target.m, gt, sizeof(target.m));
            gripOn = true;
        }
        supportDrawn = Mul(AffineInverse(side1Pose[g_rig.side[1].hand]), target);
        static int logged = 0;
        if (logged < 2) {
            ++logged;
            const V3 t = Origin(target), c = Origin(offCtrl), r = Origin(rel);
            MLOG("armik: free hand at %.1f %.1f %.1f (its controller %.1f %.1f %.1f; the gun hand sits at %.1f %.1f %.1f in its "
                 "controller's frame)", t.x, t.y, t.z, c.x, c.y, c.z, r.x, r.y, r.z);
        }
    }
    static int seenFree = -1;
    if (seenFree != static_cast<int>(freeHand)) {
        seenFree = freeHand;
        MLOG("armik: support hand %s", freeHand ? "free (the mirror of the gun hand's grip, on the other controller)" : "on the gun");
    }
    // GOAL A3: two-handed on a pump gun, the support hand (the game's own, on the forend) rides the pump as the off hand
    // draws it back.
    float pumpD[3] = {0, 0, 0};
    const bool pumpRide = framesOk && twoHanded && !freeHand && reload::PumpShift(pumpD);
    if (g_cfg.debugReloadTrace) {  // Debug.ReloadTrace: how far the hand rides, now and then
        static DWORD nextRideLog = GetTickCount();
        const float moved = std::sqrt(pumpD[0] * pumpD[0] + pumpD[1] * pumpD[1] + pumpD[2] * pumpD[2]);
        if (pumpRide && moved > 0.5f && static_cast<LONG>(GetTickCount() - nextRideLog) >= 0) {
            nextRideLog = GetTickCount() + 1000;
            MLOG("armik: trace -- the support hand rides the pump, %.1f units back", moved);
        }
    }

    for (int si = 0; si < 2; ++si) {
        const Side& s = g_rig.side[si];
        const std::vector<M4>& S = si == 1 ? side1Pose : saved;  // the pose this arm starts from
        const V3 bodyShoulderS = Origin(Mul(S[s.arm], l2w));
        const bool ride = si == 1 && pumpRide;
        const bool moveHand = (si == 1 && freeHand) || ride;
        // How this side's hand chain is drawn.
        const M4 ah = si == 1 && freeHand ? supportDrawn : ride ? Mul(A, Translate(V3{pumpD[0], pumpD[1], pumpD[2]})) : A;
        if (moveHand) {
            const M4 kHand = Mul(ah, invL2W);
            for (int i : s.handGroup) bones[i] = Mul(S[i], kHand);
            if (gripOn) {  // the grip's fingers, in the hand's frame (the hand itself is at the target already)
                const M4 handW = Mul(S[s.hand], ah);
                for (int k = 0; k < 15; ++k) {
                    const int idx = FingerIndex(g_gripNames[k]);
                    if (idx < 0) continue;
                    const float* f = g_gripFingers + 12 * k;
                    const M4 fm{{{f[0], f[1], f[2], 0}, {f[3], f[4], f[5], 0}, {f[6], f[7], f[8], 0}, {f[9], f[10], f[11], 1}}};
                    bones[idx] = Mul(Mul(fm, handW), invL2W);
                }
            }
        }
        const V3 wrist = Origin(Mul(S[s.hand], ah));
        const V3 elbowOld = Origin(Mul(S[s.fore], ah));
        const V3 shoulderOld = Origin(Mul(S[s.arm], ah));
        V3 shoulder = anchor[si];
        const float lu = Len(Sub(elbowOld, shoulderOld)), lf = Len(Sub(wrist, elbowOld));
        if (lu < 1e-3f || lf < 1e-3f) continue;
        // Two-bone solve: shoulder -> elbow -> wrist, bending the way the game's pose bends (a little down). Just out of
        // reach the arm stretches (up to 30%); beyond that the shoulder follows the hand.
        const V3 u = Unit(Sub(wrist, shoulder));
        const float stretch = std::fmin(std::fmax(Len(Sub(wrist, shoulder)) / ((lu + lf) * 0.999f), 1.0f), 1.3f);
        const float lus = lu * stretch, lfs = lf * stretch;
        const float reach = (lus + lfs) * 0.999f;
        if (Len(Sub(wrist, shoulder)) > reach) shoulder = Sub(wrist, Scale(u, reach));
        float dist = Len(Sub(wrist, shoulder));
        dist = std::fmin(std::fmax(dist, std::fabs(lus - lfs) + 1e-3f), reach);
        bones[s.clav] = Mul(S[s.clav], Mul(Mul(l2w, Translate(Sub(shoulder, bodyShoulderS))), invL2W));
        const float along = (lus * lus - lfs * lfs + dist * dist) / (2.0f * dist);
        const float out = std::sqrt(std::fmax(lus * lus - along * along, 0.0f));
        const V3 bodyElbow = Origin(Mul(S[s.fore], l2w)), bodyWrist = Origin(Mul(S[s.hand], l2w));
        const V3 u0 = Unit(Sub(bodyWrist, bodyShoulderS));
        const V3 e0 = Sub(bodyElbow, bodyShoulderS);
        // The game's bend counts only as far as its arm is bent: a nearly straight pose has no real bend direction (round
        // 20: noise there flipped the elbow about) -- then the elbow goes down and a little out.
        const V3 e0p = Sub(e0, Scale(u0, Dot(e0, u0)));
        const float w = std::fmin(Len(e0p) / (0.25f * lu), 1.0f);
        const V3 outward = Unit(Sub(anchor[si], Scale(Add(anchor[0], anchor[1]), 0.5f)));
        const V3 hint = Scale(Unit(e0p), w);
        const float wh = w;
        V3 bend = Add(Add(hint, V3{0.0f, 0.0f, -0.5f}), Scale(outward, 0.3f * (1.0f - wh)));
        bend = Unit(Sub(bend, Scale(u, Dot(bend, u))));
        if (Len(bend) < 0.5f) bend = Unit(Sub(V3{0, 0, -1}, Scale(u, -u.z)));
        const V3 elbow = Add(shoulder, Add(Scale(u, along), Scale(bend, out)));
        g_lastWrist[si][0] = wrist.x;
        g_lastWrist[si][1] = wrist.y;
        g_lastWrist[si][2] = wrist.z;
        g_lastElbow[si][0] = elbow.x;
        g_lastElbow[si][1] = elbow.y;
        g_lastElbow[si][2] = elbow.z;
        if (g_armTraceUntil && static_cast<LONG>(GetTickCount() - g_armTraceUntil) < 0) {
            float hp[3], hy = 0.0f, hu = 100.0f;
            if (view::HeadInWorld(hp, hy, hu)) {
                LARGE_INTEGER q;
                QueryPerformanceCounter(&q);
                MLOG("armik: trace -- t %lld side %d torso %.1f elbow %.1f %.1f %.1f shoulder %.1f %.1f %.1f", q.QuadPart / 10000, si,
                     torso * 57.29578f, elbow.x - hp[0], elbow.y - hp[1], elbow.z - hp[2], shoulder.x - hp[0], shoulder.y - hp[1],
                     shoulder.z - hp[2]);
            }
        }
        // The upper arm and the forearm bone: from the BODY's pose (moved with the shoulder), turned onto their new
        // segments -- no wrist twist (round 16: a 90-degree turn spun the bicep and shoulder around).
        const M4 bsh = Mul(l2w, Translate(Sub(shoulder, bodyShoulderS)));
        const V3 elbowBody = Origin(Mul(S[s.fore], bsh)), wristBody = Origin(Mul(S[s.hand], bsh));
        // Weapon.ElbowHinge (round 20: each segment's own shortest turn left the elbow twisted):
        //   2 (default) the forearm is carried by the upper arm's turn, as its child, then bent onto its new direction
        //     from there -- the shoulder as before, the elbow without a fold;
        //   1 both turned about the elbow's hinge (shoulder -> elbow -> wrist) -- clean elbow, but the shoulder pinched;
        //   0 each turned on its own.
        const M4 tSwing = SegmentMove(shoulder, Sub(elbowBody, shoulder), shoulder, Sub(elbow, shoulder));
        M4 tArm = tSwing, tFore = SegmentMove(elbowBody, Sub(wristBody, elbowBody), elbow, Sub(wrist, elbow));
        if (g_cfg.elbowHinge == 2) {
            const V3 f = Sub(wristBody, elbowBody);
            const V3 f1 = Add(Add(Scale(Row(tSwing, 0), f.x), Scale(Row(tSwing, 1), f.y)), Scale(Row(tSwing, 2), f.z));
            tFore = Mul(tSwing, SegmentMove(Origin(Mul(Translate(elbowBody), tSwing)), f1, elbow, Sub(wrist, elbow)));
        } else if (g_cfg.elbowHinge == 1) {
            const V3 hingeBody = Cross(Sub(elbowBody, shoulder), Sub(wristBody, elbowBody));
            const V3 hingeNew = Cross(Sub(elbow, shoulder), Sub(wrist, elbow));
            M4 ha, hf;
            if (HingeMove(shoulder, Sub(elbowBody, shoulder), hingeBody, shoulder, Sub(elbow, shoulder), hingeNew, ha) &&
                HingeMove(elbowBody, Sub(wristBody, elbowBody), hingeBody, elbow, Sub(wrist, elbow), hingeNew, hf)) {
                tArm = ha;
                tFore = hf;
            }
        }
        const M4 kArm = Mul(Mul(Mul(bsh, tArm), Stretch(shoulder, Sub(elbow, shoulder), stretch)), invL2W);
        for (int i : s.armGroup) bones[i] = Mul(S[i], kArm);
        const M4 foreTF = Mul(Mul(bsh, tFore), Stretch(elbow, Sub(wrist, elbow), stretch));
        bones[s.fore] = Mul(S[s.fore], Mul(foreTF, invL2W));
        // The forearm roll bones: the twist-free forearm turned about its axis by 60% of the wrist's twist (round 17:
        // all of it twisted the arm too much with the pistol).
        const V3 axis = Unit(Sub(wrist, elbow));
        V3 p1 = Row(Mul(S[s.hand], foreTF), 1), p2 = Row(Mul(S[s.hand], ah), 1);
        p1 = Unit(Sub(p1, Scale(axis, Dot(p1, axis))));
        p2 = Unit(Sub(p2, Scale(axis, Dot(p2, axis))));
        // Kept continuous from frame to frame and within 150 degrees (round 20: near 180 it flipped side to side).
        static float lastTwist[2] = {0.0f, 0.0f};
        float twist = std::atan2(Dot(Cross(p1, p2), axis), Dot(p1, p2));
        float dt = twist - lastTwist[si];
        while (dt > 3.14159265f) dt -= 6.2831853f;
        while (dt < -3.14159265f) dt += 6.2831853f;
        twist = std::fmax(-2.618f, std::fmin(2.618f, lastTwist[si] + dt));
        lastTwist[si] = twist;
        const M4 kRoll = Mul(Mul(foreTF, AxisAngle(wrist, axis, 0.6f * twist)), invL2W);
        for (int i : s.rolls) bones[i] = Mul(S[i], kRoll);
    }
    CollapseArms(bones);  // D106
}

// Diagnostics: per walk or sprint (MOHAPlayerPawn.CurrentActivity 1-3 = walk, sprint, crouch-walk, which the Stand_Walk,
// Stand_Sprint and Crouch_Walk BeginStates set and every other state replaces), how far the drawn gun hand moved in its
// controller's frame from where it was just before -- the headset log shows whether moving still moves the gun
// (Weapon.SprintArms and WalkArms, viewmodel.cpp; Weapon.CatchUp). The controller is taken where the eyes see it: moved
// with the body since the view its frame came from, whatever CatchUp is.
// Only each frame's last arms update counts: while moving the parts update up to 6 times a frame (gun, arms, gun, arms...),
// two of them 37 cm higher, and only the last is drawn (probe, round 24). A frame's updates come within ~1 ms; frames
// are 4+ ms apart; a sample 20+ cm from the frame before is one of the undrawn ones and is skipped.
struct SprintDiag {
    std::uintptr_t pawn = 0;
    bool     in = false, havePending = false, pendingSprint = false, haveLast = false;
    bool     pendingRun = false, sprinted = false;  // the pending sample / this move had the sprint activity
    bool     pendingStance = false, stance = false; // ... the stance-change activity (D111)
    DWORD    start = 0;
    M4       before, pending, last;
    float    maxOff = 0.0f, maxDeg = 0.0f;
    double   lastT = 0.0;
    unsigned logged = 0, skipped = 0;
};
SprintDiag g_sprintDiag;

// Degrees between two rotations (row-vector matrices): the angle of a^-1 b from its trace.
float AngleBetween(const M4& a, const M4& b) {
    float tr = 0.0f;
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) tr += a.m[i][k] * b.m[i][k];  // trace(a^T b) for orthonormal rows
    return std::acos(std::fmax(-1.0f, std::fmin(1.0f, (tr - 1.0f) * 0.5f))) * 57.29578f;
}

void CommitSprintSample(const M4& hand, bool moving, bool running, bool stanceNow, float upm) {
    SprintDiag& s = g_sprintDiag;
    static unsigned inRow = 0;
    if (s.haveLast && Len(Sub(Origin(hand), Origin(s.last))) > 20.0f * upm / 100.0f && inRow < 2) {
        ++s.skipped;  // not a drawn pose (see above); they come alone, so a third in a row re-anchors
        ++inRow;
        return;
    }
    inRow = 0;
    s.last = hand;
    s.haveLast = true;
    if (moving) {
        if (!s.in) {
            s.in = true;
            s.sprinted = false;
            s.stance = false;
            s.start = GetTickCount();
            s.maxOff = s.maxDeg = 0.0f;
            s.skipped = 0;
        }
        s.sprinted = s.sprinted || running;
        s.stance = s.stance || stanceNow;
        s.maxOff = std::fmax(s.maxOff, Len(Sub(Origin(hand), Origin(s.before))));
        s.maxDeg = std::fmax(s.maxDeg, AngleBetween(s.before, hand));
        return;
    }
    if (s.in) {
        s.in = false;
        if (s.logged < 60) {
            ++s.logged;
            static const char* kArms[] = {"game", "walk", "idle"};
            MLOG("armik: %s of %u ms -- the gun hand moved up to %.1f cm and turned up to %.0f deg in its controller's frame "
                 "(Weapon.WalkArms=%s SprintArms=%s CatchUp=%d; %u odd samples skipped)",
                 s.stance ? (g_cfg.stanceArms ? "a stance change (Weapon.StanceArms=idle)" : "a stance change (Weapon.StanceArms=game)")
                 : s.sprinted ? "a sprint" : "a walk", static_cast<unsigned>(GetTickCount() - s.start), s.maxOff * 100.0f / upm,
                 s.maxDeg, g_cfg.walkArms ? "idle" : "game", kArms[g_cfg.sprintArms < 0 || g_cfg.sprintArms > 2 ? 0 : g_cfg.sprintArms],
                 g_cfg.catchUp ? 1 : 0, s.skipped);
        }
    }
    s.before = hand;
}

// D76 research: per shot of the main gun (hdr->gunShots), how far the drawn gun hand moves in its controller's frame in
// the 300 ms after it, from the frame before -- whether the game's fire animation still kicks the gun in VR.
void TraceShot(const M4& hand, float upm) {
    static std::uint32_t seen = 0;
    static bool init = false, open = false, haveLast = false;
    static M4 before, last;
    static DWORD start = 0;
    static float maxOff = 0.0f, maxDeg = 0.0f, at[3] = {0, 0, 0};
    static DWORD peakMs = 0;
    static float maxRise = 0.0f;
    static unsigned logged = 0;
    const shared::Header* hdr = bridge::SharedHeader();
    if (!hdr) return;
    const std::uint32_t shots = hdr->gunShots;
    if (!init) {
        init = true;
        seen = shots;
    }
    const DWORD now = GetTickCount();
    if (shots != seen) {
        seen = shots;
        if (!open && haveLast) {
            open = true;
            before = last;
            start = now;
            maxOff = maxDeg = maxRise = 0.0f;
        }
    }
    if (open) {
        const V3 dv = Sub(Origin(hand), Origin(before));
        const float off = Len(dv) * 100.0f / upm;
        if (off > maxOff) {
            maxOff = off;
            peakMs = now - start;
            at[0] = dv.x * 100.0f / upm;
            at[1] = dv.y * 100.0f / upm;
            at[2] = dv.z * 100.0f / upm;
        }
        maxDeg = std::fmax(maxDeg, AngleBetween(before, hand));
        // The muzzle's rise: the hand's forward (row 0) turned up (+Z of the controller frame), in degrees.
        const V3 f0 = Unit(Row(before, 0)), f1 = Unit(Row(hand, 0));
        maxRise = std::fmax(maxRise, (std::asin(std::fmax(-1.0f, std::fmin(1.0f, f1.z))) - std::asin(std::fmax(-1.0f, std::fmin(1.0f, f0.z)))) * 57.29578f);
        if (now - start > 300) {
            open = false;
            if (logged < 10) {
                ++logged;
                MLOG("armik: shot %u (%.47s) -- the drawn gun hand moved up to %.1f cm (%.1f %.1f %.1f) at %u ms, %.1f cm at 300 ms, "
                     "and turned up to %.1f deg (rise %.1f) in its controller's frame", shots, hdr->weaponKey, maxOff, at[0], at[1], at[2],
                     static_cast<unsigned>(peakMs), Len(Sub(Origin(hand), Origin(before))) * 100.0f / upm, maxDeg, maxRise);
            }
        }
    }
    last = hand;
    haveLast = true;
}

// D111 (the player, after D109: "the hands still play a bit of an animation when crouching. Block that"): the pawn's
// stance change (CurrentActivity 25, 0.7 s) plays <weapon>_stand_to_crouch / crouch_to_stand on the arms. It can't be
// swapped for idle as walking is (viewmodel's activity tick): single player ends the stance change on that animation's
// OnAnimEnd, and the game camera's glide between the two heights is its Camera bone. So the game plays it, and only
// where the parts are DRAWN the gun hand's movement against the camera is taken out: every first-person part gets
//   K = hand^-1 x (hand x Camera^-1 as it was just before the change) x Camera        (the arms' component space)
// in front of the move, which leaves the gun hand -- and the gun on its socket -- exactly where the idle pose had them
// in the camera's frame, whatever the animation does. The socket's offset from the Camera bone cancels out. Blended
// back over 0.2 s when the activity ends (the idle pose it returns to differs a little).
// D111 / D113 / D114: the stance change's lock. The pawn's stance change (CurrentActivity 25, 0.7 s) plays the weapon's
// stand-to-crouch / crouch-to-stand animation on the arms; the game needs it (single player ends the change on its
// OnAnimEnd, and the camera's glide is its Camera bone), so it plays, and only where the first-person parts are DRAWN
// is it taken out. Each part is drawn from where it was just before the change, in the frame of the camera the move
// is built on (viewmodel's): the arms' bones (D113: the gun hand alone left the support hand to the animation), and
// every other part's own frame (D114: the gun rides a socket the stand's animation turns 3.7 deg against the hand --
// the player: "arms no longer shake, but gun still does"). In that frame a part held still is still in the hand,
// exactly, whatever the animation does to the bones, the socket or the Camera bone.
struct StanceLock {
    std::uintptr_t pawn = 0;
    bool   haveRef = false;
    std::vector<M4> pose0;  // the arms' bones (component space) at the reference moment
    M4     x0;              // ... and the arms' frame then, in the move's camera: LocalToWorld x toView x camera^-1
    struct Part {
        std::uintptr_t comp = 0;
        M4   g0;            // another part's own frame at that moment, in the move's camera
        bool has = false;
        M4   cand;          // (as candPose)
        bool candOk = false;
    } parts[8];
    // The reference is the LAST update before a Draw: a tick updates the parts several times, some of them half way
    // (the frame moved, the bones not yet), and the tick a change begins is one of those. Each unlocked update leaves a
    // candidate; the Draw's view takes it (NoteView).
    std::vector<M4> candPose;
    M4     candX0;
    bool   candOk = false;
    std::vector<M4> eff;    // the pose the arms are drawn from now
    float  weight = 0.0f;   // 0 none .. 1 held (at once as a change begins); back down over the blend when it ends
    bool   inChange = false;
    float  wFrom = 0.0f;    // the weight the blend back starts from
    double until = 0.0;     // the blend back ends here (seconds, QPC)
    double lastEnd = -10.0; // the last change ended here: no new reference for half a second (the game's own blend out)
    unsigned logged = 0, recorded = 0;
    // The Camera bone and the arms' LocalToWorld as they were when the view the move is built on was taken (the Draw
    // before this update): for the camera's own move since then (CarryNow).
    bool   haveViewCam = false;
    M4     viewCam;
    M4     viewL2W;
    DWORD  viewCamTick = 0;
};
StanceLock g_stance;
constexpr double kStanceBlend = 0.2;
DWORD g_autoTraceUntil = 0;  // D113: the first stance changes of a session are recorded per Draw ("armik: drawn")

double NowSeconds() {
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&f);
    return static_cast<double>(q.QuadPart) / static_cast<double>(f.QuadPart);
}

// a x (1 - t) + b x t, the rotation's rows made orthonormal again (two poses of one frame, close together).
M4 Blend(const M4& a, const M4& b, float t) {
    if (t >= 1.0f) return b;
    if (t <= 0.0f) return a;
    M4 r = a;
    for (int i = 0; i < 4; ++i)
        for (int c = 0; c < 3; ++c) r.m[i][c] = a.m[i][c] * (1.0f - t) + b.m[i][c] * t;
    V3 x = Unit(Row(r, 0)), y = Row(r, 1);
    y = Unit(Sub(y, Scale(x, Dot(x, y))));
    const V3 z = Cross(x, y);
    const V3 rows[3] = {x, y, z};
    for (int i = 0; i < 3; ++i) {
        r.m[i][0] = rows[i].x;
        r.m[i][1] = rows[i].y;
        r.m[i][2] = rows[i].z;
    }
    return r;
}

// The local player's arms: their bones (the game's pose), how many, and their LocalToWorld.
bool ArmsNow(std::uintptr_t pawn, const M4*& bones, int& num, M4& l2w) {
    if (!pawn || !g_rig.ok || g_rig.camera < 0) return false;
    const int ao = names::PropertyOffset(pawn, "FPArms");
    const std::uintptr_t arms = ao >= 0 ? names::ReadPointer(pawn + ao) : 0;
    if (!arms) return false;
    const int sbo = names::PropertyOffset(arms, "SpaceBases"), l2wo = names::PropertyOffset(arms, "LocalToWorld"),
              smo = names::PropertyOffset(arms, "SkeletalMesh");
    if (sbo < 0 || l2wo < 0 || smo < 0 || names::ReadPointer(arms + smo) != g_rig.mesh) return false;
    bones = reinterpret_cast<const M4*>(names::ReadPointer(arms + sbo));
    num = static_cast<int>(names::ReadPointer(arms + sbo + 4));
    if (!bones || num <= g_rig.camera || num <= g_rig.side[0].hand || g_rig.side[0].hand < 0 || num > 512) return false;
    std::memcpy(l2w.m, reinterpret_cast<const void*>(arms + l2wo), sizeof(l2w.m));
    return true;
}

// The lock for one part's bake. `l2w` is the part's LocalToWorld, `toView` what the bake puts between it and the move
// (the room step and the catch-up, taken back off). False: no lock (and the reference refreshed). True: for the arms,
// g_stance.eff is the pose to draw them from; for any other part, `frame` is the frame to draw it from in place of its
// LocalToWorld. Every part's bake calls it: the same inputs give the same answer, and the state only moves with the
// activity and the clock.
bool StanceHold(std::uintptr_t pawn, std::uintptr_t comp, bool isArms, const M4& l2w, const M4& toView, M4& frame) {
    if (!g_cfg.stanceArms) return false;
    const M4* bones = nullptr;
    int num = 0;
    M4 l2wA;
    float ci[16];
    const int co = names::PropertyOffset(pawn, "CurrentActivity");
    if (co < 0 || !ArmsNow(pawn, bones, num, l2wA) || !viewmodel::ViewCamera(ci)) return false;
    M4 camInv;
    std::memcpy(camInv.m, ci, sizeof(camInv.m));
    StanceLock& s = g_stance;
    if (pawn != s.pawn) {
        s = StanceLock{};
        s.pawn = pawn;
    }
    const std::uint8_t act = *reinterpret_cast<const std::uint8_t*>(pawn + co);
    const double now = NowSeconds();
    const bool changing = act == 25;  // PLAYER_ACTIVITY_STANCE_CHANGE
    if (!changing && now >= s.until) {
        s.weight = 0.0f;
        s.inChange = false;
        // Idle, or walking with the arms at idle (WalkArms): where the next change starts from. Not in the half second
        // after a change (the game is still blending its animation out: the last reference stands).
        if ((act == 0 || act == 1 || act == 3) && (!s.haveRef || now - s.lastEnd > 0.5)) {
            const M4 inCam = Mul(toView, camInv);
            if (isArms) {
                s.candPose.assign(bones, bones + num);
                s.candX0 = Mul(l2wA, inCam);
                s.candOk = true;
            }
            if (!isArms) {
                StanceLock::Part* slot = nullptr;
                for (auto& pt : s.parts)
                    if (pt.comp == comp) slot = &pt;
                for (auto& pt : s.parts)
                    if (!slot && !pt.comp) slot = &pt;
                if (!slot) slot = &s.parts[0];
                if (slot->comp != comp) *slot = StanceLock::Part{};
                slot->comp = comp;
                slot->cand = Mul(l2w, inCam);
                slot->candOk = true;
            }
        }
        return false;
    }
    // (A candidate left earlier in this tick, before the change showed, is one of the half-way ones: dropped.)
    s.candOk = false;
    for (auto& pt : s.parts) pt.candOk = false;
    if (!s.haveRef || static_cast<int>(s.pose0.size()) != num) return false;
    if (changing) {
        if (!s.inChange) {  // a change begins (perhaps inside the last one's blend back)
            s.inChange = true;
            if (s.logged < 6) {
                ++s.logged;
                MLOG("armik: a stance change -- the arms and gun held as idle had them against the view (Weapon.StanceArms=idle)");
            }
            if (s.recorded < 6) {
                ++s.recorded;
                g_autoTraceUntil = GetTickCount() + 1400;
            }
        }
        s.until = now + kStanceBlend;
        // Held from the first update: the animation's first frame already turns the gun 1.6 deg in the hand (a ramp up
        // over 50 ms let it show). The reference is the last Draw's pose, so there is nothing to step over.
        s.weight = 1.0f;
    } else {
        if (s.inChange) {
            s.inChange = false;
            s.lastEnd = now;
            s.wFrom = s.weight;
        }
        s.weight = s.wFrom * static_cast<float>((s.until - now) / kStanceBlend);
    }
    // The move's camera, in the world as it is now: camera x toView^-1.
    const M4 camNow = Mul(AffineInverse(camInv), AffineInverse(toView));
    if (isArms) {
        const M4 m = Mul(Mul(s.x0, camNow), AffineInverse(l2wA));  // pose0 -> the arms' space now
        s.eff.resize(static_cast<std::size_t>(num));
        for (int i = 0; i < num; ++i) s.eff[i] = Blend(bones[i], Mul(s.pose0[i], m), s.weight);
        s.eff[g_rig.camera] = bones[g_rig.camera];  // (the camera itself is the game's)
        return true;
    }
    for (const auto& pt : s.parts)
        if (pt.comp == comp && pt.has) {
            frame = Blend(l2w, Mul(pt.g0, camNow), s.weight);
            return true;
        }
    // A part with no reference (it appeared since): with the gun hand, as the hand is held.
    const int hi = g_rig.side[0].hand;
    const M4 m = Mul(Mul(s.x0, camNow), AffineInverse(l2wA));
    const M4 held = Blend(bones[hi], Mul(s.pose0[hi], m), s.weight);
    frame = Mul(Mul(l2w, AffineInverse(Mul(bones[hi], l2wA))), Mul(held, l2wA));
    return true;
}

// The body's move since the view the hands' frames come from (Weapon.CatchUp), for everything placed by them. D112:
// through a stance change the eye rides the game camera's glide (unless the physical crouch holds it), and the hands,
// placed a frame earlier, stepped 2-3 cm against it: the camera's move since that view is carried too.
bool CarryNow(std::uintptr_t pawn, M4& W) {
    float w[16];
    if (!viewmodel::BodyMoveSinceView(w)) return false;
    std::memcpy(W.m, w, sizeof(W.m));
    const StanceLock& s = g_stance;
    const M4* bones = nullptr;
    int num = 0;
    M4 l2wA;
    if (g_cfg.stanceArms && s.weight > 0.0f && pawn == s.pawn && !view::EyeHeld() && s.haveViewCam &&
        GetTickCount() - s.viewCamTick < 250 && ArmsNow(pawn, bones, num, l2wA)) {
        // (The camera's move beyond the body's: on the tick the cylinder is resized the mesh goes up 47 units and its
        // bones down 47 -- the camera stays. A room-scale step since the view moved the arms with the pawn; it is no move
        // of the camera's against the hands -- D99 keeps it out of W -- so it comes off.)
        V3 nowAt = Origin(Mul(bones[g_rig.camera], l2wA));
        float rs[3];
        if (viewmodel::RoomSince(rs)) nowAt = Sub(nowAt, V3{rs[0], rs[1], rs[2]});
        const V3 carried = Origin(Mul(Translate(Origin(Mul(s.viewCam, s.viewL2W))), W));
        V3 move = Sub(nowAt, carried);
        // D115 (the player, seated, the head 43 cm under the recentre height: "hands and gun shake when reaching the bottom
        // of the crouch. One quick shake when beginning to stand back up"): Camera.MinEyeHeight stops the EYE 60 cm above
        // the feet while the camera goes on down (to 53 there) and starts back up from under it. The hands went with the
        // camera for those frames and the eye did not. They go with the eye's base: the higher of the camera and that floor.
        float camZ = 0.0f, floorZ = 0.0f;
        if (view::EyeFloor(camZ, floorZ)) move.z = std::fmax(camZ + move.z, floorZ) - std::fmax(camZ, floorZ);
        W = Mul(W, Translate(move));
    }
    return true;
}

}  // namespace

void SoldierTurned(float rad) {
    g_soldierTurnPend.fetch_add(static_cast<int>(rad * 1e6f));
}

void NoteView() {
    // D124: the bakes since the last view are what this view's frame draws.
    AcquireSRWLockExclusive(&g_mirrorLock);
    const unsigned drawnNow = g_drawnArms.serial;
    const bool drawnMirrored = g_drawnArms.mirrored;
    std::memcpy(g_mirrorBefore, g_mirrorDrawn, sizeof(g_mirrorBefore));
    std::memcpy(g_mirrorDrawn, g_mirrorPending, sizeof(g_mirrorDrawn));
    ReleaseSRWLockExclusive(&g_mirrorLock);
    // The latch is right only if the render thread has finished the frame before (frame pacing has each Draw wait for the
    // last one's Present; uncapped, the game thread may be a frame ahead): counted in left-hand mode, per 10 s.
    {
        static unsigned views = 0, late = 0, logged = 0;
        static DWORD nextLog = 0;
        if (drawnMirrored && g_latchedSerial) {
            ++views;
            if (drawnNow != g_latchedSerial) ++late;
        }
        const DWORD now = GetTickCount();
        if (views && static_cast<LONG>(now - nextLog) >= 0) {
            if (logged < 40 && (late || logged < 2)) {
                ++logged;
                MLOG("armik: left-hand mode -- %u of %u views began before the render thread had drawn the frame before; "
                     "of the parts' draws %u took their own record, %u the one before's, %u had no match (the latest)", late,
                     views, g_drawsOwn.load(), g_drawsBefore.load(), g_drawsUnmatched.load());
            }
            g_drawsOwn = 0;
            g_drawsBefore = 0;
            g_drawsUnmatched = 0;
            views = late = 0;
            nextLog = now + 10000;
        }
    }
    for (const BakedMirrorRec& r : g_mirrorPending)
        if (r.serial && static_cast<int>(r.serial - g_latchedSerial) > 0) g_latchedSerial = r.serial;
    StanceLock& s = g_stance;
    s.haveViewCam = false;
    // The parts' last update before this Draw is what it shows: the reference for a change that begins next.
    if (s.candOk) {
        s.pose0.swap(s.candPose);
        s.x0 = s.candX0;
        s.haveRef = true;
        s.candOk = false;
    }
    for (auto& pt : s.parts)
        if (pt.candOk) {
            pt.g0 = pt.cand;
            pt.has = true;
            pt.candOk = false;
        }
    const std::uintptr_t pawn = aim::LocalPlayerPawn();
    if (!g_cfg.stanceArms || !pawn || !g_rig.ok || g_rig.camera < 0) return;
    const int ao = names::PropertyOffset(pawn, "FPArms");
    const std::uintptr_t arms = ao >= 0 ? names::ReadPointer(pawn + ao) : 0;
    const int sbo = arms ? names::PropertyOffset(arms, "SpaceBases") : -1, smo = arms ? names::PropertyOffset(arms, "SkeletalMesh") : -1;
    if (sbo < 0 || smo < 0 || names::ReadPointer(arms + smo) != g_rig.mesh) return;
    const auto* bones = reinterpret_cast<const M4*>(names::ReadPointer(arms + sbo));
    const int num = static_cast<int>(names::ReadPointer(arms + sbo + 4));
    if (!bones || g_rig.camera >= num) return;
    const int l2wo = names::PropertyOffset(arms, "LocalToWorld");
    if (l2wo < 0) return;
    s.viewCam = bones[g_rig.camera];
    std::memcpy(s.viewL2W.m, reinterpret_cast<const void*>(arms + l2wo), sizeof(s.viewL2W.m));
    s.viewCamTick = GetTickCount();
    s.haveViewCam = true;
}

namespace {

void TrackSprint(std::uintptr_t pawn, const M4& handInCtrl) {
    const int co = names::PropertyOffset(pawn, "CurrentActivity");
    const std::uint8_t act = co >= 0 ? *reinterpret_cast<const std::uint8_t*>(pawn + co) : 0;
    SprintDiag& s = g_sprintDiag;
    LARGE_INTEGER q, f;
    QueryPerformanceCounter(&q);
    QueryPerformanceFrequency(&f);
    const double t = static_cast<double>(q.QuadPart) / static_cast<double>(f.QuadPart);
    // A stance change (D111) is measured through the 0.4 s after it too: the animation blending out, the lock blending back.
    static double stanceAt = -1.0;
    if (act == 25) stanceAt = t;
    const bool stance = stanceAt >= 0.0 && t - stanceAt < 0.4;
    const bool sprinting = act == 1 || act == 2 || act == 3 || stance;  // walking, sprinting, crouch-walking; a stance change
    // A new pawn (a level change), or no update for a while (the gun not in the hand, a pause): whatever was open is
    // not one sprint -- drop it unlogged (review, round 24: it would log the whole gap as the sprint's length).
    if (pawn != s.pawn || (s.havePending && t - s.lastT > 0.25)) {
        s.pawn = pawn;
        s.in = s.havePending = s.haveLast = false;
    }
    if (s.havePending && t - s.lastT > 0.002) {  // a new frame: the last one's last update was the drawn one
        float head[3], yaw = 0.0f, upm = 100.0f;
        view::HeadInWorld(head, yaw, upm);
        CommitSprintSample(s.pending, s.pendingSprint, s.pendingRun, s.pendingStance, upm > 1.0f ? upm : 100.0f);
        TraceShot(s.pending, upm > 1.0f ? upm : 100.0f);
    }
    s.pending = handInCtrl;
    s.pendingSprint = sprinting;
    s.pendingRun = act == 2;
    s.pendingStance = stance;
    s.havePending = true;
    s.lastT = t;
}

// The off-hand grenade's carrier (offhand.cpp, spike S2): its bones put where the off hand holds it (the mesh's frame in
// the world: bones x Gw x inv(LocalToWorld)), or collapsed (a zero 3x3: nothing drawn) when there is no off-hand frame.
void BakeCarrier(std::uintptr_t comp) {
    const int sbo = names::PropertyOffset(comp, "SpaceBases"), l2wo = names::PropertyOffset(comp, "LocalToWorld");
    if (sbo < 0 || l2wo < 0) return;
    auto* bones = reinterpret_cast<M4*>(names::ReadPointer(comp + sbo));
    const int num = static_cast<int>(names::ReadPointer(comp + sbo + 4));
    if (!bones || num <= 0 || num > 512) return;
    Saved* sv = nullptr;
    for (Saved& s : g_saved)
        if (s.comp == comp || (!sv && s.comp == 0)) sv = &s;
    if (!sv) return;  // no slot free: left as the game has it this update
    sv->comp = comp;
    sv->bones.assign(bones, bones + num);
    // D54, the rack eject's round: only its round bone, put in the world where its fall has it (no catch-up: it is in the
    // world, not in a hand); every other bone collapsed (a zero 3x3), and all of them once it is gone.
    if (rackround::IsCarrier(comp) || pouchmag::IsCarrier(comp)) {  // (D89: the spare in the pouch, the same way)
        float rw[16];
        int rb = -1;
        const bool on = rackround::IsCarrier(comp) ? rackround::BoneFrame(comp, rb, rw) : pouchmag::BoneFrame(comp, rb, rw);
        M4 l2w, F;
        std::memcpy(l2w.m, reinterpret_cast<const void*>(comp + l2wo), sizeof(l2w.m));
        std::memcpy(F.m, rw, sizeof(F.m));
        // (The review of D54: the round's frame is in the real world; in left-hand mode the proxy draws it through this
        // frame's mirror, as the arms' parts -- l2w x M -- so the bake puts it through M first: F x M x M = F.)
        float mn[16];
        if (viewmodel::DrawMirror(mn)) {
            M4 Mm;
            std::memcpy(Mm.m, mn, sizeof(Mm.m));
            F = Mul(F, Mm);
        }
        const M4 inv = AffineInverse(l2w);
        for (int i = 0; i < num; ++i) {
            if (on && i == rb) {
                bones[i] = Mul(F, inv);
                continue;
            }
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c) bones[i].m[r][c] = 0.0f;
        }
        MarkBaked(comp);
        NoteMirror(comp, nullptr, false, l2w);  // (D124: in the real world through M -- drawn through M)
        return;
    }
    float gw[16];
    bool carried = false;
    M4 carriedBy = kIdentity;
    const bool pistol = comp == offpistol::CarrierComponent();
    const bool knifeItem = !pistol && comp == knife::CarrierComponent();
    if (pistol ? offpistol::CarrierFrame(gw) : knifeItem ? knife::CarrierFrame(gw) : offhand::CarrierFrame(gw)) {
        M4 l2w, G;
        std::memcpy(l2w.m, reinterpret_cast<const void*>(comp + l2wo), sizeof(l2w.m));
        std::memcpy(G.m, gw, sizeof(G.m));
        // The body's move since the view the frame comes from (Weapon.CatchUp), as the arms' hand gets it: the hand and
        // the item in it can't separate while walking.
        M4 W;
        if (g_cfg.catchUp && CarryNow(aim::LocalPlayerPawn(), W)) {
            G = Mul(G, W);
            carried = true;
            carriedBy = W;
        }
        const M4 k = Mul(G, AffineInverse(l2w));
        for (int i = 0; i < num; ++i) {
            M4 b = sv->bones[i];
            // The pistol's parts off their reference pose (the C96's stock and box magazine by its upgrade level, its clip
            // where the game's idle holds it): collapsed, or put at their place in the mesh.
            bool collapse = false;
            float at[3];
            if (pistol && offpistol::CarrierBone(i, &b.m[0][0], collapse, at)) {
                if (collapse)
                    for (int r = 0; r < 3; ++r)
                        for (int c = 0; c < 3; ++c) b.m[r][c] = 0.0f;
                else
                    for (int c = 0; c < 3; ++c) b.m[3][c] = at[c];
            }
            bones[i] = Mul(b, k);
        }
    } else {
        for (int i = 0; i < num; ++i)
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c) bones[i].m[r][c] = 0.0f;
    }
    MarkBaked(comp);
    {
        M4 l2wNow;
        std::memcpy(l2wNow.m, reinterpret_cast<const void*>(comp + l2wo), sizeof(l2wNow.m));
        NoteMirror(comp, carried ? &carriedBy : nullptr, false, l2wNow);
    }
}

// Just before MeshObject->Update (EBX = the component; its LocalToWorld is final): bake the move into a first-person
// part of the player's (and, for the arms, the IK).
void OnMeshUpdate(SafetyHookContext& ctx) {
    const std::uintptr_t comp = ctx.ebx;
    if (!comp) return;
    // This is the base class's UpdateTransform (every skinned mesh): only MOHASkeletalMeshComponents have the FOV.
    static std::uintptr_t mohaClass = 0;
    const std::uintptr_t cls = names::ReadPointer(comp + addr::kObjectClass);
    if (!cls) return;
    if (cls != mohaClass) {
        if (mohaClass || names::Name(cls) != "MOHASkeletalMeshComponent") return;
        mohaClass = cls;
    }
    const float fov = *reinterpret_cast<const float*>(comp + addr::kMohaSkelMeshFov);
    if (fov == 0.0f) return;  // not a first-person part
    if (comp == offhand::CarrierComponent() || comp == offpistol::CarrierComponent() || comp == knife::CarrierComponent() ||
        rackround::IsCarrier(comp) || pouchmag::IsCarrier(comp)) {  // the off hand's item (the rack eject's round, the
                                                                    // pouch's spare): before the move test
        BakeCarrier(comp);
        return;
    }
    float d[16], dInv[16];
    if (!viewmodel::CurrentMove(d, dInv)) return;
    const std::uintptr_t pawn = aim::LocalPlayerPawn();
    if (!pawn) return;
    const bool arms = names::Outer(comp) == pawn;  // the arms' Outer is the pawn, the gun's its weapon
    const int sbo = names::PropertyOffset(comp, "SpaceBases"), l2wo = names::PropertyOffset(comp, "LocalToWorld"),
              smo = names::PropertyOffset(comp, "SkeletalMesh");
    if (sbo < 0 || l2wo < 0 || smo < 0) return;
    auto* bones = reinterpret_cast<M4*>(names::ReadPointer(comp + sbo));
    const int num = static_cast<int>(names::ReadPointer(comp + sbo + 4));
    if (!bones || num <= 0 || num > 512) return;
    if (arms) {
        const std::uintptr_t mesh = names::ReadPointer(comp + smo);
        if (mesh != g_rig.mesh && !Resolve(mesh, num)) {
            static int logged = 0;
            if (logged++ < 3) MLOG("armik: %s has no arm bones this rig expects -- the arms move with the gun", names::Name(mesh).c_str());
        }
    }
    Saved* sv = nullptr;
    for (Saved& s : g_saved)
        if (s.comp == comp || (!sv && s.comp == 0)) sv = &s;
    if (!sv) sv = &g_saved[0];
    sv->comp = comp;
    sv->bones.assign(bones, bones + num);

    M4 l2w, D, W = kIdentity;
    std::memcpy(l2w.m, reinterpret_cast<const void*>(comp + l2wo), sizeof(l2w.m));
    std::memcpy(D.m, d, sizeof(D.m));
    // What the part's frame is taken back by, to the world of the view the move was built in: a room-scale step since
    // then (D99: it moved the component with the pawn, not the hands) and, with Weapon.CatchUp, the body's move -- the
    // pawn's FEET's (D112). (D114: on the tick a stance change resizes the collision cylinder the pawn's centre and the
    // part's LocalToWorld go up 47 units and the bones come down 47: the part does not move in the world, and neither
    // do the feet. D112 had taken the part back by the centre's move, which only suited a hold built on the bones of the
    // view before.)
    M4 Wfeet = kIdentity, toView = kIdentity, toViewBody = kIdentity;  // (toViewBody: without the room step)
    {
        float w[16], rs[3];
        if (viewmodel::BodyMoveSinceView(w)) std::memcpy(Wfeet.m, w, sizeof(Wfeet.m));
        if (g_cfg.catchUp) toViewBody = AffineInverse(Wfeet);
        toView = toViewBody;
        if (viewmodel::RoomSince(rs)) toView = Mul(Translate(V3{-rs[0], -rs[1], -rs[2]}), toViewBody);
        // D121: a turn the mod gave the soldier since then turned the component with the pawn (after the step): the part
        // now = at the view x step x turn x W, so it is taken back by W, the turn, then the step.
        float rt[16];
        if (viewmodel::RoomTurnSince(rt)) {
            M4 T;
            std::memcpy(T.m, rt, sizeof(T.m));
            const bool stepped = viewmodel::RoomSince(rs);
            toView = Mul(toViewBody, AffineInverse(T));
            if (stepped) toView = Mul(toView, Translate(V3{-rs[0], -rs[1], -rs[2]}));
        }
    }
    // D111 / D113 / D114: through a stance change every part is drawn from where idle had it against the view (the lock
    // above): the arms from the held pose, any other part from its held frame.
    const std::vector<M4>* pose = &sv->bones;
    M4 from = l2w;  // the frame the part is drawn from
    const bool held = StanceHold(pawn, comp, arms, l2w, toView, from);
    if (held && arms && static_cast<int>(g_stance.eff.size()) == num) pose = &g_stance.eff;
    // The body's move since the player view D and the hand frames come from: one tick, 3-5 cm a frame at a walk.
    // Weapon.CatchUp (round 25, "slight jitter in general movement ... rubber banding"): left alone, the parts trail the
    // eyes by that move -- the gun by (R_gun R_cam^-1 - I) x the move (up to a few cm with the gun off the view's axis, and
    // it changes with every frame's length), the free hand and the shoulders by all of it; a snap turn jumps them for a
    // frame. Carried along instead: the part taken back to the view's world, moved, and carried on by W, and the IK's
    // targets x W (ENGINE-NOTES 5ah). D112: W is the feet's move, with the camera's own through a stance change.
    W = Wfeet;
    CarryNow(pawn, W);
    const M4 carry = g_cfg.catchUp ? W : kIdentity;
    const M4 invL2W = AffineInverse(l2w);
    const M4 A = Mul(Mul(Mul(from, toView), D), carry);  // where the part is drawn: bone * A
    // The move as the game's own pose takes it (for what else is placed by it: the flash, the brass), as before D114
    // when nothing is held: the catch-up's and the move, without the room step.
    {
        const M4 body = Mul(Mul(toViewBody, D), carry);
        M4 note = body;
        if (held && arms && g_rig.ok && pose != &sv->bones) {
            const int hi = g_rig.side[0].hand;
            note = Mul(Mul(AffineInverse(Mul(sv->bones[hi], l2w)), Mul((*pose)[hi], l2w)), body);  // (by the gun hand)
        } else if (held && !arms) {
            note = Mul(Mul(invL2W, from), body);
        }
        NoteBakedMove(comp, note);
    }
    const M4 kMove = Mul(A, invL2W);
    for (int i = 0; i < num; ++i) bones[i] = Mul((*pose)[i], kMove);
    if (!arms && names::Outer(comp) != pawn) g_lastGunW = A;  // (the gun's own frame as drawn: its bones x A)
    if (!arms)
        reload::OnGunBake(comp, &sv->bones[0].m[0][0], &bones[0].m[0][0], num, &l2w.m[0][0], &A.m[0][0], &kMove.m[0][0],
                          &carry.m[0][0]);
    if (arms && g_rig.ok && static_cast<int>(sv->bones.size()) == num) {
        // Where the drawn gun hand sits in its controller's frame (the per-move log), the controller where the eyes see it.
        float gf[16], of[16];
        bool ov = false, th = false;
        if (viewmodel::HandFrames(gf, of, ov, th)) {
            M4 gunCtrl;
            std::memcpy(gunCtrl.m, gf, sizeof(gunCtrl.m));
            g_lastHandW = Mul((*pose)[g_rig.side[0].hand], A);
            g_lastCtrlW = Mul(gunCtrl, W);
            TrackSprint(pawn, Mul(g_lastHandW, AffineInverse(g_lastCtrlW)));
        }
        SolveArms(bones, *pose, l2w, A, invL2W, carry);
        // Debug.ReloadTrace (round 31 research): the gun mesh's frame in the arms' RightProp frame (the RightGun socket and
        // the mesh's own offset), once per gun, and the arms' parents of the grip bones, once.
        if (g_cfg.debugReloadTrace) {
            static std::vector<std::string> seen;
            float gl[16];
            std::string key;
            const std::uintptr_t data = names::ReadPointer(g_rig.mesh + addr::kSkelMeshRefSkeleton);
            auto nameOf = [&](int i) { return names::NameAt(data + static_cast<std::uintptr_t>(i) * addr::kMeshBoneStride); };
            int prop = -1;
            for (int i = 0; i < num && data; ++i)
                if (nameOf(i) == "RightProp") prop = i;
            if (prop >= 0 && reload::LastGun(gl, key) && std::find(seen.begin(), seen.end(), key) == seen.end()) {
                seen.push_back(key);
                M4 g;
                std::memcpy(g.m, gl, sizeof(g.m));
                const M4 S = Mul(g, AffineInverse(Mul(sv->bones[prop], l2w)));
                MLOG("armik: trace -- %s's mesh in RightProp's frame: X %.4f %.4f %.4f  Y %.4f %.4f %.4f  Z %.4f %.4f %.4f  T %.3f %.3f %.3f",
                     key.c_str(), S.m[0][0], S.m[0][1], S.m[0][2], S.m[1][0], S.m[1][1], S.m[1][2], S.m[2][0], S.m[2][1],
                     S.m[2][2], S.m[3][0], S.m[3][1], S.m[3][2]);
                if (seen.size() == 1)
                    for (int i = 0; i < num; ++i) {
                        const std::string nm = nameOf(i);
                        if (nm.rfind("LeftHand", 0) == 0 || nm == "RightProp" || nm == "HipsOffset" || nm == "Root") {
                            const int par = *reinterpret_cast<const int*>(data + static_cast<std::uintptr_t>(i) * addr::kMeshBoneStride + 56);
                            MLOG("armik: trace --   bone %d %s, parent %d %s", i, nm.c_str(), par, par >= 0 && par < num ? nameOf(par).c_str() : "?");
                        }
                    }
            }
        }
    }
    MarkBaked(comp);
    NoteMirror(comp, &carry, arms && g_rig.ok && static_cast<int>(sv->bones.size()) == num, l2w);
    static int logged = 0;
    if (logged < 2) {
        ++logged;
        MLOG("armik: baked the move into %s (%s, %d bones)", names::Name(comp).c_str(), arms ? "the arms" : "the gun", num);
    }
}

void __fastcall Hook_UpdateTransform(std::uintptr_t comp) {  // ECX = the component, no stack arguments
    g_hook.thiscall<void>(comp);
    // The game's own pose back (its Camera bone, sockets and later reads); the renderer has its copy.
    for (Saved& s : g_saved) {
        if (s.comp != comp) continue;
        const int sbo = names::PropertyOffset(comp, "SpaceBases");
        auto* bones = reinterpret_cast<M4*>(names::ReadPointer(comp + sbo));
        const int num = static_cast<int>(names::ReadPointer(comp + sbo + 4));
        if (bones && num == static_cast<int>(s.bones.size())) std::memcpy(bones, s.bones.data(), s.bones.size() * sizeof(M4));
        s.comp = 0;
    }
}

}  // namespace

bool BakedMove(std::uintptr_t comp, float (&d)[16]) {
    const DWORD now = GetTickCount();
    for (const BakedMoveRec& r : g_bakedMoves) {
        if (r.comp != comp || now - r.tick > 250) continue;
        std::memcpy(d, r.d.m, sizeof(d));
        return true;
    }
    return false;
}

bool FreeHandRel(float (&rel)[16]) {
    if (!g_freeRelTick || GetTickCount() - g_freeRelTick > 250) return false;
    std::memcpy(rel, g_freeRel.m, sizeof(rel));
    return true;
}

bool BakedMirror(std::uintptr_t comp, const float (&proxyL2W)[16], bool& mirrored, float (&m)[16], unsigned& serial) {
    const DWORD now = GetTickCount();
    const DWORD window = g_cfg.debugMuzzleFreeze > 0 ? 0xFFFFFFFFu : 250u;  // (as IsBaked: a frozen world keeps its bake)
    const BakedMirrorRec* own = nullptr;
    const BakedMirrorRec* latest = nullptr;
    bool before = false;
    AcquireSRWLockShared(&g_mirrorLock);
    for (const BakedMirrorRec& r : g_mirrorDrawn) {
        if (r.comp != comp || now - r.tick >= window) continue;
        latest = &r;
        if (!std::memcmp(r.l2w.m, proxyL2W, sizeof(r.l2w.m))) own = &r;
        break;
    }
    if (!own)
        for (const BakedMirrorRec& r : g_mirrorBefore) {
            if (r.comp != comp || now - r.tick >= window || std::memcmp(r.l2w.m, proxyL2W, sizeof(r.l2w.m)) != 0) continue;
            own = &r;
            before = true;
            break;
        }
    const BakedMirrorRec* use = own ? own : latest;
    if (use) {
        mirrored = use->mirrored;
        std::memcpy(m, use->m.m, sizeof(m));
        serial = use->serial;
        if (use->mirrored) (before ? g_drawsBefore : own ? g_drawsOwn : g_drawsUnmatched).fetch_add(1, std::memory_order_relaxed);
    }
    ReleaseSRWLockShared(&g_mirrorLock);
    return use != nullptr;
}

bool MirrorBare() {
    const int t = g_mirrorTest.load(std::memory_order_relaxed);
    return t == 1 || (t == 0 && !g_cfg.leftHandMirrorBaked);
}
void SetMirrorTest(int test) { g_mirrorTest.store(test, std::memory_order_relaxed); }
bool MirrorTested() { return g_mirrorTest.load(std::memory_order_relaxed) != 0; }

void NoteDrawnArms(unsigned serial, bool mirrored, const float (&m)[16]) {
    AcquireSRWLockExclusive(&g_mirrorLock);
    g_drawnArms.serial = serial;
    g_drawnArms.mirrored = mirrored;
    std::memcpy(g_drawnArms.m.m, m, sizeof(g_drawnArms.m.m));
    ReleaseSRWLockExclusive(&g_mirrorLock);
}

unsigned LatchedArmsSerial() { return g_latchedSerial; }

bool TraceDrawnMirrored(float (&elbows)[2][3], float (&wrists)[2][3], bool& paired, unsigned& serial) {
    DrawnRec d;
    AcquireSRWLockShared(&g_mirrorLock);
    d = g_drawnArms;
    ReleaseSRWLockShared(&g_mirrorLock);
    if (!d.serial || !d.mirrored) return false;
    const SolvedRec& s = g_solved[d.serial % 32];
    paired = s.serial == d.serial;
    serial = d.serial;
    if (paired) {
        std::memcpy(elbows, s.elbow, sizeof(elbows));
        std::memcpy(wrists, s.wrist, sizeof(wrists));
    }
    auto through = [&d](float (&p)[3]) {
        const V3 q = Origin(Mul(Translate(V3{p[0], p[1], p[2]}), d.m));
        p[0] = q.x;
        p[1] = q.y;
        p[2] = q.z;
    };
    for (int i = 0; i < 2; ++i) {
        through(elbows[i]);
        through(wrists[i]);
    }
    return true;
}

bool IsBaked(std::uintptr_t comp) {
    const DWORD now = GetTickCount();
    // Debug.MuzzleFreeze pauses the world, so nothing is re-baked: the last bake stays valid, else the proxy hook would
    // move the baked parts a second time after 250 ms (the frozen frame showed the gun turned ~20 deg off the flash).
    const DWORD window = g_cfg.debugMuzzleFreeze > 0 ? 0xFFFFFFFFu : 250u;
    for (int i = 0; i < kBakeSlots; ++i)
        if (g_bakedComp[i].load(std::memory_order_relaxed) == comp && now - g_bakedTick[i].load(std::memory_order_relaxed) < window)
            return true;
    return false;
}

bool Install(const Config& cfg) {
    g_cfg = cfg;
    if (!cfg.armIK || cfg.viewModel != 2) {
        MLOG("armik: Weapon.ArmIK=%d (needs Weapon.ViewModel=2) -- the arms move with the gun", cfg.armIK);
        return false;
    }
    if (!patch::BytesMatch(addr::kMohaSkelUpdateTransform, addr::kMohaSkelUpdateTransformBytes,
                           sizeof(addr::kMohaSkelUpdateTransformBytes)) ||
        !patch::BytesMatch(addr::kSkelMeshObjectUpdateCall, addr::kSkelMeshObjectUpdateCallBytes,
                           sizeof(addr::kSkelMeshObjectUpdateCallBytes))) {
        MLOG("armik: UpdateTransform bytes differ -- standing down");
        return false;
    }
    auto res = safetyhook::InlineHook::create(reinterpret_cast<void*>(addr::kMohaSkelUpdateTransform),
                                              reinterpret_cast<void*>(&Hook_UpdateTransform));
    if (!res) {
        MLOG("armik: inline hook failed (error %d)", static_cast<int>(res.error().type));
        return false;
    }
    g_hook = std::move(*res);
    auto mid = safetyhook::MidHook::create(reinterpret_cast<void*>(addr::kSkelMeshObjectUpdateCall), OnMeshUpdate);
    if (!mid) {
        MLOG("armik: mid hook failed (error %d) -- standing down", static_cast<int>(mid.error().type));
        g_hook = {};
        return false;
    }
    g_mid = std::move(*mid);
    MLOG("armik: hooked UpdateTransform 0x%08X and the MeshObject update 0x%08X (ElbowHinge=%d)",
         static_cast<unsigned>(addr::kMohaSkelUpdateTransform), static_cast<unsigned>(addr::kSkelMeshObjectUpdateCall), cfg.elbowHinge);
    return true;
}

bool TestCommand(const wchar_t* line) {
    if (std::wcscmp(line, L"mohavr arm trace") != 0) return false;
    g_armTraceUntil = GetTickCount() + 3000;
    return true;
}

bool TraceDrawn(float (&elbows)[2][3]) {
    const DWORD now = GetTickCount();
    const bool manual = g_armTraceUntil && static_cast<LONG>(now - g_armTraceUntil) <= 0;
    const bool recorder = g_autoTraceUntil && static_cast<LONG>(now - g_autoTraceUntil) <= 0;
    if (!manual && !recorder) return false;
    std::memcpy(elbows, g_lastElbow, sizeof(elbows));
    return true;
}

// The gun in the gun hand's frame and the gun hand in its controller's (origin, then the X axis), and the lock's weight.
void TraceGun(float (&gunInHand)[6], float (&handInCtrl)[6], float& weight) {
    const M4 g = Mul(g_lastGunW, AffineInverse(g_lastHandW)), h = Mul(g_lastHandW, AffineInverse(g_lastCtrlW));
    for (int i = 0; i < 3; ++i) {
        gunInHand[i] = g.m[3][i];
        gunInHand[3 + i] = g.m[0][i];
        handInCtrl[i] = h.m[3][i];
        handInCtrl[3 + i] = h.m[0][i];
    }
    weight = g_stance.weight;
}

bool TraceWrists(float (&wrists)[2][3], bool& twoHanded) {
    std::memcpy(wrists, g_lastWrist, sizeof(wrists));
    twoHanded = g_lastTwoHanded;
    return true;
}

}  // namespace mohavr::armsik
