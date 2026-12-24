// Kerosene - World controls, Time & Weather, Mission.
#include "kerosene.h"

namespace world {
namespace {
// ---- world ----
bool g_freeze = false, g_riot = false, g_riotPlayer = false, g_flee = false, g_noCops = false, g_keepClear = false;
bool g_spareMission = true;
int g_traffic = 4, g_peds = 4, g_gravity = 0, g_clearR = 1, g_clearWhat = 0;
const float kDensity[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
const char* const kDensityNames[] = {"None", "x0.25", "x0.5", "x0.75", "Normal", "x1.5", "x2"};
const float kClearR[] = {25.f, 50.f, 100.f, 250.f};
const char* const kClearNames[] = {"25 m", "50 m", "100 m", "250 m"};
const char* const kClearWhatNames[] = {"Everything", "Peds", "Vehicles"};
const char* const kGravity[] = {"Normal", "Low", "Very Low", "None"};
// RYULAB fork: Kuras Air (drain all water). WATER::_SET_GLOBAL_WATER_HEIGHT_OFFSET is unnamed in
// ViceHook 0.31.0 natives.h, so it is called by its 64-bit native ID. Negative = drained, 0 = normal.
constexpr uint64_t kSetGlobalWaterHeightOffset = 0x0E6AB09603F21411ull;
// Companion natives (VISE catalog 1.0.2.1, unnamed in ViceHook natives.h): calm waves, clear local
// water-effect areas (cave/interior pools the global offset misses), dry puddles/wetness, and stop the
// in-water particle/postFX that makes drained seabeds look dark and blurry.
constexpr uint64_t kClearWaterEffectAreas = 0x0FFFA09603F21411ull;
constexpr uint64_t kOverrideOceanBeaufort = 0x077EC09603F21411ull;
constexpr uint64_t kResetWaterGridCentre = 0x0FFFB09603F21411ull;
constexpr uint64_t kSetPuddleLevelOverride = 0x6A9F030D8D984D25ull;
constexpr uint64_t kClearPuddleLevelOverride = 0x3A56D3FE817FF82Full;
constexpr uint64_t kRemoveWetness = 0x35DECF1A3B15507Bull;
constexpr uint64_t kDisableInWaterPtfx = 0xCC2F12410497F564ull;
float g_waterTarget = 0.f, g_waterCurrent = 0.f;
bool g_waterDrained = false;
bool g_waterEffectsOff = false;
bool g_waterJernih = true;  // Mode Jernih: fight underwater postFX/timecycle below original sea level
bool g_waterJernihApplied = false;
bool g_waterEkosistem = true;  // Ekosistem Laut: keep sea fauna rendered/alive while drained
double g_nextEkosistem = 0;
int g_ekosistemCount = -1;
std::vector<Entity> g_faunaSpawned;  // sea animals we respawned (cleaned up on restore)
bool g_faunaSpawning = false;
double g_nextFaunaSpawn = 0;
int g_faunaModelIdx = 0;
void setWaterTarget(float offset) {
    g_waterTarget = offset;
    g_waterDrained = offset < -0.5f;
    if (g_waterDrained) g_waterJernih = true;  // drained seabed is unusable dark: Jernih always on
    util::log("ryulab kuras-air: target %.0f m", double(offset));
}
// Ekosistem Laut: draining moves the surface, so fish/sea animals end up out of water and their AI
// despawns or suffocates them — the seabed renders empty. While drained, periodically pin nearby
// animal peds as mission entities (game does not despawn them), make them invincible with full
// health and long underwater time, and block flee/panic reactions, so the ecosystem stays rendered.
// Only the water is gone; fauna stays. Restored naturally when they leave the radius / water returns
// is not attempted (mission flag is harmless; invincibility only on animals we pinned nearby).
void tickEkosistem(double now) {
    if (!g_waterEkosistem || g_waterCurrent >= -0.5f || now < g_nextEkosistem) return;
    g_nextEkosistem = now + 0.5;
    const Ped me = PLAYER::PLAYER_PED_ID();
    const Vector3 pc = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    static Entity pool[2048];
    const int n = worldGetAll(VH_WORLD_PEDS, pool, 2048);
    int kept = 0;
    for (int i = 0; i < n && i < 2048; ++i) {
        const Entity e = pool[i];
        if (!e.valid() || e == me || !game::exists(e)) continue;
        if (PED::IS_PED_HUMAN(e) || PED::IS_PED_A_PLAYER(e)) continue;
        if (ENTITY::GET_IS_ANIMAL(e) == FALSE && PED::IS_PED_HUMAN(e)) continue;
        const Vector3 p = game::coords(e);
        const float dx = p.x - pc.x, dy = p.y - pc.y, dz = p.z - pc.z;
        if (dx * dx + dy * dy + dz * dz > 150.f * 150.f) continue;
        if (PED::IS_PED_DEAD_OR_DYING(e, TRUE)) continue;
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);  // no ambient despawn
        ENTITY::SET_ENTITY_INVINCIBLE(e, TRUE);
        if (ENTITY::GET_ENTITY_HEALTH(e) < 200)
            ENTITY::SET_ENTITY_HEALTH(e, 200, Entity{}, FALSE, FALSE);
        PED::SET_PED_MAX_TIME_UNDERWATER(e, 3600.f);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(e, TRUE);  // no flee/panic out of water
        PED::SET_PED_FLEE_ATTRIBUTES(e, 0, FALSE);
        ++kept;
    }
    if (kept != g_ekosistemCount) {
        g_ekosistemCount = kept;
        util::log("ryulab ekosistem: %d hewan laut dijaga tetap hidup/terrender", kept);
    }
    // Respawn: pinning alone was not enough — ambient sea fauna despawns before/without ever
    // rendering once the water is gone (user: cave seabed empty). If few animals are around,
    // spawn our own sea fauna on the seabed nearby (models from data/peds.txt catalog), pinned
    // invincible mission entities, capped, removed again when the water is restored.
    g_faunaSpawned.erase(std::remove_if(g_faunaSpawned.begin(), g_faunaSpawned.end(),
                                        [](Entity& e) { return !game::exists(e); }),
                         g_faunaSpawned.end());
    if (kept >= 6 || (int)g_faunaSpawned.size() >= 12 || g_faunaSpawning || now < g_nextFaunaSpawn)
        return;
    g_nextFaunaSpawn = now + 8.0;
    g_faunaSpawning = true;
    const Vector3 base = pc;
    jobs::post("RYULAB ekosistem laut", [base] {
        static const char* const kSeaModels[] = {
            "crf_shark_blacktip_m_00", "crr_turtle_seagreen_m_00", "crf_ray_eaglespotted_m_00",
            "crm_dolphin_bottlenosecommon_m_00", "crf_barracuda_great_m_00",
            "crf_stingray_atlantic_m_00", "crc_crab_stoneflorida_m_00", "crf_cobia_generic_m_00",
        };
        int made = 0;
        for (int i = 0; i < 4 && (int)g_faunaSpawned.size() < 12; ++i) {
            const char* name = kSeaModels[(g_faunaModelIdx++) % 8];
            const uint64_t key = util::modelKey(name);
            if (!game::loadModel(key, 4000) || !game::modelIsPed(key)) {
                game::releaseModel(key);
                util::log("ryulab ekosistem: model %s tidak bisa di-spawn", name);
                continue;
            }
            const float ang = float(i) * 1.7f + float(g_faunaModelIdx) * 0.6f;
            const float dist = 14.f + float(i % 3) * 8.f;
            Vector3 pos{base.x + std::cos(ang) * dist, base.y + std::sin(ang) * dist, base.z};
            float z = 0;
            if (game::groundZ(pos, &z) && std::fabs(z - base.z) < 25.f) pos.z = z + 0.6f;
            Ped p;
            const bool ok = game::createPed(key, pos, ang * 57.3f, &p);
            game::releaseModel(key);
            if (!ok || !game::exists(p)) continue;
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
            ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
            ENTITY::SET_ENTITY_HEALTH(p, 200, Entity{}, FALSE, FALSE);
            PED::SET_PED_MAX_TIME_UNDERWATER(p, 3600.f);
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
            PED::SET_PED_FLEE_ATTRIBUTES(p, 0, FALSE);
            TASK::TASK_WANDER_STANDARD(p, 10.f, 10);
            g_faunaSpawned.push_back(p);
            ++made;
        }
        util::log("ryulab ekosistem: %d hewan laut di-spawn ulang di dasar laut (total %zu)",
                  made, g_faunaSpawned.size());
        g_faunaSpawning = false;
    });
}
void cleanupFauna() {
    for (Entity& e : g_faunaSpawned)
        if (game::exists(e)) game::deleteEntity(e);
    if (!g_faunaSpawned.empty())
        util::log("ryulab ekosistem: %zu hewan laut spawn dibersihkan", g_faunaSpawned.size());
    g_faunaSpawned.clear();
    g_ekosistemCount = -1;
}
void tickWater(double now) {
    tickEkosistem(now);
    if (ui::keyPressed('K') && (ui::keyMods('K') & ui::kModAlt))
        setWaterTarget(g_waterDrained ? 0.f : -300.f);
    if (g_waterCurrent != g_waterTarget) {
        const float step = 0.5f;  // ~30 m/s at 60 fps: -300 m drains in ~10 s
        g_waterCurrent = g_waterCurrent < g_waterTarget
            ? std::min(g_waterTarget, g_waterCurrent + step)
            : std::max(g_waterTarget, g_waterCurrent - step);
    }
    if (g_waterCurrent != 0.f || g_waterTarget != 0.f)
        vh::invoke<void>(kSetGlobalWaterHeightOffset, g_waterCurrent);
    if (g_waterCurrent < -0.5f) {
        // Drained: suppress underwater look every frame (game re-applies it). NOTE: do NOT call
        // kClearWaterEffectAreas here — clearing water-effect areas also wiped sea fauna rendering
        // (user report: ecosystem gone). Only the water surface moves; animals must stay.
        vh::invoke<void>(kOverrideOceanBeaufort, 0, true);
        WATER::SET_CALMED_WAVE_HEIGHT_SCALER(0.05f);
        vh::invoke<void>(kSetPuddleLevelOverride, 0.f);
        vh::invoke<void>(kRemoveWetness);
        vh::invoke<void>(kDisableInWaterPtfx, true);
        // Underwater state: below ORIGINAL sea level the game still applies underwater
        // timecycle + animpostfx (dark, blurry, chromatic) even though the surface moved.
        // No native disables that state, so Mode Jernih fights it every frame.
        GRAPHICS::CLEAR_TIMECYCLE_MODIFIER();
        GRAPHICS::SET_TIMECYCLE_MODIFIER_STRENGTH(0.f);
        if (g_waterJernih) {
            GRAPHICS::ANIMPOSTFX_STOP_ALL();
            PED::SET_PED_MAX_TIME_UNDERWATER(PLAYER::PLAYER_PED_ID(), 3600.f);
            // City-daylight balance: no fog/exposure setter exists in natives.h, so lock midday
            // sun every frame, dry the ped (wet skin specular reads near-black against bright
            // sand), and add soft fill lights around the player. Earlier 900-intensity flood
            // overexposed the ground while the character stayed dark; gentler, lower lights
            // closer to eye level fill the ped like normal ambient bounce.
            CLOCK::SET_CLOCK_TIME(12, 0, 0, FALSE);
            CLOCK::PAUSE_CLOCK(TRUE, FALSE);
            GRAPHICS::_DISABLE_FAR_ARTIFICIAL_LIGHTS(FALSE);
            const Ped ped = PLAYER::PLAYER_PED_ID();
            PED::CLEAR_PED_WETNESS(ped);
            PED::_SET_PED_WETNESS_AMOUNT(ped, 0.f);
            PED::SET_PED_WETNESS_HEIGHT(ped, 0.f);
            PED::CLEAR_PED_ENV_DIRT(ped);
            const Vector3 pc = ENTITY::GET_ENTITY_COORDS(ped, FALSE);
            // Camera-relative fill (user report: back lit, front black when facing camera — the old
            // fixed grid lit the ground/back, not the side the camera sees). Put the key fill
            // between camera and player, slightly above eye level, so the visible/front side is lit
            // like city daylight whichever way the camera orbits; plus a soft top light. No grid,
            // so the ground is not overexposed.
            const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD();
            float fx = cam.x - pc.x, fy = cam.y - pc.y;
            const float fl = std::sqrt(fx * fx + fy * fy);
            if (fl > 0.01f) { fx /= fl; fy /= fl; } else { fx = 0.f; fy = 1.f; }
            // Deep seabed/cave was still near-black teal (user screenshot): much stronger,
            // wider daylight rig — front key, both sides, back, high top, plus a ring around
            // the player so cave walls/seabed texture read clearly in every direction.
            GRAPHICS::DRAW_LIGHT_WITH_RANGE({pc.x + fx * 6.f, pc.y + fy * 6.f, pc.z + 3.2f},
                                            255, 248, 235, 38.f, 650.f);  // front key, follows camera
            GRAPHICS::DRAW_LIGHT_WITH_RANGE({pc.x - fy * 7.f, pc.y + fx * 7.f, pc.z + 4.f},
                                            255, 246, 230, 34.f, 420.f);  // left fill
            GRAPHICS::DRAW_LIGHT_WITH_RANGE({pc.x + fy * 7.f, pc.y - fx * 7.f, pc.z + 4.f},
                                            255, 246, 230, 34.f, 420.f);  // right fill
            GRAPHICS::DRAW_LIGHT_WITH_RANGE({pc.x - fx * 5.f, pc.y - fy * 5.f, pc.z + 5.f},
                                            255, 244, 224, 36.f, 380.f);  // back/rim balance
            GRAPHICS::DRAW_LIGHT_WITH_RANGE({pc.x, pc.y, pc.z + 18.f},
                                            255, 250, 240, 70.f, 600.f);  // top daylight, seabed texture
            for (int i = 0; i < 4; ++i) {  // ring: cave walls around the player
                const float a = float(i) * 1.5708f;
                GRAPHICS::DRAW_LIGHT_WITH_RANGE(
                    {pc.x + std::cos(a) * 18.f, pc.y + std::sin(a) * 18.f, pc.z + 7.f},
                    255, 247, 232, 42.f, 320.f);
            }
            if (!g_waterJernihApplied) {
                weather::applyName("am_sunny");
                g_waterJernihApplied = true;
                util::log("ryulab kuras-air: Mode Jernih aktif (postfx/timecycle dibersihkan, cerah siang terkunci, lampu area terang)");
            }
        }
        g_waterEffectsOff = true;
    } else if (g_waterEffectsOff && g_waterTarget == 0.f && g_waterCurrent == 0.f) {
        vh::invoke<void>(kOverrideOceanBeaufort, -1, true);
        WATER::SET_CALMED_WAVE_HEIGHT_SCALER(1.f);
        vh::invoke<void>(kClearPuddleLevelOverride);
        vh::invoke<void>(kDisableInWaterPtfx, false);
        CLOCK::PAUSE_CLOCK(FALSE, FALSE);  // release Mode Jernih midday lock
        vh::invoke<void>(kResetWaterGridCentre);
        g_waterEffectsOff = false;
        g_waterJernihApplied = false;
        cleanupFauna();  // remove respawned sea fauna now the water is back
        util::log("ryulab kuras-air: efek air dipulihkan");
    }
}

// RYULAB fork: Ambil & Lempar (grab & throw anything), realistic carry edition.
// Toggle on: nearest object/ped/animal within 5 m (no minimum distance) is marked with a
// green light + [T] AMBIL prompt, and T grabs exactly that marked entity. There is no
// TASK_PLAY_ANIM in this build, so the pickup/carry/throw animation is procedural: ViceHook's
// pedBoneRotationSet bends spine + right arm through a lift arc, holds a carry pose while walking,
// and swings through on throw. The entity is attached to the right-hand bone, so it stays carried
// while walking/running. While carrying, the nearest NPC near the camera crosshair is the aim
// target (marked by notification on lock change); E / left click throws with a ballistic arc
// toward that NPC, or along the camera if none. Vehicles excluded.
bool g_grabEnabled = false;
bool g_superMode=false, g_superFly=false, g_superSpeed=false, g_superStrength=false, g_superInv=false, g_superLaser=false, g_superJump=false;

// RYULAB Mode Spicy (18+): toggle on/off bundled adult mods VISF-VISE-Port (intimacy.enabled
// in mods.ini next to vodka.exe) and OStimGTA (mods\OStimGTA.asi <-> .asi.off).
// Plugins load at startup, so changes apply on next game start.
bool g_spicyMode = false;
std::wstring parentDir(std::wstring d) {
    while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
    size_t pos = d.find_last_of(L"\\/");
    return pos == std::wstring::npos ? d : d.substr(0, pos + 1);
}
void applySpicyMode() {
    std::wstring modsDir = parentDir(util::dataDir());
    std::wstring vodkaDir = parentDir(modsDir);
    std::wstring iniPath = vodkaDir + L"mods.ini";
    std::string content;
    if (FILE* f = _wfopen(iniPath.c_str(), L"rb")) {
        char buf[4096]; size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) content.append(buf, n);
        fclose(f);
    }
    std::string line = std::string("intimacy.enabled = ") + (g_spicyMode ? "1" : "0");
    size_t pos = content.find("intimacy.enabled");
    if (pos != std::string::npos) {
        size_t eol = content.find('\n', pos);
        content.replace(pos, (eol == std::string::npos ? content.size() : eol) - pos, line);
    } else {
        if (!content.empty() && content.back() != '\n') content += "\n";
        content += line + "\n";
    }
    if (FILE* f = _wfopen(iniPath.c_str(), L"wb")) { fwrite(content.data(), 1, content.size(), f); fclose(f); }
    std::wstring asi = modsDir + L"OStimGTA.asi", off = asi + L".off";
    if (g_spicyMode) MoveFileW(off.c_str(), asi.c_str());
    else MoveFileW(asi.c_str(), off.c_str());
    util::log("ryulab spicy: Mode Spicy %s", g_spicyMode ? "ON" : "OFF");
    util::notify(g_spicyMode ? "RYULAB: Mode Spicy ON (18+) - restart game agar VISF + OStimGTA aktif"
                             : "RYULAB: Mode Spicy OFF - restart game agar VISF + OStimGTA mati");
}

Entity g_held;
bool g_heldIsPed = false;
Entity g_aimTarget;
// Carry is positioned manually each frame (not ATTACH to the hand bone: bone-local offsets made
// large props like a bench float vertically beside the player). Model bounds decide placement:
// small things centred in front of the chest, large things overhead with the long axis across.
Vector3 g_heldMin{-0.3f, -0.3f, -0.3f}, g_heldMax{0.3f, 0.3f, 0.3f};
bool g_heldLarge = false;
// Throw style follows the object's type/shape, like real life: a bottle is thrown one-handed
// overhand, a ball two-handed from the chest, furniture heaved overhead with both hands, and
// an animal tossed two-handed. Carry pose, windup/release animation, release point, speed,
// spin and impact all key off this classification.
enum ThrowKind { kBottle = 0, kBall = 1, kFurniture = 2, kAnimal = 3, kHuman = 4 };
int g_heldKind = kBall;
float g_heldVol = 0.05f;
bool g_aimHead = false;  // R while carrying toggles aim point dada <-> kepala
const char* kindName(int k) {
    return k == kBottle ? "botol/benda kecil satu tangan" : k == kBall ? "bola/benda sedang dua tangan"
           : k == kFurniture ? "furnitur besar di atas kepala" : k == kHuman ? "NPC manusia (gendong bahu/fireman)"
           : "hewan";
}
float kindReleaseDelay(int k) { return k == kFurniture || k == kHuman ? 0.38f : k == kBottle ? 0.28f : 0.30f; }
float kindSpeed(int k, float vol) {
    const float base = k == kBottle ? 32.f : k == kBall ? 24.f : k == kFurniture ? 14.f : k == kHuman ? 16.f : 20.f;
    return std::clamp(base - std::cbrt(vol) * 2.f, 11.f, 34.f);
}
Entity g_thrownEnt;          // just-thrown entity, no-collision with player until g_noCollideUntil
double g_noCollideUntil = 0;
// A single SET_ENTITY_VELOCITY right after unfreezing a static prop is often lost before the
// entity enters the physics world, leaving it hanging frozen mid-air (seen in game: bench/cooler
// stuck floating). Re-apply the launch velocity (gravity-compensated) every frame briefly.
Vector3 g_throwVel{0, 0, 0};
double g_throwBoostUntil = 0, g_throwBoostStart = 0;
constexpr uint64_t kGrabModelDimensions = 0x2FAB58182347222Aull;  // GET_MODEL_DIMENSIONS
void measureHeld(const Entity& e) {
    g_heldMin = game::vec(-0.3f, -0.3f, -0.3f); g_heldMax = game::vec(0.3f, 0.3f, 0.3f);
    const uint64_t key = game::modelOf(e);
    alignas(16) float mn[8] = {}, mx[8] = {};
    if (key && game::nativeOk(kGrabModelDimensions))
        vh::invoke<void>(kGrabModelDimensions, key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));
    const float w = mx[0] - mn[0], l = mx[1] - mn[1], h = mx[2] - mn[2];
    if (std::isfinite(w) && std::isfinite(l) && std::isfinite(h) && w > 0.02f && w < 30.f && l > 0.02f && l < 30.f &&
        h > 0.02f && h < 30.f) {
        g_heldMin = game::vec(mn[0], mn[1], mn[2]); g_heldMax = game::vec(mx[0], mx[1], mx[2]);
    }
    const float dw = g_heldMax.x - g_heldMin.x, dl = g_heldMax.y - g_heldMin.y, dh = g_heldMax.z - g_heldMin.z;
    g_heldVol = std::max(0.001f, dw * dl * dh);
    const float maxDim = std::max({dw, dl, dh});
    // A human NPC is not a small animal: cradling one at chest height with the ped origin
    // (at the feet) centre-compensated floated the whole body metres above the head.
    const bool human = g_heldIsPed && PED::IS_PED_HUMAN(g_held) != FALSE;
    const float minDim = std::min({dw, dl, dh});
    const bool roundish = maxDim >= 0.18f && maxDim <= 0.7f && minDim > maxDim * 0.62f;
    g_heldKind = human ? kHuman : g_heldIsPed ? kAnimal
                 : roundish ? kBall  // bola: genggam dua tangan seperti bola basket
                 : (maxDim <= 0.55f && g_heldVol <= 0.06f) ? kBottle
                 : (maxDim <= 1.3f && g_heldVol <= 0.8f) ? kBall : kFurniture;
    // Only a truly large animal (shark/dolphin-sized) goes overhead; a bird's wingspan
    // alone (>1.3 m) used to trigger overhead carry and float it high above the head.
    g_heldLarge = g_heldKind == kFurniture || (g_heldKind == kAnimal && maxDim > 2.2f && g_heldVol > 0.4f);  // human: fireman carry, never overhead-float
    util::log("ryulab grab: ukuran %.2f x %.2f x %.2f m, volume %.3f m3, jenis %s", double(dw), double(dl),
              double(dh), double(g_heldVol), kindName(g_heldKind));
}
// Place the held entity centred on the player: heading follows the player, model centre offset
// compensated, frozen with zero velocity so its physics can never push/ragdoll the player.
float g_carryBack = 0, g_carryUp = 0;  // windup offset while throw anim plays
float headZ(Ped me, const Vector3& pc) {
    // GET_ENTITY_COORDS for a ped is NOT at the feet (origin sits ~pelvis height), which is
    // why every carry floated ~0.9 m too high in game. Anchor to the head bone instead.
    const int idx = PED::GET_PED_BONE_INDEX(me, 0x5226);  // SKEL_HEAD
    if (idx >= 0) {
        const Vector3 hp = ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(me, idx);
        if (std::isfinite(hp.z) && std::abs(hp.z - pc.z) < 3.f) return hp.z;
    }
    return pc.z + 0.75f;  // fallback: pelvis origin -> head
}
void placeHeld(Ped me) {
    const Vector3 pc = game::coords(me);
    const float hz = headZ(me, pc);
    const float h = game::heading(me);  // radians
    const float fx = -std::sin(h), fy = std::cos(h);       // player forward
    const float cx = (g_heldMin.x + g_heldMax.x) * 0.5f;   // model centre, local
    const float cy = (g_heldMin.y + g_heldMax.y) * 0.5f;
    const float cz = (g_heldMin.z + g_heldMax.z) * 0.5f;
    const float w = g_heldMax.x - g_heldMin.x, l = g_heldMax.y - g_heldMin.y;
    if (g_heldKind == kHuman) {
        // Fireman carry: body horizontal across the shoulders, head to the player's right,
        // feet to the left, face up. Rotation (pitch +90 deg, yaw h+90 deg, order 2) maps
        // ped-local axes X->player forward, Y->up, Z (feet->head)->player right, so the
        // model centre sits at origin + F*cx + U*cy + R*cz; subtract that so the centre
        // rests on the shoulders (1.45 m), not floating above the head. No SET_ENTITY_HEADING
        // here: it would undo the pitch and stand the NPC upright again.
        const float prx = std::cos(h), pry = std::sin(h);  // player right
        const float tx = pc.x + fx * (-0.05f - g_carryBack), ty = pc.y + fy * (-0.05f - g_carryBack);
        const float tz = hz - 0.28f + g_carryUp;  // shoulders, below head
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(
            g_held, game::vec(tx - (fx * cx + prx * cz), ty - (fy * cx + pry * cz), tz - cy),
            TRUE, TRUE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_ROTATION(g_held, game::vec(1.5707963f, 0.f, h + 1.5707963f), 2, TRUE);
        ENTITY::SET_ENTITY_VELOCITY(g_held, game::vec(0, 0, 0));
        return;
    }
    float eh, dist, z, side = 0.f;
    if (g_heldLarge) {  // overhead, long axis across the body
        eh = (l >= w) ? h + 1.5707963f : h;
        dist = 0.1f;
        z = hz + 0.18f - g_heldMin.z;  // bottom resting on raised hands, not floating above
    } else if (g_heldKind == kBottle) {  // one hand, up by the right shoulder ready to throw
        eh = h; dist = 0.42f; side = 0.34f;
        z = hz - 0.18f - cz;  // right shoulder height
    } else if (g_heldKind == kAnimal) {  // small animal: cradled in both hands at chest height,
        // body horizontal across the chest (head to the side), hands under its belly.
        // Centre-compensated from model bounds so it sits IN the hands, not above the head.
        eh = h + 1.5707963f;
        dist = 0.42f + std::min(std::max(w, l), 0.8f) * 0.25f;
        z = hz - 0.42f - cz;  // body centre at chest height
    } else {            // ball: in front of the chest, long axis across, cradled two-handed
        eh = (l > w * 1.4f) ? h + 1.5707963f : h;
        dist = 0.5f + std::min(l, w) * 0.5f;
        z = hz - 0.52f - cz;  // chest/belly, basketball grip  // chest height, hands under it
    }
    // Rotate local centre offset by entity heading (local Y = forward at heading).
    const float ex = -std::sin(eh), ey = std::cos(eh);     // entity forward
    const float rx = std::cos(eh), ry = std::sin(eh);      // entity right
    const float prx = std::cos(h), pry = std::sin(h);  // player right
    const Vector3 pos = game::vec(pc.x + fx * (dist - g_carryBack) + prx * side - (rx * cx + ex * cy),
                                  pc.y + fy * (dist - g_carryBack) + pry * side - (ry * cx + ey * cy), z + g_carryUp);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_held, pos, TRUE, TRUE, FALSE, -1.0f);
    // Force upright/horizontal orientation every frame: a grabbed bird kept its ragdoll
    // pitch and hung vertically. Rotation units are radians in this build.
    ENTITY::SET_ENTITY_ROTATION(g_held, game::vec(0.f, 0.f, eh), 2, TRUE);
    ENTITY::SET_ENTITY_HEADING(g_held, eh);
    ENTITY::SET_ENTITY_VELOCITY(g_held, game::vec(0, 0, 0));
}
double g_grabAnimT = -1;   // pickup animation start (seconds, tick clock)
double g_throwAnimT = -1;  // throw swing start
double g_grabNow = 0;
// Bone tags = (ElfHash(upper-case name) % 0xFE8F) + 0x170 per ViceHook SDK (SKEL_R_FOREARM 0xD3AB checks out).
constexpr int kBoneSpine = 0x384C, kBoneRUpperArm = 0xB3F1, kBoneRForearm = 0xD3AB, kBoneRHand = 0x590E;
constexpr int kBoneLUpperArm = 0x93F1, kBoneLForearm = 0xD1AB, kBoneLHand = 0x872E;
constexpr int kBoneRClavicle = 0xD612, kBoneLClavicle = 0x7612;
bool g_throwPending = false;  // windup playing, entity releases at the swing peak
using BoneRotFn = BOOL (*)(Ped, int, float, float, float);
using BoneClearFn = void (*)(Ped, int);
BoneRotFn boneRot() {
    static BoneRotFn fn = nullptr; static bool tried = false;
    if (!tried) { tried = true;
        if (HMODULE m = GetModuleHandleW(L"ViceHook.dll"))
            fn = reinterpret_cast<BoneRotFn>(reinterpret_cast<void*>(GetProcAddress(m, "pedBoneRotationSet"))); }
    return fn;
}
void boneClear(Ped p) {
    static BoneClearFn fn = nullptr; static bool tried = false;
    if (!tried) { tried = true;
        if (HMODULE m = GetModuleHandleW(L"ViceHook.dll"))
            fn = reinterpret_cast<BoneClearFn>(reinterpret_cast<void*>(GetProcAddress(m, "pedBoneRotationClear"))); }
    if (fn) for (int b : {kBoneSpine, kBoneRUpperArm, kBoneRForearm, kBoneRHand, kBoneLUpperArm,
                          kBoneLForearm, kBoneLHand, kBoneRClavicle, kBoneLClavicle}) fn(p, b);
}
// Two-arm grip poses (spine, upper-arm, forearm, hand-curl pitch in degrees, eased).
// Large: both arms raised overhead, palms under the object's bottom. Small: both hands at chest
// gripping the sides/bottom like holding a ball/bottle. Hand curl sells the grip.
struct Pose { float spine, ru, rf, rh, lu, lf, lh, spread; };
void poseArms(Ped me, const Pose& in) {
    // Clamp every joint to a human range: the old -158/-172 deg overhead angles plus
    // clavicle twist visibly deformed the shoulder in game. Bone tags verified against
    // the SDK ElfHash formula (R/L upperarm 0xB3F1/0x93F1, forearm 0xD3AB/0xD1AB,
    // hand 0x590E/0x872E); clavicles are left to the animation entirely now.
    Pose p = in;
    p.spine = std::clamp(p.spine, -18.f, 24.f);
    p.ru = std::clamp(p.ru, -118.f, 45.f);  p.lu = std::clamp(p.lu, -118.f, 45.f);
    p.rf = std::clamp(p.rf, -105.f, 30.f);  p.lf = std::clamp(p.lf, -105.f, 30.f);
    p.rh = std::clamp(p.rh, -55.f, 30.f);   p.lh = std::clamp(p.lh, -55.f, 30.f);
    p.spread = std::clamp(p.spread, 0.f, 6.f);
    static bool logged = false;
    if (auto fn = boneRot()) {
        const BOOL ok = fn(me, kBoneSpine, p.spine, 0.f, 0.f);
        if (!logged) { logged = true; util::log("ryulab grab: pose tulang aktif=%d", ok ? 1 : 0); }
        fn(me, kBoneRUpperArm, p.ru, 0.f, -p.spread);
        fn(me, kBoneLUpperArm, p.lu, 0.f, p.spread);
        fn(me, kBoneRForearm, p.rf, 0.f, 0.f);
        fn(me, kBoneLForearm, p.lf, 0.f, 0.f);
        fn(me, kBoneRHand, p.rh, 0.f, 0.f);
        fn(me, kBoneLHand, p.lh, 0.f, 0.f);
    }
}
Pose blendPose(const Pose& a, const Pose& b, float t) {
    auto m = [t](float x, float y) { return x + (y - x) * t; };
    return {m(a.spine, b.spine), m(a.ru, b.ru), m(a.rf, b.rf), m(a.rh, b.rh),
            m(a.lu, b.lu), m(a.lf, b.lf), m(a.lh, b.lh), m(a.spread, b.spread)};
}
// Grip pose while carrying, per object type.
Pose carryPose() {
    if (g_heldKind == kBottle)  // right hand grips it by the shoulder, left arm relaxed
        return {2.f, -72.f, -100.f, -50.f, 8.f, -14.f, -10.f, 6.f};
    if (g_heldLarge)            // both palms under the bottom, overhead
        return {-4.f, -112.f, -30.f, -40.f, -112.f, -30.f, -40.f, 6.f};  // arms up-forward, palms under
    if (g_heldKind == kHuman)   // fireman: right arm up over the body holding it on the shoulder,
        return {6.f, -92.f, -68.f, -42.f, -28.f, -52.f, -30.f, 6.f};  // left hand steadies at chest
    if (g_heldKind == kAnimal)  // both hands under the belly at chest height, elbows tucked
        return {5.f, -42.f, -78.f, -38.f, -42.f, -78.f, -38.f, 8.f};
    return {6.f, -62.f, -88.f, -50.f, -62.f, -88.f, -50.f, 10.f};  // basketball grip: both hands on sides/under
}
Pose windupPose() {
    if (g_heldKind == kBottle)  // cocked back like a baseball throw, spine twisted
        return {-12.f, -112.f, -100.f, -35.f, -34.f, -28.f, -10.f, 6.f};
    if (g_heldKind == kHuman)   // crouch-load: body pulled back on the shoulder before the heave
        return {-10.f, -104.f, -62.f, -40.f, -96.f, -58.f, -38.f, 6.f};
    if (g_heldLarge)            // heaved back overhead
        return {-12.f, -116.f, -52.f, -40.f, -116.f, -52.f, -40.f, 6.f};
    return {-10.f, -108.f, -56.f, -42.f, -108.f, -56.f, -42.f, 6.f};  // ball/animal raised back
}
Pose releasePose() {
    if (g_heldKind == kBottle)  // arm snaps forward, wrist flicks, spine unwinds
        return {14.f, -116.f, -18.f, 24.f, 18.f, -16.f, 0.f, 6.f};
    if (g_heldKind == kHuman)   // both arms drive forward, body heaved off the shoulder
        return {20.f, -58.f, -26.f, 8.f, -58.f, -26.f, 8.f, 6.f};
    if (g_heldLarge)            // both arms drive forward/down, whole body into the heave
        return {22.f, -62.f, -24.f, 10.f, -62.f, -24.f, 10.f, 14.f};
    return {14.f, -96.f, -28.f, 18.f, -96.f, -28.f, 18.f, 14.f};  // two-hand chest/overhead toss
}
float ease(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }
void tickGrabAnim(Ped me) {
    if (g_throwAnimT >= 0) {
        // Windup (0-0.22 s, entity still gripped and pulled back/up) -> release at swing peak ->
        // follow-through (arms sweep forward/down, spine twists into it) -> recover. ~0.75 s.
        const float el = float(g_grabNow - g_throwAnimT);
        const float rel = kindReleaseDelay(g_heldKind);  // entity leaves the hand at the swing peak
        if (el >= rel + 0.45f) { g_throwAnimT = -1; g_carryBack = g_carryUp = 0; boneClear(me); return; }
        const float wind = ease(el / rel);
        const float swing = el < rel ? 0.f : ease((el - rel) / 0.16f);
        const float recover = el < rel + 0.16f ? 0.f : ease((el - rel - 0.16f) / 0.29f);
        g_carryBack = (g_heldKind == kBottle ? 0.22f : 0.35f) * wind * (1.f - swing);
        g_carryUp = 0.25f * wind * (1.f - swing);
        Pose pose = blendPose(carryPose(), windupPose(), wind);
        pose = blendPose(pose, releasePose(), swing);
        pose = blendPose(pose, Pose{}, recover);
        poseArms(me, pose);
        return;
    }
    if (!g_held.valid()) return;
    if (g_grabAnimT >= 0) {  // bend down, both hands reach, lift to carry pose over ~0.8 s
        const float t = float(g_grabNow - g_grabAnimT) / 0.8f;
        if (t < 1.f) {
            const float bend = t < 0.45f ? ease(t / 0.45f) : 1.f - ease((t - 0.45f) / 0.55f);
            const float lift = ease(std::clamp((t - 0.3f) / 0.7f, 0.f, 1.f));
            const Pose reach{38.f, 45.f, 25.f, -10.f, 45.f, 25.f, -10.f, 10.f};  // bend, both hands reach down
            Pose pose = blendPose(Pose{}, reach, bend);
            pose = blendPose(pose, carryPose(), lift);
            poseArms(me, pose);
            return;
        }
        g_grabAnimT = -1;
    }
    // Carry grip held while walking/running, slight bob from speed.
    const float speed = std::abs(ENTITY::GET_ENTITY_SPEED(me));
    const float bob = std::sin(float(g_grabNow) * (4.f + speed)) * std::min(speed, 6.f) * 1.2f;
    Pose pose = carryPose(); pose.ru += bob; pose.lu += bob; pose.rf -= bob * 0.6f; pose.lf -= bob * 0.6f;
    poseArms(me, pose);
}
double g_lastAimNotify = -10;  // target-lock notification throttle (was spamming x31)
Entity g_lastAimNotified;
Entity findAimTarget(Ped me) {  // nearest NPC close to camera crosshair ray, up to 60 m
    const Vector3 cam = CAM::GET_GAMEPLAY_CAM_COORD();
    const Vector3 dir = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    // Hysteresis: keep the current lock while it stays roughly in view, instead of
    // flickering between NPCs (each flicker used to fire another notification).
    if (g_aimTarget.valid() && g_aimTarget != me && g_aimTarget != g_held && game::exists(g_aimTarget) &&
        !PED::IS_PED_A_PLAYER(g_aimTarget) && !PED::IS_PED_IN_ANY_VEHICLE(g_aimTarget, FALSE, FALSE, FALSE)) {
        const Vector3 p = game::coords(g_aimTarget);
        const float dx = p.x - cam.x, dy = p.y - cam.y, dz = (p.z + 0.9f) - cam.z;
        const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist >= 2.f && dist <= 65.f && (dx * dir.x + dy * dir.y + dz * dir.z) / dist > 0.94f)
            return g_aimTarget;
    }
    Entity best; float bestScore = 1e9f;
    static Entity pool[2048];
    const int n = worldGetAll(VH_WORLD_PEDS, pool, 2048);
    for (int i = 0; i < n && i < 2048; ++i) {
        const Entity e = pool[i];
        if (!e.valid() || e == me || e == g_held || !game::exists(e)) continue;
        if (PED::IS_PED_A_PLAYER(e) || PED::IS_PED_IN_ANY_VEHICLE(e, FALSE, FALSE, FALSE)) continue;
        const Vector3 p = game::coords(e);
        const float dx = p.x - cam.x, dy = p.y - cam.y, dz = (p.z + 0.9f) - cam.z;
        const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist > 60.f || dist < 2.f) continue;
        const float dot = (dx * dir.x + dy * dir.y + dz * dir.z) / dist;
        if (dot < 0.965f) continue;  // within ~15 degrees of crosshair
        const float score = dist * (1.02f - dot);
        if (score < bestScore) { bestScore = score; best = e; }
    }
    return best;
}
// In-flight impact tracking: a thrown object that reaches an NPC must actually hit them —
// ragdoll/knockback, damage and a flee/cower reaction, scaled by the object's mass and speed,
// not just pass through or bounce off silently.
struct Flight { Entity ent, target; Vector3 prev; double until = 0; float vol = 0, speed = 0; int kind = kBall; bool aimHead = false; };
Flight g_flight;
float segPointDist(const Vector3& a, const Vector3& b, const Vector3& pt) {
    const float abx = b.x - a.x, aby = b.y - a.y, abz = b.z - a.z;
    const float len2 = abx * abx + aby * aby + abz * abz;
    float t = len2 > 0.0001f ? ((pt.x - a.x) * abx + (pt.y - a.y) * aby + (pt.z - a.z) * abz) / len2 : 0.f;
    t = std::clamp(t, 0.f, 1.f);
    const float dx = a.x + abx * t - pt.x, dy = a.y + aby * t - pt.y, dz = a.z + abz * t - pt.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
void applyImpact(Ped me, Entity npc, const Vector3& vel, float speed) {
    const float mass = g_flight.kind == kHuman ? 70.f : g_flight.kind == kAnimal ? 25.f : std::clamp(g_flight.vol * 120.f, 1.f, 180.f);
    const float momentum = mass * speed;
    const Vector3 np = game::coords(npc);
    const bool headHit = g_flight.aimHead || (g_flight.prev.z - np.z) > 1.45f;
    int damage = int(std::clamp(5.f + momentum / 12.f, 5.f, 120.f) * (headHit ? 1.6f : 1.f));
    PED::APPLY_DAMAGE_TO_PED(npc, damage, 0, me, FALSE, util::joaat("weapon_unarmed"));
    AUDIO::PLAY_PAIN(npc, 1, 0.f, FALSE, FALSE);
    const float hl = std::max(0.1f, std::sqrt(vel.x * vel.x + vel.y * vel.y));
    const float force = std::clamp(momentum / 8.f, 4.f, 90.f);
    PED::SET_PED_CAN_RAGDOLL(npc, TRUE);
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(npc, TRUE);
    ENTITY::APPLY_FORCE_TO_ENTITY(npc, 1,
        game::vec(vel.x / hl * force, vel.y / hl * force, force * (headHit ? 0.15f : 0.35f)),
        game::vec(0, 0, 0), 0, FALSE, TRUE, TRUE, FALSE, TRUE);
    const bool dead = PED::IS_PED_DEAD_OR_DYING(npc, TRUE) != FALSE;
    if (!dead && force >= 18.f) TASK::TASK_KNOCKED_OUT(npc, 0, FALSE);       // heavy hit: knocked flat
    else if (!dead && force >= 8.f) TASK::TASK_COWER(npc, 4000, me, 0);     // staggered, cowers
    else if (!dead) TASK::TASK_FLEE_PED(npc, me, 0, 0);                      // light hit: runs away
    util::notify("RYULAB: kena NPC! impact %s, damage %d%s", kindName(g_flight.kind), damage,
                 headHit ? " (kepala)" : "");
    util::log("ryulab grab: impact NPC jenis %s volume %.3f m3 kecepatan %.0f m/s massa~%.0f kg damage %d knockback %.0f%s%s",
              kindName(g_flight.kind), double(g_flight.vol), double(speed), double(mass), damage,
              double(force), headHit ? " kepala" : "", dead ? " NPC tumbang" : "");
    // The object loses most of its energy in the hit and drops/bounces off.
    if (game::exists(g_flight.ent))
        ENTITY::SET_ENTITY_VELOCITY(g_flight.ent, game::vec(vel.x * 0.3f, vel.y * 0.3f, std::abs(vel.z) * 0.25f));
    g_flight = Flight{};
}
double g_nextFlightScan = 0;  // throttle: full ped-pool scan at 10 Hz, not every frame (lag)
void tickFlight(Ped me, double now) {
    if (!g_flight.ent.valid()) return;
    if (now > g_flight.until || !game::exists(g_flight.ent)) { g_flight = Flight{}; return; }
    const Vector3 cur = game::coords(g_flight.ent);
    const Vector3 vel = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, g_flight.ent, FALSE);  // GET_ENTITY_VELOCITY
    const float speed = std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z);
    if (speed > 3.f) {
        const float radius = 0.55f + std::cbrt(g_flight.vol) * 0.5f;
        auto check = [&](Entity npc) -> bool {
            if (!npc.valid() || npc == me || npc == g_flight.ent || !game::exists(npc)) return false;
            if (PED::IS_PED_A_PLAYER(npc) || PED::IS_PED_DEAD_OR_DYING(npc, TRUE)) return false;
            const Vector3 np = game::coords(npc);
            const float aimZ = g_flight.aimHead ? 1.62f : 1.05f;
            if (segPointDist(g_flight.prev, cur, game::vec(np.x, np.y, np.z + aimZ)) <= radius ||
                segPointDist(g_flight.prev, cur, game::vec(np.x, np.y, np.z + 0.55f)) <= radius) {
                applyImpact(me, npc, vel, speed);
                return true;
            }
            return false;
        };
        if (!check(g_flight.target) && now >= g_nextFlightScan) {  // anyone else in flight path, 10 Hz
            g_nextFlightScan = now + 0.1;
            static Entity pool[2048];
            const int n = worldGetAll(VH_WORLD_PEDS, pool, 2048);
            for (int i = 0; i < n && i < 2048; ++i) if (check(pool[i])) break;
        }
    }
    if (g_flight.ent.valid()) g_flight.prev = cur;
}
void dropHeld(bool thrown) {
    if (!g_held.valid()) return;
    const Ped me = game::me();
    const Entity held = g_held;  // capture, then clear state first so nothing re-attaches it
    const bool heldPed = g_heldIsPed;
    g_held = Entity{}; g_heldIsPed = false; g_grabAnimT = -1;
    if (game::exists(held) && held != me) {
        ENTITY::DETACH_ENTITY(held, TRUE, TRUE);
        ENTITY::FREEZE_ENTITY_POSITION(held, FALSE);
        ENTITY::SET_ENTITY_DYNAMIC(held, TRUE);
        ENTITY::SET_ENTITY_HAS_GRAVITY(held, TRUE);
        if (thrown) {
            if (g_throwAnimT < 0) g_throwAnimT = g_grabNow; g_throwPending = false; g_carryBack = g_carryUp = 0;
            // Launch from in front of the head, clear of the player's body, and keep player<->entity
            // collision off briefly: re-enabling collision while overlapping was launching the player.
            const Vector3 pc = game::coords(me);
            const float h = game::heading(me);
            const float cz = (g_heldMin.z + g_heldMax.z) * 0.5f;
            // Release from the hand position for this throw type, clear of the player's body:
            // bottle from the right shoulder, ball/animal from both hands, furniture overhead.
            const float relFwd = g_heldKind == kBottle ? 1.0f : g_heldLarge ? 1.3f : 1.1f;
            const float relSide = g_heldKind == kBottle ? 0.38f : 0.f;
            const float relZ = (g_heldKind == kBottle ? 0.05f : g_heldLarge ? 0.45f : -0.05f)
                               + (headZ(me, pc) - pc.z);
            Vector3 from = game::vec(pc.x - std::sin(h) * relFwd + std::cos(h) * relSide,
                                     pc.y + std::cos(h) * relFwd + std::sin(h) * relSide,
                                     pc.z + relZ - cz);
            if (g_heldKind == kHuman) {
                // Centre-compensated like the carry (local X->F, Y->U, Z->R): the body's
                // centre leaves from in front of the chest, so it does not start metres
                // above/ahead and hang horizontal. cz is ~half height (origin at feet).
                const float cx = (g_heldMin.x + g_heldMax.x) * 0.5f;
                const float cy = (g_heldMin.y + g_heldMax.y) * 0.5f;
                const float fx = -std::sin(h), fy = std::cos(h);
                const float rx = std::cos(h), ry = std::sin(h);
                from = game::vec(pc.x + fx * (1.15f - cx) - rx * cz,
                                 pc.y + fy * (1.15f - cx) - ry * cz, headZ(me, pc) - 0.15f - cy);
            }
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(held, from, TRUE, TRUE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(held, me, TRUE);
            ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(me, held, TRUE);
            g_thrownEnt = held; g_noCollideUntil = g_grabNow + 0.9;
            ENTITY::SET_ENTITY_COLLISION(held, TRUE, TRUE, TRUE);
            PHYSICS::ACTIVATE_PHYSICS(held);
            // Throw speed by volume, like a ball/bottle: small things fly fast and flat,
            // big furniture slower with a higher arc.
            const float vol = g_heldVol;
            const float throwSpeed = kindSpeed(g_heldKind, vol);
            Vector3 vel;
            if (g_aimTarget.valid() && g_aimTarget != me && g_aimTarget != held && game::exists(g_aimTarget)) {
                // Ballistic arc to the aimed NPC's chest, leading its movement.
                const Vector3 tp = game::coords(g_aimTarget);
                const float dist0 = std::sqrt((tp.x - from.x) * (tp.x - from.x) +
                                              (tp.y - from.y) * (tp.y - from.y));
                const float t = std::clamp(dist0 / throwSpeed, 0.3f, 2.5f);
                const Vector3 tv = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, g_aimTarget, FALSE);
                const float dx = tp.x + tv.x * t - from.x, dy = tp.y + tv.y * t - from.y;
                const float dz = (tp.z + (g_aimHead ? 1.62f : 1.15f)) - from.z;  // aim point: kepala/dada
                vel = game::vec(dx / t, dy / t, dz / t + 4.9f * t);
                util::log("ryulab grab: dilempar ke NPC (%s) jarak %.0f m, jenis %s, volume %.3f m3, kecepatan %.0f m/s",
                          g_aimHead ? "bidik kepala" : "bidik dada", double(dist0), kindName(g_heldKind),
                          double(vol), double(throwSpeed));
            } else {
                const Vector3 d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
                vel = game::vec(d.x * throwSpeed, d.y * throwSpeed,
                                d.z * throwSpeed + throwSpeed * 0.30f);
                util::log("ryulab grab: dilempar arah kamera, jenis %s, volume %.3f m3, kecepatan %.0f m/s",
                          kindName(g_heldKind), double(vol), double(throwSpeed));
            }
            if (heldPed) {  // ragdoll only the thrown ped/animal, never the player.
                // Unfreeze + gravity + collision BEFORE ragdoll/velocity, or the ped
                // hangs horizontal mid-air exactly as carried.
                ENTITY::FREEZE_ENTITY_POSITION(held, FALSE);
                ENTITY::SET_ENTITY_DYNAMIC(held, TRUE);
                ENTITY::SET_ENTITY_HAS_GRAVITY(held, TRUE);
                ENTITY::SET_ENTITY_COLLISION(held, TRUE, TRUE, TRUE);
                PED::SET_PED_CAN_RAGDOLL(held, TRUE);
                PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(held, TRUE);
                TASK::CLEAR_PED_TASKS(held, FALSE, FALSE);
                TASK::TASK_KNOCKED_OUT(held, 0, FALSE);
                PHYSICS::ACTIVATE_PHYSICS(held);
            }
            ENTITY::SET_ENTITY_VELOCITY(held, vel);  // velocity only on the thrown entity
            // Tumble spin around the horizontal axis across the throw direction.
            const float hl = std::sqrt(vel.x * vel.x + vel.y * vel.y) + 0.001f;
            const float spin = g_heldKind == kBottle ? 11.f : g_heldKind == kBall ? 7.f
                               : g_heldKind == kFurniture ? 2.5f : g_heldKind == kHuman ? 3.5f : 5.f;
            ENTITY::SET_ENTITY_ANGULAR_VELOCITY(
                held, game::vec(-vel.y / hl * spin, vel.x / hl * spin, spin * 0.25f));
            if (heldPed)  // velocity alone is often ignored by a fresh ragdoll: push the centre of mass too
                ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(held, 1, vel, FALSE, TRUE, TRUE, FALSE);
            g_throwVel = vel; g_throwBoostStart = g_grabNow;
            // Peds: sustain unfreeze/ragdoll/gravity/velocity+force until landing (max 4 s),
            // not just 0.35 s — a thrown NPC used to hang/stick mid-air once the boost ended.
            g_throwBoostUntil = g_grabNow + (heldPed ? 4.0 : 0.35);
            g_flight = Flight{held, g_aimTarget, from, g_grabNow + 4.0, vol, throwSpeed, g_heldKind, g_aimHead};
        } else {
            ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(held, me, TRUE);
            ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(me, held, TRUE);
            g_thrownEnt = held; g_noCollideUntil = g_grabNow + 0.9;
            ENTITY::SET_ENTITY_COLLISION(held, TRUE, TRUE, TRUE);
            PHYSICS::ACTIVATE_PHYSICS(held);
        }
    }
    if (!thrown) { boneClear(me); util::log("ryulab grab: dilepas"); }
    g_aimTarget = Entity{}; g_lastAimNotified = Entity{};
}
// Nearest grabbable entity: NO minimum distance (a bottle at your feet counts), radius 5 m in
// every direction; camera direction only prioritises, small props get a bonus so a bottle on a
// towel wins over the bench behind it. Shared by the AMBIL marker and the T key, so what is
// marked is exactly what E grabs.
Entity g_marked; bool g_markedPed = false;
uint32_t g_ambilHandle = 0; double g_ambilNext = 0; Entity g_ambilShown;
Entity findGrabbable(Ped me, bool& isPedOut) {
    const Vector3 c = game::coords(me);
    const Vector3 dir = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    Entity best; float bestScore = 1e9f; bool bestPed = false;
    static Entity pool[2048];
    for (int kind : {VH_WORLD_OBJECTS, VH_WORLD_PICKUPS, VH_WORLD_PEDS}) {
        const int n = worldGetAll(kind, pool, 2048);
        for (int i = 0; i < n && i < 2048; ++i) {
            const Entity e = pool[i];
            if (!e.valid() || e == me || !game::exists(e)) continue;
            const bool isPed = ENTITY::IS_ENTITY_A_PED(e) != FALSE;
            if (isPed && (PED::IS_PED_A_PLAYER(e) || PED::IS_PED_IN_ANY_VEHICLE(e, FALSE, FALSE, FALSE))) continue;
            if (!isPed && !ENTITY::IS_ENTITY_AN_OBJECT(e) && kind != VH_WORLD_PICKUPS) continue;
            if (ENTITY::IS_ENTITY_ATTACHED(e)) continue;
            const Vector3 p = game::coords(e);
            const float dx = p.x - c.x, dy = p.y - c.y, dz = p.z - c.z;
            const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (dist > 5.f) continue;  // no minimum: very close still grabbable
            const float dot = dist > 0.001f ? (dx * dir.x + dy * dir.y + dz * dir.z) / dist : 1.f;
            const float score = dist - dot * 0.9f - (isPed ? 0.f : 0.35f);
            if (score < bestScore) { bestScore = score; best = e; bestPed = isPed; }
        }
    }
    isPedOut = bestPed;
    return best;
}
// "AMBIL" marker: pulsing green light above the marked entity + [T] AMBIL prompt through the
// game's subtitle renderer (hudSubtitle), refreshed throttled, cleared when nothing is marked.
void tickAmbilMarker(Ped me, double now) {
    using FnSubtitle = uint32_t (*)(const char*, int);
    using FnSubtitleClear = BOOL (*)(uint32_t);
    static FnSubtitle sub = nullptr; static FnSubtitleClear subClear = nullptr; static bool tried = false;
    if (!tried) { tried = true;
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
            sub = reinterpret_cast<FnSubtitle>(reinterpret_cast<void*>(GetProcAddress(vh, "hudSubtitle")));
            subClear = reinterpret_cast<FnSubtitleClear>(reinterpret_cast<void*>(GetProcAddress(vh, "hudSubtitleClear")));
        } }
    if (!g_marked.valid() || !game::exists(g_marked)) {
        if (g_ambilHandle && subClear) subClear(g_ambilHandle);
        g_ambilHandle = 0; g_ambilShown = Entity{}; return;
    }
    const Vector3 p = game::coords(g_marked);
    const float pulse = 0.65f + 0.35f * std::sin(float(now) * 9.f);
    GRAPHICS::DRAW_LIGHT_WITH_RANGE({p.x, p.y, p.z + 0.9f}, 40, 255, 90, 1.6f, 260.f * pulse);
    if (sub && (g_marked != g_ambilShown || now >= g_ambilNext)) {
        if (g_ambilHandle && subClear) subClear(g_ambilHandle);
        g_ambilHandle = sub("[T] AMBIL", 1400);
        g_ambilShown = g_marked; g_ambilNext = now + 1.2;
    }
}
void tickGrab(double now) {
    g_grabNow = now;
    const Ped me = game::me();
    if (g_thrownEnt.valid() && now < g_throwBoostUntil && game::exists(g_thrownEnt)) {
        // Keep it dynamic with gravity and re-apply launch velocity until physics owns it
        // (objects) / until landing (peds), so it can never hang stuck mid-air. vz decays
        // with gravity for a natural arc. The carry loop cannot re-freeze it: dropHeld
        // cleared g_held before release, and placeHeld only runs while g_held is valid.
        const bool thrownPed = ENTITY::IS_ENTITY_A_PED(g_thrownEnt) != FALSE;
        const float el = float(now - g_throwBoostStart);
        if (thrownPed && el > 0.6f && !ENTITY::IS_ENTITY_IN_AIR(g_thrownEnt) &&
            ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(g_thrownEnt, TRUE) < 1.2f) {
            g_throwBoostUntil = now;  // landed: stop sustaining, let ragdoll settle naturally
            util::log("ryulab grab: NPC/hewan dilempar mendarat setelah %.1f dtk", double(el));
        } else {
            ENTITY::FREEZE_ENTITY_POSITION(g_thrownEnt, FALSE);
            ENTITY::SET_ENTITY_DYNAMIC(g_thrownEnt, TRUE);
            ENTITY::SET_ENTITY_HAS_GRAVITY(g_thrownEnt, TRUE);
            ENTITY::SET_ENTITY_COLLISION(g_thrownEnt, TRUE, TRUE, TRUE);
            PHYSICS::ACTIVATE_PHYSICS(g_thrownEnt);
            const Vector3 bv = game::vec(g_throwVel.x, g_throwVel.y, g_throwVel.z - 9.8f * el);
            ENTITY::SET_ENTITY_VELOCITY(g_thrownEnt, bv);
            if (thrownPed) {  // ragdoll peds ignore plain velocity: keep pushing + ragdoll on
                PED::SET_PED_CAN_RAGDOLL(g_thrownEnt, TRUE);
                PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(g_thrownEnt, TRUE);
                ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(g_thrownEnt, 1, bv, FALSE, TRUE, TRUE, FALSE);
            }
        }
    }
    if (g_thrownEnt.valid() && now >= g_noCollideUntil && now >= g_throwBoostUntil) {
        // Restore player collision only once the sustained throw is over; clearing
        // g_thrownEnt at 0.9 s used to cut the ped boost short and leave it stuck.
        if (game::exists(g_thrownEnt)) {
            ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(g_thrownEnt, me, FALSE);
            ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(me, g_thrownEnt, FALSE);
            ENTITY::FREEZE_ENTITY_POSITION(g_thrownEnt, FALSE);
        }
        g_thrownEnt = Entity{};
    }
    tickFlight(me, now);  // impact on NPC, even if the toggle was switched off mid-flight
    if (!g_grabEnabled) { g_marked = Entity{}; tickAmbilMarker(me, now); if (g_held.valid()) dropHeld(false); return; }
    if (ui::isOpen()) return;
    const bool tPressed = ui::keyPressed('T');
    const bool click = ui::keyPressed(0x01);  // VK_LBUTTON
    if (g_held.valid()) {
        if (!game::exists(g_held)) { g_held = Entity{}; boneClear(me); return; }
        placeHeld(me);  // centred carry, follows heading while walking/running
        tickGrabAnim(me);  // re-assert grip pose after placement, every frame
        if (ui::keyPressed('R')) {  // switch aim point dada <-> kepala
            g_aimHead = !g_aimHead;
            util::notify("RYULAB: bidik %s NPC (R untuk ganti)", g_aimHead ? "KEPALA" : "DADA");
        }
        // Aim scan walks the whole ped pool: 8 Hz is plenty for a lock, every frame was lag.
        static double nextAimScan = 0;
        Entity aim = g_aimTarget;
        if (now >= nextAimScan) { nextAimScan = now + 0.12; aim = findAimTarget(me); }
        if (aim != g_aimTarget) {
            g_aimTarget = aim;
            // Notify once per genuinely new target, at most every 4 s: no more x31 spam.
            if (aim.valid() && aim != g_lastAimNotified && now - g_lastAimNotify >= 4.0) {
                g_lastAimNotified = aim; g_lastAimNotify = now;
                const float d = game::dist(game::coords(me), game::coords(aim));
                util::notify("RYULAB: target NPC terkunci %.0f m, bidik %s — T/klik lempar %s ke dia (R ganti titik bidik)",
                             double(d), g_aimHead ? "kepala" : "dada", kindName(g_heldKind));
            }
        }
        if (g_aimTarget.valid() && game::exists(g_aimTarget)) {
            // Pulsing red marker light on the exact aim point (no DRAW_MARKER in this build).
            const Vector3 tp = game::coords(g_aimTarget);
            const float pulse = 0.65f + 0.35f * std::sin(float(now) * 9.f);
            GRAPHICS::DRAW_LIGHT_WITH_RANGE(
                {tp.x, tp.y, tp.z + (g_aimHead ? 1.62f : 1.15f)}, 255, 30, 30, 2.2f, 320.f * pulse);
        }
        if (g_throwPending) {  // release exactly at the swing peak, synced with the animation
            if (now - g_throwAnimT >= kindReleaseDelay(g_heldKind)) dropHeld(true);
            return;
        }
        if (tPressed || click) { g_throwPending = true; g_throwAnimT = now; }
        return;
    }
    if (g_throwAnimT >= 0) tickGrabAnim(me);  // throw follow-through after release
    if (!game::exists(me) || PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) {
        g_marked = Entity{}; tickAmbilMarker(me, now); return;
    }
    // Mark nearest grabbable: pool scan (objects+pickups+peds) throttled to 8 Hz and cached;
    // marker light/prompt still draw every frame from the cache. T grabs exactly the marked one.
    static double nextGrabScan = 0;
    if (now >= nextGrabScan || (tPressed && !g_marked.valid())) {
        nextGrabScan = now + 0.12;
        g_marked = findGrabbable(me, g_markedPed);
    } else if (g_marked.valid() && !game::exists(g_marked)) {
        g_marked = Entity{};
    }
    tickAmbilMarker(me, now);
    if (!tPressed) return;
    Entity best = g_marked; const bool bestPed = g_markedPed;
    if (!best.valid()) { util::notify("RYULAB Ambil & Lempar: tidak ada benda/hewan di sekitar (maks 5 m)"); return; }
    g_marked = Entity{}; tickAmbilMarker(me, now);
    g_held = best; g_heldIsPed = bestPed; g_grabAnimT = now;
    measureHeld(best);
    if (bestPed) { TASK::CLEAR_PED_TASKS(best, FALSE, FALSE); PED::SET_PED_CAN_RAGDOLL(best, FALSE); }
    ENTITY::DETACH_ENTITY(best, TRUE, TRUE);
    ENTITY::SET_ENTITY_COLLISION(best, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(best, me, TRUE);
    ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(me, best, TRUE);
    ENTITY::FREEZE_ENTITY_POSITION(best, TRUE);  // manual placement; physics cannot push the player
    placeHeld(me);
    util::notify("RYULAB: diambil (%s) — arahkan ke NPC, R bidik dada/kepala, T/klik kiri untuk melempar",
                 kindName(g_heldKind));
    util::log("ryulab grab: ambil %s jenis %s (animasi angkat + carry sesuai jenis)",
              bestPed ? "ped/hewan" : "objek", kindName(g_heldKind));
}

// CLEAR_AREA takes (position, radius, flags) as in RDR2, whose known flag names include PROJECTILES 0x1,
// BROADCAST 0x80000 and AMBIENT_POPULATION 0x100000. Up to 0.9.0 Kerosene passed 0, and Clear Area did nothing
// visible in game. 0x0B5C0583 is the value gta6master (MIT) passes, taken from a reference trainer; it carries
// the ambient population and projectile bits. Not yet confirmed in game here: the sweep below does the work
// either way, with the deletion Kerosene's spawner already uses (tested).
constexpr int kClearAreaFlags = 0x0B5C0583;
std::vector<Entity> g_frozen;
std::vector<Ped> g_rioters;
double g_nextFreeze = 0, g_nextRiot = 0, g_nextKeepClear = 0;

// Traffic Density None and after (#52; 0.14.1, Daniel210191's pull request #321). None keeps the game's random trains
// and boats off and the ambient vehicle range at 0 every frame. Despite its name, the game's per-frame reset doesn't put
// that range back on 1.0.2.1, and traffic comes from the smaller of the density and the range: leaving None left the
// roads empty at any density until the game restarted. Leaving None (or Turn Everything Off, Reset or Unload Kerosene)
// now sets the range back to 1 once, with the trains and boats. A hot reload (Insert) forgets that None was on while the
// game still holds the 0, so state.ini keeps the game session None was set in (traffic_none_session), cleared again
// when None ends: a marker from an earlier run of the game is ignored.
// Insert can unload the trainer while None is active. Only reclaim a restriction
// set by Kerosene in this same game process, even with Remember Options disabled.
bool trafficSuppressedBeforeReload() {
    const auto& session = util::gameSessionId();
    util::Ini ini;
    return !session.empty() && ini.load(util::dataDir() + L"state.ini") &&
           ini.get("traffic_none_session") == session;
}

void saveTrafficSuppression(bool off) {
    const auto& session = util::gameSessionId();
    if (session.empty()) return;
    const auto path = util::dataDir() + L"state.ini";
    util::Ini ini;
    ini.load(path);
    ini.set("traffic_none_session", off ? session : "");
    ini.save(path, "# Kerosene runtime state (used to recover after a hot reload)\n");
}

void suppressTraffic(bool off) {
    static bool suppressed = trafficSuppressedBeforeReload();
    // On 1.0.2.1 the per-frame density reset skips the ambient vehicle cap.
    // Leaving it at zero can prevent new traffic even at a positive density.
    if (off || suppressed)
        VEHICLE::SET_AMBIENT_VEHICLE_RANGE_MULTIPLIER_THIS_FRAME(off ? 0.f : 1.f);
    if (off == suppressed) return;
    VEHICLE::SET_RANDOM_TRAINS(off ? FALSE : TRUE);
    VEHICLE::SET_RANDOM_BOATS(off ? FALSE : TRUE);
    suppressed = off;
    saveTrafficSuppression(off);
}

// ---- what is around you ----
// GTA VI's nearby lists are short (yours holds about 16 entries), so a wide area is found the way Visuals finds it:
// your list, then the lists of up to `hops` peds found, then the people in the vehicles found. Every entry is
// checked to exist and to be within r of you.
struct Area {
    std::vector<Ped> peds;
    std::vector<Vehicle> vehs;
};

template <typename T>
void addOnce(std::vector<T>& v, const T& e, size_t cap) {
    if (!e.valid() || v.size() >= cap) return;
    for (const T& o : v)
        if (o == e) return;
    v.push_back(e);
}

int hopsFor(float r) { return r <= 30.f ? 4 : r <= 60.f ? 10 : r <= 120.f ? 20 : 40; }

Area gather(float r, size_t cap, int hops) {
    Area a;
    const Ped me = game::me();
    if (!game::exists(me)) return a;
    const Vector3 c = game::coords(me);
    const Vehicle mine = game::vehicle();
    auto within = [&](const Entity& e) { return game::exists(e) && game::dist(game::coords(e), c) <= r; };
    auto addPed = [&](const Ped& p) {
        if (p.valid() && p != me && within(p) && !PED::IS_PED_A_PLAYER(p)) addOnce(a.peds, p, cap);
    };
    auto addVeh = [&](const Vehicle& v) {
        if (v.valid() && v != mine && within(v)) addOnce(a.vehs, v, cap);
    };
    for (const Ped& p : game::nearbyPeds(r, int(cap))) addOnce(a.peds, p, cap);
    for (const Vehicle& v : game::nearbyVehicles(r, int(cap))) addOnce(a.vehs, v, cap);
    for (size_t i = 0; i < a.peds.size() && hops > 0 && a.peds.size() < cap; ++i, --hops) {
        const Ped src = a.peds[i];
        if (!game::exists(src)) continue;
        for (const Ped& p : game::pedsNear(src, 64)) addPed(p);
        for (const Vehicle& v : game::vehiclesNear(src, 32)) addVeh(v);
    }
    // Drivers and passengers: the nearby lists don't always carry the people in vehicles (seats -1..2, as Visuals).
    for (const Vehicle& v : a.vehs)
        for (int seat = -1; seat < 3; ++seat) addPed(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat));
    return a;
}

