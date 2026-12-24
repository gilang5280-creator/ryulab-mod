// The simulator's input run (KEROSENE_SIM_INPUT=1, 0.13.5, addon API 1.3): a fake addon with hotkeys (a key with Ctrl,
// a held one that repeats and tells its release, a pad combo, one polled instead of called, defaults that clash), its
// reading of keys, typed text, the pad and the mouse, and its own screen keeping input from the game; a second addon
// whose hotkey pauses while the first has the keyboard; and the player's side in Settings > Hotkeys > Addon Hotkeys.
#include "kerosene.h"
#include "workshop_harness.h"

#include <sys/stat.h>

namespace {
struct Input {
    const KeroseneApiV1* api = nullptr;
    KeroHotkey toggle = 0, boost = 0, padOnly = 0, clash = 0, clash2 = 0, badPad = 0, dup = 0, polled = 0, later = 0, menuKey = 0;
    int toggles = 0, padHits = 0, menuHits = 0;
    int boostDown = 0, boostUp = 0, boostRep = 0;
    uint32_t qSeen = 0;              // every key_state bit 'Q' showed
    int qPressed = 0, qReleased = 0, qDown = 0;
    int polledPressed = 0;
    std::string typed;
    bool wantTyped = false;
    bool screen = false;             // its own screen is open: it keeps input from the game
    uint32_t want = 0, took = 0;
    int32_t blockU = -1;
    KeroPadStateV1 pad{};
    KeroMouseStateV1 mouse{};
    int32_t padResult = -1, mouseResult = -1;
    uint32_t padPressed = 0;
    float wheelSum = 0;
    KeroHud widget = 0;
    KeroMenu page = 0;
    KeroItem row = 0;
} gI;
int gOtherHits = 0;
const KeroseneApiV1* gOther = nullptr;

// The mouse, as ViceHook 0.12.0's getMouseState gives it.
struct VhMouseSim { uint32_t size; float x, y; BOOL inside; uint32_t buttons; int32_t wheel; };
VhMouseSim gM{sizeof(VhMouseSim), 0.5f, 0.5f, TRUE, 0, 0};
BOOL simMouse(VhMouseSim* out) {
    *out = gM;
    return TRUE;
}
std::vector<int> gVhBlocked;
void simBlockGameKey(int vk) { gVhBlocked.push_back(vk); }

void KEROSENE_CALL onHotkey(void*, KeroHotkey h, uint32_t ev) {
    if (h == gI.toggle && ev == KEROSENE_HOTKEY_DOWN) ++gI.toggles;
    if (h == gI.padOnly && ev == KEROSENE_HOTKEY_DOWN) ++gI.padHits;
    if (h == gI.menuKey && ev == KEROSENE_HOTKEY_DOWN) ++gI.menuHits;
    if (h == gI.boost) {
        if (ev == KEROSENE_HOTKEY_DOWN) ++gI.boostDown;
        if (ev == KEROSENE_HOTKEY_UP) ++gI.boostUp;
        if (ev == KEROSENE_HOTKEY_REPEATED) ++gI.boostRep;
    }
}
void KEROSENE_CALL onTick(void*, double) {
    const KeroseneApiV1* a = gI.api;
    void* c = a->context;
    const uint32_t q = a->key_state(c, 'Q');
    gI.qSeen |= q;
    gI.qPressed += (q & KEROSENE_INPUT_PRESSED) != 0;
    gI.qReleased += (q & KEROSENE_INPUT_RELEASED) != 0;
    gI.qDown += (q & KEROSENE_INPUT_DOWN) != 0;
    gI.polledPressed += (a->hotkey_state(c, gI.polled) & KEROSENE_INPUT_PRESSED) != 0;
    if (gI.wantTyped) {
        char buf[64];
        if (a->text_typed(c, buf, sizeof buf)) gI.typed += buf;
    }
    gI.pad.size = sizeof gI.pad;
    gI.padResult = a->pad_state(c, &gI.pad);
    gI.padPressed |= gI.pad.pressed;
    gI.mouse.size = sizeof gI.mouse;
    gI.mouseResult = a->mouse_state(c, &gI.mouse);
    gI.wheelSum += gI.mouse.wheel;
    if (gI.screen) {
        gI.took = a->input_capture(c, gI.want);
        gI.blockU = a->block_key(c, 'U');
    }
}
void KEROSENE_CALL drawPanel(void*, const KeroHudFrameV1* f) { gI.api->draw_rect(gI.api->context, 0, 0, f->width, f->height, 0x000000A0); }

int32_t KEROSENE_CALL inInfo(KeroseneAddonInfoV1* o) {
    o->abi_major = 1, o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "test.input"), snprintf(o->name, sizeof o->name, "Input Tester"), snprintf(o->version, sizeof o->version, "1.0");
    return KEROSENE_OK;
}
KeroHotkey reg(const char* id, const char* name, uint32_t key, uint32_t mods, uint32_t pad, uint32_t flags, bool callback = true) {
    KeroHotkeyDescV1 d{sizeof d};
    d.id = id, d.name = name, d.description = "A test hotkey", d.key = key, d.mods = mods, d.pad = pad, d.flags = flags;
    d.callback = callback ? onHotkey : nullptr;
    return gI.api->register_hotkey(gI.api->context, &d);
}
int32_t KEROSENE_CALL inInit(const KeroseneApiV1* a) {
    gI.api = a;
    void* c = a->context;
    gI.toggle = reg("toggle", "Toggle Radar", 'K', KEROSENE_MOD_CTRL, 0, 0);
    gI.boost = reg("boost", "Boost", 'B', 0, 0, KEROSENE_HOTKEY_RELEASE | KEROSENE_HOTKEY_REPEAT);
    gI.padOnly = reg("pad", "Pad Only", 0, 0, KEROSENE_PAD_RB | KEROSENE_PAD_Y, 0);
    gI.clash = reg("clash", "Clash", uint32_t(ui::hotkey(ui::Hotkey::Noclip)), 0, 0, 0);
    gI.clash2 = reg("clash2", "Clash Two", 'K', KEROSENE_MOD_CTRL, 0, 0);
    gI.badPad = reg("badpad", "Bad Pad", 0, 0, KEROSENE_PAD_A, 0);
    gI.dup = reg("toggle", "Again", 'M', 0, 0, 0);
    gI.polled = reg("polled", "Polled", 'J', 0, 0, KEROSENE_HOTKEY_KEEP_FROM_GAME, false);
    gI.later = reg("later", "Later", 'L', 0, 0, KEROSENE_HOTKEY_OFF_BY_DEFAULT);
    gI.menuKey = reg("inmenu", "In Menu", 'N', KEROSENE_MOD_SHIFT, 0, KEROSENE_HOTKEY_IN_MENU);
    a->register_tick(c, onTick, nullptr);
    KeroHudDescV1 d{sizeof d};
    d.id = "panel", d.name = "Panel", d.width = 200, d.height = 100, d.anchor = KEROSENE_ANCHOR_CENTER, d.draw = drawPanel, d.redraw_hz = 10;
    gI.widget = a->hud_create(c, &d);
    gI.page = a->menu_create(c, "Input Tester");
    gI.row = a->add_hotkey_row(c, gI.page, gI.toggle);
    return KEROSENE_OK;
}
void KEROSENE_CALL inShutdown() {}

