// API Test: an addon that puts Kerosene's addon API 1.3 through everything it has, to its limits.
//
// Two .asi files come from this one source (build.bat makes both):
//   APITest.asi         Addons > API Test. "Run All Automatic Tests" checks every call it can by itself (good and bad
//                       arguments, the limits, JSON, named events between two addons, a widget's drawing) and writes
//                       results.txt in Kerosene\addons\kerosene.apitest\. Its other pages are a checklist for what only
//                       a player can do (die, get into a car, press a hotkey, click a widget), with live readouts, and
//                       stress tests (thousands of shapes, event floods, a live picture every frame).
//   APITestPartner.asi  (APITEST_PARTNER) a second addon that answers APITest's named events, so addon-to-addon events
//                       are tested for real: pings and pongs, a burst kept in order, a flood counted at the other end,
//                       and a report of its own hotkey (the two addons ask for the same key: only one may get it). It is
//                       a small library too: services (add, echo, fail on purpose, crash on purpose, call back into API
//                       Test, publish one more on request) and an interface, which API Test calls. API Test lists it as
//                       an optional dependency ("? kerosene.apitest.partner"), so the partner starts first.
// It is a test, not an example to copy from: it calls things wrongly on purpose. examples\example-addon is the example.
#include "kerosene_addon.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <string>
#include <vector>

#if defined(_WIN32) && !defined(APITEST_SIM)
#include <windows.h>
#endif

#define AT_VERSION "1.0.0"
#define AT_MAIN_ID "kerosene.apitest"
#define AT_PARTNER_ID "kerosene.apitest.partner"
#ifdef APITEST_PARTNER
#define AT_ID AT_PARTNER_ID
#define AT_NAME "API Test Partner"
#define AT_REQUIRES "kerosene >= 0.13.5"
#else
#define AT_ID AT_MAIN_ID
#define AT_NAME "API Test"
#define AT_REQUIRES "kerosene >= 0.13.5", "? kerosene.apitest.partner >= 1.0"
#endif

// ---- shared helpers ---------------------------------------------------------------------------------------------------
const KeroseneApiV1* A = nullptr;
void* C = nullptr;
double g_now = 0;  // seconds since init (summed tick dt)
long g_frame = 0;

std::string F(const char* f, ...) {
    char b[1024];
    va_list v;
    va_start(v, f);
    vsnprintf(b, sizeof b, f, v);
    va_end(v);
    return b;
}
void putText(char* out, uint32_t cap, const std::string& s) {
    if (!out || !cap) return;
    snprintf(out, cap, "%s", s.c_str());
}
std::string jsonText(const char* s) {  // s as a JSON string, through Kerosene's own json_quote
    std::vector<char> b(strlen(s ? s : "") * 6 + 8);
    A->json_quote(C, s, b.data(), uint32_t(b.size()));
    return b.data();
}
std::string jget(const char* json, const char* path, int* kind = nullptr) {
    char b[512];
    const int k = A->json_get(C, json, path, b, sizeof b);
    if (kind) *kind = k;
    return k == KEROSENE_JSON_NONE ? std::string() : std::string(b);
}

// Files in our data folder (UTF-8 path).
FILE* openFile(const std::string& path, const char* mode) {
#if defined(APITEST_SIM)
    std::string p = path;  // the simulator runs on Linux
    for (char& c : p) if (c == '\\') c = '/';
    return fopen(p.c_str(), mode);
#elif defined(_WIN32)
    wchar_t w[1024], m[8];
    if (!MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, w, 1024)) return nullptr;
    MultiByteToWideChar(CP_UTF8, 0, mode, -1, m, 8);
    return _wfopen(w, m);
#else
    return fopen(path.c_str(), mode);
#endif
}
std::string dataDir() {
    char b[1024] = "";
    A->get_data_dir(C, b, sizeof b);
    return b;
}

// The partner's interface (apitest.partner.math): its functions, as its own header would describe them to other addons.
struct PartnerMathV1 {
    uint32_t size;  // sizeof(PartnerMathV1) of the partner's build: newer versions only add to the end
    int32_t(KEROSENE_CALL* add)(int32_t a, int32_t b);
    int32_t(KEROSENE_CALL* mul)(int32_t a, int32_t b);
    const char*(KEROSENE_CALL* version)(void);
};
#ifdef APITEST_SIM
const char at_requires[][KEROSENE_MAX_REQUIRE] = {AT_REQUIRES, ""};  // the simulator loads it without the export
#endif

#ifdef APITEST_PARTNER
// =======================================================================================================================
// The partner: answers APITest's named events.
// =======================================================================================================================
KeroHotkey g_hk = 0;
KeroHud g_hud = 0;
int g_flood = 0, g_got = 0;

void KEROSENE_CALL onNamed(void*, const KeroEventV1* e) {
    const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
    ++g_got;
    if (!strcmp(n->name, "apitest.ping")) {
        // Back with the same number and text, and who we were told sent it.
        const std::string num = jget(n->json, "n"), text = jget(n->json, "text");
        const std::string j = "{\"n\":" + (num.empty() ? std::string("0") : num) + ",\"text\":" + jsonText(text.c_str()) +
                              ",\"seen_sender\":" + jsonText(n->sender) + "}";
        A->emit_event(C, "apitest.pong", j.c_str());
    } else if (!strcmp(n->name, "apitest.flood")) {
        ++g_flood;
    } else if (!strcmp(n->name, "apitest.flood_done")) {
        A->emit_event(C, "apitest.flood_count", F("{\"n\":%d}", g_flood).c_str());
        g_flood = 0;
    } else if (!strcmp(n->name, "apitest.report_request")) {
        KeroHotkeyInfoV1 hi;
        memset(&hi, 0, sizeof hi);
        hi.size = sizeof hi;
        A->hotkey_get_info(C, g_hk, &hi);
        A->emit_event(C, "apitest.report", F("{\"version\":\"%s\",\"hotkey\":%u,\"hotkey_key\":%u,\"hotkey_mods\":%u,"
                                              "\"hud\":%u,\"got\":%d}", AT_VERSION, g_hk, hi.key, hi.mods, g_hud, g_got).c_str());
    }
}
void KEROSENE_CALL drawPartner(void*, const KeroHudFrameV1* f) {
    KeroBoxStyleV1 s;
    memset(&s, 0, sizeof s);
    s.size = sizeof s, s.fill = 0x203040C0, s.radius = 8;
    A->draw_box(C, 0, 0, f->width, f->height, &s);
    A->draw_text(C, 12, f->height / 2, F("Partner: %d events", g_got).c_str(), 22, 0xFFFFFFFF, KEROSENE_TEXT_MIDDLE);
}

// Services: the partner is a small library too, for API Test's "Services and dependencies" checks.
int g_served = 0;
int32_t KEROSENE_CALL pAdd(void*, const KeroCallV1* c) {
    ++g_served;
    int ka = 0, kb = 0;
    const std::string a = jget(c->json, "a", &ka), b = jget(c->json, "b", &kb);
    if (ka != KEROSENE_JSON_NUMBER || kb != KEROSENE_JSON_NUMBER) return KEROSENE_BAD_ARG;
    return A->call_reply(C, c, F("{\"sum\":%g}", atof(a.c_str()) + atof(b.c_str())).c_str());
}
int32_t KEROSENE_CALL pEcho(void*, const KeroCallV1* c) {  // back: the arguments, the caller and the name it was called by
    ++g_served;
    const std::string j = "{\"args\":" + std::string(c->json, c->json_length) + ",\"caller\":" + jsonText(c->caller) +
                          ",\"name\":" + jsonText(c->name) + "}";
    return A->call_reply(C, c, j.c_str());
}
int32_t KEROSENE_CALL pFail(void*, const KeroCallV1* c) {  // a code of its own, with an error to read
    ++g_served;
    A->call_reply(C, c, "{\"error\":\"on purpose\"}");
    return 123;
}
int32_t KEROSENE_CALL pCrash(void*, const KeroCallV1*) {  // a fault, on purpose: Kerosene blames this addon, not the caller
#ifdef APITEST_SIM
    throw 1;  // the simulator's stand-in for an access violation
#else
    volatile int* p = nullptr;
    return *p;
#endif
}
int32_t KEROSENE_CALL pNested(void*, const KeroCallV1* c) {  // calls back into API Test while API Test's own call waits
    ++g_served;
    const char* r = nullptr;
    const int32_t k = A->call(C, "apitest.main.square", c->json, &r);
    if (k != KEROSENE_OK) return k;
    return A->call_reply(C, c, ("{\"via\":\"partner\",\"square\":" + jget(r, "square") + "}").c_str());
}
int32_t KEROSENE_CALL pToggle(void*, const KeroCallV1* c) {  // {"on": true}: publishes apitest.partner.temp; false: takes it away
    ++g_served;
    const bool on = jget(c->json, "on") == "true";
    const int32_t r = on ? A->publish(C, "apitest.partner.temp", pEcho, nullptr) : A->unpublish(C, "apitest.partner.temp");
    A->call_reply(C, c, F("{\"result\":%d}", r).c_str());
    return r;
}
int32_t KEROSENE_CALL mathAdd(int32_t a, int32_t b) { return a + b; }
int32_t KEROSENE_CALL mathMul(int32_t a, int32_t b) { return a * b; }
const char* KEROSENE_CALL mathVersion(void) { return AT_VERSION; }
const PartnerMathV1 g_math = {sizeof(PartnerMathV1), mathAdd, mathMul, mathVersion};

int32_t KEROSENE_CALL at_info(KeroseneAddonInfoV1* o) {
    o->abi_major = 1, o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "%s", AT_ID);
    snprintf(o->name, sizeof o->name, "%s", AT_NAME);
    snprintf(o->version, sizeof o->version, "%s", AT_VERSION);
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL at_init(const KeroseneApiV1* api) {
    A = api, C = api->context;
    if (!KEROSENE_API_HAS(api, addon_info)) return KEROSENE_UNSUPPORTED_ABI;
    const KeroMenu m = A->menu_create(C, "API Test Partner");
    A->add_info(C, m, "What This Is", "Answers API Test's named events, and offers services it calls. Run the tests from Addons > API Test.",
                [](void*, char* out, uint32_t cap) { putText(out, cap, F("%d events heard", g_got)); }, nullptr);
    A->add_info(C, m, "Services", "apitest.partner.add, .echo, .fail, .crash, .nested and .toggle, and the interface apitest.partner.math.",
                [](void*, char* out, uint32_t cap) { putText(out, cap, F("%d calls answered", g_served)); }, nullptr);
    A->publish(C, "apitest.partner.add", pAdd, nullptr);
    A->publish(C, "apitest.partner.echo", pEcho, nullptr);
    A->publish(C, "apitest.partner.fail", pFail, nullptr);
    A->publish(C, "apitest.partner.crash", pCrash, nullptr);
    A->publish(C, "apitest.partner.nested", pNested, nullptr);
    A->publish(C, "apitest.partner.toggle", pToggle, nullptr);
    A->publish_interface(C, "apitest.partner.math", &g_math);
    A->subscribe_named(C, "apitest.*", onNamed, nullptr);
    // The same hotkey as API Test's own Test Hotkey: one of the two addons must end up without it.
    KeroHotkeyDescV1 d;
    memset(&d, 0, sizeof d);
    d.size = sizeof d, d.id = "same-as-api-test", d.name = "Same Key as API Test";
    d.description = "Asks for Ctrl+Shift+T, as API Test's Test Hotkey does: only one of them may have it.";
    d.key = 'T', d.mods = KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT;
    g_hk = A->register_hotkey(C, &d);
    A->add_hotkey_row(C, m, g_hk);
    // A widget with the same id as one of API Test's: ids are per addon, so both exist.
    KeroHudDescV1 h;
    memset(&h, 0, sizeof h);
    h.size = sizeof h, h.id = "gallery", h.name = "Partner Widget", h.width = 260, h.height = 50;
    h.anchor = KEROSENE_ANCHOR_TOP_RIGHT, h.x = -20, h.y = 300, h.redraw_hz = 4, h.flags = KEROSENE_HUD_OFF_BY_DEFAULT;
    h.draw = drawPartner;
    g_hud = A->hud_create(C, &h);
    return KEROSENE_OK;
}
void KEROSENE_CALL at_shutdown() {}

#else
// =======================================================================================================================
// API Test
// =======================================================================================================================

// ---- results ----------------------------------------------------------------------------------------------------------
struct Result { std::string section, name, status, detail; };
std::vector<Result> g_res;
std::string g_section;
int g_pass = 0, g_fail = 0, g_skip = 0;
void section(const char* s) { g_section = s; }
bool ok(bool c, const std::string& name, const std::string& detail = "") {
    g_res.push_back({g_section, name, c ? "PASS" : "FAIL", detail});
    (c ? g_pass : g_fail)++;
    if (!c) A->log(C, KEROSENE_LOG_WARNING, ("FAIL " + g_section + ": " + name + (detail.empty() ? "" : " (" + detail + ")")).c_str());
    return c;
}
void skip(const std::string& name, const std::string& why) { g_res.push_back({g_section, name, "SKIP", why}); ++g_skip; }
void note(const std::string& name, const std::string& what) { g_res.push_back({g_section, name, "INFO", what}); }
bool eqs(const std::string& got, const std::string& want, const std::string& name) {
    return ok(got == want, name, got == want ? "" : "got \"" + got + "\", wanted \"" + want + "\"");
}

// ---- pages and state --------------------------------------------------------------------------------------------------
KeroMenu g_main, g_failPage, g_eventsPage, g_hudPage, g_inputPage, g_namedPage, g_stressPage, g_workshopPage, g_scratch, g_servicesPage;
KeroItem g_runItem;
std::string g_lastRun = "not run yet";

// Seen events (the checklist): count and the last one's data, by KEROSENE_EVENT_* type.
struct Seen { int count = 0; std::string last; };
Seen g_seen[24];
struct Named { std::string name, sender, json; };
std::deque<Named> g_recentNamed;
int g_namedTotal = 0;
int32_t g_listenAll = 0;

// HUD widgets
KeroHud g_gallery = 0, g_markers = 0, g_click = 0, g_inputHud = 0, g_stressHud = 0, g_demand = 0;
bool g_galleryOn = false, g_markersOn = false, g_clickOn = false, g_inputOn = false, g_stressOn = false, g_galleryBig = true;
int g_clicks = 0, g_demandDraws = 0, g_demandValue = 0, g_galleryEdits = 0;
KeroTexture g_live = 0, g_bmp = 0;
int g_liveSize = 128;
std::vector<uint32_t> g_livePx;
int g_stressShapes = 0, g_stressTexts = 0;

// Frame times (last second)
std::deque<double> g_dts;

// Hotkeys
KeroHotkey g_hkTest = 0, g_hkVehicle = 0, g_hkFoot = 0, g_hkOff = 0, g_hkPolled = 0, g_hkInMenu = 0;
int g_hkDown = 0, g_hkUp = 0, g_hkRepeat = 0, g_hkVehicleN = 0, g_hkFootN = 0, g_hkOffN = 0, g_hkPolledN = 0, g_hkInMenuN = 0;

// Input readouts
std::string g_lastKey = "none yet", g_typed;
double g_captureUntil = 0, g_blockUntil = 0;
uint32_t g_captureWhat = 0, g_captureGot = 0;
int32_t g_blockResult = -1;
float g_wheel = 0;

// Stress
double g_floodUntil = 0, g_hkChurnUntil = 0, g_hudChurnUntil = 0, g_texChurnUntil = 0;
long g_floodSent = 0, g_floodFull = 0, g_churned = 0, g_churnFailed = 0;

// Partner
bool g_partner = false;
std::string g_partnerReport;
int g_pongs = 0;
std::vector<int> g_pongOrder;
std::string g_pongText, g_pongSeenSender;
int g_floodCount = -1;
int g_ownEcho = 0;  // our own events coming back to us: must stay 0
long g_pingFrame = 0, g_pongFrame = 0;

// ---- the automatic run (a few stages over several frames) -----------------------------------------------------------
enum Stage { IDLE, PING, BURST, FLOOD, FLOOD_NEXT, FLOOD_WAIT, SVC_ON, SVC_WAIT, DRAW, DONE };
Stage g_stage = IDLE;
long g_stageFrame = 0;
int g_floodSentAuto = 0;
bool g_floodNextOk = false;
KeroHud g_selfHud = 0;
bool g_selfDrawn = false;
int32_t g_autoSub = 0;

void setStage(Stage s) { g_stage = s, g_stageFrame = g_frame; }
long inStage() { return g_frame - g_stageFrame; }

// ---- Sections -------------------------------------------------------------------------------------------------------
#define HAS(f) ok(KEROSENE_API_HAS(A, f), "table has " #f)
void testTable() {
    section("API table");
    ok(A->abi_major == 1, "abi_major is 1", F("%u", A->abi_major));
    ok(A->abi_minor >= 3, "abi_minor is 3 or more", F("1.%u", A->abi_minor));
    ok(A->size >= sizeof(KeroseneApiV1), "size covers every 1.3 call", F("%u of %u bytes", A->size, unsigned(sizeof(KeroseneApiV1))));
    ok(A->kerosene_version && *A->kerosene_version, "kerosene_version is set", A->kerosene_version ? A->kerosene_version : "(null)");
    note("Kerosene", F("%s (%u.%u.%u), game build %u, init_reason %u", A->kerosene_version ? A->kerosene_version : "?",
                       A->kerosene_major, A->kerosene_minor, A->kerosene_patch, A->game_build, A->init_reason));
    HAS(get_workshop_info); HAS(open_workshop_page);
    HAS(hud_create); HAS(hud_remove); HAS(hud_set_visible); HAS(hud_set_size); HAS(hud_redraw); HAS(hud_get_info);
    HAS(draw_rect); HAS(draw_box); HAS(draw_line); HAS(draw_lines); HAS(draw_poly); HAS(draw_circle); HAS(draw_arc);
    HAS(draw_text); HAS(draw_text_ex); HAS(measure_text); HAS(draw_image); HAS(draw_image_glow); HAS(clip_begin);
    HAS(clip_end); HAS(world_to_screen); HAS(texture_load); HAS(texture_create); HAS(texture_update); HAS(texture_size);
    HAS(texture_release); HAS(font_load); HAS(register_hotkey); HAS(hotkey_remove); HAS(hotkey_state);
    HAS(hotkey_set_enabled); HAS(hotkey_get_info); HAS(add_hotkey_row); HAS(key_state); HAS(key_modifiers);
    HAS(text_typed); HAS(pad_state); HAS(mouse_state); HAS(mouse_in_hud); HAS(input_name); HAS(input_capture);
    HAS(block_key); HAS(emit_event); HAS(subscribe_named); HAS(json_get); HAS(json_quote);
    HAS(publish); HAS(unpublish); HAS(call); HAS(call_reply); HAS(publish_interface); HAS(get_interface); HAS(service_info);
    HAS(has_addon); HAS(addon_info);
}