bool inVehicle(const Ped& p, const Vehicle& v) {
    if (!p.valid() || !game::exists(v)) return false;
    for (int seat = -1; seat < 3; ++seat)
        if (Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat)) == p) return true;
    return false;
}

// Left alone by Clear Area, Freeze and Riot: you, your story character while you are another ped (hidden under
// you), your bodyguards and anyone riding with you.
bool yours(const Ped& p, const Vehicle& mine) {
    return p == game::me() || p == game::basePed() || PED::IS_PED_A_PLAYER(p) || bodyguards::isBodyguard(p) ||
           (mine.valid() && inVehicle(p, mine));
}

// A story mission's own character or vehicle. IS_ENTITY_A_MISSION_ENTITY can't tell: in game (2026-12-06) it was
// true for all 18 ordinary peds and vehicles around you, so GTA VI's ambient population is script-owned, and the
// game's CLEAR_AREA spared them all too. The population type tells: GTA V's ePopulationType has 7 = mission and
// 1-5 = the random kinds (permanent, parked, patrol, scenario, ambient). What Kerosene spawned is never one.
constexpr uint32_t kPopMission = 7;
// 0.14.1 (Daniel210191's pull request #292): with Traffic Density None, a car ordered from ScooterBros vanished as you
// walked up to it: it's neither your current nor your last vehicle, so the sweep took it. A delivery reads population
// type 8 on 1.0.2.1 (an Elegy, a Cypher and a Neon, checked in game). The sweep spares a vehicle of that type, and so
// whoever rides in it; Clear Area and Keep Area Clear still take it (you asked for that). Type 8 is a population
// category, not ownership: another vehicle of that type stays too while it has it.
constexpr uint32_t kPopDelivery = 8;
// Left alone by a clear (with yours, above): a story mission's own (Spare Story Missions on), and in the sweep what
// Kerosene spawned and a delivery. Read the population type only when it can matter.
bool keepForClear(const Entity& e, bool sweep, bool vehicle) {
    if (!sweep && !g_spareMission) return false;
    if (game::spawnedByKerosene(e)) return sweep;
    if (!g_spareMission && !vehicle) return false;
    const uint32_t pop = ENTITY::GET_ENTITY_POPULATION_TYPE(e);
    return (g_spareMission && pop == kPopMission) || (sweep && vehicle && pop == kPopDelivery);
}