void KEROSENE_CALL onOther(void*, KeroHotkey, uint32_t ev) { gOtherHits += ev == KEROSENE_HOTKEY_DOWN; }
int32_t KEROSENE_CALL otherInfo(KeroseneAddonInfoV1* o) {
    o->abi_major = 1, o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "test.other"), snprintf(o->name, sizeof o->name, "Other Tester"), snprintf(o->version, sizeof o->version, "1.0");
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL otherInit(const KeroseneApiV1* a) {
    gOther = a;
    KeroHotkeyDescV1 d{sizeof d};
    d.id = "h", d.name = "Other H", d.key = 'H', d.callback = onOther;
    a->register_hotkey(a->context, &d);
    return KEROSENE_OK;
}
void KEROSENE_CALL otherShutdown() {}
}  // namespace

bool inputTest(WsHarness& h) {
    simVhExports()["getMouseState"] = reinterpret_cast<FARPROC>(&simMouse);
    simVhExports()["blockGameKey"] = reinterpret_cast<FARPROC>(&simBlockGameKey);
    h.pad(0, 0, 0, 0, 0);
    h.attach();
    const std::string ini = h.root + "mods/Kerosene/settings.ini";
    auto slurp = [](const std::string& p) { std::string s; FILE* f = fopen(p.c_str(), "rb"); char b[4096]; size_t n; while (f && (n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); if (f) fclose(f); return s; };
    auto loggedSince = [&](const std::string& s, size_t from) { for (size_t i = from; i < h.logs->size(); ++i) if ((*h.logs)[i].find(s) != std::string::npos) return true; return false; };
    auto notedSince = [&](const std::string& s, size_t from) { for (size_t i = from; i < h.notes->size(); ++i) if ((*h.notes)[i].find(s) != std::string::npos) return true; return false; };
    auto rowValue = [&](const std::string& label) {  // "label|value" from the page's drawing
        for (auto& x : h.labels()) if (x.rfind(label, 0) == 0) return x;
        return std::string();
    };
    auto hasLabel = [&](const std::string& s) { for (auto& x : h.labels()) if (x.rfind(s, 0) == 0) return true; return false; };
    auto combo = [&](int mod, int vk) { h.key(mod, true); h.frames(1); h.tap(vk); h.key(mod, false); h.frames(2); };

    printf("== 0.13.5 addon hotkeys and input (addon API 1.3)\n");
    const size_t l0 = h.logs->size();
    addons::Module mod{inInfo, inInit, inShutdown, 0x7900, "InputTester.asi"};
    h.check(addons::load(mod), "an addon with hotkeys loads");
    h.check(gI.toggle && gI.boost && gI.padOnly && gI.polled && gI.later && gI.menuKey, "its hotkeys are registered");
    h.check(!gI.dup, "a second hotkey with the same id is refused");
    h.check(gI.clash && gI.clash2 && gI.badPad, "hotkeys whose defaults clash still register");
    h.check(loggedSince("hotkey clash starts with no key", l0) && loggedSince("hotkey clash2 starts with no key", l0),
            "a default that's Kerosene's (Noclip) or the addon's own other hotkey's starts with no key, and the log says why");
    h.check(loggedSince("a pad combo is two KEROSENE_PAD_* buttons", l0), "a pad combo of one button is refused (logged)");
    addons::Module other{otherInfo, otherInit, otherShutdown, 0x7A00, "OtherTester.asi"};
    h.check(addons::load(other), "a second addon with a hotkey loads");
    h.frames(5);
    {
        KeroHotkeyInfoV1 info{sizeof info};
        const int32_t r = gI.api->hotkey_get_info(gI.api->context, gI.toggle, &info);
        h.check(r == KEROSENE_OK && info.key == 'K' && info.mods == KEROSENE_MOD_CTRL && std::string(info.key_text) == "Ctrl+K" && !*info.pad_text,
                util::fmt("hotkey_get_info: Ctrl+K (%s)", info.key_text));
        gI.api->hotkey_get_info(gI.api->context, gI.padOnly, &info);
        h.check(info.pad == (KEROSENE_PAD_RB | KEROSENE_PAD_Y) && std::string(info.pad_text) == "RB + Y", util::fmt("... and the pad combo's name (%s)", info.pad_text));
        gI.api->hotkey_get_info(gI.api->context, gI.later, &info);
        h.check(info.key == 0, "OFF_BY_DEFAULT: no key until the player picks one");
        char name[48];
        gI.api->input_name(gI.api->context, VK_F6, KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, KEROSENE_PAD_LB | KEROSENE_PAD_A, name, sizeof name);
        h.check(std::string(name) == "Ctrl+Shift+F6 / LB + A", util::fmt("input_name: a key and a combo (%s)", name));
        gI.api->input_name(gI.api->context, 0, 0, KEROSENE_PAD_B, name, sizeof name);
        h.check(std::string(name) == "B", util::fmt("input_name: one pad button (%s)", name));
        const uint32_t n = gI.api->input_name(gI.api->context, VK_F6, KEROSENE_MOD_CTRL, 0, name, 4);
        h.check(n == 7 && std::string(name) == "Ctr", util::fmt("input_name: cut to the room given, whole length returned (%u, %s)", n, name));
    }

    printf("-- hotkeys run\n");
    combo(VK_CONTROL, 'K');
    h.check(gI.toggles == 1, util::fmt("Ctrl+K runs Toggle Radar once (%d)", gI.toggles));
    h.tap('K'); h.frames(2);
    h.check(gI.toggles == 1, "K alone doesn't");
    h.key('B', true); h.frames(60); h.key('B', false); h.frames(3);
    h.check(gI.boostDown == 1 && gI.boostUp == 1 && gI.boostRep >= 8 && gI.boostRep <= 14,
            util::fmt("B held a second: down once, repeats (%d), and its release (KEROSENE_HOTKEY_RELEASE)", gI.boostRep));
    combo(VK_SHIFT, 'B');
    h.check(gI.boostDown == 2, "B with Shift held (sprinting) still runs B");
    h.pad(KEROSENE_PAD_RB, 0, 0, 0, 0); h.frames(3);
    h.pad(KEROSENE_PAD_RB | KEROSENE_PAD_Y, 0, 0, 0, 0); h.frames(3);
    h.pad(0, 0, 0, 0, 0); h.frames(3);
    h.check(gI.padHits == 1, util::fmt("hold RB, press Y: the pad combo runs it (%d)", gI.padHits));
    h.keyFilter(true);
    h.blockedKeys();
    h.tap('J'); h.frames(2);
    const std::vector<int> kept = h.blockedKeys();
    h.check(gI.polledPressed == 1, util::fmt("a hotkey with no callback: hotkey_state says PRESSED for one frame (%d)", gI.polledPressed));
    h.check(std::count(kept.begin(), kept.end(), int('J')) > 0, "KEEP_FROM_GAME: J is kept from the game");
    gI.api->hotkey_set_enabled(gI.api->context, gI.toggle, 0);
    combo(VK_CONTROL, 'K');
    h.check(gI.toggles == 1, "hotkey_set_enabled 0: Ctrl+K does nothing");
    gI.api->hotkey_set_enabled(gI.api->context, gI.toggle, 1);
    h.tap(VK_F7); h.frames(4);
    combo(VK_CONTROL, 'K');
    combo(VK_SHIFT, 'N');
    h.check(gI.toggles == 1 && gI.menuHits == 1, util::fmt("with the menu open only IN_MENU hotkeys run (%d %d)", gI.toggles, gI.menuHits));
    h.tap(VK_F7); h.frames(4);

    printf("-- reading keys, text, the pad and the mouse\n");
    h.tap('Q'); h.frames(2);
    h.check(gI.qPressed == 1 && gI.qReleased == 1 && gI.qDown >= 1 && !(gI.qSeen & KEROSENE_INPUT_REPEATED),
            util::fmt("key_state: Q pressed once, held, released once (%d %d %d)", gI.qPressed, gI.qDown, gI.qReleased));
    h.check(gI.api->key_modifiers(gI.api->context) == 0, "key_modifiers: none held");
    gI.wantTyped = true;
    h.frames(2);
    h.key(VK_SHIFT, true); h.frames(1); h.tap('H'); h.key(VK_SHIFT, false); h.frames(1);
    h.tap('I'); h.tap(VK_SPACE); h.tap('2'); h.frames(2);
    h.check(gI.typed == "Hi 2", util::fmt("text_typed: what was typed, Shift included (\"%s\")", gI.typed.c_str()));
    gI.wantTyped = false;
    h.pad(KEROSENE_PAD_A, 32767, 3000, 255, 0); h.frames(3);
    h.check(gI.padResult == KEROSENE_OK && gI.pad.connected && gI.pad.kind == KEROSENE_PAD_KIND_XBOX && (gI.pad.buttons & KEROSENE_PAD_A) &&
                (gI.padPressed & KEROSENE_PAD_A) && gI.pad.left_x > 0.99f && std::fabs(gI.pad.left_y) < 0.1f && gI.pad.left_trigger > 0.99f &&
                (gI.pad.buttons & KEROSENE_PAD_LT),
            util::fmt("pad_state: A, the left stick right (%.2f, %.2f), the left trigger (%.2f, LT)", gI.pad.left_x, gI.pad.left_y, gI.pad.left_trigger));
    h.pad(0, 5000, 0, 0, 0); h.frames(3);
    h.check(gI.pad.left_x == 0.f && !(gI.pad.buttons & KEROSENE_PAD_A), "a small push is in the dead zone (0)");
    h.frames(30);
    gM.x = 0.25f, gM.y = 0.75f; h.frames(1);
    gM.x = 0.5f, gM.y = 0.5f, gM.buttons = 1, gM.wheel += 240; h.frames(1);
    h.check(gI.mouseResult == KEROSENE_OK && gI.mouse.inside && std::fabs(gI.mouse.dx - 480.f) < 1.f && std::fabs(gI.mouse.dy + 270.f) < 1.f &&
                (gI.mouse.pressed & KEROSENE_MOUSE_LEFT) && std::fabs(gI.mouse.wheel - 2.f) < 0.01f,
            util::fmt("mouse_state: moved (%.0f, %.0f) px, the left button down, 2 notches (%.1f)", gI.mouse.dx, gI.mouse.dy, gI.mouse.wheel));
    h.check(gI.api->key_state(gI.api->context, VK_LBUTTON) & KEROSENE_INPUT_DOWN, "key_state(VK_LBUTTON): the mouse's left button");
    gM.buttons = 0; h.frames(1);
    h.check(gI.mouse.released & KEROSENE_MOUSE_LEFT, "... and let go");
    {
        float at[2] = {0, 0};
        const int32_t in = gI.api->mouse_in_hud(gI.api->context, gI.widget, at);
        h.check(in == 1 && std::fabs(at[0] - 100.f) < 1.f && std::fabs(at[1] - 50.f) < 1.f,
                util::fmt("mouse_in_hud: the pointer at the window's middle is in the middle of a centred widget (%.1f, %.1f)", at[0], at[1]));
        gM.x = 0.05f; h.frames(1);
        h.check(gI.api->mouse_in_hud(gI.api->context, gI.widget, at) == 0 && at[0] < 0, "... and off it, to its left");
        gI.api->hud_set_visible(gI.api->context, gI.widget, 0); h.frames(2);
        h.check(gI.api->mouse_in_hud(gI.api->context, gI.widget, at) == -1, "-1 for a widget that isn't shown");
    }

    printf("-- the addon's own screen keeps input from the game\n");
    gI.screen = true;
    gI.want = KEROSENE_CAPTURE_KEYBOARD | KEROSENE_CAPTURE_PAD | KEROSENE_CAPTURE_MOUSE;
    h.blockedKeys();
    const int kept0 = h.padKept();
    h.frames(3);
    h.check(gI.took == gI.want, util::fmt("input_capture: keyboard, pad and mouse all took (%u)", gI.took));
    h.check((h.blocked() & VH_BLOCK_KEYBOARD) && (h.blocked() & 4u) && h.padKept() > kept0,
            util::fmt("ViceHook keeps the keyboard and the mouse, and the pad is kept (flags %u)", h.blocked()));
    h.check(gI.blockU == KEROSENE_OK, "block_key: U kept");
    const int other0 = gOtherHits;  // (Shift+H, typed above, ran it)
    h.tap('H'); h.frames(2);
    h.check(gOtherHits == other0, "another addon's hotkey pauses while this one has the keyboard");
    combo(VK_CONTROL, 'K');
    h.check(gI.toggles == 2, "its own hotkey still runs (to close its screen)");
    gI.screen = false;
    h.frames(3);
    h.check(!(h.blocked() & VH_BLOCK_KEYBOARD) && !(h.blocked() & 4u), "stops keeping them a frame after it stops asking");
    h.tap('H'); h.frames(2);
    h.check(gOtherHits == other0 + 1, "... and the other addon's hotkey runs again");
    h.keyFilter(false);
    gVhBlocked.clear();
    h.check(gI.api->block_key(gI.api->context, 'U') == KEROSENE_OK && gVhBlocked.size() == 1, "no key filter: block_key goes through ViceHook's blockGameKey");

    printf("-- Settings > Hotkeys > Addon Hotkeys\n");
    h.tap(VK_F7); h.frames(5);
    h.check(h.open("Settings") && h.open("Hotkeys"), "Settings > Hotkeys");
    h.check(hasLabel("Addon Hotkeys"), "lists Addon Hotkeys");
    h.check(h.open("Addon Hotkeys"), "Addon Hotkeys");
    h.frames(2);
    h.check(hasLabel("---- Input Tester ----") && hasLabel("---- Other Tester ----") && hasLabel("Toggle Radar") && hasLabel("Pad Only"),
            "a heading per addon, a row per hotkey");
    h.check(h.select("Toggle Radar", 20), "Toggle Radar");
    h.tap(VK_RETURN); h.frames(2);
    combo(VK_CONTROL, 'P');
    h.frames(3);
    h.check(gI.api->hotkey_get_info && [&] { KeroHotkeyInfoV1 i{sizeof i}; gI.api->hotkey_get_info(gI.api->context, gI.toggle, &i); return i.key == 'P' && i.mods == KEROSENE_MOD_CTRL; }(),
            "picked Ctrl+P for it");
    h.frames(70);
    h.check(slurp(ini).find("addon_hotkey.test.input.toggle=Ctrl+P|none") != std::string::npos, "kept in settings.ini");
    const size_t n0 = h.notes->size();
    h.tap(VK_RETURN); h.frames(2);
    h.tap('H'); h.frames(3);
    h.check(notedSince("Other Tester's Other H", n0), "another addon's key is refused, and says whose it is");
    h.tap(VK_RETURN); h.frames(2);
    h.tap(ui::hotkey(ui::Hotkey::Noclip)); h.frames(3);
    h.check([&] { KeroHotkeyInfoV1 i{sizeof i}; gI.api->hotkey_get_info(gI.api->context, gI.toggle, &i); return i.key == 'P'; }(),
            "Kerosene's Noclip key is refused, and it keeps Ctrl+P");
    h.tap(VK_RIGHT); h.frames(3);
    h.check([&] { KeroHotkeyInfoV1 i{sizeof i}; gI.api->hotkey_get_info(gI.api->context, gI.toggle, &i); return i.key == 'K'; }(), "Right: back to the addon's Ctrl+K");
    h.frames(70);
    h.check(slurp(ini).find("addon_hotkey.test.input.toggle=") == std::string::npos, "... and its line leaves settings.ini");
    h.check(h.select("Later", 30), "Later (off by default)");
    h.tap(VK_RIGHT); h.frames(3);
    h.check([&] { KeroHotkeyInfoV1 i{sizeof i}; gI.api->hotkey_get_info(gI.api->context, gI.later, &i); return i.key == 'L'; }(), "Right puts the addon's suggested L on it");
    h.frames(70);
    h.check(slurp(ini).find("addon_hotkey.test.input.later=L|none") != std::string::npos, "kept (it differs from no key)");
    h.tap(VK_BACK); h.frames(2);
    // Kerosene's own hotkeys and Key Bindings refuse an addon's key.
    const size_t n1 = h.notes->size();
    h.check(h.select("Noclip", 30), "Hotkeys > Noclip");
    h.tap(VK_RETURN); h.frames(2);
    h.tap('J'); h.frames(3);
    h.check(notedSince("Input Tester's Polled", n1), "Kerosene's Noclip can't take J: it's the addon's Polled hotkey");
    h.tap(VK_F7); h.frames(3);

    printf("-- on the addon's own page\n");
    h.tap(VK_F7); h.frames(3);
    for (int i = 0; i < 8 && !(hasLabel("Addons") && hasLabel("Settings")); ++i) { h.tap(VK_BACK); h.frames(2); }
    h.check(h.open("Addons") && h.open("Input Tester"), "Addons > Input Tester");
    h.frames(2);
    h.check(gI.row && hasLabel("Toggle Radar"), "add_hotkey_row: its row is there");
    h.check(h.select("Toggle Radar", 5), "its row");
    h.tap(VK_RETURN); h.frames(2);
    h.key(VK_MENU, true); h.frames(1); h.tap('G'); h.key(VK_MENU, false); h.frames(3);
    h.check([&] { KeroHotkeyInfoV1 i{sizeof i}; gI.api->hotkey_get_info(gI.api->context, gI.toggle, &i); return i.key == 'G' && i.mods == KEROSENE_MOD_ALT; }(),
            "picked Alt+G from the addon's page");
    h.tap(VK_F7); h.frames(3);
    combo(VK_MENU, 'G');
    h.check(gI.toggles == 3, util::fmt("and Alt+G runs it (%d)", gI.toggles));
    h.frames(70);

    printf("-- the addon stops\n");
    gI.api->hotkey_remove(gI.api->context, gI.boost);
    h.tap('B'); h.frames(2);
    h.check(gI.boostDown == 2, "hotkey_remove: B does nothing now");
    addons::reap({0x7A00});  // the first addon's module is gone
    h.frames(3);
    h.check(slurp(ini).find("addon_hotkey.test.input.toggle=Alt+G|none") != std::string::npos, "its hotkeys' lines stay in settings.ini for next time");
    h.tap(VK_F7); h.frames(3);
    for (int i = 0; i < 8 && !(hasLabel("Addons") && hasLabel("Settings")); ++i) { h.tap(VK_BACK); h.frames(2); }
    h.check(h.open("Settings") && h.open("Hotkeys") && h.open("Addon Hotkeys"), "Addon Hotkeys again");
    h.frames(2);
    h.check(!hasLabel("Toggle Radar") && hasLabel("Other H"), "only the addon still running is listed");
    (void)rowValue;
    return true;
}