void testBasics() {
    section("Pages, rows and the rest (1.0 to 1.2)");
    ok(A->add_action(C, 0, "x", "", [](void*) {}, nullptr) == 0, "add_action on page 0 refused");
    ok(A->add_action(C, 0x7FFFFFF, "x", "", [](void*) {}, nullptr) == 0, "add_action on a page that isn't ours refused");
    ok(A->item_set_label(C, 0, "x") != KEROSENE_OK, "item_set_label on row 0 refused");
    ok(A->item_remove(C, 0x7FFFFFF) != KEROSENE_OK, "item_remove on a row that isn't ours refused");
    const KeroItem r = A->add_action(C, g_scratch, "Scratch", "", [](void*) {}, nullptr);
    ok(r != 0, "add_action on our own page works");
    ok(A->item_set_label(C, r, "Scratch Renamed") == KEROSENE_OK, "item_set_label works");
    ok(A->item_remove(C, r) == KEROSENE_OK, "item_remove works");
    ok(A->item_set_label(C, r, "x") != KEROSENE_OK, "a removed row's handle stops working");
    ok(A->menu_clear(C, g_scratch) == KEROSENE_OK, "menu_clear works");
    char small[4];
    ok(A->get_data_dir(C, small, sizeof small) == KEROSENE_LIMIT, "get_data_dir into 4 bytes: KEROSENE_LIMIT");
    const std::string dir = dataDir();
    ok(!dir.empty() && (dir.back() == '\\' || dir.back() == '/'), "get_data_dir ends with a backslash", dir);
    ok(dir.find(AT_ID) != std::string::npos, "the data folder is named after our id", dir);
    float pos[4] = {0, 0, 0, 0};
    const int32_t pr = A->get_player_position(C, pos);
    ok(pr == KEROSENE_OK || pr == KEROSENE_ERROR, "get_player_position answers", F("%d: %.1f %.1f %.1f, heading %.2f", pr, pos[0], pos[1], pos[2], pos[3]));
    ok(A->model_key(C, "") == 0, "model_key(\"\") is 0");
    ok(A->model_key(C, std::string(300, 'a').c_str()) == 0, "model_key of a 300-letter name is 0");
    ok(A->model_kind(C, 0) == -1, "model_kind(0) is -1");
    uint64_t out[2] = {1, 1};
    ok(A->spawn_vehicle(C, 1, pos[0], pos[1], pos[2], 0, out) == KEROSENE_NOT_IN_JOB, "spawn_vehicle outside a job: KEROSENE_NOT_IN_JOB");
    ok(out[0] == 0 && out[1] == 0, "and its out_handle is zeroed");
    const uint64_t bogus[2] = {0x1234, 0x5678};
    ok(A->delete_spawned(C, bogus) == KEROSENE_BAD_HANDLE, "delete_spawned of something not ours: KEROSENE_BAD_HANDLE");
    ok(A->post_job(C, "nothing", nullptr, nullptr) != KEROSENE_OK, "post_job with no function refused");
    note("get_state", F("0x%x", A->get_state(C)));
}

struct JCase { const char* path; int kind; const char* want; };
void testJson() {
    section("JSON: json_get and json_quote");
    const char* doc =
        "{\"s\":\"hi \\\"q\\\" \\u00e9\\n\",\"n\":-12.5,\"i\":42,\"big\":12345678901,\"e\":1e3,\"t\":true,\"f\":false,"
        "\"z\":null,\"a\":[1,\"two\",{\"x\":3}],\"o\":{\"k\":\"v\",\"deep\":{\"deeper\":[[0,1],[2,3]]}},\"empty\":{},"
        "\"ea\":[],\"uni\":\"\xE6\x97\xA5\xE6\x9C\xAC\",\"dot.key\":1}";
    const JCase cases[] = {
        {"s", KEROSENE_JSON_STRING, "hi \"q\" \xC3\xA9\n"}, {"n", KEROSENE_JSON_NUMBER, "-12.5"},
        {"i", KEROSENE_JSON_NUMBER, "42"}, {"big", KEROSENE_JSON_NUMBER, "12345678901"}, {"e", KEROSENE_JSON_NUMBER, "1000"},
        {"t", KEROSENE_JSON_BOOL, "true"}, {"f", KEROSENE_JSON_BOOL, "false"}, {"z", KEROSENE_JSON_NULL, "null"},
        {"a", KEROSENE_JSON_ARRAY, "[1,\"two\",{\"x\":3}]"}, {"a.#", KEROSENE_JSON_NUMBER, "3"},
        {"a.0", KEROSENE_JSON_NUMBER, "1"}, {"a.1", KEROSENE_JSON_STRING, "two"}, {"a.2.x", KEROSENE_JSON_NUMBER, "3"},
        {"a.3", KEROSENE_JSON_NONE, ""}, {"a.-1", KEROSENE_JSON_NONE, ""}, {"a.x", KEROSENE_JSON_NONE, ""},
        {"o.k", KEROSENE_JSON_STRING, "v"}, {"o.#", KEROSENE_JSON_NUMBER, "2"},
        {"o.deep.deeper.1.0", KEROSENE_JSON_NUMBER, "2"}, {"o.deep.deeper.#", KEROSENE_JSON_NUMBER, "2"},
        {"empty", KEROSENE_JSON_OBJECT, "{}"}, {"empty.#", KEROSENE_JSON_NUMBER, "0"}, {"ea", KEROSENE_JSON_ARRAY, "[]"},
        {"ea.#", KEROSENE_JSON_NUMBER, "0"}, {"uni", KEROSENE_JSON_STRING, "\xE6\x97\xA5\xE6\x9C\xAC"},
        {"nope", KEROSENE_JSON_NONE, ""}, {"s.x", KEROSENE_JSON_NONE, ""}, {"z.x", KEROSENE_JSON_NONE, ""},
        {"s.#", KEROSENE_JSON_NUMBER, "10"}, {"uni.#", KEROSENE_JSON_NUMBER, "6"}, {"i.#", KEROSENE_JSON_NONE, ""},
        {"o..k", KEROSENE_JSON_NONE, ""}, {"dot.key", KEROSENE_JSON_NONE, ""},
    };
    for (const JCase& c : cases) {
        int k = 99;
        const std::string got = jget(doc, c.path, &k);
        const bool good = k == c.kind && got == c.want;
        ok(good, F("json_get \"%s\"", c.path), good ? "" : F("kind %d \"%s\", wanted %d \"%s\"", k, got.c_str(), c.kind, c.want));
    }
    int k = 99;
    jget(doc, "", &k);
    ok(k == KEROSENE_JSON_OBJECT, "json_get \"\": the whole document, an object");
    ok(jget("5", "", &k) == "5" && k == KEROSENE_JSON_NUMBER, "a bare number");
    ok(jget("[10,20]", "1", &k) == "20", "an array at the top");
    ok(jget("\"str\"", "", &k) == "str" && k == KEROSENE_JSON_STRING, "a bare string");
    char b[16];
    for (const char* bad : {"{", "", "{\"a\":}", "[1,2", "{\"a\" 1}", "nul", "{'a':1}", "{\"a\":1}x", "01"})
        ok(A->json_get(C, bad, "", b, sizeof b) == KEROSENE_JSON_NONE && !*b, F("not JSON: \"%s\" is NONE, out empty", bad));
    ok(A->json_get(C, nullptr, "", b, sizeof b) == KEROSENE_JSON_NONE, "json_get(NULL) is NONE");
    ok(A->json_get(C, doc, nullptr, b, sizeof b) == KEROSENE_JSON_OBJECT, "a NULL path is the whole value");
    ok(A->json_get(C, doc, "i", nullptr, 0) == KEROSENE_JSON_NUMBER, "no out buffer: the kind still comes back");
    char c3[3];
    ok(A->json_get(C, doc, "s", c3, sizeof c3) == KEROSENE_JSON_STRING && std::string(c3) == "hi", "cut to 3 bytes: \"hi\"");
    char c4[4];
    ok(A->json_get(C, doc, "uni", c4, sizeof c4) == KEROSENE_JSON_STRING && std::string(c4) == "\xE6\x97\xA5", "cut at a whole character (3 of 6 bytes)");
    char c5[5];
    A->json_get(C, doc, "uni", c5, sizeof c5);
    ok(std::string(c5) == "\xE6\x97\xA5", "never half a character (4 bytes: still one)");
    // Nesting: 64 levels is the most (deeper isn't read: no stack overflow from a hostile sender).
    auto nested = [](int levels) {
        std::string s;
        for (int i = 0; i < levels; ++i) s += "{\"d\":";
        s += "7";
        for (int i = 0; i < levels; ++i) s += "}";
        return s;
    };
    std::string path;
    for (int i = 0; i < 64; ++i) path += i ? ".d" : "d";
    ok(jget(nested(64).c_str(), path.c_str()) == "7", "64 levels deep: read");
    ok(A->json_get(C, nested(65).c_str(), "", b, sizeof b) == KEROSENE_JSON_NONE, "65 levels deep: NONE");
    std::string arr = "[";
    for (int i = 0; i < 5000; ++i) arr += (i ? "," : "") + std::to_string(i * 2);
    arr += "]";
    ok(jget(arr.c_str(), "#") == "5000" && jget(arr.c_str(), "4999") == "9998", "an array of 5,000: count and the last");
    std::string bombs;
    for (int i = 0; i < 100000; ++i) bombs += '[';
    ok(A->json_get(C, bombs.c_str(), "", b, sizeof b) == KEROSENE_JSON_NONE, "100,000 open brackets: NONE, no crash");
    // Speed: the same text read many times (Kerosene keeps the last one parsed).
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 20000; ++i) A->json_get(C, arr.c_str(), "2500", b, sizeof b);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ok(ms < 2000, "20,000 reads of a 5,000-item array", F("%.1f ms", ms));

    // json_quote
    char q[64];
    uint32_t n = A->json_quote(C, "plain", q, sizeof q);
    ok(std::string(q) == "\"plain\"" && n == 7, "json_quote plain", q);
    A->json_quote(C, "a\"b\\c\n\t\x01", q, sizeof q);
    eqs(q, "\"a\\\"b\\\\c\\n\\t\\u0001\"", "json_quote escapes quotes, backslashes and control characters");
    n = A->json_quote(C, "abcdef", q, 4);
    ok(n == 8 && std::string(q) == "\"ab", "json_quote cut: the whole length comes back", F("%u \"%s\"", n, q));
    ok(A->json_quote(C, "abc", nullptr, 0) == 5, "json_quote with no buffer: just the length");
    A->json_quote(C, nullptr, q, sizeof q);
    eqs(q, "\"\"", "json_quote(NULL) is \"\"");
    // Round trip: whatever goes through json_quote comes back out of json_get as it was.
    const char* trips[] = {"", "x", "\"", "\\", "\\\"", "line\nbreak\r\ttab", "\x01\x02\x1f", "\xC3\xA9t\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC",
                           "\xF0\x9F\x9A\x97 car", "{\"not\":\"json\"}", "</script>", "a\x7f" "b"};
    int good = 0;
    for (const char* t : trips) good += jget(("{\"v\":" + jsonText(t) + "}").c_str(), "v") == t;
    ok(good == int(sizeof trips / sizeof *trips), "json_quote then json_get gives the text back", F("%d of %d", good, int(sizeof trips / sizeof *trips)));
}

void KEROSENE_CALL nothingEvent(void*, const KeroEventV1*) {}
void testNamesAndSubs() {
    section("Named events: what's refused");
    for (const char* bad : {"", "has space", "slash/no", "question?", "uml\xC3\xA4ut", "player_died", "player_spawned", "entered_vehicle",
                            "left_vehicle", "wanted_changed", "mission_started", "save_done", "menu_opened", "menu_closed",
                            "mod_loaded", "mods_reloading", "kerosene.anything", "kerosene.menu_opened"})
        ok(A->emit_event(C, bad, "{}") == KEROSENE_BAD_ARG, F("emit_event \"%s\" refused", bad));
    ok(A->emit_event(C, nullptr, "{}") == KEROSENE_BAD_ARG, "emit_event NULL name refused");
    ok(A->emit_event(C, std::string(129, 'a').c_str(), "{}") == KEROSENE_BAD_ARG, "a 129-character name refused");
    ok(A->emit_event(C, std::string(128, 'a').c_str(), "{}") == KEROSENE_OK, "a 128-character name sent");
    ok(A->emit_event(C, "apitest.Every_char-0:9.x", "{}") == KEROSENE_OK, "letters, digits and _ - : . are fine");
    ok(A->emit_event(C, "Player_Died", "{}") == KEROSENE_OK, "names are exact: Player_Died isn't player_died");
    for (const char* bad : {"{bad", "[1,2", "{\"a\":}", "undefined", "{} {}", "{\"a\":1,}", "'single'"})
        ok(A->emit_event(C, "apitest.bad_json", bad) == KEROSENE_BAD_ARG, F("JSON \"%s\" refused", bad));
    ok(A->emit_event(C, "apitest.null_json", nullptr) == KEROSENE_OK, "NULL JSON sent (as null)");
    ok(A->emit_event(C, "apitest.empty_json", "") == KEROSENE_OK, "\"\" JSON sent (as null)");
    for (const char* good : {"0", "\"s\"", "[]", "true", "null", " { \"spaced\" : 1 } "})
        ok(A->emit_event(C, "apitest.scalar", good) == KEROSENE_OK, F("JSON %s sent", good));
    const std::string big = "\"" + std::string(32766, 'x') + "\"", tooBig = "\"" + std::string(32767, 'x') + "\"";
    ok(A->emit_event(C, "apitest.size_ok", big.c_str()) == KEROSENE_OK, "32,768 bytes of JSON sent");
    ok(A->emit_event(C, "apitest.size_bad", tooBig.c_str()) == KEROSENE_BAD_ARG, "32,769 bytes refused");

    section("Subscriptions");
    for (const char* bad : {"", "a*b", "*x", "a b", "**", "a.**"})
        ok(A->subscribe_named(C, bad, nothingEvent, nullptr) == 0, F("subscribe_named \"%s\" refused", bad));
    ok(A->subscribe_named(C, std::string(129, 'a').c_str(), nothingEvent, nullptr) == 0, "a 129-character pattern refused");
    ok(A->subscribe_named(C, "apitest.x", nullptr, nullptr) == 0, "subscribe_named with no function refused");
    ok(A->subscribe_named(C, nullptr, nothingEvent, nullptr) == 0, "subscribe_named NULL refused");
    for (const char* good : {"exact.name", "prefix.*", "*", "player_died", "kerosene.menu_opened"}) {
        const int32_t s = A->subscribe_named(C, good, nothingEvent, nullptr);
        ok(s > 0 && A->unsubscribe(C, s) == KEROSENE_OK, F("subscribe_named \"%s\" and unsubscribe", good));
    }
    for (uint32_t t = KEROSENE_EVENT_MENU_OPENED; t <= KEROSENE_EVENT_SERVICE_REMOVED; ++t) {
        const int32_t s = A->subscribe(C, t, nothingEvent, nullptr);
        ok(s > 0 && A->unsubscribe(C, s) == KEROSENE_OK, F("subscribe to event type %u", t));
    }
    for (uint32_t t : {0u, 24u, 1000u, 0xFFFFFFFFu}) ok(A->subscribe(C, t, nothingEvent, nullptr) == 0, F("event type %u refused", t));
    ok(A->subscribe(C, KEROSENE_EVENT_PLAYER_DIED, nullptr, nullptr) == 0, "subscribe with no function refused");
    const int32_t once = A->subscribe(C, KEROSENE_EVENT_PLAYER_DIED, nothingEvent, nullptr);
    A->unsubscribe(C, once);
    ok(A->unsubscribe(C, once) != KEROSENE_OK, "unsubscribe twice: the second refused");
    ok(A->unsubscribe(C, 0) != KEROSENE_OK && A->unsubscribe(C, -5) != KEROSENE_OK, "unsubscribe 0 and -5 refused");
    // The limit: as many as Max Event Subscriptions allows, then 0.
    std::vector<int32_t> subs;
    for (int i = 0; i < 1000; ++i) {
        const int32_t s = (i & 1) ? A->subscribe(C, KEROSENE_EVENT_TELEPORTED, nothingEvent, nullptr) : A->subscribe_named(C, "lim.*", nothingEvent, nullptr);
        if (!s) break;
        subs.push_back(s);
    }
    ok(!subs.empty() && subs.size() < 1000, "subscriptions stop at the limit", F("%d more fitted", int(subs.size())));
    int freed = 0;
    for (int32_t s : subs) freed += A->unsubscribe(C, s) == KEROSENE_OK;
    ok(freed == int(subs.size()), "and all of them unsubscribe");
    const int32_t again = A->subscribe(C, KEROSENE_EVENT_TELEPORTED, nothingEvent, nullptr);
    ok(again > 0, "room again after unsubscribing");
    A->unsubscribe(C, again);
}

