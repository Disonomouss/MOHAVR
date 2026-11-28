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
    const int lo = ctrl ? names::PropertyOffset(ctrl, "csaList") : -1;
    if (lo < 0) return out;
    const std::uintptr_t data = names::ReadPointer(ctrl + lo);
    const int num = static_cast<int>(names::ReadPointer(ctrl + lo + 4));
    if (!data || num <= 0) return out;
    float at[3], head[3], fwd[3], yaw = 0.0f, upm = 100.0f, cam[3] = {}, camDir[3] = {};
    names::ReadVector(pawn + addr::kActorLocation, at);
    haveHead = view::HeadViewNow() && view::HeadInWorld(head, yaw, upm) && view::HeadForwardInWorld(fwd);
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

}  // namespace

void Configure(bool head) {
    g_head = head;
    MLOG("uselook: a use prompt's look test takes %s ([Controls] UseDirection)",
         head ? "the head's direction" : "the game's camera (the soldier's heading)");
}

void OnDraw() {
    if (!On() && g_held.empty()) return;
    const std::uintptr_t pawn = aim::LocalPlayerPawn();
    const std::uintptr_t ctrl = pawn ? Obj(pawn, "Controller") : 0;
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
