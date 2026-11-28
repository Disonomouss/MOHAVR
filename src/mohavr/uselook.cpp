// D117: the use prompt's "look at it" test with the head's direction. See uselook.hpp.
//
// The script (MOHAPlayerController.UpdateCSAList), for each action in the controller's csaList the pawn is inside the
// cylinder of (|GetPosition() - Pawn.Location| < CylinderComponent.CollisionRadius):
//     dot = Normal(csa.Location - cameraLoc) dot Vector(cameraRot)          (GetPlayerViewPoint)
//     if (csa.bLookAt && dot < csa.fLookAtThreshold) csa.bDirty = true      (no prompt, and the use button passes it by)
//     csa.fWeight = (dot + 1 - |csa.Location - Pawn.Location| / InteractDistance) * fWeightScale, -100 when dirty
// and the heaviest is csaList[0], the one the prompt shows and the use button takes.
#include "uselook.hpp"

#include <windows.h>

#include <cmath>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include "addresses.hpp"
#include "aim.hpp"
#include "log.hpp"
#include "names.hpp"
#include "script_call.hpp"
#include "vr_view.hpp"

namespace mohavr::uselook {
using namespace script;
namespace {

bool g_head = false;  // [Controls] UseDirection=head
bool g_plantTurn = true;  // [Comfort] PlantTurn: 1 = the game turns the soldier to the charge as a plant starts (the view with him)
// D119: the heading the view keeps through a plant (the controller's yaw as the plant began), and the Draws it is kept
// for after the plant ends (the frame whose camera still has the charge's yaw).
bool g_holding = false;
int  g_holdYaw = 0, g_holdTail = 0, g_holdTest = 0;  // g_holdTest ("mohavr use hold 0|1|ini"): 1 on, 2 off, 0 the ini's
int  g_test = 0;      // "mohavr use head|body|ini": 1 head, 2 body, 0 the ini's
constexpr float kPass = -2.0f, kFail = 2.0f;  // a threshold no dot is under / every dot is under
constexpr float kMargin = 0.03f;              // the game's own dot this near its threshold: the head's answer is written too

// An action whose threshold is the mod's now.
struct Held {
    std::uintptr_t csa;
    std::string    name;
    float          orig, wrote;
};
std::vector<Held> g_held;
// Test ("mohavr use look 1 [threshold]"): actions given bLookAt (and a threshold) for a test, with what they had.
struct LookTest {
    std::uintptr_t csa;
    std::string    name;
    bool           had;
    float          thr;
};
std::vector<LookTest> g_lookTest;

struct Row {
    std::uintptr_t csa;
    std::string    name;
    bool  lookAt, enabled, inside, dirty, displayed;
    float radius, dist, orig, cur, scale;
    float gameDot, headDot, weight;  // weight: the script's, with the head's dot
    bool  gamePass, headPass, outranked;
};

bool Alive(std::uintptr_t csa, const std::string& name) {
    return csa && names::IsA(csa, "MOHACSA") && names::Name(csa) == name && !Bit(csa, "bDeleteMe");
}

float* Threshold(std::uintptr_t csa) {
    const int o = names::PropertyOffset(csa, "fLookAtThreshold");
    return o >= 0 ? reinterpret_cast<float*>(csa + o) : nullptr;
}

float Len(const float (&v)[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

// The game's view point as the script gets it (PlayerController.GetPlayerViewPoint).
bool GameView(std::uintptr_t ctrl, float (&loc)[3], float (&dir)[3]) {
    Call v(ctrl, "GetPlayerViewPoint", true);
    if (!v.ok || !v.Run()) return false;
    const std::uint8_t* l = v.At("out_Location", 12);
    const std::uint8_t* r = v.At("out_Rotation", 12);
    if (!l || !r) return false;
    int rot[3];
    std::memcpy(loc, l, 12);
    std::memcpy(rot, r, 12);
    const float k = 3.14159265f / 32768.0f;
    const float p = static_cast<float>(static_cast<std::int16_t>(rot[0] & 0xFFFF)) * k, y = static_cast<float>(rot[1] & 0xFFFF) * k;
    dir[0] = std::cos(p) * std::cos(y);
    dir[1] = std::cos(p) * std::sin(y);
    dir[2] = std::sin(p);
    return true;
}

// The listed actions, each with the game's answer and the head's. `haveHead` false: no head-tracked view now.
// `all` false: only those with bLookAt (the others cost no script call).
std::vector<Row> Rows(std::uintptr_t pawn, std::uintptr_t ctrl, bool& haveHead, bool& haveGame, bool all) {
    std::vector<Row> out;
    haveHead = haveGame = false;
    float head[3], fwd[3], yaw = 0.0f, upm = 100.0f;
    haveHead = view::HeadViewNow() && view::HeadInWorld(head, yaw, upm) && view::HeadForwardInWorld(fwd);
    const int lo = ctrl ? names::PropertyOffset(ctrl, "csaList") : -1;
    if (lo < 0) return out;
    const std::uintptr_t data = names::ReadPointer(ctrl + lo);
    const int num = static_cast<int>(names::ReadPointer(ctrl + lo + 4));
    if (!data || num <= 0) return out;
    float at[3], cam[3] = {}, camDir[3] = {};
    names::ReadVector(pawn + addr::kActorLocation, at);
    const float reach = Float(ctrl, "InteractDistance", 0.0f);
    bool asked = false;
    for (int i = 0; i < num && i < 32; ++i) {
        const std::uintptr_t csa = names::ReadPointer(data + 4u * static_cast<std::uintptr_t>(i));
        if (!csa || Bit(csa, "bDeleteMe")) continue;
        const float* thr = Threshold(csa);
        if (!thr) continue;
        Row r{};
        r.csa = csa;
        r.name = names::Name(csa);
        r.lookAt = Bit(csa, "bLookAt");
        if (!r.lookAt && !all) continue;
        r.enabled = Bit(csa, "bEnabled");
        r.dirty = Bit(csa, "bDirty");
        r.displayed = Bit(csa, "bDisplayed");
        r.cur = r.orig = *thr;
        for (const Held& h : g_held)
            if (h.csa == csa && h.name == r.name) r.orig = h.orig;
        r.scale = Float(csa, "fWeightScale", 1.0f);
        r.radius = Float(Obj(csa, "CylinderComponent"), "CollisionRadius", 0.0f);
        float loc[3], pos[3];
        names::ReadVector(csa + addr::kActorLocation, loc);
        std::memcpy(pos, loc, sizeof(pos));
        {
            Call gp(csa, "GetPosition", true);
            const std::uint8_t* p = gp.ok && gp.Run() ? gp.At("ReturnValue", 12) : nullptr;
            if (p) std::memcpy(pos, p, 12);
        }
        const float toPos[3] = {pos[0] - at[0], pos[1] - at[1], pos[2] - at[2]};
        const float toLoc[3] = {loc[0] - at[0], loc[1] - at[1], loc[2] - at[2]};
        r.dist = Len(toPos);
        r.inside = r.dist < r.radius;
        if (!asked) {
            asked = true;
            haveGame = GameView(ctrl, cam, camDir);
        }
        r.gameDot = r.headDot = -2.0f;
        if (haveGame) {
            const float d[3] = {loc[0] - cam[0], loc[1] - cam[1], loc[2] - cam[2]};
            const float n = Len(d);
            r.gameDot = n > 1e-3f ? (d[0] * camDir[0] + d[1] * camDir[1] + d[2] * camDir[2]) / n : 0.0f;
        }
        if (haveHead) {
            // The head's answer: the script's test with the head as the camera. (The game's camera already has the head's
            // pitch -- measured, D117 -- so a player who hasn't turned gets the game's own answer.)
            const float d[3] = {loc[0] - head[0], loc[1] - head[1], loc[2] - head[2]};
            const float n = Len(d);
            r.headDot = n > 1e-3f ? (d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2]) / n : 0.0f;
        }
        r.gamePass = r.gameDot >= r.orig;
        r.headPass = r.headDot >= r.orig;
        r.weight = (r.headDot + 1.0f - (reach > 1.0f ? Len(toLoc) / reach : 0.0f)) * r.scale;
        out.push_back(r);
    }
    return out;
}

void Restore(const char* why) {
    if (g_held.empty()) return;
    int put = 0;
    for (const Held& h : g_held) {
        float* thr = Alive(h.csa, h.name) ? Threshold(h.csa) : nullptr;
        if (thr && *thr == h.wrote) {
            *thr = h.orig;
            ++put;
        }
    }
    MLOG("uselook: %d of %zu action(s) back to the game's own look test (%s)", put, g_held.size(), why);
    g_held.clear();
}

// MOHACSA.IsUsableBy(the controller), as the script asks it first (an action that isn't usable is passed by).
bool Usable(std::uintptr_t csa, std::uintptr_t ctrl) {
    Call usable(csa, "IsUsableBy", true);
    if (!usable.ok) return true;
    const int po = usable.Off("PC") >= 0 ? usable.Off("PC") : usable.Off("PlayerController");
    if (po < 0) return true;
    std::memcpy(usable.parms + po, &ctrl, sizeof(ctrl));
    return usable.Run() && usable.ReturnBool();
}

// Sets the thresholds so that the script's test gives the head's answer.
void Apply(std::vector<Row>& rows, std::uintptr_t ctrl) {
    // Several the head faces at once: the script ranks by its camera's dot, so only the head's heaviest passes.
    int best = -1, facing = 0;
    for (const Row& r : rows) facing += (r.lookAt && r.enabled && r.inside && r.headPass) ? 1 : 0;
    std::vector<char> rival(rows.size(), 0);
    if (facing > 1) {
        facing = 0;
        for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
            const Row& r = rows[static_cast<size_t>(i)];
            if (!r.lookAt || !r.enabled || !r.inside || !r.headPass || !Usable(r.csa, ctrl)) continue;
            rival[static_cast<size_t>(i)] = 1;
            ++facing;
            if (best < 0 || r.weight > rows[static_cast<size_t>(best)].weight) best = i;
        }
    }
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        Row& r = rows[static_cast<size_t>(i)];
        r.outranked = facing > 1 && rival[static_cast<size_t>(i)] && i != best;
        float want = r.orig;
        if (r.lookAt && r.inside) {
            const bool pass = r.headPass && !r.outranked;
            if (r.outranked || pass != r.gamePass || std::fabs(r.gameDot - r.orig) < kMargin) want = pass ? kPass : kFail;
        }
        if (want == r.cur) continue;
        float* thr = Threshold(r.csa);
        if (!thr) continue;
        *thr = want;
        size_t at = g_held.size();
        for (size_t k = 0; k < g_held.size(); ++k)
            if (g_held[k].csa == r.csa) at = k;
        static int logged = 0;
        if (want == r.orig) {
            if (at < g_held.size()) g_held.erase(g_held.begin() + static_cast<std::ptrdiff_t>(at));
            if (logged < 80 && ++logged)
                MLOG("uselook: %s -- the head and the game's camera agree again (head %.2f, camera %.2f, needs %.2f): the game's "
                     "own look test", r.name.c_str(), r.headDot, r.gameDot, r.orig);
        } else {
            if (at < g_held.size()) g_held[at].wrote = want;
            else g_held.push_back({r.csa, r.name, r.orig, want});
            if (logged < 80 && ++logged)
                MLOG("uselook: %s (%s) -- %s (head %.2f, the game's camera %.2f, needs %.2f): %s", r.name.c_str(),
                     names::ClassName(r.csa).c_str(),
                     r.outranked ? "the head faces another more" : want == kPass ? "the head faces it" : "the head faces away",
                     r.headDot, r.gameDot, r.orig, want == kPass ? "the prompt allowed" : "the prompt held back");
        }
        r.cur = want;
    }
    // An action that left the list (the player walked off, it was used up): its own threshold back.
    for (size_t k = g_held.size(); k-- > 0;) {
        bool listed = false;
        for (const Row& r : rows) listed = listed || r.csa == g_held[k].csa;
        if (listed) continue;
        float* thr = Alive(g_held[k].csa, g_held[k].name) ? Threshold(g_held[k].csa) : nullptr;
        if (thr && *thr == g_held[k].wrote) *thr = g_held[k].orig;
        g_held.erase(g_held.begin() + static_cast<std::ptrdiff_t>(k));
    }
}

bool On() { return g_test == 1 || (g_test == 0 && g_head); }

// --- Tests: the level's actions, wherever they are ("mohavr use find") ---------------------------------------------
// UWorld (addr::kGWorld) holds its levels in an array, and each ULevel its actors in one whose first entry is that
// level's WorldInfo. Neither offset is pinned: both are found by what they hold (every read guarded).
bool ArrayAt(std::uintptr_t at, std::uintptr_t& data, int& num) {
    data = ReadU32(at);
    num = static_cast<int>(ReadU32(at + 4));
    const int max = static_cast<int>(ReadU32(at + 8));
    return data > 0x10000 && num > 0 && num <= 200000 && max >= num && max <= 400000 && ReadU32(data) > 0x10000;
}

bool LevelActors(std::uintptr_t level, std::uintptr_t& data, int& num) {
    for (std::uintptr_t off = 0x28; off < 0x200; off += 4)
        if (ArrayAt(level + off, data, num) && names::ClassName(ReadU32(data)) == "WorldInfo") return true;
    return false;
}

std::vector<std::uintptr_t> Levels() {
    std::vector<std::uintptr_t> out;
    const std::uintptr_t world = ReadU32(addr::kGWorld);
    if (!world) return out;
    for (std::uintptr_t off = 0x28; off < 0x300 && out.empty(); off += 4) {
        std::uintptr_t data = 0;
        int num = 0;
        if (!ArrayAt(world + off, data, num) || num > 64) continue;
        bool all = true;
        for (int i = 0; i < num && all; ++i) all = names::ClassName(ReadU32(data + 4u * static_cast<std::uintptr_t>(i))) == "Level";
        if (!all) continue;
        for (int i = 0; i < num; ++i) out.push_back(ReadU32(data + 4u * static_cast<std::uintptr_t>(i)));
    }
    return out;
}

std::vector<std::uintptr_t> g_found;  // "mohavr use find"'s actions, nearest first
std::vector<std::uintptr_t> g_guns;   // and its artillery pieces, in the order found

// --- Tests: what a plant does to the soldier's heading ("mohavr use plant") ----------------------------------------
DWORD g_plantUntil = 0;
int   g_plantLines = 0;

void RecordPlant(std::uintptr_t ctrl) {
    if (!g_plantUntil) return;
    if (static_cast<LONG>(GetTickCount() - g_plantUntil) >= 0) {
        g_plantUntil = 0;
        MLOG("uselook: plant -- the recorder ended (%d lines)", g_plantLines);
        return;
    }
    static std::string lastState;
    static int lastYaw = 0x7FFFFFFF;
    const std::string state = names::StateName(ctrl);
    const int yaw = reinterpret_cast<const int*>(ctrl + addr::kActorRotation)[1] & 0xFFFF;
    const bool planting = state == "PlayerPlacingDemoCharge";
    // Once per plant, a second in: what the game's own line for the charge's "shot" meets -- from its eye along the
    // controller's rotation (the actor that shot hits is sent the level's DemoChargePlaced event).
    static DWORD plantSince = 0;
    static bool traced = false;
    if (!planting) {
        plantSince = 0;
        traced = false;
    } else if (!plantSince) {
        plantSince = GetTickCount() | 1u;
    } else if (!traced && GetTickCount() - plantSince > 1000) {
        traced = true;
        float eye[3] = {}, ep = 0.0f, ey = 0.0f;
        if (view::GameCamera(eye, ep, ey)) {
            const int* r = reinterpret_cast<const int*>(ctrl + addr::kActorRotation);
            const float k = 3.14159265f / 32768.0f;
            const float p = static_cast<float>(static_cast<std::int16_t>(r[0] & 0xFFFF)) * k, y = static_cast<float>(r[1] & 0xFFFF) * k;
            const float end[3] = {eye[0] + 2000.0f * std::cos(p) * std::cos(y), eye[1] + 2000.0f * std::cos(p) * std::sin(y),
                                  eye[2] + 2000.0f * std::sin(p)};
            float hit[3] = {};
            std::uintptr_t actor = 0;
            const bool got = aim::WorldTrace(Obj(ctrl, "Pawn"), eye, end, hit, &actor);
            const float d[3] = {hit[0] - eye[0], hit[1] - eye[1], hit[2] - eye[2]};
            MLOG("uselook: plant -- the game's own line (the controller's pitch %.1f yaw %.1f deg, from its eye) meets %s%s at %.1f m",
                 p * 57.2958f, static_cast<float>(static_cast<std::int16_t>(r[1] & 0xFFFF)) * 360.0f / 65536.0f,
                 got ? names::Name(actor).c_str() : "nothing", got ? (" (" + names::ClassName(actor) + ")").c_str() : "", Len(d) / 100.0f);
        }
    }
    if (state == lastState && (!planting || yaw == lastYaw)) return;
    if (g_plantLines++ > 600) return;
    float fwd[3] = {}, cl[3] = {}, cp = 0.0f, cy = 0.0f;
    const bool head = view::HeadViewNow() && view::HeadForwardInWorld(fwd);
    view::GameCamera(cl, cp, cy);
    MLOG("uselook: plant -- state %s; the controller's yaw %.1f deg; the view's game yaw %.1f; the head's yaw in the world %.1f%s",
         state.c_str(), static_cast<float>(static_cast<std::int16_t>(yaw)) * 360.0f / 65536.0f, cy * 57.2958f,
         std::atan2(fwd[1], fwd[0]) * 57.2958f, head ? "" : " (not the view's)");
    lastState = state;
    lastYaw = yaw;
}

}  // namespace