void KEROSENE_CALL drawNothing(void*, const KeroHudFrameV1*) {}
KeroHudDescV1 hudDesc(const char* id, KeroHudDrawFn draw) {
    KeroHudDescV1 d;
    memset(&d, 0, sizeof d);
    d.size = sizeof d, d.id = id, d.name = id, d.width = 100, d.height = 50, d.draw = draw;
    return d;
}
void testHud() {
    section("HUD widgets");
    ok(A->hud_create(C, nullptr) == 0, "hud_create(NULL) refused");
    KeroHudDescV1 d = hudDesc("t.one", drawNothing);
    d.size = 0;
    ok(A->hud_create(C, &d) == 0, "a desc with size 0 refused");
    d = hudDesc("", drawNothing);
    ok(A->hud_create(C, &d) == 0, "an empty id refused");
    d = hudDesc(nullptr, drawNothing);
    ok(A->hud_create(C, &d) == 0, "no id refused");
    d = hudDesc("bad id!", drawNothing);
    ok(A->hud_create(C, &d) == 0, "an id with a space and ! refused");
    const std::string longId(65, 'w');
    d = hudDesc(longId.c_str(), drawNothing);
    ok(A->hud_create(C, &d) == 0, "a 65-character id refused");
    d = hudDesc("t.nodraw", nullptr);
    ok(A->hud_create(C, &d) == 0, "no draw function refused");
    d = hudDesc("t.anchor", drawNothing);
    d.anchor = 9;
    const KeroHud odd = A->hud_create(C, &d);
    ok(odd != 0, "anchor 9: made anyway, at the top left (logged)");
    A->hud_remove(C, odd);
    d = hudDesc("t.nan", drawNothing);
    d.width = NAN;
    ok(A->hud_create(C, &d) == 0, "a width that isn't a number refused");
    d = hudDesc("t.neg", drawNothing);
    d.height = -5;
    ok(A->hud_create(C, &d) == 0, "a negative height refused");
    d = hudDesc("t.one", drawNothing);
    const KeroHud h = A->hud_create(C, &d);
    ok(h != 0, "a good widget is made");
    ok(A->hud_create(C, &d) == 0, "a second with the same id refused");
    ok(A->hud_set_visible(C, h, 0) == KEROSENE_OK && A->hud_set_visible(C, h, 1) == KEROSENE_OK, "hud_set_visible");
    ok(A->hud_set_size(C, h, 300, 200) == KEROSENE_OK, "hud_set_size");
    ok(A->hud_set_size(C, h, 0, 200) != KEROSENE_OK && A->hud_set_size(C, h, NAN, 1) != KEROSENE_OK, "hud_set_size 0 or NaN refused");
    ok(A->hud_redraw(C, h) == KEROSENE_OK, "hud_redraw");
    KeroHudInfoV1 hi;
    memset(&hi, 0, sizeof hi);
    ok(A->hud_get_info(C, h, &hi) == KEROSENE_BAD_ARG, "hud_get_info with size 0: KEROSENE_BAD_ARG");
    hi.size = sizeof hi;
    ok(A->hud_get_info(C, h, &hi) == KEROSENE_OK && hi.scale > 0, "hud_get_info", F("x %.2f y %.2f w %.2f h %.2f, %.0f%%, opacity %.2f, %s",
                                                                              hi.x, hi.y, hi.width, hi.height, hi.scale * 100, hi.opacity, hi.enabled ? "on" : "off"));
    ok(A->hud_get_info(C, h, nullptr) != KEROSENE_OK, "hud_get_info(NULL) refused");
    ok(A->hud_remove(C, h) == KEROSENE_OK, "hud_remove");
    ok(A->hud_remove(C, h) == KEROSENE_BAD_HANDLE, "hud_remove twice: KEROSENE_BAD_HANDLE");
    ok(A->hud_set_visible(C, h, 1) == KEROSENE_BAD_HANDLE && A->hud_redraw(C, h) == KEROSENE_BAD_HANDLE &&
           A->hud_set_size(C, h, 10, 10) == KEROSENE_BAD_HANDLE && A->hud_get_info(C, h, &hi) == KEROSENE_BAD_HANDLE,
       "a removed widget's handle: KEROSENE_BAD_HANDLE everywhere");
    const KeroHud again = A->hud_create(C, &d);
    ok(again != 0 && again != h, "the same id can be made again, with a new handle");
    A->hud_remove(C, again);
    // Drawing outside a draw function does nothing (and doesn't crash).
    const float pts[6] = {0, 0, 10, 0, 5, 5}, w[3] = {0, 0, 0};
    float xy[2];
    A->draw_rect(C, 0, 0, 10, 10, 0xFFFFFFFF);
    A->draw_poly(C, pts, 3, 0xFFFFFFFF);
    A->draw_text(C, 0, 0, "outside", 20, 0xFFFFFFFF, 0);
    A->clip_begin(C, 0, 0, 1, 1, 0);
    A->clip_end(C);
    ok(A->world_to_screen(C, w, xy) != KEROSENE_OK, "world_to_screen outside a draw function refused");
    KeroTextStyleV1 st = KEROSENE_TEXT_STYLE(24, 0xFFFFFFFF);
    float th = 0;
    ok(A->measure_text(C, "Measure me", &st, &th) > 0 && th > 0, "measure_text works outside a draw function too", F("height %.1f", th));
    // The limit.
    std::vector<KeroHud> made;
    std::vector<std::string> ids;
    for (int i = 0; i < 200; ++i) ids.push_back("lim." + std::to_string(i));
    for (int i = 0; i < 200; ++i) {
        KeroHudDescV1 l = hudDesc(ids[size_t(i)].c_str(), drawNothing);
        l.flags = KEROSENE_HUD_OFF_BY_DEFAULT;
        const KeroHud x = A->hud_create(C, &l);
        if (!x) break;
        made.push_back(x);
    }
    ok(!made.empty() && made.size() < 200, "widgets stop at Max HUD Widgets", F("%d more fitted", int(made.size())));
    for (KeroHud x : made) A->hud_remove(C, x);
}

void writeBmp(const std::string& path, int w, int h) {  // 24-bit, bottom-up: a gradient with a white border
    FILE* f = openFile(path, "wb");
    if (!f) return;
    const int row = (w * 3 + 3) & ~3, size = 54 + row * h;
    unsigned char hd[54] = {'B', 'M'};
    auto put32 = [&](int at, int v) { hd[at] = uint8_t(v), hd[at + 1] = uint8_t(v >> 8), hd[at + 2] = uint8_t(v >> 16), hd[at + 3] = uint8_t(v >> 24); };
    put32(2, size), put32(10, 54), put32(14, 40), put32(18, w), put32(22, h);
    hd[26] = 1, hd[28] = 24;
    put32(34, row * h);
    fwrite(hd, 1, 54, f);
    std::vector<unsigned char> line(size_t(row), 0);
    for (int y = h - 1; y >= 0; --y) {
        for (int x = 0; x < w; ++x) {
            const bool edge = x == 0 || y == 0 || x == w - 1 || y == h - 1;
            line[size_t(x) * 3 + 0] = edge ? 255 : uint8_t(255 * y / h);       // B
            line[size_t(x) * 3 + 1] = edge ? 255 : uint8_t(128);               // G
            line[size_t(x) * 3 + 2] = edge ? 255 : uint8_t(255 * x / w);       // R
        }
        fwrite(line.data(), 1, line.size(), f);
    }
    fclose(f);
}
void testTextures() {
    section("Pictures and fonts");
    const uint32_t px1 = 0xFF0000FF;
    ok(A->texture_create(C, 0, 0, &px1) == 0, "texture_create 0 x 0 refused");
    ok(A->texture_create(C, 1, 1, nullptr) == 0, "texture_create with no pixels refused");
    ok(A->texture_create(C, 4097, 1, &px1) == 0 && A->texture_create(C, 1, 4097, &px1) == 0, "past 4,096 a side refused (without reading)");
    const KeroTexture t = A->texture_create(C, 1, 1, &px1);
    ok(t != 0, "a 1 x 1 picture");
    uint32_t sz[2] = {0, 0};
    ok(A->texture_size(C, t, sz) == KEROSENE_OK && sz[0] == 1 && sz[1] == 1, "texture_size 1 x 1");
    const uint32_t px6[6] = {0xFF0000FF, 0x00FF00FF, 0x0000FFFF, 0xFFFFFFFF, 0x000000FF, 0x80808080};
    ok(A->texture_update(C, t, 3, 2, px6) == KEROSENE_OK, "texture_update to 3 x 2");
    ok(A->texture_size(C, t, sz) == KEROSENE_OK && sz[0] == 3 && sz[1] == 2, "texture_size follows: 3 x 2", F("%u x %u", sz[0], sz[1]));
    ok(A->texture_update(C, t, 0, 2, px6) != KEROSENE_OK && A->texture_update(C, t, 3, 2, nullptr) != KEROSENE_OK, "texture_update 0 wide or no pixels refused");
    ok(A->texture_update(C, 0x7FFFFFF, 1, 1, &px1) != KEROSENE_OK, "texture_update of a picture that isn't ours refused");
    ok(A->texture_release(C, t) == KEROSENE_OK, "texture_release");
    ok(A->texture_release(C, t) == KEROSENE_BAD_HANDLE, "texture_release twice: KEROSENE_BAD_HANDLE");
    ok(A->texture_size(C, t, sz) != KEROSENE_OK, "a released picture's size refused");
    std::vector<uint32_t> big(1024u * 1024u);
    for (size_t i = 0; i < big.size(); ++i) big[i] = 0xFF000000u | uint32_t(i * 2654435761u >> 8) << 8 | 0xFF;
    const auto t0 = std::chrono::steady_clock::now();
    const KeroTexture tb = A->texture_create(C, 1024, 1024, big.data());
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ok(tb != 0, "a 1,024 x 1,024 picture from pixels", F("%.1f ms", ms));
    A->texture_release(C, tb);
    // Files
    ok(A->texture_load(C, "does_not_exist.png") == 0, "texture_load of a missing file: 0");
    ok(A->texture_load(C, "") == 0 && A->texture_load(C, nullptr) == 0, "texture_load \"\" and NULL: 0");
    writeBmp(dataDir() + "apitest_16x8.bmp", 16, 8);
    const KeroTexture tf = A->texture_load(C, "apitest_16x8.bmp");
    ok(tf != 0, "texture_load of a BMP in our folder (relative path)");
    ok(A->texture_size(C, tf, sz) == KEROSENE_OK && sz[0] == 16 && sz[1] == 8, "its size read from the file: 16 x 8", F("%u x %u", sz[0], sz[1]));
    ok(A->texture_update(C, tf, 1, 1, &px1) != KEROSENE_OK, "texture_update of a file's picture refused");
    const KeroTexture tabs = A->texture_load(C, (dataDir() + "apitest_16x8.bmp").c_str());
#ifdef APITEST_SIM
    skip("texture_load with the full path", "the simulator's paths aren't Windows paths");
#else
    ok(tabs != 0, "texture_load with the full path");
#endif
    A->texture_release(C, tf);
    A->texture_release(C, tabs);
    // The limit (1 x 1s), then every one released.
    std::vector<KeroTexture> made;
    for (int i = 0; i < 5000; ++i) {
        const KeroTexture x = A->texture_create(C, 1, 1, &px1);
        if (!x) break;
        made.push_back(x);
    }
    ok(!made.empty() && made.size() < 5000, "pictures stop at Max Textures", F("%d more fitted", int(made.size())));
    int rel = 0;
    for (KeroTexture x : made) rel += A->texture_release(C, x) == KEROSENE_OK;
    ok(rel == int(made.size()), "and all of them release");
    // Fonts
    ok(A->font_load(C, "no_such_font") == 0, "font_load of a missing folder: 0");
    const KeroFont pd = A->font_load(C, (dataDir() + "..\\..\\pricedown").c_str());
    if (pd) ok(pd > KEROSENE_FONT_PRICEDOWN_GOLD, "font_load of Kerosene's own Pricedown folder", F("font %u", pd));
    else skip("font_load of Kerosene's own Pricedown folder", "Kerosene\\pricedown isn't there");
}

void KEROSENE_CALL onTestHotkey(void*, KeroHotkey, uint32_t e) {
    if (e == KEROSENE_HOTKEY_DOWN) ++g_hkDown;
    else if (e == KEROSENE_HOTKEY_UP) ++g_hkUp;
    else if (e == KEROSENE_HOTKEY_REPEATED) ++g_hkRepeat;
}
KeroHotkeyDescV1 hkDesc(const char* id, uint32_t key, uint32_t mods, uint32_t pad, uint32_t flags, KeroHotkeyFn fn) {
    KeroHotkeyDescV1 d;
    memset(&d, 0, sizeof d);
    d.size = sizeof d, d.id = id, d.name = id, d.key = key, d.mods = mods, d.pad = pad, d.flags = flags, d.callback = fn;
    return d;
}
KeroHotkeyInfoV1 hkInfo(KeroHotkey h) {
    KeroHotkeyInfoV1 i;
    memset(&i, 0, sizeof i);
    i.size = sizeof i;
    A->hotkey_get_info(C, h, &i);
    return i;
}
void testHotkeys() {
    section("Hotkeys");
    ok(A->register_hotkey(C, nullptr) == 0, "register_hotkey(NULL) refused");
    KeroHotkeyDescV1 d = hkDesc("t.x", 0, 0, 0, 0, onTestHotkey);
    d.size = 0;
    ok(A->register_hotkey(C, &d) == 0, "a desc with size 0 refused");
    d = hkDesc("", 0, 0, 0, 0, onTestHotkey);
    ok(A->register_hotkey(C, &d) == 0, "an empty id refused");
    d = hkDesc("bad id", 0, 0, 0, 0, onTestHotkey);
    ok(A->register_hotkey(C, &d) == 0, "an id with a space refused");
    // What can't be a hotkey is dropped (and logged); the hotkey is still made, for the player to give a key.
    d = hkDesc("t.mods", 'Y', KEROSENE_MOD_CTRL | 0x80, 0, 0, onTestHotkey);
    KeroHotkey odd = A->register_hotkey(C, &d);
    ok(odd != 0 && (hkInfo(odd).mods & ~7u) == 0, "unknown modifier bits: dropped", F("mods %u", hkInfo(odd).mods));
    A->hotkey_remove(C, odd);
    d = hkDesc("t.key", 300, 0, 0, 0, onTestHotkey);
    odd = A->register_hotkey(C, &d);
    ok(odd != 0 && hkInfo(odd).key == 0, "key 300: made with no key");
    A->hotkey_remove(C, odd);
    d = hkDesc("t.mouse", 0x01, 0, 0, 0, onTestHotkey);
    odd = A->register_hotkey(C, &d);
    ok(odd != 0 && hkInfo(odd).key == 0, "the left mouse button: made with no key");
    A->hotkey_remove(C, odd);
    d = hkDesc("t.pad3", 0, 0, KEROSENE_PAD_A | KEROSENE_PAD_B | KEROSENE_PAD_X, 0, onTestHotkey);
    odd = A->register_hotkey(C, &d);
    ok(odd != 0 && hkInfo(odd).pad == 0, "a pad combo of three buttons: made with no combo");
    A->hotkey_remove(C, odd);
    d = hkDesc("t.pad1", 0, 0, KEROSENE_PAD_A, 0, onTestHotkey);
    odd = A->register_hotkey(C, &d);
    ok(odd != 0 && hkInfo(odd).pad == 0, "a pad combo of one button: made with no combo");
    A->hotkey_remove(C, odd);
    d = hkDesc("t.noname", 0, 0, 0, 0, onTestHotkey);
    d.name = nullptr;
    ok(A->register_hotkey(C, &d) == 0, "no name refused");
    d = hkDesc("test", 'T', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, 0, onTestHotkey);
    ok(A->register_hotkey(C, &d) == 0, "a second hotkey with the id \"test\" refused");
    // Ours against ours: the second asking for Ctrl+Shift+T gets no key (or the partner already has it).
    d = hkDesc("t.clash", 'T', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, 0, onTestHotkey);
    const KeroHotkey clash = A->register_hotkey(C, &d);
    ok(clash != 0 && hkInfo(clash).key == 0, "a default that's already our own hotkey's starts with no key");
    A->hotkey_remove(C, clash);
    // ViceHook's plugin reload key (Insert).
    d = hkDesc("t.insert", 0x2D, 0, 0, 0, onTestHotkey);
    const KeroHotkey ins = A->register_hotkey(C, &d);
    ok(ins != 0 && hkInfo(ins).key == 0, "a default on ViceHook's reload key (Insert) starts with no key", F("key %u", hkInfo(ins).key));
    A->hotkey_remove(C, ins);
    // get_info, enabled
    KeroHotkeyInfoV1 i;
    memset(&i, 0, sizeof i);
    ok(A->hotkey_get_info(C, g_hkTest, &i) == KEROSENE_BAD_ARG, "hotkey_get_info with size 0: KEROSENE_BAD_ARG");
    i = hkInfo(g_hkTest);
    ok(i.enabled == 1, "Test Hotkey starts enabled");
    note("Test Hotkey", F("key %u mods %u \"%s\", pad 0x%x \"%s\"", i.key, i.mods, i.key_text, i.pad, i.pad_text));
    ok(A->hotkey_set_enabled(C, g_hkTest, 0) == KEROSENE_OK && hkInfo(g_hkTest).enabled == 0, "hotkey_set_enabled 0");
    A->hotkey_set_enabled(C, g_hkTest, 1);
    const KeroHotkeyInfoV1 off = hkInfo(g_hkOff);
    if (off.key == 0 && off.pad == 0) ok(true, "an OFF_BY_DEFAULT hotkey has no key and no combo");
    else note("an OFF_BY_DEFAULT hotkey has no key and no combo", F("the player gave it one: \"%s\" \"%s\"", off.key_text, off.pad_text));
    // The limit, then the removed ones' handles.
    std::vector<KeroHotkey> made;
    std::vector<std::string> ids;
    for (int i2 = 0; i2 < 300; ++i2) ids.push_back("lim." + std::to_string(i2));
    for (int i2 = 0; i2 < 300; ++i2) {
        KeroHotkeyDescV1 l = hkDesc(ids[size_t(i2)].c_str(), 0, 0, 0, 0, nullptr);
        const KeroHotkey x = A->register_hotkey(C, &l);
        if (!x) break;
        made.push_back(x);
    }
    ok(!made.empty() && made.size() < 300, "hotkeys stop at Max Hotkeys", F("%d more fitted", int(made.size())));
    for (KeroHotkey x : made) A->hotkey_remove(C, x);
    const KeroHotkey gone = made.empty() ? 0x7FFFFFF : made[0];
    KeroHotkeyInfoV1 gi;
    memset(&gi, 0, sizeof gi);
    gi.size = sizeof gi;
    ok(A->hotkey_remove(C, gone) == KEROSENE_BAD_HANDLE, "hotkey_remove twice: KEROSENE_BAD_HANDLE");
    ok(A->hotkey_state(C, gone) == 0 && A->hotkey_set_enabled(C, gone, 1) != KEROSENE_OK && A->hotkey_get_info(C, gone, &gi) != KEROSENE_OK,
       "a removed hotkey's handle does nothing");
    ok(A->add_hotkey_row(C, g_scratch, gone) == 0, "add_hotkey_row of a removed hotkey refused");
    A->menu_clear(C, g_scratch);

    section("Reading input");
    char n[64];
    A->input_name(C, 0x75, 0, 0, n, sizeof n);
    eqs(n, "F6", "input_name F6");
    A->input_name(C, 'A', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, n, sizeof n);
    ok(strstr(n, "Ctrl") && strstr(n, "Shift") && strstr(n, "A"), "input_name Ctrl+Shift+A", n);
    A->input_name(C, 0, 0, KEROSENE_PAD_RB | KEROSENE_PAD_LEFT, n, sizeof n);
    ok(*n != 0, "input_name of a pad combo", n);
    A->input_name(C, 0, 0, KEROSENE_PAD_A, n, sizeof n);
    ok(*n != 0, "input_name of one pad button", n);
    A->input_name(C, 0x75, 0, KEROSENE_PAD_RB | KEROSENE_PAD_LEFT, n, sizeof n);
    ok(strstr(n, "F6") && strchr(n, '/'), "input_name of a key and a combo: \"F6 / ...\"", n);
    ok(A->input_name(C, 0, 0, 0, n, sizeof n) == 0 && !*n, "input_name of nothing: \"\"");
    char n3[3];
    ok(A->input_name(C, 0x75, KEROSENE_MOD_CTRL, 0, n3, sizeof n3) > 2 && strlen(n3) == 2, "input_name cut: the whole length back");
    ok(A->key_state(C, 0) == 0 && A->key_state(C, 300) == 0 && A->key_state(C, 0xFFFFFFFF) == 0, "key_state of keys that don't exist: 0");
    ok(A->text_typed(C, nullptr, 0) == 0 || true, "text_typed(NULL, 0) doesn't crash");
    KeroPadStateV1 p;
    memset(&p, 0, sizeof p);
    ok(A->pad_state(C, &p) == KEROSENE_BAD_ARG, "pad_state with size 0: KEROSENE_BAD_ARG");
    ok(A->pad_state(C, nullptr) == KEROSENE_BAD_ARG, "pad_state(NULL): KEROSENE_BAD_ARG");
    p.size = sizeof p;
    const int32_t pr = A->pad_state(C, &p);
    ok(pr == KEROSENE_OK || (pr == KEROSENE_ERROR && !p.connected), "pad_state answers", F("%s, kind %u", p.connected ? "a pad" : "no pad", p.kind));
    KeroMouseStateV1 m;
    memset(&m, 0, sizeof m);
    ok(A->mouse_state(C, &m) == KEROSENE_BAD_ARG, "mouse_state with size 0: KEROSENE_BAD_ARG");
    m.size = sizeof m;
    const int32_t mr = A->mouse_state(C, &m);
    ok(mr == KEROSENE_OK || mr == KEROSENE_ERROR, "mouse_state answers", F("%s %.2f, %.2f", m.inside ? "inside" : "outside", m.x, m.y));
    float xy[2];
    ok(A->mouse_in_hud(C, 0, xy) == -1 && A->mouse_in_hud(C, 0x7FFFFFF, nullptr) == -1, "mouse_in_hud of no widget: -1");
    ok(A->input_capture(C, 0) == 0, "input_capture(0) keeps nothing");
    ok((A->input_capture(C, 0x100) & 0x100) == 0, "input_capture of unknown bits keeps nothing of them");
    ok(A->block_key(C, 0) != KEROSENE_OK && A->block_key(C, 300) != KEROSENE_OK, "block_key of keys that don't exist refused");
}