// For the log: how many of each population type, and how many say "mission entity" (one line per Clear Area).
std::string census(const std::vector<Entity>& all) {
    int types[16] = {}, other = 0, mission = 0, ours = 0;
    for (const Entity& e : all) {
        if (!game::exists(e)) continue;
        const uint32_t t = ENTITY::GET_ENTITY_POPULATION_TYPE(e);
        if (t < 16) ++types[t]; else ++other;
        mission += ENTITY::IS_ENTITY_A_MISSION_ENTITY(e) ? 1 : 0;
        ours += game::spawnedByKerosene(e) ? 1 : 0;
    }
    std::string s = "population types";
    for (int t = 0; t < 16; ++t)
        if (types[t]) s += util::fmt(" %d:%d", t, types[t]);
    if (other) s += util::fmt(" other:%d", other);
    return s + util::fmt(", mission-entity flag %d, Kerosene's %d", mission, ours);
}

// ---- Clear Area ----
// Kept: you and yours (above), your current and last vehicle and, with Spare Story Missions on, a story mission's
// own peds and vehicles (keepForClear). What you spawned with Kerosene goes too. A vehicle carrying a kept ped is
// kept with it.
struct Cleared {
    int peds = 0, vehs = 0, kept = 0;
};

// sweep (Density None, below; 0.11.1, from akarakalp's pull request #111): what Kerosene spawned stays too, so None never
// takes your cars; the game's own CLEAR_AREA isn't used; and when only people are swept, the drivers and passengers of
// traffic stay (a car left without its driver would stand in the road).
Cleared clearArea(float r, int what, int hops, bool log = false, bool sweep = false) {
    Cleared out;
    const Ped me = game::me();
    if (!game::exists(me)) return out;
    const Vector3 c = game::coords(me);
    const Vehicle mine = game::vehicle();
    const Vehicle last = PLAYER::GET_PLAYERS_LAST_VEHICLE();
    const bool peds = what != 2, vehs = what != 1;
    // Found before the game's own clear, so what it removes is counted too.
    Area a = gather(r, 400, hops);
    if (log) {
        std::vector<Entity> all(a.peds.begin(), a.peds.end());
        all.insert(all.end(), a.vehs.begin(), a.vehs.end());
        util::log("world: clear %.0f m found %d peds, %d vehicles; %s", r, int(a.peds.size()), int(a.vehs.size()), census(all).c_str());
    }

    if (what == 0 && ui::settings.experimental && !sweep) {
        MISC::CLEAR_AREA(c, r, kClearAreaFlags);
        FIRE::STOP_FIRE_IN_RANGE(c, r);
        GRAPHICS::REMOVE_DECALS_IN_RANGE(c, r);
    }

    auto keptPed = [&](const Ped& p) { return yours(p, mine) || keepForClear(p, sweep, false); };
    std::vector<Vehicle> keptVehs;
    for (Vehicle v : a.vehs) {
        if (!game::exists(v)) continue;
        bool keep = v == mine || v == last || (sweep && !vehs) || keepForClear(v, sweep, true);
        for (int seat = -1; seat < 3 && !keep; ++seat) {
            const Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
            keep = occ.valid() && game::exists(occ) && keptPed(occ);
        }
        if (keep) keptVehs.push_back(v);
    }
    auto inKeptVehicle = [&](const Ped& p) {
        for (const Vehicle& v : keptVehs)
            if (inVehicle(p, v)) return true;
        return false;
    };

    if (peds)
        for (Ped p : a.peds) {
            if (!game::exists(p)) { ++out.peds; continue; }  // the game's clear took it
            if (keptPed(p) || inKeptVehicle(p)) { ++out.kept; continue; }
            if (game::deleteEntity(p)) ++out.peds;
        }
    if (vehs)
        for (Vehicle v : a.vehs) {
            if (!game::exists(v)) { ++out.vehs; continue; }
            if (std::find(keptVehs.begin(), keptVehs.end(), v) != keptVehs.end()) { ++out.kept; continue; }
            // Its driver and passengers go with it (none of them is kept, or the vehicle would be), so nobody is
            // left standing in the road.
            for (int seat = -1; seat < 3; ++seat) {
                Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
                if (occ.valid() && game::exists(occ) && !PED::IS_PED_A_PLAYER(occ)) game::deleteEntity(occ);
            }
            if (game::deleteEntity(v)) ++out.vehs;
        }
    g_frozen.erase(std::remove_if(g_frozen.begin(), g_frozen.end(), [](const Entity& e) { return !game::exists(e); }), g_frozen.end());
    g_rioters.erase(std::remove_if(g_rioters.begin(), g_rioters.end(), [](const Ped& e) { return !game::exists(e); }), g_rioters.end());
    return out;
}