void Configure(bool head, bool plantTurn) {
    g_head = head;
    g_plantTurn = plantTurn;
    MLOG("uselook: a use prompt's look test takes %s ([Controls] UseDirection); planting a charge %s ([Comfort] PlantTurn)",
         head ? "the head's direction" : "the game's camera (the soldier's heading)",
         plantTurn ? "turns the soldier, and the view with him, to the charge (the game's)" : "leaves the view where it is");
}

bool HeldYaw(int& yaw) {
    if (!g_holding && g_holdTail <= 0) return false;
    yaw = g_holdYaw;
    return true;
}

// D119: a plant's turn of the soldier kept out of the view. Per Draw, before the views.
static void HoldPlantTurn(std::uintptr_t ctrl) {
    const bool want = g_holdTest == 1 || (g_holdTest == 0 && !g_plantTurn);
    if (g_holdTail > 0) --g_holdTail;
    const bool planting = want && ctrl && names::StateName(ctrl) == "PlayerPlacingDemoCharge";
    static int logged = 0;
    if (planting && !g_holding) {
        // MountStartingRot: the controller's rotation as the state began (PlayerPlacingDemoCharge.BeginState), which the
        // script eases to the charge's yaw from.
        const int o = names::PropertyOffset(ctrl, "MountStartingRot");
        if (o < 0) return;
        g_holdYaw = reinterpret_cast<const int*>(ctrl + o)[1];
        g_holding = true;
        g_holdTail = 0;
        if (logged++ < 20)
            MLOG("uselook: a plant begins -- the view keeps the soldier's heading (%.1f deg) while the game turns him to the "
                 "charge ([Comfort] PlantTurn=0)", static_cast<float>(static_cast<std::int16_t>(g_holdYaw & 0xFFFF)) * 360.0f / 65536.0f);
    } else if (!planting && g_holding) {
        // The plant over (done or let go): his heading back, and the view held for the frame whose camera is still turned.
        g_holding = false;
        g_holdTail = 2;
        if (ctrl) {
            int* rot = reinterpret_cast<int*>(ctrl + addr::kActorRotation);
            const float turned = static_cast<float>(static_cast<std::int16_t>((rot[1] - g_holdYaw) & 0xFFFF)) * 360.0f / 65536.0f;
            rot[1] = g_holdYaw;
            if (logged++ < 20) MLOG("uselook: the plant over -- the soldier's heading put back (the game had turned him %+.1f deg)", turned);
        }
    }
}