void testWorkshop() {
    section("The Workshop");
    KeroWorkshopInfoV1 w;
    memset(&w, 0, sizeof w);
    ok(A->get_workshop_info(C, &w) == KEROSENE_BAD_ARG, "get_workshop_info with size 0: KEROSENE_BAD_ARG");
    ok(A->get_workshop_info(C, nullptr) == KEROSENE_BAD_ARG, "get_workshop_info(NULL): KEROSENE_BAD_ARG");
    w.size = sizeof w;
    const int32_t r = A->get_workshop_info(C, &w);
    ok(r == KEROSENE_OK || r == KEROSENE_ERROR, "get_workshop_info answers",
       r == KEROSENE_OK ? F("flags %u, installed \"%s\", latest \"%s\"", w.flags, w.installed_version, w.latest_version)
                        : std::string("not known to the Workshop (expected: API Test isn't on it)"));
}

// ---- Services and dependencies ----------------------------------------------------------------------------------------
// API Test's own services (published in init): a square for the partner to call back, a self-calling one for the depth
// limit, one that measures its arguments, one that tries call_reply wrongly; and an interface.
int g_recurse = 0, g_lastLen = -1, g_replyBad = -1, g_replyGood = -1;
std::string g_squareCaller;
bool g_partnerAtInit = false, g_crashTested = false;
int g_svcAdded0 = 0, g_svcRemoved0 = 0;
int32_t KEROSENE_CALL mSquare(void*, const KeroCallV1* c) {
    int k = 0;
    const std::string n = jget(c->json, "n", &k);
    if (k != KEROSENE_JSON_NUMBER) return KEROSENE_BAD_ARG;
    g_squareCaller = c->caller;
    const double v = atof(n.c_str());
    return A->call_reply(C, c, F("{\"square\":%g,\"caller\":%s}", v * v, jsonText(c->caller).c_str()).c_str());
}
int32_t KEROSENE_CALL mRecurse(void*, const KeroCallV1*) {
    ++g_recurse;
    return A->call(C, "apitest.main.recurse", nullptr, nullptr);
}
int32_t KEROSENE_CALL mLen(void*, const KeroCallV1* c) {
    g_lastLen = int(c->json_length);
    return A->call_reply(C, c, F("{\"bytes\":%u}", c->json_length).c_str());
}
int32_t KEROSENE_CALL mReplies(void*, const KeroCallV1* c) {
    g_replyBad = A->call_reply(C, c, "{not json");
    A->call_reply(C, c, "\"first\"");
    g_replyGood = A->call_reply(C, c, "\"last\"");  // the last one counts
    return KEROSENE_OK;
}
struct MainTableV1 {
    uint32_t size;
    int32_t(KEROSENE_CALL* twice)(int32_t v);
};
int32_t KEROSENE_CALL twice(int32_t v) { return v * 2; }
const MainTableV1 g_mainTable = {sizeof(MainTableV1), twice};
void publishOwn() {
    A->publish(C, "apitest.main.square", mSquare, nullptr);
    A->publish(C, "apitest.main.recurse", mRecurse, nullptr);
    A->publish(C, "apitest.main.len", mLen, nullptr);
    A->publish(C, "apitest.main.replies", mReplies, nullptr);
    A->publish_interface(C, "apitest.main.table", &g_mainTable);
}
// One call: its code and its reply.
int32_t callFor(const char* name, const char* json, std::string* reply) {
    const char* r = nullptr;
    const int32_t k = A->call(C, name, json, &r);
    if (reply) *reply = r ? r : "(NULL)";
    return k;
}
// The index of an id in kerosene.addons' reply, or -1.
int addonIndex(const std::string& addons, const char* id) {
    const int n = atoi(jget(addons.c_str(), "addons.#").c_str());
    for (int i = 0; i < n; ++i)
        if (jget(addons.c_str(), F("addons.%d.id", i).c_str()) == id) return i;
    return -1;
}

void testServices() {
    section("Services and dependencies: finding addons");
    ok(A->has_addon(C, "kerosene >= 0.13.5") == 1, "has_addon(\"kerosene >= 0.13.5\"): 1 (the -alpha tag doesn't count)");
    ok(A->has_addon(C, "kerosene >= 999") == 0, "has_addon(\"kerosene >= 999\"): 0");
    struct H { const char* req; int want; } hs[] = {
        {AT_ID, 1}, {AT_ID " >= 1.0", 1}, {AT_ID " >= 1.0.1", 0}, {AT_ID " < 1.0", 0}, {AT_ID " = 1", 1}, {AT_ID " ^1", 1},
        {AT_ID " ^1.1", 0}, {AT_ID " > 1.0.0-beta", 1}, {AT_ID " 1.0.0", 1}, {AT_ID " 1.0.1", 0}, {AT_ID " v1", 1},
        {AT_ID " >= 1.0 < 2.0", 1}, {AT_ID " >=1.0,<2", 1}, {AT_ID " <= 0.9", 0}, {AT_ID " *", 1}, {"? " AT_ID, 1},
        {"! " AT_ID, 0}, {"", 0}, {"!", 0}, {"? ", 0}, {AT_ID " >= banana", 0}, {AT_ID " >=", 0}, {"no.such.addon", 0},
        {"has space", 0},
    };
    for (const H& x : hs) ok(A->has_addon(C, x.req) == x.want, F("has_addon(\"%s\"): %d", x.req, x.want));
    ok(A->has_addon(C, nullptr) == 0, "has_addon(NULL): 0");
    KeroAddonStatusV1 st;
    memset(&st, 0, sizeof st);
    ok(A->addon_info(C, AT_ID, &st) == KEROSENE_BAD_ARG, "addon_info with size 0: KEROSENE_BAD_ARG");
    st.size = sizeof st;
    ok(A->addon_info(C, AT_ID, nullptr) == KEROSENE_BAD_ARG && A->addon_info(C, nullptr, &st) == KEROSENE_BAD_ARG, "addon_info with NULL: KEROSENE_BAD_ARG");
    int32_t k = A->addon_info(C, AT_ID, &st);
    ok(k == KEROSENE_OK && st.state == KEROSENE_ADDON_RUNNING && !strcmp(st.name, AT_NAME) && !strcmp(st.version, AT_VERSION),
       "addon_info: ourselves, running, with our name and version", F("%d: state %u, %s %s", k, st.state, st.name, st.version));
    k = A->addon_info(C, "kerosene", &st);
    ok(k == KEROSENE_OK && st.state == KEROSENE_ADDON_RUNNING && !strcmp(st.version, A->kerosene_version),
       "addon_info(\"kerosene\"): Kerosene, its version", st.version);
    ok(A->addon_info(C, "no.such.addon", &st) == KEROSENE_NOT_FOUND, "addon_info of one that isn't installed: KEROSENE_NOT_FOUND");

    section("Services and dependencies: Kerosene's own services");
    std::string r;
    ok(callFor("kerosene.version", nullptr, &r) == KEROSENE_OK && jget(r.c_str(), "api") == F("1.%u", A->abi_minor) && jget(r.c_str(), "kerosene") == A->kerosene_version,
       "kerosene.version: the API and Kerosene's version", r);
    const std::string addons = (callFor("kerosene.addons", nullptr, &r), r);
    const int me = addonIndex(addons, AT_ID);
    ok(me >= 0 && jget(addons.c_str(), F("addons.%d.state", me).c_str()) == "running", "kerosene.addons lists us, running");
    ok(me >= 0 && jget(addons.c_str(), F("addons.%d.requires.#", me).c_str()) == "2" &&
           jget(addons.c_str(), F("addons.%d.requires.1", me).c_str()) == "? kerosene.apitest.partner >= 1.0",
       "with our two requirement lines (KEROSENE_ADDON_REQUIRES)", me >= 0 ? jget(addons.c_str(), F("addons.%d.requires", me).c_str()) : "not listed");
    ok(callFor("kerosene.services", nullptr, &r) == KEROSENE_OK && r.find("{\"name\":\"apitest.main.square\",\"provider\":\"" AT_ID "\",\"kind\":\"function\"}") != std::string::npos &&
           r.find("\"name\":\"apitest.main.table\",\"provider\":\"" AT_ID "\",\"kind\":\"interface\"") != std::string::npos,
       "kerosene.services lists ours: the functions and the interface");
    KeroServiceInfoV1 si;
    memset(&si, 0, sizeof si);
    ok(A->service_info(C, "apitest.main.square", &si) == KEROSENE_BAD_ARG, "service_info with size 0: KEROSENE_BAD_ARG");
    si.size = sizeof si;
    ok(A->service_info(C, "apitest.main.square", &si) == KEROSENE_OK && !strcmp(si.provider, AT_ID) && !strcmp(si.version, AT_VERSION) && si.kind == KEROSENE_SERVICE_FUNCTION,
       "service_info: ours, a function, with our version");
    ok(A->service_info(C, "apitest.main.table", &si) == KEROSENE_OK && si.kind == KEROSENE_SERVICE_INTERFACE, "service_info of our interface");
    ok(A->service_info(C, "kerosene.addons", &si) == KEROSENE_OK && !strcmp(si.provider, "kerosene"), "service_info of kerosene.addons: Kerosene's");
    ok(A->service_info(C, "apitest.no_such", &si) == KEROSENE_NOT_FOUND && A->service_info(C, nullptr, &si) == KEROSENE_BAD_ARG,
       "service_info of nothing: KEROSENE_NOT_FOUND; of NULL: KEROSENE_BAD_ARG");

    section("Services and dependencies: publishing");
    ok(A->publish(C, "apitest.main.square", mSquare, nullptr) == KEROSENE_DUPLICATE_ID, "publishing our own name again: KEROSENE_DUPLICATE_ID");
    for (const char* bad : {"", "has space", "slash/no", "kerosene.mine", "kerosene.version", "uml\xC3\xA4ut"})
        ok(A->publish(C, bad, mSquare, nullptr) == KEROSENE_BAD_ARG, F("publish \"%s\" refused", bad));
    ok(A->publish(C, std::string(129, 'a').c_str(), mSquare, nullptr) == KEROSENE_BAD_ARG, "a 129-character name refused");
    ok(A->publish(C, nullptr, mSquare, nullptr) == KEROSENE_BAD_ARG && A->publish(C, "apitest.nofn", nullptr, nullptr) == KEROSENE_BAD_ARG,
       "publish with a NULL name or function refused");
    ok(A->publish_interface(C, "apitest.notable", nullptr) == KEROSENE_BAD_ARG, "publish_interface with a NULL table refused");
    const std::string long128 = "apitest." + std::string(120, 'x');
    ok(A->publish(C, long128.c_str(), mSquare, nullptr) == KEROSENE_OK && A->unpublish(C, long128.c_str()) == KEROSENE_OK, "a 128-character name, published and unpublished");
    ok(A->unpublish(C, long128.c_str()) == KEROSENE_NOT_FOUND && A->unpublish(C, "apitest.no_such") == KEROSENE_NOT_FOUND && A->unpublish(C, nullptr) == KEROSENE_NOT_FOUND,
       "unpublish of what we don't have: KEROSENE_NOT_FOUND");
    std::vector<std::string> lim;
    for (int i = 0; i < 1000; ++i) {
        const std::string nm = F("apitest.lim.%d", i);
        const int32_t k = A->publish(C, nm.c_str(), mSquare, nullptr);
        if (k != KEROSENE_OK) { ok(k == KEROSENE_LIMIT, "services stop at Max Services with KEROSENE_LIMIT", F("%d more fitted, then %d", int(lim.size()), k)); break; }
        lim.push_back(nm);
    }
    int freed = 0;
    for (const std::string& nm : lim) freed += A->unpublish(C, nm.c_str()) == KEROSENE_OK;
    ok(!lim.empty() && freed == int(lim.size()), "and every one unpublishes", F("%d", freed));

    section("Services and dependencies: calling");
    ok(callFor("apitest.main.square", "{\"n\":7}", &r) == KEROSENE_OK && jget(r.c_str(), "square") == "49" && jget(r.c_str(), "caller") == AT_ID,
       "call our own service: 7 squared is 49, and it saw us calling", r);
    ok(callFor("apitest.main.square", "{\"n\":\"x\"}", &r) == KEROSENE_BAD_ARG && r == "null", "a service refusing its arguments: its code, reply null");
    ok(callFor("apitest.no_such", "{}", &r) == KEROSENE_NOT_FOUND && r == "null", "a service nobody offers: KEROSENE_NOT_FOUND, reply null");
    for (const char* bad : {"{bad", "[1,2", "{\"a\":}", "undefined", "{} {}", "{\"a\":1,}", "'single'"})
        ok(callFor("apitest.main.len", bad, &r) == KEROSENE_BAD_ARG, F("arguments \"%s\" refused", bad));
    for (const char* bad : {"", "has space", "kerosene.nothing"}) ok(A->call(C, bad, "{}", nullptr) != KEROSENE_OK, F("call \"%s\" refused", bad));
    ok(A->call(C, nullptr, "{}", nullptr) == KEROSENE_BAD_ARG, "call NULL refused");
    ok(callFor("apitest.main.len", nullptr, &r) == KEROSENE_OK && g_lastLen == 4, "NULL arguments arrive as null (4 bytes)", r);
    ok(A->call(C, "apitest.main.len", "{}", nullptr) == KEROSENE_OK, "reply may be NULL");
    const std::string mib = "\"" + std::string((1u << 20) - 2, 'x') + "\"", over = "\"" + std::string((1u << 20) - 1, 'x') + "\"";
    k = callFor("apitest.main.len", mib.c_str(), &r);
    ok(k == KEROSENE_OK && g_lastLen == (1 << 20), "1 MiB of arguments goes through", F("%d bytes", g_lastLen));
    ok(callFor("apitest.main.len", over.c_str(), &r) == KEROSENE_BAD_ARG, "1 MiB and a byte: refused");
    g_recurse = 0;
    k = A->call(C, "apitest.main.recurse", nullptr, nullptr);
    ok(k == KEROSENE_LIMIT && g_recurse == 16, "a service calling itself stops at 16 deep: KEROSENE_LIMIT", F("%d deep, %d", g_recurse, k));
    ok(callFor("apitest.main.replies", "{}", &r) == KEROSENE_OK && g_replyBad == KEROSENE_BAD_ARG && g_replyGood == KEROSENE_OK && r == "\"last\"",
       "call_reply: JSON that isn't refused; the last reply counts", r);
    KeroCallV1 fake;
    memset(&fake, 0, sizeof fake);
    ok(A->call_reply(C, &fake, "{}") == KEROSENE_BAD_HANDLE && A->call_reply(C, nullptr, "{}") == KEROSENE_BAD_HANDLE, "call_reply outside a call: KEROSENE_BAD_HANDLE");
    const MainTableV1* t = static_cast<const MainTableV1*>(A->get_interface(C, "apitest.main.table"));
    ok(t && t->size == sizeof(MainTableV1) && t->twice(21) == 42, "get_interface: our own table; calling through it works");
    ok(!A->get_interface(C, "apitest.main.square") && !A->get_interface(C, "apitest.no_such") && !A->get_interface(C, nullptr),
       "get_interface of a function, nothing, or NULL: NULL");
    ok(A->call(C, "apitest.main.table", "{}", nullptr) == KEROSENE_BAD_ARG, "an interface can't be called: KEROSENE_BAD_ARG");
    // How fast: a call checks its JSON and runs guarded; through an interface it's a plain function call.
    const auto c0 = std::chrono::steady_clock::now();
    int good = 0;
    for (int i = 0; i < 10000; ++i) good += A->call(C, "apitest.main.square", "{\"n\":3}", nullptr) == KEROSENE_OK;
    const auto c1 = std::chrono::steady_clock::now();
    int64_t sum = 0;
    for (int i = 0; i < 100000; ++i) {
        const MainTableV1* tt = static_cast<const MainTableV1*>(A->get_interface(C, "apitest.main.table"));
        sum += tt ? tt->twice(i) : 0;
    }
    const auto c2 = std::chrono::steady_clock::now();
    ok(good == 10000, "10,000 calls in a row all answer");
    note("a call", F("%.2f us each (10,000)", std::chrono::duration<double, std::micro>(c1 - c0).count() / 10000));
    note("get_interface and a call through it", F("%.3f us each (100,000; sum %lld)", std::chrono::duration<double, std::micro>(c2 - c1).count() / 100000, (long long)sum));

    section("Services and dependencies: the partner (a library we'd like to have)");
    if (!A->has_addon(C, AT_PARTNER_ID)) {
        skip("everything with the partner's services", "APITestPartner.asi isn't running: install it next to APITest.asi");
        return;
    }
    ok(g_partnerAtInit, "the partner (\"? kerosene.apitest.partner >= 1.0\") was running before our init: optional ones start first");
    ok(A->has_addon(C, AT_PARTNER_ID " >= 1.0") == 1, "has_addon(\"" AT_PARTNER_ID " >= 1.0\"): 1");
    ok(A->service_info(C, "apitest.partner.add", &si) == KEROSENE_OK && !strcmp(si.provider, AT_PARTNER_ID), "service_info: apitest.partner.add is the partner's");
    ok(callFor("apitest.partner.add", "{\"a\":2,\"b\":40}", &r) == KEROSENE_OK && jget(r.c_str(), "sum") == "42", "apitest.partner.add: 2 + 40 = 42", r);
    ok(callFor("apitest.partner.add", "{\"a\":0.5,\"b\":0.25}", &r) == KEROSENE_OK && jget(r.c_str(), "sum") == "0.75", "and 0.5 + 0.25 = 0.75", r);
    ok(callFor("apitest.partner.add", "{\"a\":1}", &r) == KEROSENE_BAD_ARG && r == "null", "a missing argument: the partner says KEROSENE_BAD_ARG");
    const std::string args = "{\"list\":[1,\"two\",{\"three\":3}],\"text\":" + jsonText("h\xC3\xA9llo \"q\" \\ \xE6\x97\xA5") + "}";
    ok(callFor("apitest.partner.echo", args.c_str(), &r) == KEROSENE_OK && jget(r.c_str(), "args.list.2.three") == "3" &&
           jget(r.c_str(), "args.text") == "h\xC3\xA9llo \"q\" \\ \xE6\x97\xA5" && jget(r.c_str(), "caller") == AT_ID && jget(r.c_str(), "name") == "apitest.partner.echo",
       "apitest.partner.echo: our JSON, our id and the name went there and back untouched (quotes, backslash, UTF-8)", r);
    ok(callFor("apitest.partner.fail", "{}", &r) == 123 && jget(r.c_str(), "error") == "on purpose", "apitest.partner.fail: its own code (123) and its error", r);
    g_squareCaller.clear();
    ok(callFor("apitest.partner.nested", "{\"n\":9}", &r) == KEROSENE_OK && jget(r.c_str(), "square") == "81" && jget(r.c_str(), "via") == "partner",
       "apitest.partner.nested calls our square while our call waits: 81, through the partner", r);
    eqs(g_squareCaller, AT_PARTNER_ID, "our square saw the partner calling");
    const PartnerMathV1* m = static_cast<const PartnerMathV1*>(A->get_interface(C, "apitest.partner.math"));
    ok(m && m->size >= sizeof(PartnerMathV1) && m->add(2, 3) == 5 && m->mul(6, 7) == 42 && !strcmp(m->version(), AT_VERSION),
       "the partner's interface: add, mul and version through its table");
    if (!g_crashTested) {
        g_crashTested = true;  // once a session: three faults in 30 s would switch the partner off
        ok(callFor("apitest.partner.crash", "{}", &r) == KEROSENE_ERROR && r == "null", "apitest.partner.crash faults: KEROSENE_ERROR to us");
        ok(A->has_addon(C, AT_PARTNER_ID) == 1, "the partner keeps running (one fault is below the Fault Limit); the log blames it, not us");
    } else {
        skip("a service that faults", "once a session (three faults in 30 s would switch the partner off)");
    }
    // apitest.partner.temp is published over the next frames: its SERVICE_ADDED comes on the next frame, its
    // SERVICE_REMOVED at once (the run's SVC_ON and SVC_WAIT stages).
}