void clearNow() {
    const Cleared c = clearArea(kClearR[g_clearR], g_clearWhat, hopsFor(kClearR[g_clearR]), true);
    std::string kept = c.kept ? util::fmt(", kept %d (yours or story mission)", c.kept) : std::string();
    if (g_clearWhat == 1) util::notify("Cleared %s: %d peds%s", i18n::tr(kClearNames[g_clearR]).c_str(), c.peds, kept.c_str());
    else if (g_clearWhat == 2) util::notify("Cleared %s: %d vehicles%s", i18n::tr(kClearNames[g_clearR]).c_str(), c.vehs, kept.c_str());
    else util::notify("Cleared %s: %d peds, %d vehicles%s", i18n::tr(kClearNames[g_clearR]).c_str(), c.peds, c.vehs, kept.c_str());
    if (c.peds + c.vehs == 0 && c.kept > 0 && g_spareMission)
        util::notify("Everything here counts as a story mission's: switch off Spare Story Missions to clear it");
    util::log("world: clear %s (%s): %d peds, %d vehicles removed, %d kept, game clear %s", kClearNames[g_clearR],
              kClearWhatNames[g_clearWhat], c.peds, c.vehs, c.kept,
              g_clearWhat == 0 && ui::settings.experimental ? "on" : "off");
}