void OnDraw() {
    const bool holdWanted = g_holdTest == 1 || (g_holdTest == 0 && !g_plantTurn);
    if (!On() && g_held.empty() && !g_plantUntil && !holdWanted && !g_holding && g_holdTail <= 0) return;
    const std::uintptr_t pawn = aim::LocalPlayerPawn();
    const std::uintptr_t ctrl = pawn ? Obj(pawn, "Controller") : 0;
    if (holdWanted || g_holding || g_holdTail > 0) HoldPlantTurn(ctrl);
    if (ctrl) RecordPlant(ctrl);
    if (!On() && g_held.empty()) return;
    if (!On() || !pawn || !ctrl) {
        Restore(!On() ? "off" : "no pawn");
        return;
    }
    bool haveHead = false, haveGame = false;
    std::vector<Row> rows = Rows(pawn, ctrl, haveHead, haveGame, false);
    if (rows.empty()) {
        Restore("at none now");
        return;
    }
    if (!haveHead || !haveGame) {
        Restore(!haveHead ? "the view isn't the head's now" : "no view point from the game");
        return;
    }
    Apply(rows, ctrl);
}

bool TestCommand(const wchar_t* line) {
    if (std::wcsncmp(line, L"mohavr use", 10) != 0) return false;
    const std::uintptr_t pawn = aim::LocalPlayerPawn();
    const std::uintptr_t ctrl = pawn ? Obj(pawn, "Controller") : 0;
    if (!ctrl) {
        MLOG("uselook: test -- no pawn");
        return true;
    }
    if (!std::wcscmp(line, L"mohavr use head") || !std::wcscmp(line, L"mohavr use body") || !std::wcscmp(line, L"mohavr use ini")) {
        g_test = line[11] == L'h' ? 1 : line[11] == L'b' ? 2 : 0;
        MLOG("uselook: test -- the look test now takes %s", On() ? "the head's direction" : "the game's camera");
        return true;
    }
    int n = 0;
    float deg = 0.0f;
    float thrIn = -1.0f;
    if (swscanf_s(line, L"mohavr use look %d %f", &n, &thrIn) >= 1) {
        // Test only: every listed action gets bLookAt (a dropped weapon's has none) and, if given, a threshold; "look 0"
        // puts back what they had. Not while a threshold is held (send "mohavr use body" first).
        if (!g_held.empty()) {
            MLOG("uselook: test -- %zu threshold(s) held: \"mohavr use body\" first", g_held.size());
            return true;
        }
        if (n) {
            bool hh = false, hg = false;
            for (const Row& r : Rows(pawn, ctrl, hh, hg, true)) {
                bool known = false;
                for (const LookTest& t : g_lookTest) known = known || t.csa == r.csa;
                if (!known) g_lookTest.push_back({r.csa, r.name, r.lookAt, r.cur});
                SetBit(r.csa, "bLookAt", true);
                float* thr = Threshold(r.csa);
                if (thr && thrIn >= 0.0f) *thr = thrIn;
                MLOG("uselook: test -- %s (%s): bLookAt %d -> 1, threshold %.2f -> %.2f", r.name.c_str(),
                     names::ClassName(r.csa).c_str(), r.lookAt ? 1 : 0, r.cur, thr ? *thr : r.cur);
            }
        } else {
            for (const LookTest& t : g_lookTest) {
                if (!Alive(t.csa, t.name)) continue;
                SetBit(t.csa, "bLookAt", t.had);
                if (float* thr = Threshold(t.csa)) *thr = t.thr;
            }
            MLOG("uselook: test -- %zu action(s) given back their own bLookAt and threshold", g_lookTest.size());
            g_lookTest.clear();
        }
        return true;
    }
    if (swscanf_s(line, L"mohavr use turn %f", &deg) == 1) {
        // The soldier turned as a snap turn does (the controller's yaw): the heading a real turn leaves behind.
        int* rot = reinterpret_cast<int*>(ctrl + addr::kActorRotation);
        rot[1] += static_cast<int>(deg * 65536.0f / 360.0f);
        MLOG("uselook: test -- the soldier turned %+.0f deg (the controller's yaw now %d)", deg, rot[1] & 0xFFFF);
        return true;
    }
    if (!std::wcsncmp(line, L"mohavr use hold ", 16)) {
        g_holdTest = line[16] == L'1' ? 1 : line[16] == L'0' ? 2 : 0;
        MLOG("uselook: test -- a plant's turn is now %s", (g_holdTest == 1 || (g_holdTest == 0 && !g_plantTurn)) ? "kept out of the view" : "the game's");
        return true;
    }
    if (!std::wcscmp(line, L"mohavr use plant")) {
        g_plantUntil = (GetTickCount() + 60000) | 1u;
        g_plantLines = 0;
        MLOG("uselook: test -- recording the controller's state and yaw for 60 s (each change while planting)");
        return true;
    }
    if (!std::wcscmp(line, L"mohavr use find")) {
        // Every action in the loaded levels, nearest first; "mohavr use goto <n>" then stands the player at one.
        float at[3];
        names::ReadVector(pawn + addr::kActorLocation, at);
        struct Hit {
            std::uintptr_t a;
            float          d;
        };
        std::vector<Hit> hits;
        const std::vector<std::uintptr_t> levels = Levels();
        int actors = 0, chargeish = 0, guns = 0;
        std::string kinds, where;
        g_guns.clear();
        for (std::uintptr_t level : levels) {
            std::uintptr_t data = 0;
            int num = 0;
            if (!LevelActors(level, data, num)) continue;
            actors += num;
            if (where.size() < 600) where += " " + names::Name(names::Outer(level)) + "(" + std::to_string(num) + ")";
            for (int i = 0; i < num; ++i) {
                const std::uintptr_t a = ReadU32(data + 4u * static_cast<std::uintptr_t>(i));
                if (!a) continue;
                const bool csa = names::IsA(a, "MOHACSA");
                if (!csa && names::IsA(a, "MOHAHeavyArtilleryWeapon")) {
                    ++guns;
                    g_guns.push_back(a);
                    const int so = names::PropertyOffset(a, "DemoChargeSocket");
                    float gl[3];
                    names::ReadVector(a + addr::kActorLocation, gl);
                    const std::uintptr_t spot = Obj(a, "DemoChargeCSA");
                    const bool live = spot && names::IsA(spot, "MOHACSA") && !Bit(spot, "bDeleteMe");
                    if (guns <= 12)
                        MLOG("uselook: test --   gun %s (%s) at %.0f %.0f %.0f, state %s, Health %.0f, bEnabled %d: DemoChargeSocket "
                             "%s, its charge spot %s (%s%s)", names::Name(a).c_str(), names::ClassName(a).c_str(), gl[0], gl[1], gl[2],
                             names::StateName(a).c_str(), Float(a, "Health", -1.0f), Bit(a, "bEnabled") ? 1 : 0,
                             so >= 0 ? names::NameAt(a + so).c_str() : "?", names::Name(spot).c_str(),
                             !spot ? "none" : live ? "alive" : "gone", live ? (Bit(spot, "bEnabled") ? ", enabled" : ", disabled") : "");
                    if (live) {  // (a spawned, attached spot is not always in its level's list)
                        bool have = false;
                        for (const Hit& h : hits) have = have || h.a == spot;
                        float sl[3];
                        names::ReadVector(spot + addr::kActorLocation, sl);
                        const float sd[3] = {sl[0] - at[0], sl[1] - at[1], sl[2] - at[2]};
                        if (!have) hits.push_back({spot, Len(sd)});
                    }
                }
                if (!csa) {
                    const std::string c = names::ClassName(a);
                    if (c.find("Demo") != std::string::npos || c.find("Charge") != std::string::npos) {
                        ++chargeish;
                        if (kinds.find(c) == std::string::npos && kinds.size() < 300) kinds += " " + c;
                    }
                    continue;
                }
                float loc[3];
                names::ReadVector(a + addr::kActorLocation, loc);
                const float d[3] = {loc[0] - at[0], loc[1] - at[1], loc[2] - at[2]};
                hits.push_back({a, Len(d)});
            }
        }
        for (size_t i = 1; i < hits.size(); ++i)
            for (size_t k = i; k > 0 && hits[k].d < hits[k - 1].d; --k) std::swap(hits[k], hits[k - 1]);
        g_found.clear();
        MLOG("uselook: test -- %zu level(s), %d actors, %zu action(s), %d artillery piece(s); %d other actor(s) named Demo / "
             "Charge:%s", levels.size(), actors, hits.size(), guns, chargeish, kinds.empty() ? " none" : kinds.c_str());
        MLOG("uselook: test -- the levels:%s", where.c_str());
        for (size_t i = 0; i < hits.size() && i < 40; ++i) {
            const std::uintptr_t a = hits[i].a;
            float loc[3];
            names::ReadVector(a + addr::kActorLocation, loc);
            const float* thr = Threshold(a);
            g_found.push_back(a);
            MLOG("uselook: test --   find #%zu %s (%s): %.1f m away at %.0f %.0f %.0f, yaw %.0f deg; bLookAt %d threshold %.2f, "
                 "enabled %d, cylinder %.0f", i, names::Name(a).c_str(), names::ClassName(a).c_str(), hits[i].d / 100.0f, loc[0],
                 loc[1], loc[2],
                 static_cast<float>(static_cast<std::int16_t>(reinterpret_cast<const int*>(a + addr::kActorRotation)[1] & 0xFFFF)) *
                     360.0f / 65536.0f,
                 Bit(a, "bLookAt") ? 1 : 0, thr ? *thr : 0.0f, Bit(a, "bEnabled") ? 1 : 0,
                 Float(Obj(a, "CylinderComponent"), "CollisionRadius", 0.0f));
        }
        return true;
    }
    {
        int gi = 0;
        if (swscanf_s(line, L"mohavr use respawn %d", &gi) == 1) {
            // Test only: a blown-up gun given a charge spot again, by its own PostBeginPlay (which spawns one on its socket
            // when it has none), then enabled. The save is restored after a test; nothing of this is kept.
            if (gi < 0 || gi >= static_cast<int>(g_guns.size()) || !names::IsA(g_guns[static_cast<size_t>(gi)], "MOHAHeavyArtilleryWeapon")) {
                MLOG("uselook: test -- no gun #%d (\"mohavr use find\" first; %zu found)", gi, g_guns.size());
                return true;
            }
            const std::uintptr_t gun = g_guns[static_cast<size_t>(gi)];
            const std::uintptr_t old = Obj(gun, "DemoChargeCSA");
            if (old && names::IsA(old, "MOHACSA") && !Bit(old, "bDeleteMe")) {
                MLOG("uselook: test -- %s still has its charge spot %s", names::Name(gun).c_str(), names::Name(old).c_str());
            } else {
                SetObj(gun, "DemoChargeCSA", 0);
                Call pbp(gun, "PostBeginPlay");
                const bool ran = pbp.ok && pbp.Run();
                MLOG("uselook: test -- %s.PostBeginPlay %s", names::Name(gun).c_str(), ran ? "ran" : "FAILED");
            }
            const std::uintptr_t spot = Obj(gun, "DemoChargeCSA");
            if (!spot || !names::IsA(spot, "MOHACSA")) {
                MLOG("uselook: test -- no charge spot came of it");
                return true;
            }
            Call en(spot, "SetEnabled");
            const std::uint32_t yes = 1;
            const bool ran = en.ok && en.Set("CSAEnabled", &yes, sizeof(yes)) && en.Run();
            float sl[3];
            names::ReadVector(spot + addr::kActorLocation, sl);
            const float* thr = Threshold(spot);
            MLOG("uselook: test -- %s's charge spot %s at %.0f %.0f %.0f, yaw %.0f deg: SetEnabled(true) %s; bLookAt %d threshold "
                 "%.2f, cylinder %.0f", names::Name(gun).c_str(), names::Name(spot).c_str(), sl[0], sl[1], sl[2],
                 static_cast<float>(static_cast<std::int16_t>(reinterpret_cast<const int*>(spot + addr::kActorRotation)[1] & 0xFFFF)) *
                     360.0f / 65536.0f,
                 ran ? "ran" : "FAILED", Bit(spot, "bLookAt") ? 1 : 0, thr ? *thr : 0.0f,
                 Float(Obj(spot, "CylinderComponent"), "CollisionRadius", 0.0f));
            return true;
        }
    }
    {
        int idx = 0;
        float back = 60.0f, turn = 0.0f;
        if (swscanf_s(line, L"mohavr use goto %d %f %f", &idx, &back, &turn) >= 1) {
            // The player stood `back` units before the action along the way it faces, his own yaw that way plus `turn`.
            if (idx < 0 || idx >= static_cast<int>(g_found.size()) || !names::IsA(g_found[static_cast<size_t>(idx)], "MOHACSA")) {
                MLOG("uselook: test -- no action #%d (\"mohavr use find\" first; %zu found)", idx, g_found.size());
                return true;
            }
            const std::uintptr_t a = g_found[static_cast<size_t>(idx)];
            float loc[3];
            names::ReadVector(a + addr::kActorLocation, loc);
            const int ayaw = reinterpret_cast<const int*>(a + addr::kActorRotation)[1];
            const float y = static_cast<float>(ayaw & 0xFFFF) * (3.14159265f / 32768.0f);
            float spot[3] = {loc[0] - back * std::cos(y), loc[1] - back * std::sin(y), loc[2]};
            const int rot[3] = {0, ayaw + static_cast<int>(turn * 65536.0f / 360.0f), 0};
            Call mv(pawn, "ClientSetLocation");
            const bool ran = mv.ok && mv.Set("NewLocation", spot, sizeof(spot)) && mv.Set("NewRotation", rot, sizeof(rot)) && mv.Run();
            float to[3];
            names::ReadVector(pawn + addr::kActorLocation, to);
            MLOG("uselook: test -- to action #%d %s: asked %.0f %.0f %.0f (%.0f before it), now at %.0f %.0f %.0f; the soldier's "
                 "yaw its own %+.0f deg (ClientSetLocation %s)", idx, names::Name(a).c_str(), spot[0], spot[1], spot[2], back, to[0],
                 to[1], to[2], turn, ran ? "ran" : "FAILED");
            return true;
        }
    }
    bool haveHead = false, haveGame = false;
    const std::vector<Row> rows = Rows(pawn, ctrl, haveHead, haveGame, true);
    float cl[3] = {}, cp = 0.0f, cy = 0.0f, head[3] = {}, hy = 0.0f, upm = 100.0f, fwd[3] = {};
    view::GameCamera(cl, cp, cy);
    if (haveHead) {
        view::HeadInWorld(head, hy, upm);
        view::HeadForwardInWorld(fwd);
    }
    MLOG("uselook: test -- %zu action(s) listed; the look test takes %s; the game's camera pitch %.1f yaw %.1f deg; the head %s "
         "yaw %.1f pitch %.1f deg; %zu threshold(s) held", rows.size(), On() ? "the head" : "the game's camera", cp * 57.2958f,
         cy * 57.2958f, haveHead ? "tracked," : "NOT the view's,", std::atan2(fwd[1], fwd[0]) * 57.2958f,
         std::asin(std::fmax(-1.0f, std::fmin(1.0f, fwd[2]))) * 57.2958f, g_held.size());
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        MLOG("uselook: test --   #%zu %s (%s)%s%s: %.0f from the pawn, cylinder %.0f (%s); threshold %.2f (its own %.2f); the game's "
             "camera %.2f (%s), the head %.2f (%s), weight by the head %.2f; bDirty %d bDisplayed %d", i, r.name.c_str(),
             names::ClassName(r.csa).c_str(), r.lookAt ? "" : ", no bLookAt", r.enabled ? "" : ", disabled", r.dist, r.radius,
             r.inside ? "inside" : "outside", r.cur, r.orig, r.gameDot, r.gamePass ? "passes" : "fails", r.headDot,
             r.headPass ? "passes" : "fails", r.weight, r.dirty ? 1 : 0, r.displayed ? 1 : 0);
    }
    return true;
}

}  // namespace mohavr::uselook