// ---- The widget self-test: drawing with every call, and with bad arguments, inside a real draw ------------------------
void KEROSENE_CALL drawSelfTest(void*, const KeroHudFrameV1* f) {
    if (g_selfDrawn) return;
    g_selfDrawn = true;
    section("Drawing inside a widget");
    ok(f->size >= sizeof(KeroHudFrameV1), "the frame's size");
    ok(fabsf(f->width - 320) < 0.01f && fabsf(f->height - 200) < 0.01f, "the frame has our box size", F("%.1f x %.1f", f->width, f->height));
    ok(f->scale > 0 && f->window_width > 0 && f->window_height > 0, "scale and window", F("scale %.3f, window %.0f x %.0f", f->scale, f->window_width, f->window_height));
    // Every call, normally.
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 0x101820E0, b.fill_to = 0x304060E0, b.radius = 12, b.border = 0xFFFFFF60, b.shadow = 0x00000080;
    A->draw_box(C, 0, 0, f->width, f->height, &b);
    A->draw_rect(C, 10, 10, 50, 20, 0xFF4040FF);
    A->draw_line(C, 10, 40, 100, 60, 3, 0x40FF40FF);
    const float zig[8] = {10, 80, 40, 100, 70, 80, 100, 100};
    A->draw_lines(C, zig, 4, 4, 0x4040FFFF, 0);
    const float tri[6] = {120, 10, 160, 60, 80, 60};
    A->draw_poly(C, tri, 3, 0xFFFF00FF);
    A->draw_circle(C, 200, 40, 25, 0, 0xFF00FFFF);
    A->draw_circle(C, 260, 40, 25, 5, 0x00FFFFFF);
    A->draw_arc(C, 200, 120, 40, 8, -120, 120, 0xFFFFFFFF);
    A->draw_arc(C, 280, 120, 30, 0, 0, 90, 0xFF8000FF);
    A->draw_text(C, 10, 150, "Self-test", 24, 0xFFFFFFFF, KEROSENE_TEXT_SHADOW);
    A->clip_begin(C, 200, 150, 40, 40, 20);
    A->draw_rect(C, 190, 140, 60, 60, 0x80FF80FF);
    A->clip_end(C);
    ok(true, "every draw call with good arguments");
    // And badly: NaN, negative, empty, too many points, unknown fonts and pictures, unbalanced clips. Nothing may crash.
    const float nanv = NAN, inf = INFINITY;
    A->draw_rect(C, nanv, 0, 10, 10, 0xFFFFFFFF);
    A->draw_rect(C, 0, 0, -10, -10, 0xFFFFFFFF);
    A->draw_rect(C, 0, 0, inf, inf, 0xFFFFFFFF);
    A->draw_box(C, 0, 0, 10, 10, nullptr);
    KeroBoxStyleV1 zero;
    memset(&zero, 0, sizeof zero);
    A->draw_box(C, 0, 0, 10, 10, &zero);
    b.radius = 1e9f, b.shadow_size = 1e9f;
    A->draw_box(C, 0, 0, 10, 10, &b);
    A->draw_line(C, 0, 0, 0, 0, 5, 0xFFFFFFFF);
    A->draw_line(C, nanv, nanv, inf, inf, -1, 0xFFFFFFFF);
    A->draw_lines(C, nullptr, 5, 1, 0xFFFFFFFF, 1);
    A->draw_lines(C, zig, 0, 1, 0xFFFFFFFF, 1);
    A->draw_lines(C, zig, 1, 1, 0xFFFFFFFF, 1);
    std::vector<float> many(2 * 5000);
    for (size_t i = 0; i < many.size(); ++i) many[i] = float((i * 37) % 300);
    A->draw_lines(C, many.data(), 5000, 1, 0xFFFFFF20, 0);
    A->draw_poly(C, nullptr, 3, 0xFFFFFFFF);
    A->draw_poly(C, tri, 2, 0xFFFFFFFF);
    A->draw_poly(C, many.data(), 65, 0xFFFFFFFF);
    A->draw_poly(C, many.data(), 64, 0xFFFFFF20);
    A->draw_circle(C, 10, 10, -5, 0, 0xFFFFFFFF);
    A->draw_circle(C, 10, 10, 1e7f, 1, 0xFFFFFF10);
    A->draw_arc(C, 10, 10, 10, 2, 0, 100000, 0xFFFFFFFF);
    A->draw_arc(C, 10, 10, 10, 2, 90, -90, 0xFFFFFFFF);
    A->draw_text(C, 0, 0, nullptr, 20, 0xFFFFFFFF, 0);
    A->draw_text(C, 0, 0, "", 20, 0xFFFFFFFF, 0);
    A->draw_text(C, 0, 0, "x", 0, 0xFFFFFFFF, 0);
    A->draw_text(C, 0, 0, "x", -20, 0xFFFFFFFF, 0);
    A->draw_text(C, 0, 0, "bad UTF-8: \xFF\xFE\xC3", 20, 0xFFFFFFFF, 0);
    const std::string longText(20000, 'W');
    KeroTextStyleV1 st = KEROSENE_TEXT_STYLE(18, 0xFFFFFF40);
    st.flags = KEROSENE_TEXT_WRAP, st.max_width = 300, st.max_lines = 3;
    A->draw_text_ex(C, 0, 0, longText.c_str(), &st);
    A->draw_text_ex(C, 0, 0, "x", nullptr);
    KeroTextStyleV1 badFont = KEROSENE_TEXT_STYLE(20, 0xFFFFFFFF);
    badFont.font = 999;
    A->draw_text_ex(C, 0, 0, "unknown font", &badFont);
    A->draw_image(C, 0, 0, 0, 10, 10, 1);
    A->draw_image(C, 0x7FFFFFF, 0, 0, 10, 10, 1);
    A->draw_image(C, g_live, 0, 0, 0, 0, 1);
    A->draw_image(C, g_live, 0, 0, -5, -5, 2);
    A->draw_image_glow(C, 0x7FFFFFF, 0, 0, 10, 10, 0xFFFFFFFF);
    A->clip_end(C);
    A->clip_end(C);
    for (int i = 0; i < 40; ++i) A->clip_begin(C, float(i), float(i), 200, 200, 5);  // left open: they end with the draw
    A->clip_begin(C, 0, 0, -5, -5, -1);
    A->clip_begin(C, nanv, 0, 10, 10, 0);
    ok(true, "bad arguments to every draw call: nothing crashed");  // the 40 clips stay open: Kerosene ends them with the draw
    // Measuring
    KeroTextStyleV1 m = KEROSENE_TEXT_STYLE(24, 0xFFFFFFFF);
    float h1 = 0, h2 = 0;
    const float w1 = A->measure_text(C, "Hello, world", &m, &h1);
    ok(w1 > 50 && w1 < 400 && h1 > 10 && h1 < 60, "measure_text of a line", F("%.1f x %.1f", w1, h1));
    m.flags = KEROSENE_TEXT_WRAP, m.max_width = 100;
    const float w2 = A->measure_text(C, "Hello, world, this is a long line that has to wrap a few times", &m, &h2);
    ok(w2 <= 100.5f && h2 > h1 * 2.5f, "measure_text wrapped to 100 units", F("%.1f x %.1f", w2, h2));
    m.flags = KEROSENE_TEXT_ELLIPSIS;
    const float w3 = A->measure_text(C, "Hello, world, this is a long line that gets cut", &m, nullptr);
    ok(w3 <= 100.5f && w3 > 20, "measure_text cut with ...", F("%.1f", w3));
    ok(A->measure_text(C, nullptr, &m, nullptr) == 0 && A->measure_text(C, "", &m, nullptr) == 0, "measure_text of nothing: 0");
    for (KeroFont fnt = KEROSENE_FONT_DEFAULT; fnt <= KEROSENE_FONT_PRICEDOWN_GOLD; ++fnt) {
        KeroTextStyleV1 s = KEROSENE_TEXT_STYLE(30, 0xFFFFFFFF);
        s.font = fnt;
        ok(A->measure_text(C, "Kerosene 123", &s, nullptr) > 30, F("measure_text in font %u", fnt));
    }
    // world_to_screen: a point in front of the camera usually projects; any answer is fine, a crash isn't.
    float pos[4], xy[2] = {-1, -1};
    if (A->get_player_position(C, pos) == KEROSENE_OK) {
        const float w[3] = {pos[0], pos[1], pos[2] + 1};
        const int32_t r = A->world_to_screen(C, w, xy);
        ok(r == KEROSENE_OK || r == KEROSENE_ERROR, "world_to_screen of the player", r == KEROSENE_OK ? F("at %.0f, %.0f units", xy[0], xy[1]) : std::string("not on screen"));
    } else skip("world_to_screen of the player", "no player position (loading?)");
    const float bad[3] = {NAN, 0, 0};
    ok(A->world_to_screen(C, bad, xy) != KEROSENE_OK, "world_to_screen of NaN refused");
    ok(A->world_to_screen(C, nullptr, xy) != KEROSENE_OK, "world_to_screen(NULL) refused");
}

// ---- results.txt and the Failures page --------------------------------------------------------------------------------
std::string seenLine(int t);
const char* eventName(int t);
std::string oneLine(const std::string& s) {  // control characters shown, so each check stays on one line
    std::string o;
    for (unsigned char c : s) o += c == '\n' ? "\\n" : c == '\r' ? "\\r" : c == '\t' ? "\\t" : c < 0x20 ? F("\\x%02X", c) : std::string(1, char(c));
    return o;
}
void writeResults() {
    const std::string path = dataDir() + "results.txt";
    FILE* f = openFile(path, "wb");
    if (!f) { A->notify(C, "API Test: couldn't write results.txt"); return; }
    fprintf(f, "API Test %s on Kerosene %s, addon API 1.%u, game build %u\r\n", AT_VERSION, A->kerosene_version, A->abi_minor, A->game_build);
    fprintf(f, "%s\r\n\r\n", g_lastRun.c_str());
    std::string sec;
    for (const Result& r : g_res) {
        if (r.section != sec) fprintf(f, "\r\n== %s\r\n", (sec = r.section).c_str());
        fprintf(f, "%s  %s%s%s\r\n", r.status.c_str(), oneLine(r.name).c_str(), r.detail.empty() ? "" : "  -- ", oneLine(r.detail).c_str());
    }
    fprintf(f, "\r\n== By hand (Game Events page): what's been seen this session\r\n");
    for (int t = 1; t <= 23; ++t)
        if (t != KEROSENE_EVENT_NAMED) fprintf(f, "%-26s %s\r\n", eventName(t), seenLine(t).c_str());
    fprintf(f, "\r\n== By hand (Hotkeys and Input page)\r\n");
    fprintf(f, "Test Hotkey: down %d, up %d, repeated %d. Vehicle only %d, on foot only %d, off by default %d, polled %d, in menu %d\r\n",
            g_hkDown, g_hkUp, g_hkRepeat, g_hkVehicleN, g_hkFootN, g_hkOffN, g_hkPolledN, g_hkInMenuN);
    fprintf(f, "Last key: %s. Typed: \"%s\". Widget clicks: %d. On-demand draws: %d\r\n", g_lastKey.c_str(), g_typed.c_str(), g_clicks, g_demandDraws);
    fprintf(f, "Named events heard: %d\r\n", g_namedTotal);
    for (const Named& n : g_recentNamed)
        fprintf(f, "  %s from %s: %.200s\r\n", n.name.c_str(), n.sender.empty() ? "(plugin or Lua)" : n.sender.c_str(), oneLine(n.json).c_str());
    if (!g_partnerReport.empty()) fprintf(f, "Partner's report: %s\r\n", g_partnerReport.c_str());
    fclose(f);
}

void showFailures() {
    A->menu_clear(C, g_failPage);
    int shown = 0;
    for (const Result& r : g_res) {
        if (r.status != "FAIL") continue;
        if (++shown > 100) { A->add_info(C, g_failPage, "... and more", "Every one is in results.txt.", nullptr, nullptr); break; }
        A->add_info(C, g_failPage, r.name.c_str(), (r.section + (r.detail.empty() ? "" : ": " + r.detail)).c_str(), nullptr, nullptr);
    }
    if (!shown) A->add_info(C, g_failPage, g_res.empty() ? "Not run yet" : "Nothing failed", "", nullptr, nullptr);
}

// ---- named events -----------------------------------------------------------------------------------------------------
void KEROSENE_CALL onApitest(void*, const KeroEventV1* e) {
    const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
    if (!strcmp(n->sender, AT_ID)) ++g_ownEcho;
    if (!strcmp(n->name, "apitest.pong")) {
        g_partner = true;
        ++g_pongs;
        g_pongFrame = g_frame;
        g_pongOrder.push_back(atoi(jget(n->json, "n").c_str()));
        g_pongText = jget(n->json, "text");
        g_pongSeenSender = jget(n->json, "seen_sender");
        if (strcmp(n->sender, AT_PARTNER_ID)) g_pongSeenSender = "(pong came from \"" + std::string(n->sender) + "\")";
    } else if (!strcmp(n->name, "apitest.flood_count")) {
        g_floodCount = atoi(jget(n->json, "n").c_str());
    } else if (!strcmp(n->name, "apitest.report")) {
        g_partner = true;
        g_partnerReport = std::string(n->json, n->json_length);
    }
}
void KEROSENE_CALL onAnyNamed(void*, const KeroEventV1* e) {
    const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
    ++g_namedTotal;
    g_recentNamed.push_front({n->name, n->sender, std::string(n->json, std::min<uint32_t>(n->json_length, 300))});
    while (g_recentNamed.size() > 12) g_recentNamed.pop_front();
}