// ---- reveal map (0.10.1, Kyuhl, pull request #48) ----
// SET_MINIMAP_FOW_REVEAL_COORDINATE(point, map) looks `map` up in the fog manager's table and does nothing for a hash
// that isn't there, which is why every name tried up to 0.10.0 did nothing. Read from the running game (1.0.2.1), the
// table holds a single fog map, 0x36548962 (its name isn't known). Reveals on it clear the pause map's fog (checked in
// game, points 20-25 m apart, then the whole map). The cleared fog is kept in the save; the game's only way back,
// RESET_MINIMAP_FOW, fogs the whole map again, explored parts included: so the row asks for a second press.
// Every kFowStep metres over the map's extent, on the worker fiber, a few milliseconds of calls a frame (about 420,000
// points: a time budget instead of #48's fixed 500 a frame, so it's as quick as the frame rate allows without a stutter).
constexpr uint32_t kFogMap = 0x36548962u;
constexpr float kFowStep = 25.f;
// The map's extent: the 1,414 places in locations.txt span x -9832..3147, y -8000..8929; with a margin.
constexpr float kMapX0 = -10500.f, kMapX1 = 3800.f, kMapY0 = -8700.f, kMapY1 = 9600.f;
constexpr double kFrameBudget = 0.004, kConfirmWithin = 4.0;
bool g_revealing = false;
double g_revealAsked = -100;