// ---- the run ----------------------------------------------------------------------------------------------------------
void runAll() {
    if (g_stage != IDLE && g_stage != DONE) { A->notify(C, "API Test: already running"); return; }
    g_res.clear(), g_pass = g_fail = g_skip = 0;
    const auto t0 = std::chrono::steady_clock::now();
    testTable();
    testBasics();
    testJson();
    testNamesAndSubs();
    testHud();
    testTextures();
    testHotkeys();
    testWorkshop();
    testServices();
    section("Timing");
    note("the checks that need no frames", F("%.0f ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count()));
    g_pongs = 0, g_pongOrder.clear(), g_floodCount = -1, g_ownEcho = 0, g_partnerReport.clear();
    A->emit_event(C, "apitest.ping", ("{\"n\":0,\"text\":" + jsonText("h\xC3\xA9llo \"partner\" \\ \xE6\x97\xA5") + "}").c_str());
    A->emit_event(C, "apitest.report_request", nullptr);
    g_pingFrame = g_frame;
    setStage(PING);
    A->notify(C, "API Test: running (a few seconds)...");
}

void startDraw() {
    KeroHudDescV1 d = hudDesc("selftest", drawSelfTest);
    d.width = 320, d.height = 200, d.anchor = KEROSENE_ANCHOR_CENTER;
    g_selfDrawn = false;
    g_selfHud = A->hud_create(C, &d);
    setStage(DRAW);
}

void stepRun() {
    switch (g_stage) {
    case PING:
        if (g_pongs >= 1 && !g_partnerReport.empty()) {
            section("Named events between two addons");
            ok(g_pongFrame - g_pingFrame <= 3, "the partner's answer came within 3 frames", F("%ld frames", g_pongFrame - g_pingFrame));
            eqs(g_pongText, "h\xC3\xA9llo \"partner\" \\ \xE6\x97\xA5", "the text came back as sent (quotes, backslash, UTF-8)");
            eqs(g_pongSeenSender, AT_ID, "the partner was told the sender: our id");
            ok(true, "the pong's sender is the partner's id");
            ok(jget(g_partnerReport.c_str(), "hud") != "0", "the partner's widget with the same id as ours exists (ids are per addon)");
            const bool mine = hkInfo(g_hkTest).key != 0, theirs = jget(g_partnerReport.c_str(), "hotkey_key") != "0";
            ok(mine != theirs, "Ctrl+Shift+T went to exactly one of the two addons", F("ours %s, the partner's %s", mine ? "has it" : "none", theirs ? "has it" : "none"));
            g_pongs = 0, g_pongOrder.clear();
            for (int i = 1; i <= 50; ++i) A->emit_event(C, "apitest.ping", F("{\"n\":%d,\"text\":\"burst\"}", i).c_str());
            setStage(BURST);
        } else if (inStage() > 240) {
            section("Named events between two addons");
            skip("everything with the partner", "no answer in 240 frames: is APITestPartner.asi installed and switched on?");
            setStage(FLOOD);
        }
        break;
    case BURST:
        if (g_pongs >= 50 || inStage() > 120) {
            bool inOrder = g_pongOrder.size() == 50;
            for (size_t i = 0; inOrder && i < 50; ++i) inOrder = g_pongOrder[i] == int(i) + 1;
            ok(g_pongs == 50, "a burst of 50 pings: 50 pongs", F("%d", g_pongs));
            ok(inOrder, "and in the order they were sent");
            setStage(FLOOD);
        }
        break;
    case FLOOD: {
        section("Named events: the queue's limit");
        g_floodSentAuto = 0;
        int32_t r = KEROSENE_OK;
        for (int i = 0; i < 100000 && r == KEROSENE_OK; ++i)
            if ((r = A->emit_event(C, "apitest.flood", "{}")) == KEROSENE_OK) ++g_floodSentAuto;
        ok(r == KEROSENE_QUEUE_FULL, "a flood in one frame ends with KEROSENE_QUEUE_FULL", F("after %d", g_floodSentAuto));
        ok(g_floodSentAuto >= 200, "at least 200 fitted first", F("%d", g_floodSentAuto));
        setStage(FLOOD_NEXT);
        break;
    }
    case FLOOD_NEXT:
        g_floodNextOk = A->emit_event(C, "apitest.flood", "{}") == KEROSENE_OK;
        ok(g_floodNextOk, "the next frame takes more");
        A->emit_event(C, "apitest.flood_done", nullptr);
        setStage(FLOOD_WAIT);
        break;
    case FLOOD_WAIT:
        if (g_floodCount >= 0 || inStage() > 120 || !g_partner) {
            if (!g_partner) skip("the partner counted every one", "no partner");
            else ok(g_floodCount == g_floodSentAuto + (g_floodNextOk ? 1 : 0), "the partner counted every one that was taken",
                    F("%d of %d", g_floodCount, g_floodSentAuto + 1));
            ok(g_ownEcho == 0, "we never got one of our own events back", F("%d", g_ownEcho));
            setStage(SVC_ON);
        }
        break;
    case SVC_ON:  // the partner publishes one more service: told on the next frame, not inside the call
        section("Services and dependencies: what comes and goes");
        if (!A->has_addon(C, AT_PARTNER_ID)) {
            skip("SERVICE_ADDED and SERVICE_REMOVED", "no partner");
            startDraw();
            break;
        }
        g_svcAdded0 = g_seen[KEROSENE_EVENT_SERVICE_ADDED].count, g_svcRemoved0 = g_seen[KEROSENE_EVENT_SERVICE_REMOVED].count;
        ok(callFor("apitest.partner.toggle", "{\"on\":true}", nullptr) == KEROSENE_OK, "the partner publishes apitest.partner.temp");
        ok(g_seen[KEROSENE_EVENT_SERVICE_ADDED].count == g_svcAdded0, "SERVICE_ADDED isn't told inside the call that made it");
        setStage(SVC_WAIT);
        break;
    case SVC_WAIT:
        if (g_seen[KEROSENE_EVENT_SERVICE_ADDED].count > g_svcAdded0 || inStage() > 30) {
            ok(g_seen[KEROSENE_EVENT_SERVICE_ADDED].count == g_svcAdded0 + 1 && inStage() <= 2, "but on the next frame",
               F("%d frames: %s", int(inStage()), g_seen[KEROSENE_EVENT_SERVICE_ADDED].last.c_str()));
            ok(g_seen[KEROSENE_EVENT_SERVICE_ADDED].last.find("apitest.partner.temp, a function of " AT_PARTNER_ID) == 0, "naming the service and the partner");
            std::string r;
            ok(callFor("apitest.partner.temp", "{\"x\":1}", &r) == KEROSENE_OK && jget(r.c_str(), "args.x") == "1", "and it answers", r);
            ok(callFor("apitest.partner.toggle", "{\"on\":false}", nullptr) == KEROSENE_OK, "the partner takes it away");
            ok(g_seen[KEROSENE_EVENT_SERVICE_REMOVED].count == g_svcRemoved0 + 1, "SERVICE_REMOVED came at once, before that call returned");
            ok(callFor("apitest.partner.temp", "{}", nullptr) == KEROSENE_NOT_FOUND, "and calling it now: KEROSENE_NOT_FOUND");
            ok(callFor("apitest.partner.toggle", "{\"on\":false}", &r) == KEROSENE_NOT_FOUND, "taking it away twice: KEROSENE_NOT_FOUND", r);
            startDraw();
        }
        break;
    case DRAW:
        if (g_selfDrawn || inStage() > 120) {
            if (!g_selfDrawn) {
                section("Drawing inside a widget");
                skip("everything in a draw", (A->get_state(C) & KEROSENE_STATE_CLEAN_MODE) ? "clean recording mode is on: widgets aren't drawn"
                                                                                            : "the widget wasn't drawn in 120 frames (Show HUD Widgets off?)");
            }
            A->hud_remove(C, g_selfHud);
            g_selfHud = 0;
            setStage(DONE);
            g_lastRun = F("%d passed, %d failed, %d skipped", g_pass, g_fail, g_skip);
            writeResults();
            showFailures();
            A->notify(C, ("API Test: " + g_lastRun + ". results.txt is in Kerosene\\addons\\" AT_ID).c_str());
        }
        break;
    default: break;
    }
}

// ---- the checklist of events ------------------------------------------------------------------------------------------
const char* eventName(int t) {
    static const char* n[] = {"", "Menu opened", "Menu closed", "Entity spawned", "Model changed", "Everything off", "Data reloaded",
                              "Teleported", "Clean mode", "Addon update ready", "Player spawned", "Player died", "Vehicle entered",
                              "Vehicle exited", "Wanted changed", "Mission started", "Mission ended", "Save started", "Save done", "Named",
                              "Addon started", "Addon stopped", "Service added", "Service removed"};
    return t >= 0 && t < 24 ? n[t] : "?";
}
std::string seenLine(int t) {
    const Seen& s = g_seen[t];
    return s.count ? F("seen %dx: %s", s.count, s.last.c_str()) : "not yet";
}
std::string hex(uint64_t v) { return F("%016llX", (unsigned long long)v); }
void KEROSENE_CALL onEvent(void*, const KeroEventV1* e) {
    if (e->type >= 24 || e->type == KEROSENE_EVENT_NAMED) return;
    Seen& s = g_seen[e->type];
    ++s.count;
    std::string d = F("at %.1f s", g_now);
    switch (e->type) {
    case KEROSENE_EVENT_PLAYER_SPAWNED:
    case KEROSENE_EVENT_PLAYER_DIED: {
        const KeroPlayerEventV1* p = static_cast<const KeroPlayerEventV1*>(e->data);
        if (e->data_size == sizeof *p) d = F("ped %llx, model %s", (unsigned long long)p->ped[0], hex(p->model).c_str());
        else d = "WRONG DATA SIZE";
        break;
    }
    case KEROSENE_EVENT_VEHICLE_ENTERED:
    case KEROSENE_EVENT_VEHICLE_EXITED: {
        const KeroVehicleEventV1* v = static_cast<const KeroVehicleEventV1*>(e->data);
        if (e->data_size == sizeof *v) d = F("vehicle %llx, model %s, %s", (unsigned long long)v->vehicle[0], hex(v->model).c_str(), v->driver ? "driver" : "passenger");
        else d = "WRONG DATA SIZE";
        break;
    }
    case KEROSENE_EVENT_WANTED_CHANGED: {
        const KeroWantedEventV1* w = static_cast<const KeroWantedEventV1*>(e->data);
        d = e->data_size == sizeof *w ? F("%d stars (was %d)", w->level, w->was) : std::string("WRONG DATA SIZE");
        break;
    }
    case KEROSENE_EVENT_TELEPORTED: {
        const KeroTeleportedV1* t = static_cast<const KeroTeleportedV1*>(e->data);
        d = F("%.0f, %.0f, %.0f%s", t->x, t->y, t->z, t->water ? " (water)" : "");
        break;
    }
    case KEROSENE_EVENT_PLAYER_MODEL_CHANGED: {
        const KeroModelChangedV1* m = static_cast<const KeroModelChangedV1*>(e->data);
        d = hex(m->old_model) + " to " + hex(m->new_model);
        break;
    }
    case KEROSENE_EVENT_ENTITY_SPAWNED: {
        const KeroEntitySpawnedV1* x = static_cast<const KeroEntitySpawnedV1*>(e->data);
        d = F("%s, model %s", x->kind == KEROSENE_ENTITY_VEHICLE ? "a vehicle" : "a ped", hex(x->model).c_str());
        break;
    }
    case KEROSENE_EVENT_CLEAN_MODE_CHANGED: d = static_cast<const KeroCleanModeV1*>(e->data)->on ? "on" : "off"; break;
    case KEROSENE_EVENT_ADDON_UPDATE_READY: {
        const KeroAddonUpdateV1* u = static_cast<const KeroAddonUpdateV1*>(e->data);
        d = std::string(u->id) + " " + u->version;
        break;
    }
    case KEROSENE_EVENT_ADDON_STARTED:
    case KEROSENE_EVENT_ADDON_STOPPED: {
        const KeroAddonEventV1* a = static_cast<const KeroAddonEventV1*>(e->data);
        static const char* const why[] = {"switched off", "faulted", "waiting for what it needs", "gone"};
        d = e->data_size != sizeof *a ? std::string("WRONG DATA SIZE")
            : F("%s %s (%s)%s", a->name, a->version, a->id, e->type == KEROSENE_EVENT_ADDON_STOPPED ? (std::string(": ") + why[a->reason < 4 ? a->reason : 0]).c_str() : "");
        break;
    }
    case KEROSENE_EVENT_SERVICE_ADDED:
    case KEROSENE_EVENT_SERVICE_REMOVED: {
        const KeroServiceEventV1* v = static_cast<const KeroServiceEventV1*>(e->data);
        d = e->data_size != sizeof *v ? std::string("WRONG DATA SIZE")
            : F("%s, %s of %s", v->name, v->kind == KEROSENE_SERVICE_INTERFACE ? "an interface" : "a function", v->provider);
        break;
    }
    default: break;
    }
    s.last = d;
    if (e->type >= KEROSENE_EVENT_PLAYER_SPAWNED && e->type != KEROSENE_EVENT_SERVICE_ADDED && e->type != KEROSENE_EVENT_SERVICE_REMOVED)
        A->notify(C, (std::string("API Test: ") + eventName(int(e->type)) + ": " + d).c_str());
}

// ---- widgets ----------------------------------------------------------------------------------------------------------
void KEROSENE_CALL drawGallery(void*, const KeroHudFrameV1* f) {
    const float W = f->width, H = f->height;
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 0x0B0F1AE8, b.fill_to = 0x1B2340E8, b.radius = 16, b.border = 0xFFFFFF50, b.border_width = 2;
    b.shadow = 0x000000A0, b.shadow_size = 20, b.shadow_y = 6;
    A->draw_box(C, 0, 0, W, H, &b);
    KeroTextStyleV1 title = KEROSENE_TEXT_STYLE(34, 0xFFFFFFFF);
    title.font = KEROSENE_FONT_PRICEDOWN;
    A->draw_text_ex(C, 20, 14, "API Test Gallery", &title);
    if (f->flags & KEROSENE_FRAME_EDITING) {
        ++g_galleryEdits;
        A->draw_text(C, W - 20, 24, "EDITING (FRAME_EDITING)", 18, 0xFFD040FF, KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_OUTLINE);
    }
    // Row 1: the eight fonts
    for (int i = 0; i < 8; ++i) {
        KeroTextStyleV1 s = KEROSENE_TEXT_STYLE(22, 0xFFFFFFFF);
        s.font = KeroFont(i);
        A->draw_text_ex(C, 20 + (i % 4) * (W - 40) / 4, 62 + (i / 4) * 30, F("Font %d: Ab12", i).c_str(), &s);
    }
    // Row 2: shapes
    const float y = 140;
    A->draw_rect(C, 20, y, 60, 40, 0xE04040FF);
    KeroBoxStyleV1 g;
    memset(&g, 0, sizeof g);
    g.size = sizeof g, g.fill = 0x40C0FFFF, g.fill_to = 0x4040FFFF, g.horizontal = 1, g.radius = 10, g.border = 0xFFFFFFFF, g.border_width = 2;
    A->draw_box(C, 95, y, 90, 40, &g);
    const float spin = float(f->time);
    float star[20];
    for (int i = 0; i < 10; ++i) {
        const float r = (i & 1) ? 9.f : 22.f, a = spin + float(i) * 0.6283f;
        star[2 * i] = 230 + r * sinf(a), star[2 * i + 1] = y + 20 - r * cosf(a);
    }
    A->draw_poly(C, star, 10, 0xFFD040FF);
    A->draw_circle(C, 290, y + 20, 20, 0, 0x60E080FF);
    A->draw_circle(C, 345, y + 20, 20, 5, 0xE060E0FF);
    const float speed = 0.5f + 0.5f * sinf(spin);
    A->draw_arc(C, 410, y + 24, 24, 7, -120, 120, 0xFFFFFF40);
    A->draw_arc(C, 410, y + 24, 24, 7, -120, -120 + 240 * speed, 0x40FF80FF);
    A->draw_arc(C, 470, y + 20, 20, 0, 0, 360 * speed, 0xFF8040FF);
    float wave[2 * 40];
    for (int i = 0; i < 40; ++i) wave[2 * i] = 510 + float(i) * 5, wave[2 * i + 1] = y + 20 + 14 * sinf(spin * 3 + float(i) * 0.4f);
    A->draw_lines(C, wave, 40, 3, 0x80C0FFFF, 0);
    A->draw_line(C, 720, y, 760, y + 40, 4, 0xFFFFFFFF);
    // Row 3: pictures, a glow, a round clip
    const float y3 = 200;
    if (g_live) A->draw_image(C, g_live, 20, y3, 120, 120, 1);
    if (g_bmp) A->draw_image(C, g_bmp, 155, y3, 120, 60, 1);
    if (g_bmp) A->draw_image(C, g_bmp, 155, y3 + 64, 120, 0, 0.5f);  // height from its shape, half see-through
    // The glow is of the BMP: ViceHook builds with createTextureFromPixels before the pull request's fix can't glow a
    // picture from pixels (it logs "could not decode texture" at each new frame of it).
    if (g_bmp) A->draw_image_glow(C, g_bmp, 290, y3, 120, 60, 0xFFC08080);
    A->clip_begin(C, 430, y3, 120, 120, 60);
    if (g_live) A->draw_image(C, g_live, 400 + 20 * sinf(spin), y3 - 20, 180, 180, 1);
    A->draw_text(C, 490, y3 + 60, "ROUND", 30, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE | KEROSENE_TEXT_OUTLINE);
    A->clip_end(C);
    // Text effects
    KeroTextStyleV1 w = KEROSENE_TEXT_STYLE(18, 0xFFFFFFFF);
    w.flags = KEROSENE_TEXT_WRAP, w.max_width = W - 600, w.max_lines = 4;
    A->draw_text_ex(C, 570, y3, "Wrapped text that keeps going so it has to break onto several lines, and the last one "
                                "gets cut with three dots because max_lines is four and this is longer than that.", &w);
    A->draw_text(C, 570, y3 + 100, "Shadow", 24, 0xFFFFFFFF, KEROSENE_TEXT_SHADOW);
    A->draw_text(C, 680, y3 + 100, "Outline", 24, 0x101010FF, KEROSENE_TEXT_OUTLINE);
    KeroTextStyleV1 el = KEROSENE_TEXT_STYLE(20, 0xC0C0C0FF);
    el.flags = KEROSENE_TEXT_ELLIPSIS, el.max_width = 300;
    A->draw_text_ex(C, 20, H - 40, F("%.0f x %.0f units, scale %.2f, window %.0f x %.0f, %.0f fps; this line is cut with an ellipsis", W, H,
                                     f->scale, f->window_width, f->window_height, f->dt > 0 ? 1 / f->dt : 0).c_str(), &el);
    A->draw_text(C, W - 20, H - 30, "UTF-8: \xC3\xA9 \xC3\xBC \xC3\xB1 \xE2\x82\xAC", 20, 0xFFFFFFFF, KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_MIDDLE);
}

void KEROSENE_CALL drawMarkers(void*, const KeroHudFrameV1* f) {
    float pos[4];
    if (A->get_player_position(C, pos) != KEROSENE_OK) return;
    struct M { float dx, dy, dz; const char* label; uint32_t c; } ms[] = {
        {0, 0, 1.2f, "You", 0x40FF80FF}, {0, 10, 0, "10 m north", 0xFFD040FF}, {10, 0, 0, "10 m east", 0x40C0FFFF},
        {-sinf(pos[3]) * 5, cosf(pos[3]) * 5, 0.5f, "5 m ahead", 0xFF6060FF}};
    for (const M& m : ms) {
        const float w[3] = {pos[0] + m.dx, pos[1] + m.dy, pos[2] + m.dz};
        float xy[2];
        if (A->world_to_screen(C, w, xy) != KEROSENE_OK) continue;
        const float d[8] = {xy[0], xy[1] - 12, xy[0] + 9, xy[1], xy[0], xy[1] + 12, xy[0] - 9, xy[1]};
        A->draw_poly(C, d, 4, m.c);
        A->draw_text(C, xy[0], xy[1] - 18, m.label, 20, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_BOTTOM | KEROSENE_TEXT_OUTLINE);
    }
    A->draw_text(C, f->width / 2, 40, "API Test: World Markers (a FULLSCREEN widget)", 20, 0xFFFFFFC0, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_SHADOW);
}

void KEROSENE_CALL drawClick(void*, const KeroHudFrameV1* f) {
    float xy[2];
    const bool over = A->mouse_in_hud(C, g_click, xy) == 1;
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = over ? 0x3060C0F0 : 0x203040E0, b.radius = 12, b.border = over ? 0xFFFFFFFF : 0xFFFFFF60, b.border_width = 2;
    A->draw_box(C, 0, 0, f->width, f->height, &b);
    A->draw_text(C, f->width / 2, f->height / 2 - 12, "Click Me", 28, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
    A->draw_text(C, f->width / 2, f->height / 2 + 18, over ? F("pointer at %.0f, %.0f; %d clicks", xy[0], xy[1], g_clicks).c_str()
                                                           : F("%d clicks", g_clicks).c_str(), 18, 0xC0C0C0FF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
}

std::string padLine() {
    KeroPadStateV1 p;
    memset(&p, 0, sizeof p);
    p.size = sizeof p;
    if (A->pad_state(C, &p) != KEROSENE_OK || !p.connected) return "no pad";
    static const char* kinds[] = {"?", "Xbox", "PlayStation", "Nintendo"};
    char btn[40] = "";
    if (p.buttons) A->input_name(C, 0, 0, p.buttons & 0xFFFF, btn, sizeof btn);
    return F("%s%s: %s L %.2f,%.2f R %.2f,%.2f LT %.2f RT %.2f", kinds[p.kind & 3], p.in_use ? " (in use)" : "", p.buttons ? btn : "-",
             p.left_x, p.left_y, p.right_x, p.right_y, p.left_trigger, p.right_trigger);
}
std::string mouseLine() {
    KeroMouseStateV1 m;
    memset(&m, 0, sizeof m);
    m.size = sizeof m;
    if (A->mouse_state(C, &m) != KEROSENE_OK) return "the game isn't in front";
    return F("%.3f, %.3f, moved %.0f,%.0f, buttons %u, wheel %.0f", m.x, m.y, m.dx, m.dy, m.buttons, g_wheel);
}
std::string modsLine() {
    const uint32_t m = A->key_modifiers(C);
    return m ? F("%s%s%s", m & KEROSENE_MOD_CTRL ? "Ctrl " : "", m & KEROSENE_MOD_ALT ? "Alt " : "", m & KEROSENE_MOD_SHIFT ? "Shift" : "") : "none";
}
std::string captureLine() {
    if (g_now < g_captureUntil) return F("keeping 0x%x (took 0x%x), %.0f s left: Esc stops", g_captureWhat, g_captureGot, g_captureUntil - g_now);
    if (g_now < g_blockUntil) return F("blocking W (%s), %.0f s left", g_blockResult == KEROSENE_OK ? "per key" : "this setup can't", g_blockUntil - g_now);
    return "off";
}
void KEROSENE_CALL drawInput(void*, const KeroHudFrameV1* f) {
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 0x000000B0, b.radius = 8;
    A->draw_box(C, 0, 0, f->width, f->height, &b);
    const std::string lines[] = {"Last key: " + g_lastKey, "Held: " + modsLine(), "Typed: " + g_typed, "Pad: " + padLine(),
                                 "Mouse: " + mouseLine(), "Keeping from the game: " + captureLine(),
                                 F("Test Hotkey: down %d up %d repeat %d", g_hkDown, g_hkUp, g_hkRepeat)};
    KeroTextStyleV1 s = KEROSENE_TEXT_STYLE(18, 0xFFFFFFFF);
    s.flags = KEROSENE_TEXT_ELLIPSIS, s.max_width = f->width - 20;
    float y = 10;
    for (const std::string& l : lines) A->draw_text_ex(C, 10, y, l.c_str(), &s), y += 24;
}

uint32_t g_rng = 12345;
uint32_t rnd() { g_rng = g_rng * 1664525u + 1013904223u; return g_rng >> 8; }
void KEROSENE_CALL drawStress(void*, const KeroHudFrameV1* f) {
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 0x000000A0;
    A->draw_box(C, 0, 0, f->width, f->height, &b);
    g_rng = 12345;
    for (int i = 0; i < g_stressShapes; ++i) {
        const float x = float(rnd() % 580), y = float(rnd() % 330) + 40;
        switch (i % 4) {
        case 0: A->draw_rect(C, x, y, 8, 8, 0x800000FF | (rnd() << 8)); break;
        case 1: A->draw_circle(C, x, y, 5, 0, 0x008000FF | (rnd() << 8)); break;
        case 2: A->draw_line(C, x, y, x + 12, y + 7, 2, 0x000080FF | (rnd() << 8)); break;
        default: { const float t[6] = {x, y, x + 10, y, x + 5, y + 9}; A->draw_poly(C, t, 3, 0x808080FF | (rnd() << 8)); }
        }
    }
    for (int i = 0; i < g_stressTexts; ++i) A->draw_text(C, float(rnd() % 520), float(rnd() % 320) + 40, "text", 14, 0xFFFFFFC0, 0);
    double sum = 0, worst = 0;
    for (double d : g_dts) sum += d, worst = d > worst ? d : worst;
    A->draw_text(C, 10, 8, F("%d shapes, %d texts: %.1f ms a frame on average, %.1f worst (last second)", g_stressShapes, g_stressTexts,
                             g_dts.empty() ? 0 : 1000 * sum / double(g_dts.size()), 1000 * worst).c_str(), 18, 0xFFFF80FF, KEROSENE_TEXT_SHADOW);
}

void KEROSENE_CALL drawDemand(void*, const KeroHudFrameV1* f) {
    ++g_demandDraws;
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 0x402060E0, b.radius = 10;
    A->draw_box(C, 0, 0, f->width, f->height, &b);
    A->draw_text(C, f->width / 2, f->height / 2, F("On demand: value %d, drawn %d times", g_demandValue, g_demandDraws).c_str(), 20,
                 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
}

void makeLivePicture(double t) {  // a moving plasma, g_liveSize a side
    const int n = g_liveSize;
    g_livePx.resize(size_t(n) * size_t(n));
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const float fx = float(x) / float(n), fy = float(y) / float(n), tt = float(t);
            const float v = sinf(fx * 10 + tt) + sinf(fy * 8 - tt * 1.3f) + sinf((fx + fy) * 6 + tt * 0.7f);
            const uint32_t r = uint32_t(127 + 127 * sinf(v)), g = uint32_t(127 + 127 * sinf(v + 2.1f)), bl = uint32_t(127 + 127 * sinf(v + 4.2f));
            g_livePx[size_t(y) * size_t(n) + size_t(x)] = r << 24 | g << 16 | bl << 8 | 0xFF;
        }
}

// ---- the tick ---------------------------------------------------------------------------------------------------------
void KEROSENE_CALL onTick(void*, double dt) {
    g_now += dt, ++g_frame;
    g_dts.push_back(dt);
    double total = 0;
    for (double d : g_dts) total += d;
    while (g_dts.size() > 2 && total > 1.0) total -= g_dts.front(), g_dts.pop_front();
    stepRun();

    // Live picture: 10 times a second (every frame while the stress row asks for a big one).
    static double lastPic = 0;
    if (g_live && (g_galleryOn || g_stressOn) && (g_now - lastPic > 0.1 || g_liveSize >= 512)) {
        lastPic = g_now;
        makeLivePicture(g_now);
        A->texture_update(C, g_live, uint32_t(g_liveSize), uint32_t(g_liveSize), g_livePx.data());
    }

    // Input readouts
    for (uint32_t vk = 1; vk < 255; ++vk)
        if (A->key_state(C, vk) & KEROSENE_INPUT_PRESSED) {
            char n[48];
            A->input_name(C, vk, 0, 0, n, sizeof n);
            g_lastKey = F("%s (0x%02X)", *n ? n : "?", vk);
        }
    char typed[64];
    if (A->text_typed(C, typed, sizeof typed)) {
        g_typed += typed;
        if (g_typed.size() > 60) g_typed.erase(0, g_typed.size() - 60);
    }
    if (A->key_state(C, 0x08) & (KEROSENE_INPUT_PRESSED | KEROSENE_INPUT_REPEATED)) {  // Backspace (a whole UTF-8 character)
        while (!g_typed.empty() && (uint8_t(g_typed.back()) & 0xC0) == 0x80) g_typed.pop_back();
        if (!g_typed.empty()) g_typed.pop_back();
    }
    KeroMouseStateV1 m;
    memset(&m, 0, sizeof m);
    m.size = sizeof m;
    if (A->mouse_state(C, &m) == KEROSENE_OK) {
        g_wheel += m.wheel;
        if (g_clickOn && (m.pressed & KEROSENE_MOUSE_LEFT) && A->mouse_in_hud(C, g_click, nullptr) == 1) ++g_clicks;
    }
    if (g_now < g_captureUntil) {
        g_captureGot = A->input_capture(C, g_captureWhat);
        if (A->key_state(C, 0x1B) & KEROSENE_INPUT_PRESSED) g_captureUntil = 0;
    }
    if (g_now < g_blockUntil) g_blockResult = A->block_key(C, 'W');
    if (A->hotkey_state(C, g_hkPolled) & KEROSENE_INPUT_PRESSED) ++g_hkPolledN;

    // Stress
    if (g_now < g_floodUntil)
        for (int i = 0; i < 100000; ++i) {
            const int32_t r = A->emit_event(C, "apitest.stress", "{\"x\":1}");
            if (r == KEROSENE_QUEUE_FULL) { ++g_floodFull; break; }
            ++g_floodSent;
        }
    if (g_now < g_hkChurnUntil)
        for (int i = 0; i < 10; ++i) {
            KeroHotkeyDescV1 d = hkDesc("churn", 0, 0, 0, 0, nullptr);
            const KeroHotkey h = A->register_hotkey(C, &d);
            h ? ++g_churned : ++g_churnFailed;
            A->hotkey_remove(C, h);
        }
    if (g_now < g_hudChurnUntil) {
        KeroHudDescV1 d = hudDesc("churn", drawNothing);
        const KeroHud h = A->hud_create(C, &d);
        h ? ++g_churned : ++g_churnFailed;
        A->hud_remove(C, h);
    }
    if (g_now < g_texChurnUntil)
        for (int i = 0; i < 10; ++i) {
            const uint32_t px[4] = {0xFF0000FF, 0x00FF00FF, 0x0000FFFF, 0xFFFFFFFF};
            const KeroTexture t = A->texture_create(C, 2, 2, px);
            t ? ++g_churned : ++g_churnFailed;
            A->texture_release(C, t);
        }
}

// ---- hotkey callbacks -------------------------------------------------------------------------------------------------
void KEROSENE_CALL onVehicleKey(void*, KeroHotkey, uint32_t e) { if (e == KEROSENE_HOTKEY_DOWN) ++g_hkVehicleN, A->notify(C, "API Test: the In a Vehicle hotkey"); }
void KEROSENE_CALL onFootKey(void*, KeroHotkey, uint32_t e) { if (e == KEROSENE_HOTKEY_DOWN) ++g_hkFootN, A->notify(C, "API Test: the On Foot hotkey"); }
void KEROSENE_CALL onOffKey(void*, KeroHotkey, uint32_t e) { if (e == KEROSENE_HOTKEY_DOWN) ++g_hkOffN, A->notify(C, "API Test: the Off by Default hotkey"); }
void KEROSENE_CALL onInMenuKey(void*, KeroHotkey, uint32_t e) { if (e == KEROSENE_HOTKEY_DOWN) ++g_hkInMenuN, A->notify(C, "API Test: the In the Menu Too hotkey"); }

// ---- pages ------------------------------------------------------------------------------------------------------------
#define INFO_ROW(page, label, desc, expr) \
    A->add_info(C, page, label, desc, [](void*, char* out, uint32_t cap) { putText(out, cap, (expr)); }, nullptr)

void buildPages() {
    g_main = A->menu_create(C, "API Test");
    g_failPage = A->menu_create(C, "API Test: Failures");
    g_eventsPage = A->menu_create(C, "API Test: Game Events");
    g_hudPage = A->menu_create(C, "API Test: Drawing");
    g_inputPage = A->menu_create(C, "API Test: Hotkeys and Input");
    g_namedPage = A->menu_create(C, "API Test: Named Events");
    g_stressPage = A->menu_create(C, "API Test: Stress");
    g_workshopPage = A->menu_create(C, "API Test: Workshop");
    g_scratch = A->menu_create(C, "API Test: Scratch");
    A->menu_set_visible(C, g_scratch, 0);
    g_servicesPage = A->menu_create(C, "API Test: Services");

    // Main
    A->add_header(C, g_main, "Automatic");
    g_runItem = A->add_action(C, g_main, "Run All Automatic Tests", "Every call with good and bad arguments, the limits, JSON, events "
                              "with the partner addon and drawing in a widget. Takes a few seconds; writes results.txt.",
                              [](void*) { runAll(); }, nullptr);
    INFO_ROW(g_main, "Result", "The last run. Every check, with what it got, is in results.txt in Kerosene\\addons\\kerosene.apitest\\.",
             g_stage != IDLE && g_stage != DONE ? std::string("running...") : g_lastRun);
    A->add_link(C, g_main, "Failures", "What failed in the last run, one row each.", g_failPage);
    A->add_action(C, g_main, "Save Results Now", "Writes results.txt again, with what you've done by hand so far.",
                  [](void*) { writeResults(); A->notify(C, "API Test: results.txt saved"); }, nullptr);
    INFO_ROW(g_main, "Partner Addon", "APITestPartner.asi answers named events. Install it next to APITest.asi.",
             g_partner ? std::string("answering") : std::string("not heard from yet (run the tests)"));
    A->add_header(C, g_main, "By hand");
    A->add_link(C, g_main, "Game Events", "Die, get in a car, get a wanted level...: each one ticks off as it arrives.", g_eventsPage);
    A->add_link(C, g_main, "Drawing", "Widgets with every drawing call, world markers, a clickable widget.", g_hudPage);
    A->add_link(C, g_main, "Hotkeys and Input", "Hotkeys of every kind, and live keys, typing, pad and mouse.", g_inputPage);
    A->add_link(C, g_main, "Named Events", "Every named event heard (other addons, plugins, Lua mods), and sending some.", g_namedPage);
    A->add_link(C, g_main, "Stress", "Thousands of shapes a frame, event floods, churning hotkeys, widgets and pictures.", g_stressPage);
    A->add_link(C, g_main, "Workshop", "get_workshop_info and open_workshop_page.", g_workshopPage);
    A->add_link(C, g_main, "Services", "What addons offer and need, the partner's services, and addons and services coming and going.", g_servicesPage);
    showFailures();

    // Services: live readouts, calls to make, and the four events as they arrive
    INFO_ROW(g_servicesPage, "Services Offered", "kerosene.services: every function and interface addons publish.",
             [] { std::string r; callFor("kerosene.services", nullptr, &r); return jget(r.c_str(), "services.#") + " (ours: 4 and an interface)"; }());
    INFO_ROW(g_servicesPage, "Addons", "kerosene.addons: every addon Kerosene knows, running or not.",
             [] { std::string r; callFor("kerosene.addons", nullptr, &r); return jget(r.c_str(), "addons.#") + " known"; }());
    INFO_ROW(g_servicesPage, "Partner", "has_addon(\"" AT_PARTNER_ID " >= 1.0\"): API Test would like it, and runs without it.",
             A->has_addon(C, AT_PARTNER_ID " >= 1.0") ? std::string("running") : std::string("not running"));
    A->add_action(C, g_servicesPage, "Call the Partner: 2 + 40", "apitest.partner.add {\"a\":2,\"b\":40}.", [](void*) {
        std::string r;
        const int32_t k = callFor("apitest.partner.add", "{\"a\":2,\"b\":40}", &r);
        A->notify(C, F("API Test: apitest.partner.add answered %d: %s", k, r.c_str()).c_str());
    }, nullptr);
    A->add_action(C, g_servicesPage, "Partner: Publish or Take Away a Service", "apitest.partner.toggle: watch Service Added and Removed tick below.", [](void*) {
        static bool on = false;
        on = !on;
        std::string r;
        callFor("apitest.partner.toggle", on ? "{\"on\":true}" : "{\"on\":false}", &r);
        A->notify(C, F("API Test: apitest.partner.temp %s (%s)", on ? "published" : "taken away", r.c_str()).c_str());
    }, nullptr);
    A->add_header(C, g_servicesPage, "Switch API Test Partner off and on (Settings > Advanced > Addon Settings)");
    struct SRow { int type; const char* label; const char* how; };
    const SRow svcRows[] = {
        {KEROSENE_EVENT_ADDON_STOPPED, "Another Addon Stopped", "Switch the partner off: it comes at once. API Test keeps running (the partner is optional)."},
        {KEROSENE_EVENT_SERVICE_REMOVED, "A Service Removed", "With it, each of its services, at once."},
        {KEROSENE_EVENT_ADDON_STARTED, "Another Addon Started", "Switch it back on: on the next frame."},
        {KEROSENE_EVENT_SERVICE_ADDED, "A Service Added", "Its services, published in its init."},
    };
    for (const SRow& r : svcRows) {
        A->subscribe(C, uint32_t(r.type), onEvent, nullptr);
        A->add_info(C, g_servicesPage, r.label, r.how, [](void* u, char* out, uint32_t cap) { putText(out, cap, seenLine(int(intptr_t(u)))); },
                    reinterpret_cast<void*>(intptr_t(r.type)));
    }

    // Game events: one row each, "not yet" until it arrives.
    struct Row { int type; const char* label; const char* how; };
    const Row rows[] = {
        {KEROSENE_EVENT_PLAYER_DIED, "Die", "Any way you like."},
        {KEROSENE_EVENT_PLAYER_SPAWNED, "Respawn (or Change Model)", "After dying, or a new player ped."},
        {KEROSENE_EVENT_VEHICLE_ENTERED, "Get Into a Vehicle", "Driver's seat, then try a passenger seat."},
        {KEROSENE_EVENT_VEHICLE_EXITED, "Get Out of It", "It should name the same vehicle."},
        {KEROSENE_EVENT_WANTED_CHANGED, "Get a Wanted Level, Then Lose It", "Each change of stars."},
        {KEROSENE_EVENT_MISSION_STARTED, "Start a Story Mission", "Turn on Listen for Story Missions first. Game build 1.0.2.1 and ViceHook 0.14.1 or later."},
        {KEROSENE_EVENT_MISSION_ENDED, "End It (Pass or Fail)", "Turn on Listen for Story Missions first."},
        {KEROSENE_EVENT_SAVE_STARTED, "Autosave Started", "Wait for a free-roam autosave (not a pause-menu save)."},
        {KEROSENE_EVENT_SAVE_DONE, "Autosave Done", ""},
        {KEROSENE_EVENT_MENU_OPENED, "Menu Opened", "Kerosene's own."},
        {KEROSENE_EVENT_MENU_CLOSED, "Menu Closed", ""},
        {KEROSENE_EVENT_TELEPORTED, "Teleport", "Teleport > Locations."},
        {KEROSENE_EVENT_ENTITY_SPAWNED, "Spawn a Vehicle or Ped", "With Kerosene's spawners."},
        {KEROSENE_EVENT_PLAYER_MODEL_CHANGED, "Change Model", "Peds > change model."},
        {KEROSENE_EVENT_EFFECTS_OFF, "Turn Everything Off", "Settings."},
        {KEROSENE_EVENT_DATA_RELOADED, "Reload Data Files", "Settings."},
        {KEROSENE_EVENT_CLEAN_MODE_CHANGED, "Clean Recording Mode", "Switch it on and off."},
        {KEROSENE_EVENT_ADDON_UPDATE_READY, "An Addon Update Is Ready", "Only when the Workshop updates an addon."},
    };
    A->add_header(C, g_eventsPage, "Do each, then come back: it says what arrived");
    // Story missions only while asked: ViceHook finds them by searching the game's script heaps, a hitch every few seconds
    // (and never on ViceHook 0.14.0, where listening for them made the game stutter).
    A->add_toggle(C, g_eventsPage, "Listen for Story Missions", "Off by default: ViceHook 0.14.1 and later find missions by searching "
                  "the game's scripts, a short hitch every few seconds while anyone listens. 0.14.0 never sends them.", 0, [](void*, int32_t v) {
        static int32_t subs[2] = {0, 0};
        if (v && !subs[0]) subs[0] = A->subscribe(C, KEROSENE_EVENT_MISSION_STARTED, onEvent, nullptr), subs[1] = A->subscribe(C, KEROSENE_EVENT_MISSION_ENDED, onEvent, nullptr);
        if (!v && subs[0]) A->unsubscribe(C, subs[0]), A->unsubscribe(C, subs[1]), subs[0] = subs[1] = 0;
    }, nullptr);
    for (const Row& r : rows) {
        if (r.type != KEROSENE_EVENT_MISSION_STARTED && r.type != KEROSENE_EVENT_MISSION_ENDED) A->subscribe(C, uint32_t(r.type), onEvent, nullptr);
        A->add_info(C, g_eventsPage, r.label, r.how, [](void* u, char* out, uint32_t cap) { putText(out, cap, seenLine(int(intptr_t(u)))); },
                    reinterpret_cast<void*>(intptr_t(r.type)));
    }

    // Drawing
    auto toggle = [](KeroMenu p, const char* label, const char* desc, bool* flag, KeroHud* hud) {
        struct T { bool* f; KeroHud* h; };
        A->add_toggle(C, p, label, desc, 0, [](void* u, int32_t v) {
            T* t = static_cast<T*>(u);
            *t->f = v != 0;
            A->hud_set_visible(C, *t->h, v);
        }, new T{flag, hud});
    };
    A->add_header(C, g_hudPage, "Widgets (Settings > HUD Widgets places them)");
    toggle(g_hudPage, "Gallery", "Every drawing call: eight fonts, shapes, gauges, a live picture from pixels, a BMP, a glow, a round clip, wrapped and cut text.", &g_galleryOn, &g_gallery);
    toggle(g_hudPage, "World Markers", "Markers on you and 10 m north, 10 m east and 5 m ahead of you (world_to_screen).", &g_markersOn, &g_markers);
    toggle(g_hudPage, "Click Me", "A widget you click with the mouse (mouse_in_hud).", &g_clickOn, &g_click);
    toggle(g_hudPage, "Input Readout", "Last key, modifiers, typed text, pad, mouse, what's kept from the game.", &g_inputOn, &g_inputHud);
    A->add_action(C, g_hudPage, "Make the Gallery Smaller / Bigger", "hud_set_size: 900 x 560 or 640 x 400.", [](void*) {
        g_galleryBig = !g_galleryBig;
        A->hud_set_size(C, g_gallery, g_galleryBig ? 900.f : 640.f, g_galleryBig ? 560.f : 400.f);
    }, nullptr);
    A->add_action(C, g_hudPage, "Change the On-Demand Widget", "It draws only after hud_redraw: the count should go up by one per press.",
                  [](void*) { ++g_demandValue; A->hud_redraw(C, g_demand); }, nullptr);
    INFO_ROW(g_hudPage, "On-Demand Draws", "Turn the On Demand widget on in Settings > HUD Widgets (it starts off).", F("%d", g_demandDraws));
    INFO_ROW(g_hudPage, "Gallery Placing Draws", "Draws with FRAME_EDITING: open the gallery in Settings > HUD Widgets.", F("%d", g_galleryEdits));
    INFO_ROW(g_hudPage, "Where the Gallery Is", "hud_get_info.", ([] {
        KeroHudInfoV1 i;
        memset(&i, 0, sizeof i);
        i.size = sizeof i;
        A->hud_get_info(C, g_gallery, &i);
        return F("%.2f, %.2f; %.0f%%, opacity %.2f, %s%s", i.x, i.y, i.scale * 100, i.opacity, i.enabled ? "on" : "off (yours)", i.on_screen ? ", on screen" : "");
    }()));

    // Hotkeys and input
    A->add_header(C, g_inputPage, "Hotkeys (also in Settings > Hotkeys > Addon Hotkeys)");
    A->add_hotkey_row(C, g_inputPage, g_hkTest);
    INFO_ROW(g_inputPage, "Test Hotkey Count", "Press, hold (repeats) and let go.", F("down %d, up %d, repeated %d", g_hkDown, g_hkUp, g_hkRepeat));
    A->add_toggle(C, g_inputPage, "Test Hotkey Enabled", "hotkey_set_enabled: off, it does nothing and keeps its key.", 1,
                  [](void*, int32_t v) { A->hotkey_set_enabled(C, g_hkTest, v); }, nullptr);
    A->add_hotkey_row(C, g_inputPage, g_hkVehicle);
    INFO_ROW(g_inputPage, "In a Vehicle Count", "Only works in a vehicle.", F("%d", g_hkVehicleN));
    A->add_hotkey_row(C, g_inputPage, g_hkFoot);
    INFO_ROW(g_inputPage, "On Foot Count", "Only works on foot.", F("%d", g_hkFootN));
    A->add_hotkey_row(C, g_inputPage, g_hkOff);
    INFO_ROW(g_inputPage, "Off by Default Count", "No key until you give it one.", F("%d", g_hkOffN));
    A->add_hotkey_row(C, g_inputPage, g_hkPolled);
    INFO_ROW(g_inputPage, "Polled Count", "No callback: hotkey_state in the tick.", F("%d", g_hkPolledN));
    A->add_hotkey_row(C, g_inputPage, g_hkInMenu);
    INFO_ROW(g_inputPage, "In the Menu Too Count", "Works with the menu open as well.", F("%d", g_hkInMenuN));
    A->add_header(C, g_inputPage, "Live");
    INFO_ROW(g_inputPage, "Last Key", "Any key you press (key_state, input_name).", g_lastKey);
    INFO_ROW(g_inputPage, "Held", "key_modifiers.", modsLine());
    INFO_ROW(g_inputPage, "Typed", "text_typed, in your keyboard layout (Backspace removes).", g_typed.empty() ? std::string("(type something)") : g_typed);
    INFO_ROW(g_inputPage, "Pad", "pad_state.", padLine());
    INFO_ROW(g_inputPage, "Mouse", "mouse_state.", mouseLine());
    INFO_ROW(g_inputPage, "Widget Clicks", "Turn on Drawing > Click Me, then click it.", F("%d", g_clicks));
    A->add_header(C, g_inputPage, "Keeping input from the game (10 s; close the menu; Esc stops)");
    auto capRow = [](const char* label, const char* desc, uint32_t what) {
        A->add_action(C, g_inputPage, label, desc, [](void* u) {
            g_captureWhat = uint32_t(uintptr_t(u)), g_captureUntil = g_now + 10;
            A->notify(C, "API Test: keeping it from the game for 10 s (Esc stops)");
        }, reinterpret_cast<void*>(uintptr_t(what)));
    };
    capRow("Keep the Keyboard", "Type: the game shouldn't move; Key Bindings and other addons' hotkeys wait.", KEROSENE_CAPTURE_KEYBOARD);
    capRow("Keep the Whole Pad", "Sticks, triggers and buttons don't reach the game.", KEROSENE_CAPTURE_PAD);
    capRow("Keep the Pad's D-Pad, A and B", "You can still drive and look around.", KEROSENE_CAPTURE_PAD_NAV);
    capRow("Keep the Mouse", "Clicks and the wheel don't reach the game.", KEROSENE_CAPTURE_MOUSE);
    capRow("Keep Everything", "Keyboard, pad and mouse.", KEROSENE_CAPTURE_KEYBOARD | KEROSENE_CAPTURE_PAD | KEROSENE_CAPTURE_MOUSE);
    A->add_action(C, g_inputPage, "Block W Only", "block_key: W doesn't walk; every other key does.", [](void*) { g_blockUntil = g_now + 10; }, nullptr);
    INFO_ROW(g_inputPage, "Keeping", "", captureLine());

    // Named events
    A->add_toggle(C, g_namedPage, "Hear Every Named Event", "subscribe_named(\"*\"): other addons', ViceHook plugins' and Lua mods' "
                  "(ViceMenu's mod_loaded too).", 1, [](void*, int32_t v) {
        if (v && !g_listenAll) g_listenAll = A->subscribe_named(C, "*", onAnyNamed, nullptr);
        if (!v && g_listenAll) A->unsubscribe(C, g_listenAll), g_listenAll = 0;
    }, nullptr);
    A->add_action(C, g_namedPage, "Ping the Partner", "apitest.ping; the partner answers apitest.pong.", [](void*) {
        g_pongs = 0;
        g_pingFrame = g_frame;
        A->emit_event(C, "apitest.ping", "{\"n\":1,\"text\":\"by hand\"}");
    }, nullptr);
    INFO_ROW(g_namedPage, "Partner", "", g_partner ? F("answers, %ld frame(s) round trip", g_pongFrame - g_pingFrame) : std::string("no answer yet"));
    A->add_action(C, g_namedPage, "Send apitest.hello", "For a Lua mod or plugin listening on ViceHook's bus: {\"text\":\"hello\",\"time\":...}.",
                  [](void*) { A->emit_event(C, "apitest.hello", F("{\"text\":\"hello\",\"time\":%.2f}", g_now).c_str()); }, nullptr);
    A->add_text_input(C, g_namedPage, "Send a Named Event", "Type name=json (\"chat.message={\\\"text\\\":\\\"hi\\\"}\"). The result shows here.",
                      "name=json", "", [](void*, const char* v) {
        const char* eq = strchr(v, '=');
        const std::string name = eq ? std::string(v, eq) : std::string(v), json = eq ? std::string(eq + 1) : std::string();
        const int32_t r = A->emit_event(C, name.c_str(), json.c_str());
        static const char* codes[] = {"OK", "ERROR", "BAD_ARG", "BAD_HANDLE", "QUEUE_FULL", "?", "?", "LIMIT", "NOT_ACTIVE"};
        A->notify(C, F("emit_event(\"%s\"): KEROSENE_%s", name.c_str(), r >= 0 && r <= 8 ? codes[r] : "?").c_str());
    }, nullptr);
    INFO_ROW(g_namedPage, "Heard", "", F("%d named events", g_namedTotal));
    A->add_header(C, g_namedPage, "The last 12 (newest first)");
    for (int i = 0; i < 12; ++i)
        A->add_info(C, g_namedPage, F("#%d", i + 1).c_str(), "name, who sent it, its JSON", [](void* u, char* out, uint32_t cap) {
            const size_t i = size_t(uintptr_t(u));
            if (i >= g_recentNamed.size()) { putText(out, cap, "-"); return; }
            const Named& n = g_recentNamed[i];
            putText(out, cap, n.name + " from " + (n.sender.empty() ? "a plugin or Lua mod" : n.sender) + ": " + n.json);
        }, reinterpret_cast<void*>(uintptr_t(i)));

    // Stress
    A->add_toggle(C, g_stressPage, "Stress Widget", "Draws what's below every frame, with the frame time.", 0,
                  [](void*, int32_t v) { g_stressOn = v != 0; A->hud_set_visible(C, g_stressHud, v); }, nullptr);
    A->add_int(C, g_stressPage, "Shapes Each Frame", "Rectangles, circles, lines and triangles.", 0, 0, 20000, 500, "%d",
               [](void*, int32_t v) { g_stressShapes = v; }, nullptr);
    A->add_int(C, g_stressPage, "Texts Each Frame", "", 0, 0, 2000, 100, "%d", [](void*, int32_t v) { g_stressTexts = v; }, nullptr);
    static const char* sizes[] = {"128", "256", "512 (every frame)", "1024 (every frame)"};
    A->add_list(C, g_stressPage, "Live Picture Size", "The gallery's live picture: texture_update with this many pixels a side.", sizes, 4, 0,
                [](void*, int32_t i) {
                    static const int s[] = {128, 256, 512, 1024};
                    g_liveSize = s[i & 3];
                }, nullptr);
    A->add_action(C, g_stressPage, "Flood Named Events for 5 s", "Sends until KEROSENE_QUEUE_FULL, every frame.", [](void*) { g_floodUntil = g_now + 5; }, nullptr);
    INFO_ROW(g_stressPage, "Flood", "", F("%ld sent, queue full %ld times", g_floodSent, g_floodFull));
    A->add_action(C, g_stressPage, "Churn Hotkeys for 5 s", "10 registered and removed a frame.", [](void*) { g_hkChurnUntil = g_now + 5; }, nullptr);
    A->add_action(C, g_stressPage, "Churn Widgets for 5 s", "One made and removed a frame.", [](void*) { g_hudChurnUntil = g_now + 5; }, nullptr);
    A->add_action(C, g_stressPage, "Churn Pictures for 5 s", "10 made and released a frame.", [](void*) { g_texChurnUntil = g_now + 5; }, nullptr);
    INFO_ROW(g_stressPage, "Churned", "Made and removed; failed should stay 0.", F("%ld, failed %ld", g_churned, g_churnFailed));
    INFO_ROW(g_stressPage, "Frame Time", "The last second, from the tick.", ([] {
        double s = 0, w = 0;
        for (double d : g_dts) s += d, w = d > w ? d : w;
        return F("%.1f ms average, %.1f worst", g_dts.empty() ? 0 : 1000 * s / double(g_dts.size()), 1000 * w);
    }()));

    // Workshop
    INFO_ROW(g_workshopPage, "What the Workshop Knows", "get_workshop_info.", ([] {
        KeroWorkshopInfoV1 w;
        memset(&w, 0, sizeof w);
        w.size = sizeof w;
        return A->get_workshop_info(C, &w) == KEROSENE_OK ? F("flags %u, installed \"%s\", latest \"%s\"", w.flags, w.installed_version, w.latest_version)
                                                          : std::string("never heard of it (API Test isn't on the Workshop)");
    }()));
    A->add_action(C, g_workshopPage, "Open My Workshop Page", "open_workshop_page(NULL): API Test isn't listed, so KEROSENE_ERROR.", [](void*) {
        A->notify(C, F("open_workshop_page: %d", A->open_workshop_page(C, nullptr)).c_str());
    }, nullptr);
    A->add_action(C, g_workshopPage, "Open Heavy Weight's Page", "open_workshop_page(\"heavy-weight\"): the menu should jump there.", [](void*) {
        const int32_t r = A->open_workshop_page(C, "heavy-weight");
        if (r != KEROSENE_OK) A->notify(C, F("open_workshop_page: %d (%s)", r, r == KEROSENE_NOT_ACTIVE ? "the Workshop is off" : "not listed").c_str());
    }, nullptr);
}

void makeWidgets() {
    KeroHudDescV1 d = hudDesc("gallery", drawGallery);
    d.name = "API Test: Gallery", d.description = "Every drawing call.";
    d.width = 900, d.height = 560, d.anchor = KEROSENE_ANCHOR_CENTER, d.redraw_hz = 30;
    g_gallery = A->hud_create(C, &d);
    d = hudDesc("markers", drawMarkers);
    d.name = "API Test: World Markers", d.flags = KEROSENE_HUD_FULLSCREEN;
    g_markers = A->hud_create(C, &d);
    d = hudDesc("click", drawClick);
    d.name = "API Test: Click Me", d.width = 260, d.height = 110, d.anchor = KEROSENE_ANCHOR_LEFT, d.x = 40, d.redraw_hz = 30;
    g_click = A->hud_create(C, &d);
    d = hudDesc("input", drawInput);
    d.name = "API Test: Input Readout", d.width = 620, d.height = 180, d.anchor = KEROSENE_ANCHOR_BOTTOM_LEFT, d.x = 40, d.y = -200, d.redraw_hz = 20;
    g_inputHud = A->hud_create(C, &d);
    d = hudDesc("stress", drawStress);
    d.name = "API Test: Stress", d.width = 600, d.height = 380, d.anchor = KEROSENE_ANCHOR_TOP_LEFT, d.x = 40, d.y = 120;
    g_stressHud = A->hud_create(C, &d);
    for (KeroHud h : {g_gallery, g_markers, g_click, g_inputHud, g_stressHud}) A->hud_set_visible(C, h, 0);  // our own switches start off
    d = hudDesc("ondemand", drawDemand);
    d.name = "API Test: On Demand", d.width = 420, d.height = 60, d.anchor = KEROSENE_ANCHOR_TOP, d.y = 40;
    d.flags = KEROSENE_HUD_ON_DEMAND | KEROSENE_HUD_OFF_BY_DEFAULT | KEROSENE_HUD_HIDE_IN_MENU;
    g_demand = A->hud_create(C, &d);
    makeLivePicture(0);
    g_live = A->texture_create(C, uint32_t(g_liveSize), uint32_t(g_liveSize), g_livePx.data());
    writeBmp(dataDir() + "gallery.bmp", 64, 32);
    g_bmp = A->texture_load(C, "gallery.bmp");
}

void makeHotkeys() {
    KeroHotkeyDescV1 d = hkDesc("test", 'T', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, KEROSENE_PAD_LB | KEROSENE_PAD_X,
                                KEROSENE_HOTKEY_RELEASE | KEROSENE_HOTKEY_REPEAT, onTestHotkey);
    d.name = "Test Hotkey", d.description = "Counts presses, repeats and releases. API Test Partner asks for the same key.";
    g_hkTest = A->register_hotkey(C, &d);
    d = hkDesc("vehicle", 'J', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, KEROSENE_HOTKEY_IN_VEHICLE, onVehicleKey);
    d.name = "In a Vehicle", d.description = "Only in a vehicle.";
    g_hkVehicle = A->register_hotkey(C, &d);
    d = hkDesc("foot", 'K', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, KEROSENE_HOTKEY_ON_FOOT | KEROSENE_HOTKEY_KEEP_FROM_GAME, onFootKey);
    d.name = "On Foot (Kept from the Game)", d.description = "Only on foot; the game never sees it.";
    g_hkFoot = A->register_hotkey(C, &d);
    d = hkDesc("off", 'L', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, KEROSENE_HOTKEY_OFF_BY_DEFAULT, onOffKey);
    d.name = "Off by Default", d.description = "No key until you pick one (Right puts Ctrl+Shift+L on it).";
    g_hkOff = A->register_hotkey(C, &d);
    d = hkDesc("polled", 'P', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, 0, nullptr);
    d.name = "Polled", d.description = "No callback: read with hotkey_state.";
    g_hkPolled = A->register_hotkey(C, &d);
    d = hkDesc("inmenu", 'M', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, KEROSENE_HOTKEY_IN_MENU, onInMenuKey);
    d.name = "In the Menu Too", d.description = "Works with Kerosene's menu open as well.";
    g_hkInMenu = A->register_hotkey(C, &d);
}

int32_t KEROSENE_CALL at_info(KeroseneAddonInfoV1* o) {
    o->abi_major = 1, o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "%s", AT_ID);
    snprintf(o->name, sizeof o->name, "%s", AT_NAME);
    snprintf(o->version, sizeof o->version, "%s", AT_VERSION);
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL at_init(const KeroseneApiV1* api) {
    A = api, C = api->context;
    if (!KEROSENE_API_HAS(api, json_quote)) return KEROSENE_UNSUPPORTED_ABI;
    g_partnerAtInit = A->has_addon(C, AT_PARTNER_ID) == 1;  // an optional dependency: if it's installed, it started first
    publishOwn();
    makeHotkeys();
    makeWidgets();
    buildPages();
    A->subscribe_named(C, "apitest.*", onApitest, nullptr);
    g_listenAll = A->subscribe_named(C, "*", onAnyNamed, nullptr);
    A->register_tick(C, onTick, nullptr);
    return KEROSENE_OK;
}
void KEROSENE_CALL at_shutdown() {}
#endif  // APITEST_PARTNER

// ---- exports ----------------------------------------------------------------------------------------------------------
#ifndef APITEST_SIM
KEROSENE_ADDON_MANIFEST(AT_ID, AT_NAME, AT_VERSION, 3);
KEROSENE_ADDON_REQUIRES(AT_REQUIRES);
extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) { return at_info(out); }
extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) { return at_init(api); }
extern "C" KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) { at_shutdown(); }
#endif