void revealMap() {
    if (!game::nativeOk(0xA99134918CCB7BFDull)) return util::notify("Reveal Map: this game build doesn't have the native it needs");
    if (g_revealing) return util::notify("Already revealing the map: give it a few seconds");
    const double t = util::now();
    if (t - g_revealAsked > kConfirmWithin) {
        g_revealAsked = t;
        return util::notify("Press Reveal Map again to clear the fog from the whole map. It can't be undone");
    }
    g_revealAsked = -100;
    g_revealing = true;
    util::notify("Revealing the map...");
    jobs::post("Revealing the map", [] {
        const double started = util::now();
        int sent = 0, frames = 0;
        double sliceEnd = util::now() + kFrameBudget;
        for (float y = kMapY0; y <= kMapY1; y += kFowStep)
            for (float x = kMapX0; x <= kMapX1; x += kFowStep) {
                HUD::SET_MINIMAP_FOW_REVEAL_COORDINATE(game::vec(x, y, 0.f), kFogMap);
                if ((++sent & 63) == 0 && util::now() >= sliceEnd) {  // the clock is read every 64 calls
                    WAIT(0);
                    ++frames;
                    sliceEnd = util::now() + kFrameBudget;
                }
            }
        MAP::_SET_MINIMAP_FOW_SHOULD_UPDATE(TRUE, kFogMap);
        util::log("world: reveal map: %d points over %.0f x %.0f m in %.1f s (%d frames)", sent, kMapX1 - kMapX0, kMapY1 - kMapY0,
                  util::now() - started, frames);
        util::notify("Map revealed: open the pause map");
        g_revealing = false;
    });
}

// ---- time & weather ----
float g_speed = 1.0f;
int g_speedPreset = 0;
const float kSpeeds[] = {1.0f, 0.5f, 0.25f, 0.1f};
const char* const kSpeedNames[] = {"1.0x (normal)", "0.5x", "0.25x", "0.1x"};
// Freeze Time In Menu (0.14.1, Holacarlely's pull request #336): the game speed held while the menu is open. Off leaves Game Speed alone, 0.01x is the slowest
// the game allows (SET_TIME_SCALE bottoms out there), the rest are the slow motion presets. Remembered between
// sessions (Remember Options).
int g_menuSpeed = 0;
const float kMenuSpeeds[] = {1.0f, 0.01f, 0.1f, 0.25f, 0.5f, 1.0f};
const char* const kMenuSpeedNames[] = {"Off", "0.01x", "0.1x", "0.25x", "0.5x", "1.0x (normal)"};
bool g_slowed = false;  // SET_TIME_SCALE is being held away from 1.0 (slow motion or the menu freeze)
int g_hour = 12, g_minute = 0;
bool g_clockFrozen = false;
// Weather: weather.cpp (0.9.2).

// ---- mission ----
double g_failArmed = 0;

void unfreezeAll() {
    for (Entity& e : g_frozen)
        if (game::exists(e)) ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    g_frozen.clear();
}

void stopRiot() {
    for (Ped& p : g_rioters)
        if (game::exists(p)) {
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE);
            TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
        }
    g_rioters.clear();
}

template <typename T>
std::vector<std::string> names(const T& arr) { return std::vector<std::string>(std::begin(arr), std::end(arr)); }
}  // namespace

void reset() {
    unfreezeAll();
    stopRiot();
    g_freeze = g_riot = g_flee = g_keepClear = false;
    g_traffic = g_peds = 4;  // the density natives are per frame: not calling them hands density back to the game
    suppressTraffic(false);  // Turn Everything Off, Reset and Unload
    if (g_noCops) { g_noCops = false; PED::SET_CREATE_RANDOM_COPS(TRUE); }
    if (g_gravity != 0) { g_gravity = 0; MISC::SET_GRAVITY_LEVEL(0); }
    if (g_slowed || std::fabs(g_speed - 1.f) > 0.001f) { g_speed = 1.f; MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }
    weather::reset();
    restricted::off();
}

// 0.11.0: World holds Time & Weather (on the main menu before), and its own rows are grouped: Clear Area with its
// settings on one page, the population on another (their remembered values stay under "world").
int buildWorld(int timeM) {
    int id = ui::create("World", "world");
    const int clearM = ui::create("Clear Area", "world_clear");
    const int popM = ui::create("Traffic & Peds", "world_population");
    ui::get(clearM).rememberAs = "world";
    ui::get(popM).rememberAs = "world";
    ui::get(clearM)
        .action("Clear Area",
                "Removes nearby peds and vehicles, including ones you spawned. Keeps you, your guards, passengers "
                "and your vehicles. Set densities to None to keep it empty.",
                [] { clearNow(); })
        .list("Clear Radius", &g_clearR, names(kClearNames), "How far around you Clear Area and Keep Area Clear reach.")
        .list("Clear What", &g_clearWhat, names(kClearWhatNames),
              "Everything: peds and vehicles (with Experimental Options, fires and debris too). Peds: people only. "
              "Vehicles: vehicles and the people in them.")
        .toggle("Keep Area Clear", &g_keepClear,
                "Clears the area again every 1.5 s while you move (same radius and keeps as Clear Area), silently.")
        .noSave()  // it keeps deleting the people and cars around you: never on by itself at a start (Remember Options)
        .toggle("Spare Story Missions", &g_spareMission,
                "Leaves a story mission's own characters and vehicles alone, so Clear Area can't break the mission.")
        .exp();
    ui::get(popM)
        .list("Traffic Density", &g_traffic, names(kDensityNames),
              "How many new cars the game makes. Cars already there stay (use Clear Area). None also removes traffic "
              "within 100 m every second, never your own.")
        .exp()
        .list("Pedestrian Density", &g_peds, names(kDensityNames),
              "How many new people the game makes. People already there stay (use Clear Area). None also removes "
              "people within 100 m every second, never your own.")
        .exp()
        .toggle("Peds Flee From You", &g_flee, "Every ambient ped runs from you (held every frame).")
        .exp()
        .toggle("No Random Police", &g_noCops,
                "No ambient police are created (patrols). Police sent after a wanted level still come.",
                [] { PED::SET_CREATE_RANDOM_COPS(g_noCops ? FALSE : TRUE); })
        .exp();
    ui::get(id)
        .link("Time & Weather", timeM, "Slow motion, the time of day, every weather type of the game, rain, wind and snow.")
        .link("Clear Area", clearM, "Remove the peds and vehicles around you, how far and which, or keep the area clear.")
        .toggle("Freeze Traffic & Peds", &g_freeze,
                "Freezes every ped and vehicle within 80 m (rechecked every second). Off unfreezes them. Never your "
                "guards or passengers.",
                [] { if (!g_freeze) unfreezeAll(); })
        .noSave()  // Freeze Traffic and Riot Mode never start by themselves (Remember Options)
        .toggle("Riot Mode", &g_riot,
                "Arms the peds around you and sets them on each other (not your guards). Off: they calm down.",
                [] { if (!g_riot) stopRiot(); })
        .noSave()
        .toggle("Riot Includes You", &g_riotPlayer, "Rioters may target you too.")
        .link("Traffic & Peds", popM, "How many cars and people the game creates, peds fleeing from you, no random police.")
        .list("Gravity", &g_gravity, names(kGravity), "World gravity level. Turn Everything Off sets it back to Normal.",
              [] { MISC::SET_GRAVITY_LEVEL(g_gravity); })
        .exp()
        .toggle("Kuras Air: Kuras Seluruh Air (Alt+K)", &g_waterDrained,
                "RYULAB: menguras air maksimal ke -300 m + bersihkan sisa kolam/efek bawah air. Alt+K kuras/pulihkan. Preset lebih dangkal di bawah; area sangat dalam bisa tetap gelap/blur, Mode Jernih membantu.",
                [] { setWaterTarget(g_waterDrained ? -300.f : 0.f); })
        .noSave()
        .toggle("Kuras Air: Mode Jernih (anti gelap/blur)", &g_waterJernih,
                "RYULAB: saat terkuras, matikan postFX bawah air, bersihkan timecycle, paksa cerah siang, oksigen penuh. Matikan jika mengganggu misi/cuaca.",
                [] { g_waterJernihApplied = false; })
        .toggle("Kuras Air: Ekosistem Laut Tetap Hidup", &g_waterEkosistem,
                "RYULAB: saat terkuras, hewan laut di sekitarmu dijaga tetap terrender dan hidup (anti-despawn, "
                "kebal, tidak panik) — hanya airnya yang hilang, ekosistemnya tetap ada.")
        .action("Kuras Air: Surut 30 m", "RYULAB: permukaan air -30 m.", [] { setWaterTarget(-30.f); })
        .action("Kuras Air: Surut 60 m", "RYULAB: permukaan air -60 m.", [] { setWaterTarget(-60.f); })
        .action("Kuras Air: Kuras Total 120 m", "RYULAB: permukaan air -120 m.", [] { setWaterTarget(-120.f); })
        .action("Kuras Air: Kuras Ekstrem 200 m", "RYULAB: permukaan air -200 m.", [] { setWaterTarget(-200.f); })
        .action("Kuras Air: Kuras Maksimal 300 m", "RYULAB: permukaan air -300 m.", [] { setWaterTarget(-300.f); })
        .action("Kuras Air: Banjir +15 m", "RYULAB: permukaan air +15 m.", [] { setWaterTarget(15.f); })
        .action("Kuras Air: Pulihkan Normal", "RYULAB: permukaan air kembali normal.", [] { setWaterTarget(0.f); })
        .toggle("Ambil & Lempar (T)", &g_grabEnabled,
                "RYULAB: benda/hewan terdekat di sekitarmu (maks 5 m, sedekat apa pun bisa) ditandai lampu hijau + "
                "prompt [T] AMBIL, tekan T untuk mengambil yang ditandai itu. Posisi pegang & lempar sesuai jenisnya: "
                "botol kecil satu tangan, bola dua tangan di dada, furnitur besar di atas kepala, hewan digendong. "
                "Arahkan kamera ke NPC untuk mengunci target (penanda merah), R ganti bidik dada/kepala, T lagi/klik kiri "
                "melempar — kena NPC berdampak ragdoll/knockback+damage sesuai massa & kecepatan. Kendaraan tidak bisa diambil.")
        .noSave()
        .toggle("Subtitle Bahasa Indonesia", &subtitleid::enabled(),
                "RYULAB: subtitle dialog NPC dan baris tujuan diterjemahkan ke Bahasa Indonesia secara offline "
                "(kamus frasa + kata, tanpa API) dan menggantikan teks Inggrisnya langsung di renderer subtitle game.",
                [] { subtitleid::onToggled(); })
        .toggle("Mode Superman", &g_superMode,
                "RYULAB: toggle Mode Superman (tanpa wheel). Saat ON, skill di bawah aktif dan bisa dinyalakan/dimatikan "
                "langsung dengan hotkey: Alt+1 Terbang, Alt+2 Super Speed, Alt+3 Kekuatan Super, Alt+4 Kebal, "
                "Alt+5 Laser Mata, Alt+6 Super Jump — atau lewat toggle skill-nya di menu ini. "
                "Mod Superman Lua asli juga terpasang di paket (menu Lua SUPERMAN > Powers).",
                [] { util::notify(g_superMode ? "RYULAB: Mode Superman ON — Alt+1..6 untuk skill (lihat menu World)" : "RYULAB: Mode Superman OFF"); })
        .noSave()
        .toggle("Superman: Terbang [Alt+1]", &g_superFly,
                "RYULAB Superman: terbang. Nyalakan Mode Superman dulu, lalu Alt+1 atau toggle ini. "
                "Saat terbang: WASD arah kamera, Space naik, Ctrl turun, Shift cepat.")
        .noSave()
        .toggle("Superman: Super Speed [Alt+2]", &g_superSpeed,
                "RYULAB Superman: lari lebih cepat. Nyalakan Mode Superman dulu, lalu Alt+2 atau toggle ini.")
        .noSave()
        .toggle("Superman: Kekuatan Super [Alt+3]", &g_superStrength,
                "RYULAB Superman: hantaman super. Nyalakan Mode Superman dulu, lalu Alt+3 atau toggle ini. "
                "Pakai: klik kiri untuk menghantam di depanmu.")
        .noSave()
        .toggle("Superman: Kebal/Invincible [Alt+4]", &g_superInv,
                "RYULAB Superman: kebal damage. Nyalakan Mode Superman dulu, lalu Alt+4 atau toggle ini.")
        .noSave()
        .toggle("Superman: Laser Mata [Alt+5]", &g_superLaser,
                "RYULAB Superman: laser mata. Nyalakan Mode Superman dulu, lalu Alt+5 atau toggle ini. "
                "Pakai: tahan klik kiri, sinar merah + ledakan di titik bidik.")
        .noSave()
        .toggle("Superman: Super Jump [Alt+6]", &g_superJump,
                "RYULAB Superman: lompatan super. Nyalakan Mode Superman dulu, lalu Alt+6 atau toggle ini. "
                "Pakai: tekan Space untuk melompat jauh.")
        .noSave()
        .toggle("Mode Spicy 18+ (VISF + OStimGTA)", &g_spicyMode,
                "RYULAB: toggle on/off mod dewasa di paket: VISF-VISE-Port (intimacy.enabled di mods.ini, "
                "pengaturan Pause > VISF Settings) dan OStimGTA v5 (menu scene tombol ;). Berlaku setelah restart "
                "game karena plugin dimuat saat start. Hanya dewasa; kedua mod mengecualikan di bawah umur/hewan.",
                [] { applySpicyMode(); })
        .noSave()
        .action("Mod: Radial Menu (tahan \\)",
                "RYULAB bundle: Kingys Keybinds to Radial Mod by Kingy420 (RadialMenu.asi). Tahan \\ (keyboard) atau RB+D-pad Kanan "
                "(controller), arahkan mouse/stick ke slot, lepas untuk membuka menu mod itu. Perhatian: mod ini memberi key tersembunyi "
                "ke menu mod lain sehingga key menu lama bisa berhenti bekerja — kembalikan lewat Radial Menu > Old keys.",
                [] { util::notify("RYULAB: Radial Menu — tahan \\ lalu arahkan & lepas (Kingy420)"); })
        .action("Mod: Superman Ability",
                "RYULAB bundle: SUPERMAN v1 by DannyMZ (ViceHook Lua superman_pose + superman_fov/gore.asi + stream animasi). "
                "Buka menu Superman dari menu Lua ViceHook, nyalakan Powers: terbang, heat vision/laser, super punch/throw/grab, "
                "invincible/Super HP, super speed. Key bisa diubah di menu Superman > Keys/Controller.",
                [] { util::notify("RYULAB: Superman — buka menu Lua SUPERMAN, nyalakan Powers (DannyMZ)"); })
        .action("Reveal Map",
                "Clears the fog from the whole pause map. Press twice: it's saved with your game and can't be "
                "undone.",
                [] { revealMap(); });
    restricted::addItems(id);
    return id;
}

// Lab: `area R [FLAGS]` runs only the game's CLEAR_AREA with those flags (default Kerosene's) and logs how many of
// the peds and vehicles within R it removed, to settle which flags do what in game.
void labArea(float r, uint32_t flags) {
    const Ped me = game::me();
    if (!game::exists(me)) return util::log("lab: area: no player");
    Area a = gather(r, 400, hopsFor(r));
    std::vector<Entity> all(a.peds.begin(), a.peds.end());
    all.insert(all.end(), a.vehs.begin(), a.vehs.end());
    util::log("lab: area %.0f: %s", r, census(all).c_str());
    MISC::CLEAR_AREA(game::coords(me), r, int(flags));
    int peds = 0, vehs = 0;
    for (const Ped& p : a.peds) peds += !game::exists(p);
    for (const Vehicle& v : a.vehs) vehs += !game::exists(v);
    util::log("lab: area %.0f flags 0x%08X: %d of %d peds, %d of %d vehicles gone", r, flags, peds, int(a.peds.size()), vehs,
              int(a.vehs.size()));
}

// ViceHook's unload handler: a reload or unload while the menu is open must not leave the game frozen.
void unloadNow() {
    MISC::SET_TIME_SCALE(1.0f);
    g_slowed = false;
}

int buildTime() {
    int id = ui::create("Time & Weather", "time_weather");
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);
    (void)s_unloadHandler;
    ui::get(id)
        .list("Slow Motion Preset", &g_speedPreset, names(kSpeedNames), "Game speed presets.", [] { g_speed = kSpeeds[g_speedPreset]; })
        .noSave()  // the game speed and the clock always start as the game has them (Remember Options)
        .real("Game Speed", &g_speed, 0.1f, 1.0f, 0.05f, "%.2fx", "Fine control of game speed (MISC::SET_TIME_SCALE, held every frame).")
        .noSave()
        .list("Freeze Time In Menu", &g_menuSpeed, names(kMenuSpeedNames),
              "Game speed while the menu is open: Off leaves Game Speed alone, 0.01x is the slowest the game allows. "
              "Your Game Speed comes back when the menu closes.")
        .markNew("0.14.1")
        .integer("Time of Day", &g_hour, 0, 23, 1, "%02d:00", "Scrub the clock: the game follows as you scroll.",
                 [] { CLOCK::SET_CLOCK_TIME(g_hour, g_minute, 0, FALSE); })
        .noSave()
        .integer("Minute", &g_minute, 0, 55, 5, ":%02d", "Fine-tune the minute.", [] { CLOCK::SET_CLOCK_TIME(g_hour, g_minute, 0, FALSE); })
        .noSave()
        .action("Morning 07:00", "", [] { g_hour = 7; g_minute = 0; CLOCK::SET_CLOCK_TIME(7, 0, 0, FALSE); })
        .action("Noon 12:00", "", [] { g_hour = 12; g_minute = 0; CLOCK::SET_CLOCK_TIME(12, 0, 0, FALSE); })
        .action("Sunset 19:00", "", [] { g_hour = 19; g_minute = 0; CLOCK::SET_CLOCK_TIME(19, 0, 0, FALSE); })
        .action("Midnight 00:00", "", [] { g_hour = 0; g_minute = 0; CLOCK::SET_CLOCK_TIME(0, 0, 0, FALSE); })
        .toggle("Freeze Clock", &g_clockFrozen, "Stops time from passing.", [] { CLOCK::PAUSE_CLOCK(g_clockFrozen ? TRUE : FALSE, FALSE); })
        .noSave();
    weather::addItems(id);
    weatherfix::addItems(id);  // 0.13.0: the game's own weather, unstuck on 1.0.2.1
    return id;
}

int buildMission() {
    int id = ui::create("Mission", "mission");
    ui::get(id)
        .action("Force Mission Fail (Wasted)",
                "Fails the active mission the game's way: you get wasted (God Mode turns off first) and get the "
                "retry / skip screen. Press twice.",
                [] {
                    double t = util::now();
                    if (t > g_failArmed) {
                        g_failArmed = t + 3.0;
                        return util::notify("Press Force Mission Fail again within 3 s to confirm");
                    }
                    g_failArmed = 0;
                    player::State before = player::state();
                    player::state().god = false;
                    player::applyOffs(before);
                    ENTITY::SET_ENTITY_HEALTH(game::me(), 0, Entity{}, FALSE, FALSE);
                }).exp()
        .action("Abort Mission Directly",
                "Not possible yet: no native to end a mission has been found. Force Mission Fail works instead.", {}).na()
        .action("Skip to Next Checkpoint", "Not possible yet: no checkpoint native in this build.", {}).na();
    return id;
}


// RYULAB Mode Superman (tanpa wheel): toggle ON -> skill dinyalakan/dimatikan langsung
// dengan hotkey Alt+1..6 atau toggle skill di menu World; label menu menunjukkan keybind-nya.
const char* const kSuperNames[6]={"Terbang","Super Speed","Kekuatan Super","Kebal (Invincible)","Laser Mata","Super Jump"};
bool* superFlag(int i){ bool* f[6]={&g_superFly,&g_superSpeed,&g_superStrength,&g_superInv,&g_superLaser,&g_superJump}; return f[i]; }
// Superman fly state: velocity-based flight made the ped enter fall/ragdoll animation and
// the game crash (user report). Fly like Kerosene's proven noclip instead: frozen, no
// collision, invincible, position integrated by us and teleported, speed capped. No
// SET_ENTITY_VELOCITY on the player, no gravity, no ragdoll while flying; on exit velocity
// is zeroed and collision/ragdoll restored, invincible kept briefly until landing.
bool g_flyActive = false;
Vector3 g_flyPos{0,0,0};
double g_flyLast = 0, g_flyLandUntil = 0;
void flyStop(Ped me, bool keepInvincible) {
  if (!g_flyActive) return;
  g_flyActive = false;
  if (game::exists(me)) {
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    ENTITY::SET_ENTITY_COLLISION(me, TRUE, TRUE, FALSE);
    ENTITY::SET_ENTITY_HAS_GRAVITY(me, TRUE);
    ENTITY::SET_ENTITY_VELOCITY(me, game::vec(0,0,0));
    PED::SET_PED_CAN_RAGDOLL(me, TRUE);
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(me, TRUE);
    if (!keepInvincible && !g_superInv) ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE);
  }
  g_flyLandUntil = keepInvincible ? g_flyLast + 6.0 : 0;
  util::log("ryulab superman: terbang berhenti (aman, velocity dinolkan)");
}
void tickSuperman(double now){
  Ped me=PLAYER::PLAYER_PED_ID(); if(!game::exists(me)) return;
  const double dtRaw = g_flyLast > 0 ? now - g_flyLast : 0.016;
  g_flyLast = now;
  const float dt = float(std::clamp(dtRaw, 0.0, 0.05));  // cap: a hitch must not teleport far
  if(!g_superMode){
    flyStop(me, true);
    if(g_superInv) ENTITY::SET_ENTITY_INVINCIBLE(me,FALSE);
    g_superFly=false;
    return;
  }
  if(!ui::isOpen() && ui::keyDown(0x12)){  // Alt+1..6 toggle skill langsung
    for(int i=0;i<6;i++) if(ui::keyPressed('1'+i)){
      bool* f=superFlag(i); *f=!*f;
      util::notify("RYULAB Superman: %s %s (Alt+%d)", kSuperNames[i], *f?"ON":"OFF", i+1);
      util::log("ryulab superman: %s %s", kSuperNames[i], *f?"ON":"OFF");
      if(i==3 && !g_superInv) ENTITY::SET_ENTITY_INVINCIBLE(me,FALSE);
      if(i==1 && !g_superSpeed) PED::SET_PED_MOVE_RATE_OVERRIDE(me,1.0f);
      if(i==0 && !g_superFly) flyStop(me, true);
    }
  }
  if(g_superInv || g_flyActive) ENTITY::SET_ENTITY_INVINCIBLE(me,TRUE);
  else if (g_flyLandUntil && now >= g_flyLandUntil && !ENTITY::IS_ENTITY_IN_AIR(me)) {
    ENTITY::SET_ENTITY_INVINCIBLE(me,FALSE); g_flyLandUntil = 0;
  }
  if(g_superSpeed) PED::SET_PED_MOVE_RATE_OVERRIDE(me,1.15f);
  Vector3 cam=CAM::GET_GAMEPLAY_CAM_COORD(); Vector3 pc=ENTITY::GET_ENTITY_COORDS(me,FALSE);
  float fx=pc.x-cam.x, fy=pc.y-cam.y; float fl=std::sqrt(fx*fx+fy*fy); if(fl>0.01f){fx/=fl;fy/=fl;} else {fx=0;fy=1;}
  if(g_superFly && !PED::IS_PED_IN_ANY_VEHICLE(me,FALSE,FALSE,FALSE)){
    if(!g_flyActive){
      g_flyActive = true; g_flyPos = pc;
      TASK::CLEAR_PED_TASKS(me, FALSE, FALSE);  // out of fall/ragdoll tasks before freezing
      util::log("ryulab superman: terbang mulai (mode aman noclip, tanpa velocity/ragdoll)");
    }
    // Something else moved us (teleport/bookmark): continue from there.
    if (game::dist(pc, g_flyPos) > 4.0f) g_flyPos = pc;
    const float sp = ui::keyDown(0x10) ? 24.f : 11.f;  // capped (was 45 m/s velocity)
    float vx=0,vy=0,vz=0;
    if(!ui::isOpen()){
      if(ui::keyDown('W')){vx+=fx*sp;vy+=fy*sp;} if(ui::keyDown('S')){vx-=fx*sp;vy-=fy*sp;}
      if(ui::keyDown('A')){vx+=fy*sp;vy-=fx*sp;} if(ui::keyDown('D')){vx-=fy*sp;vy+=fx*sp;}
      if(ui::keyDown(0x20)) vz=sp*0.6f; if(ui::keyDown(0x11)) vz=-sp*0.6f;
    }
    const float vl = std::sqrt(vx*vx+vy*vy+vz*vz);
    if (vl > sp) { vx*=sp/vl; vy*=sp/vl; vz*=sp/vl; }  // diagonal not faster than cap
    g_flyPos.x += vx*dt; g_flyPos.y += vy*dt; g_flyPos.z += vz*dt;
    PED::SET_PED_CAN_RAGDOLL(me, FALSE);              // no fall/ragdoll animation while flying
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(me, FALSE);
    ENTITY::SET_ENTITY_HAS_GRAVITY(me, FALSE);
    ENTITY::SET_ENTITY_COLLISION(me, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    ENTITY::SET_ENTITY_VELOCITY(me, game::vec(0,0,0));
    game::teleport(me, g_flyPos);  // SET_ENTITY_COORDS path noclip uses in game
    const float heading = std::atan2(-fx, fy);
    ENTITY::SET_ENTITY_HEADING(me, heading);
  } else if (g_flyActive) {
    flyStop(me, true);
  }
  if(g_superJump && ui::keyPressed(0x20) && !g_superFly && !ENTITY::IS_ENTITY_IN_AIR(me))
    ENTITY::SET_ENTITY_VELOCITY(me, game::vec(fx*6.f,fy*6.f,15.f));  // capped (was 22)
  if(g_superLaser && ui::keyDown(0x01)){
    for(int i=1;i<=8;i++){ float t=float(i)*3.f;
      GRAPHICS::DRAW_LIGHT_WITH_RANGE({pc.x+fx*t,pc.y+fy*t,pc.z+1.6f},255,45,45,3.f,300.f); }
    static double nextBlast=0; if(now>=nextBlast){ nextBlast=now+0.5;
      FIRE::ADD_EXPLOSION(game::vec(pc.x+fx*25.f,pc.y+fy*25.f,pc.z+1.2f),0,1.0f,TRUE,FALSE,0.2f); } }
  if(g_superStrength && ui::keyPressed(0x01) && !g_superLaser){
    FIRE::ADD_EXPLOSION(game::vec(pc.x+fx*3.f,pc.y+fy*3.f,pc.z+0.5f),0,0.8f,FALSE,FALSE,0.5f); }
}

void tick(double now) {
    Ped me = game::me();
    if (!me.valid()) return;
    // Every frame. SET_TIME_SCALE is held while slowed (as ViceMenu does) and set back to 1.0 once. While the menu is
    // open, Freeze Time In Menu takes over the game speed.
    const float scale = ui::isOpen() && g_menuSpeed > 0 ? kMenuSpeeds[g_menuSpeed] : g_speed;
    if (std::fabs(scale - 1.f) > 0.001f) { MISC::SET_TIME_SCALE(scale); g_slowed = true; }
    else if (g_slowed) { MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }

    if (g_traffic != 4) {
        VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_traffic]);
        VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_traffic]);
        VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_traffic]);
    }
    if (g_peds != 4) {
        PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_peds]);
        PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_peds]);
        PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_peds]);  // as gta6master holds it too
    }
    if (g_flee) PLAYER::SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME(me);
    static double s_nextCops = 0;  // a switch, not a per-frame native: held every 0.75 s in case a script turns it back
    if (g_noCops && now >= s_nextCops) { s_nextCops = now + 0.75; PED::SET_CREATE_RANDOM_COPS(FALSE); }
    if (g_keepClear && now >= g_nextKeepClear) {
        g_nextKeepClear = now + 1.5;
        clearArea(kClearR[g_clearR], g_clearWhat, std::max(2, hopsFor(kClearR[g_clearR]) / 2));  // lighter: it repeats
    }

    // Density None (#52; 0.11.1, from akarakalp's pull request #111): the multipliers above only hold for the frame they're
    // called in, and plugin scripts run on about a third of the game's frames (20 ticks a second at 60 fps), so the game
    // kept creating traffic and people on the others. None also switches off the game's random trains and boats, shrinks
    // the range ambient cars are made in, and every second removes the traffic or people that still appeared within 100 m
    // (never you, your cars, bodyguards, story-mission characters or anything Kerosene spawned). One sweep for both, and
    // none while Keep Area Clear does the same.
    suppressTraffic(g_traffic == 0);
    static double s_nextSweep = 0;
    if ((g_traffic == 0 || g_peds == 0) && !g_keepClear && now >= s_nextSweep) {
        s_nextSweep = now + 1.0;
        clearArea(100.f, g_traffic == 0 && g_peds == 0 ? 0 : g_traffic == 0 ? 2 : 1, 2, false, true);
    }

    tickWater(now);  // RYULAB Kuras Air (Alt+K), re-applied every frame
    tickGrab(now);  // RYULAB Ambil & Lempar (T)
    subtitleid::tick(now);  // RYULAB Subtitle Bahasa Indonesia
    tickSuperman(now);  // RYULAB Mode Superman (Alt+1..6, tanpa wheel)
    weather::tick(now);
    weatherfix::tick(now);

    // Freeze traffic & peds: once a second, freeze whatever is new around you.
    if (g_freeze && now >= g_nextFreeze) {
        g_nextFreeze = now + 1.0;
        auto add = [](const Entity& e) {
            for (const Entity& f : g_frozen) if (f == e) return;
            ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
            g_frozen.push_back(e);
        };
        const Area a = gather(80.f, 96, 8);
        const Vehicle mine = game::vehicle();
        for (const Ped& p : a.peds)
            if (!yours(p, mine) && !PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) add(p);
        for (const Vehicle& v : a.vehs) {
            bool carriesYours = false;
            for (int seat = -1; seat < 3 && !carriesYours; ++seat) {
                const Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
                carriesYours = occ.valid() && game::exists(occ) && yours(occ, mine);
            }
            if (!carriesYours) add(v);
        }
        g_frozen.erase(std::remove_if(g_frozen.begin(), g_frozen.end(), [](const Entity& e) { return !game::exists(e); }), g_frozen.end());
    }
    // Riot: every 2 s, arm new peds and point each idle one at a random neighbour.
    if (g_riot && now >= g_nextRiot) {
        g_nextRiot = now + 2.0;
        std::vector<Ped> crowd;
        const Vehicle mine = game::vehicle();
        for (const Ped& p : gather(60.f, 32, 6).peds)
            if (crowd.size() < 24 && !yours(p, mine)) crowd.push_back(p);
        for (size_t i = 0; i < crowd.size(); ++i) {
            Ped p = crowd[i];
            if (PED::IS_PED_DEAD_OR_DYING(p, TRUE)) continue;
            bool known = false;
            for (const Ped& r : g_rioters) known = known || r == p;
            if (!known) {
                game::giveWeaponSet(p, int(i % 3));
                PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
                g_rioters.push_back(p);
            }
            Ped target;
            if (g_riotPlayer && rand() % 4 == 0) target = me;
            else if (crowd.size() > 1) target = crowd[(i + 1 + size_t(rand()) % (crowd.size() - 1)) % crowd.size()];
            if (target.valid() && target != p && !PED::IS_PED_IN_COMBAT(p, target)) TASK::TASK_COMBAT_PED(p, target, 0, 0, 0, 0);
        }
        g_rioters.erase(std::remove_if(g_rioters.begin(), g_rioters.end(), [](const Ped& e) { return !game::exists(e); }), g_rioters.end());
    }
}

}  // namespace world
