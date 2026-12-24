// Example Addon: a small Kerosene addon with one of each kind of item, events, a changing list, its data folder and
// an added vehicle, (API 1.2, Kerosene 0.12.1) spawning through Kerosene, and (API 1.3, Kerosene 0.13.5) a HUD widget,
// hotkeys the player can rebind, and a small typing screen that keeps the keyboard from the game while it's open.
// See docs\ADDONS.md. By NaVAWU
// (github.com/NaVAWU), pull request #30; the Spawning page uses the calls from Kyuhl's pull request #102.
// Build with build.bat, then copy ExampleAddon.asi next to Kerosene.asi in the mods folder.
#include "kerosene_addon.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {
const KeroseneApiV1* g_api = nullptr;
double g_seconds = 0;
bool g_counting = true;
int g_speed = 1;
int g_unit = 0;  // 0 seconds, 1 minutes
char g_name[64] = "Timer";
KeroMenu g_eventsPage = 0;
char g_recent[5][96];  // the latest events, newest first
int g_recentCount = 0;
// (API 1.3) hotkeys and the typing screen: see "Hotkeys and input" below
enum { kVkBack = 0x08, kVkReturn = 0x0D, kVkEscape = 0x1B };
KeroHotkey g_pauseKey = 0, g_resetKey = 0;
KeroItem g_nameItem = 0;
bool g_typing = false;
char g_typed[64] = "";

void onHello(void*) { g_api->notify(g_api->context, "Hello from the example addon"); }
void onCounting(void*, int32_t v) { g_counting = v != 0; }
void onSpeed(void*, int32_t v) { g_speed = v; }
void onUnit(void*, int32_t v) { g_unit = v; }
void onName(void*, const char* v) { snprintf(g_name, sizeof g_name, "%s", v); }
void onReset(void*) { g_seconds = 0; }

void typingTick();

void onTick(void*, double dt) {
    if (g_counting) g_seconds += dt * g_speed;
    if (g_typing) typingTick();
}

void onCounterText(void*, char* out, uint32_t capacity) {
    if (g_unit == 0) snprintf(out, capacity, "%s: %.1f s", g_name, g_seconds);
    else snprintf(out, capacity, "%s: %.2f min", g_name, g_seconds / 60.0);
}

// Runs on the worker fiber, where a job could call natives and wait for the game.
void job(void*) { g_api->log(g_api->context, KEROSENE_LOG_INFO, "the job ran on the worker fiber"); }

void onJob(void*) {
    if (g_api->post_job(g_api->context, "Example job", job, nullptr) == KEROSENE_QUEUE_FULL)
        g_api->notify(g_api->context, "Too many jobs waiting");
}

// Events arrive on the UI fiber, like every callback. The page lists the latest few.
void onHello2(void*);
void showRecent() {
    g_api->menu_clear(g_api->context, g_eventsPage);  // a list that changes is rebuilt this way
    if (KEROSENE_API_HAS(g_api, emit_event))  // (API 1.3)
        g_api->add_action(g_api->context, g_eventsPage, "Send a Hello Event", "Sends example.hello, with the counter's name "
                          "and time as JSON, to every addon, ViceHook plugin and Lua mod listening.", onHello2, nullptr);
    for (int i = 0; i < g_recentCount; ++i) g_api->add_info(g_api->context, g_eventsPage, g_recent[i], "", nullptr, nullptr);
    if (!g_recentCount) g_api->add_info(g_api->context, g_eventsPage, "Nothing yet: teleport or spawn a car.", "", nullptr, nullptr);
}

void onEvent(void*, const KeroEventV1* e) {
    char line[96] = "";
    if (e->type == KEROSENE_EVENT_ENTITY_SPAWNED) snprintf(line, sizeof line, "Spawned a %s", static_cast<const KeroEntitySpawnedV1*>(e->data)->kind == KEROSENE_ENTITY_VEHICLE ? "vehicle" : "ped");
    else if (e->type == KEROSENE_EVENT_TELEPORTED) {
        const KeroTeleportedV1* t = static_cast<const KeroTeleportedV1*>(e->data);
        snprintf(line, sizeof line, "Teleported to %.0f, %.0f", t->x, t->y);
    } else if (e->type == KEROSENE_EVENT_EFFECTS_OFF) snprintf(line, sizeof line, "Everything switched off");
    // (API 1.3) the game's own events
    else if (e->type == KEROSENE_EVENT_PLAYER_DIED) snprintf(line, sizeof line, "You died");
    else if (e->type == KEROSENE_EVENT_PLAYER_SPAWNED) snprintf(line, sizeof line, "You're back (or someone new)");
    else if (e->type == KEROSENE_EVENT_VEHICLE_ENTERED || e->type == KEROSENE_EVENT_VEHICLE_EXITED) {
        const KeroVehicleEventV1* v = static_cast<const KeroVehicleEventV1*>(e->data);
        snprintf(line, sizeof line, "%s a vehicle%s", e->type == KEROSENE_EVENT_VEHICLE_ENTERED ? "Got into" : "Left",
                 v->driver ? " (driving)" : "");
    } else if (e->type == KEROSENE_EVENT_WANTED_CHANGED) {
        const KeroWantedEventV1* w = static_cast<const KeroWantedEventV1*>(e->data);
        snprintf(line, sizeof line, "Wanted: %d stars (was %d)", w->level, w->was);
    } else if (e->type == KEROSENE_EVENT_MISSION_STARTED || e->type == KEROSENE_EVENT_MISSION_ENDED)
        snprintf(line, sizeof line, "Mission %s", e->type == KEROSENE_EVENT_MISSION_STARTED ? "started" : "ended");
    else if (e->type == KEROSENE_EVENT_SAVE_DONE) snprintf(line, sizeof line, "The game autosaved");
    // (API 1.3) a named event from another addon, plugin or Lua mod: its name, who sent it, and its "text" if it has one
    else if (e->type == KEROSENE_EVENT_NAMED) {
        const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
        char text[48] = "";
        g_api->json_get(g_api->context, n->json, "text", text, sizeof text);
        snprintf(line, sizeof line, "%s from %s%s%s", n->name, *n->sender ? n->sender : "a plugin", *text ? ": " : "", text);
    } else return;
    memmove(g_recent[1], g_recent[0], sizeof g_recent - sizeof g_recent[0]);
    snprintf(g_recent[0], sizeof g_recent[0], "%s", line);
    if (g_recentCount < 5) ++g_recentCount;
    showRecent();
}

// ---- Spawning (API 1.2): vehicles, peds and props made through Kerosene's own spawner -------------------------------
// The spawn calls wait for the game, so they run inside a job. Each spot is worked out from where the player stands:
// facing heading h (radians), ahead is (-sin h, cos h) and to the right (cos h, sin h).
struct Spawned { uint64_t h[2]; };
Spawned g_spawned[32];
int g_spawnedCount = 0;
enum { kVehicle, kPed, kProp };

void keep(const uint64_t h[2]) {
    if (g_spawnedCount < 32) { g_spawned[g_spawnedCount].h[0] = h[0]; g_spawned[g_spawnedCount].h[1] = h[1]; ++g_spawnedCount; }
}
void spawnJob(void* user) {
    const int what = int(reinterpret_cast<intptr_t>(user));
    void* c = g_api->context;
    float at[4];
    if (g_api->get_player_position(c, at) != KEROSENE_OK) return;
    const float h = at[3], ahead = what == kVehicle ? 7.f : 3.f;
    const float x = at[0] - sinf(h) * ahead + (what == kProp ? cosf(h) * 2.f : 0.f);
    const float y = at[1] + cosf(h) * ahead + (what == kProp ? sinf(h) * 2.f : 0.f);
    uint64_t made[2];
    int32_t r;
    if (what == kVehicle) r = g_api->spawn_vehicle(c, g_api->model_key(c, "buffalo"), x, y, at[2], h, made);
    else if (what == kPed) r = g_api->spawn_ped(c, g_api->model_key(c, "a_m_m_aa_corporate_formal_mixed_high_00"), x, y, at[2], h + 3.14159265f, made);
    else r = g_api->spawn_object(c, g_api->model_key(c, "prop_am_parasol_beach_01a"), x, y, at[2], h, made);
    if (r == KEROSENE_OK) keep(made);
    else if (r == KEROSENE_LIMIT) g_api->notify(c, "This addon has spawned as much as Addon Settings > Limits allows");
    else g_api->notify(c, "Couldn't spawn it (see ViceHook.log)");
}
void onSpawn(void* user) {
    if (g_api->post_job(g_api->context, "Example spawn", spawnJob, user) == KEROSENE_QUEUE_FULL) g_api->notify(g_api->context, "Too many jobs waiting");
}
// delete_spawned needs no job: it works from a row's function too.
void onDeleteSpawned(void*) {
    for (int i = 0; i < g_spawnedCount; ++i) g_api->delete_spawned(g_api->context, g_spawned[i].h);
    g_spawnedCount = 0;
}
void onSpawnedText(void*, char* out, uint32_t capacity) { snprintf(out, capacity, "%d", g_spawnedCount); }

// ---- The Workshop (API 1.3, Kerosene 0.13.5): what it knows about this addon, and its page -----------------------------
void onWorkshopText(void*, char* out, uint32_t capacity) {
    KeroWorkshopInfoV1 w{};
    w.size = sizeof w;
    if (g_api->get_workshop_info(g_api->context, &w) != KEROSENE_OK) return (void)snprintf(out, capacity, "not on the Workshop");
    if (w.flags & KEROSENE_WORKSHOP_UPDATE_STAGED) snprintf(out, capacity, "v%s ready: reload plugins", w.latest_version);
    else if (w.flags & KEROSENE_WORKSHOP_UPDATE_AVAILABLE) snprintf(out, capacity, "v%s is out", w.latest_version);
    else if (w.flags & KEROSENE_WORKSHOP_INSTALLED) snprintf(out, capacity, "v%s, up to date", w.installed_version);
    else snprintf(out, capacity, "listed (v%s), installed by hand", w.latest_version);
}
void onWorkshopPage(void*) { g_api->open_workshop_page(g_api->context, nullptr); }
// (API 1.3) A named event other addons (and plugins and Lua mods) can listen for: "example.hello" with JSON. The text is
// quoted with json_quote so a name with quotes in it still makes valid JSON.
void onHello2(void*) {
    char name[96], json[160];
    g_api->json_quote(g_api->context, g_name, name, sizeof name);
    snprintf(json, sizeof json, "{\"text\":%s,\"seconds\":%.0f}", name, g_seconds);
    if (g_api->emit_event(g_api->context, "example.hello", json) == KEROSENE_OK)
        g_api->notify(g_api->context, "Sent example.hello to other addons, plugins and Lua mods");
}

void onUpdateReady(void*, const KeroEventV1* e) {
    const KeroAddonUpdateV1* u = static_cast<const KeroAddonUpdateV1*>(e->data);
    if (u && strcmp(u->id, "example.example-addon") == 0) g_api->notify(g_api->context, "A new Example Addon is in place: it starts at the next reload");
}

// ---- A HUD widget (API 1.3, Kerosene 0.13.5): the counter on the screen ---------------------------------------------------
// Drawn in units (a pixel of a 1080p screen at 100%): Kerosene places and scales it where the player puts it in
// Settings > HUD Widgets, and shows the last drawing between the ten draws a second asked for.
KeroHud g_hud = 0;
void drawCounter(void*, const KeroHudFrameV1* f) {
    const KeroseneApiV1* a = g_api;
    void* c = a->context;
    KeroBoxStyleV1 panel = {sizeof panel};
    panel.fill = 0x14101CE0, panel.fill_to = 0x0A0713F0, panel.radius = 14;
    panel.border = 0xFFFFFF26, panel.border_width = 1.5f, panel.shadow = 0x00000070, panel.shadow_size = 10, panel.shadow_y = 3;
    a->draw_box(c, 0, 0, f->width, f->height, &panel);
    if (g_typing) {  // the typing screen (API 1.3 input): what's typed so far, with a caret
        char line[80];
        snprintf(line, sizeof line, "%s_", g_typed);
        a->draw_text(c, 16, 16, "Name the counter", 16, 0xFFFFFFA0, 0);
        KeroTextStyleV1 typed = KEROSENE_TEXT_STYLE(28, 0xFFFFFFFF);
        typed.flags = KEROSENE_TEXT_ELLIPSIS, typed.max_width = f->width - 32;
        a->draw_text_ex(c, 16, 38, line, &typed);
        a->draw_text(c, f->width - 12, f->height - 8, "Enter: keep   Esc: cancel", 12, 0xFFFFFF80, KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_BOTTOM);
        return;
    }
    // a ring that fills once a minute, with the seconds in it
    const float sec = float(fmod(g_seconds, 60.0));
    a->draw_circle(c, 48, 48, 30, 6, 0xFFFFFF26);
    a->draw_arc(c, 48, 48, 30, 6, 0, sec * 6.f, 0xFFC24FFF);
    char num[16];
    snprintf(num, sizeof num, "%d", int(sec));
    a->draw_text(c, 48, 48, num, 24, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
    // the counter's name and value, cut with "..." if the name is long
    KeroTextStyleV1 name = KEROSENE_TEXT_STYLE(18, 0xFFFFFFA0);
    name.flags = KEROSENE_TEXT_ELLIPSIS, name.max_width = f->width - 100;
    a->draw_text_ex(c, 92, 20, g_name, &name);
    KeroTextStyleV1 big = KEROSENE_TEXT_STYLE(34, 0xFFFFFFFF);
    big.font = KEROSENE_FONT_CONDENSED, big.flags = KEROSENE_TEXT_SHADOW;
    char text[32];
    if (g_unit == 0) snprintf(text, sizeof text, "%.1f s", g_seconds);
    else snprintf(text, sizeof text, "%.2f min", g_seconds / 60.0);
    a->draw_text_ex(c, 92, 40, text, &big);
    if (f->flags & KEROSENE_FRAME_EDITING) {
        a->draw_text(c, f->width - 10, f->height - 8, "Settings > HUD Widgets places me", 12, 0xFFFFFF80, KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_BOTTOM);
    } else if (KEROSENE_API_HAS(a, hotkey_get_info) && g_pauseKey) {  // the pause hotkey, as the player has it now
        KeroHotkeyInfoV1 k = {sizeof k};
        KeroPadStateV1 pad = {sizeof pad};
        a->pad_state(c, &pad);
        if (a->hotkey_get_info(c, g_pauseKey, &k) == KEROSENE_OK) {
            const char* key = pad.in_use && k.pad_text[0] ? k.pad_text : k.key_text;  // the pad's name when playing on one
            char hint[80];
            if (*key) snprintf(hint, sizeof hint, "%s: pause", key);
            else snprintf(hint, sizeof hint, "No pause key (Settings > Hotkeys)");
            a->draw_text(c, f->width - 10, f->height - 8, hint, 12, 0xFFFFFF80, KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_BOTTOM);
        }
    }
}
void onShowHud(void*, int32_t v) { g_api->hud_set_visible(g_api->context, g_hud, v); }

// ---- Hotkeys and input (API 1.3, Kerosene 0.13.5) ---------------------------------------------------------------------
// Two hotkeys, listed (and changed by the player) in Settings > Hotkeys > Addon Hotkeys, and a typing screen in the
// widget: while it's open the keyboard is the addon's (input_capture every tick), letters come from text_typed in the
// player's own keyboard layout, and Enter, Backspace and Esc are read with key_state.

void onHotkey(void*, KeroHotkey h, uint32_t event) {
    if (event != KEROSENE_HOTKEY_DOWN) return;
    if (h == g_pauseKey) {
        g_counting = !g_counting;
        g_api->notify(g_api->context, g_counting ? "Counter running" : "Counter paused");
    } else if (h == g_resetKey) {
        g_seconds = 0;
    }
    g_api->hud_redraw(g_api->context, g_hud);
}
void onTypeName(void*) {
    snprintf(g_typed, sizeof g_typed, "%s", g_name);
    g_typing = true;
    g_api->hud_set_visible(g_api->context, g_hud, 1);
}
void typingTick() {
    const KeroseneApiV1* a = g_api;
    void* c = a->context;
    a->input_capture(c, KEROSENE_CAPTURE_KEYBOARD);  // every tick while open; it lapses by itself once we stop
    char more[32];
    if (a->text_typed(c, more, sizeof more) && strlen(g_typed) + strlen(more) < sizeof g_typed) strcat(g_typed, more);
    if (a->key_state(c, kVkBack) & (KEROSENE_INPUT_PRESSED | KEROSENE_INPUT_REPEATED)) {
        size_t n = strlen(g_typed);
        while (n > 0 && (g_typed[n - 1] & 0xC0) == 0x80) --n;  // a whole UTF-8 character
        if (n > 0) g_typed[n - 1] = 0;
    }
    if (a->key_state(c, kVkReturn) & KEROSENE_INPUT_PRESSED) {
        snprintf(g_name, sizeof g_name, "%s", g_typed);
        if (g_nameItem) a->item_set_text(c, g_nameItem, g_name);  // the Counter Name row shows it (and keeps it)
        g_typing = false;
    }
    if (a->key_state(c, kVkEscape) & KEROSENE_INPUT_PRESSED) g_typing = false;
}

// Crashes this addon on purpose. Kerosene catches it; the third one inside 30 seconds switches the addon off.
void onCrash(void*) { *static_cast<volatile int*>(nullptr) = 1; }
}  // namespace

// (API 1.3) The addon's id and version where tools can read them without running it (kws inspect shows them, and
// Kerosene checks them against kerosene_addon_info). The same values as kerosene_addon_info below.
KEROSENE_ADDON_MANIFEST("example.example-addon", "Example Addon", "1.0", 1);

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 1;
    snprintf(out->id, sizeof out->id, "example.example-addon");
    snprintf(out->name, sizeof out->name, "Example Addon");
    snprintf(out->version, sizeof out->version, "1.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    g_api = api;
    void* c = api->context;

    api->register_tick(c, onTick, nullptr);
    const KeroMenu page = api->menu_create(c, "Example Addon");
    const KeroMenu more = api->menu_create(c, "More");

    // Headings, a text prompt and saved values need the newer API table: check it, so the addon still loads on an older Kerosene.
    const bool newer = KEROSENE_API_HAS(api, item_set_saved);
    if (newer) api->add_header(c, page, "Counter");
    api->add_action(c, page, "Say Hello", "Shows a message in the corner.", onHello, nullptr);
    const KeroItem count = api->add_toggle(c, page, "Count", "Counts while on.", 1, onCounting, nullptr);
    const KeroItem speed = api->add_int(c, page, "Speed", "How fast the counter runs.", 1, 1, 10, 1, "x%d", onSpeed, nullptr);
    const char* units[] = {"Seconds", "Minutes"};
    const KeroItem unit = api->add_list(c, page, "Unit", "What the counter shows.", units, 2, 0, onUnit, nullptr);
    api->add_info(c, page, "Counter", "The time counted.", onCounterText, nullptr);
    api->add_action(c, page, "Reset Counter", "Back to zero.", onReset, nullptr);
    if (newer) {
        const KeroItem name = api->add_text_input(c, page, "Counter Name", "A name shown with the counter.", "Name the counter:", g_name, onName, nullptr);
        g_nameItem = name;
        // These keep their values between sessions: Kerosene stores them and calls the callbacks with them on the next tick.
        const KeroItem saved[] = {count, speed, unit, name};
        for (KeroItem h : saved) api->item_set_saved(c, h, 1);
        api->add_header(c, page, "Tools");
    }
    api->add_action(c, page, "Run a Job", "Runs a function on the worker fiber (see ViceHook.log).", onJob, nullptr);
    api->add_link(c, page, "More", "A second page.", more);

    // Newer features: check the table has them, so the addon still loads on an older Kerosene.
    if (KEROSENE_API_HAS(api, get_data_dir)) {
        g_eventsPage = api->menu_create(c, "Events");
        api->add_link(c, page, "Events", "The latest events Kerosene told this addon about.", g_eventsPage);
        showRecent();
        const uint32_t events[] = {KEROSENE_EVENT_ENTITY_SPAWNED, KEROSENE_EVENT_TELEPORTED, KEROSENE_EVENT_EFFECTS_OFF};
        for (uint32_t t : events) api->subscribe(c, t, onEvent, nullptr);
        if (KEROSENE_API_HAS(api, emit_event)) {  // (API 1.3) the game's events, and every named event
            // (Not the story missions: ViceHook finds those by searching the game's scripts, a hitch every few seconds
            // while anyone listens. Subscribe to them only while your addon needs them.)
            const uint32_t game[] = {KEROSENE_EVENT_PLAYER_DIED, KEROSENE_EVENT_PLAYER_SPAWNED, KEROSENE_EVENT_VEHICLE_ENTERED,
                                     KEROSENE_EVENT_VEHICLE_EXITED, KEROSENE_EVENT_WANTED_CHANGED, KEROSENE_EVENT_SAVE_DONE};
            for (uint32_t t : game) api->subscribe(c, t, onEvent, nullptr);
            api->subscribe_named(c, "*", onEvent, nullptr);
        }

        char dir[512];
        if (api->get_data_dir(c, dir, sizeof dir) == KEROSENE_OK) api->add_info(c, more, "Data folder", dir, nullptr, nullptr);
        if (KEROSENE_API_HAS(api, add_data)) api->add_data(c, KEROSENE_DATA_VEHICLE, "Examples", "buffalo", 0);  // shows as "Example Addon: Examples"
    }

    // Spawning (API 1.2, Kerosene 0.12.1): only on a Kerosene that has it.
    if (KEROSENE_API_HAS(api, get_player_position)) {
        const KeroMenu spawning = api->menu_create(c, "Spawning");
        api->add_link(c, page, "Spawning", "Vehicles, peds and props made through Kerosene's own spawner.", spawning);
        api->add_action(c, spawning, "Spawn a Buffalo", "A car in front of you, facing your way.", onSpawn, reinterpret_cast<void*>(intptr_t(kVehicle)));
        api->add_action(c, spawning, "Spawn a Ped", "Someone in front of you, facing you.", onSpawn, reinterpret_cast<void*>(intptr_t(kPed)));
        api->add_action(c, spawning, "Spawn a Beach Parasol", "A prop in front of you, a little to the right.", onSpawn, reinterpret_cast<void*>(intptr_t(kProp)));
        api->add_info(c, spawning, "Spawned", "What this addon has spawned and not deleted yet.", onSpawnedText, nullptr);
        api->add_action(c, spawning, "Delete What I Spawned", "Deletes everything this addon spawned.", onDeleteSpawned, nullptr);
    }

    // The Workshop (API 1.3, Kerosene 0.13.5): only on a Kerosene that has it.
    if (KEROSENE_API_HAS(api, get_workshop_info)) {
        api->add_info(c, more, "Workshop", "What the Workshop knows about this addon.", onWorkshopText, nullptr);
        api->add_action(c, more, "Open on the Workshop", "Its page in Main Menu > Workshop.", onWorkshopPage, nullptr);
        api->subscribe(c, KEROSENE_EVENT_ADDON_UPDATE_READY, onUpdateReady, nullptr);
    }

    // A HUD widget (API 1.3, Kerosene 0.13.5): only on a Kerosene that has it.
    if (KEROSENE_API_HAS(api, hud_create)) {
        KeroHudDescV1 d = {sizeof d};
        d.id = "counter";
        d.name = "Example Counter";
        d.description = "The Example Addon's counter on the screen.";
        d.width = 300, d.height = 96;
        d.anchor = KEROSENE_ANCHOR_TOP, d.y = 24;  // top middle, 24 units down
        d.redraw_hz = 10;                           // the number changes ten times a second at most
        d.draw = drawCounter;
        g_hud = api->hud_create(c, &d);
        const KeroItem show = api->add_toggle(c, page, "Show on Screen", "The counter as a HUD widget (Settings > HUD "
                                              "Widgets places it).", 1, onShowHud, nullptr);
        api->item_set_saved(c, show, 1);
    }

    // Hotkeys and input (API 1.3, Kerosene 0.13.5): only on a Kerosene that has them.
    if (KEROSENE_API_HAS(api, register_hotkey)) {
        KeroHotkeyDescV1 k = {sizeof k};
        k.id = "pause";
        k.name = "Pause the Counter";
        k.description = "Pauses the Example Addon's counter, or runs it again.";
        k.key = 'K', k.mods = KEROSENE_MOD_CTRL;            // Ctrl+K on the keyboard
        k.pad = KEROSENE_PAD_LB | KEROSENE_PAD_Y;           // hold LB, press Y on a pad
        k.callback = onHotkey;
        g_pauseKey = api->register_hotkey(c, &k);
        KeroHotkeyDescV1 r = {sizeof r};
        r.id = "reset";
        r.name = "Reset the Counter";
        r.description = "Back to zero.";
        r.key = 'R', r.mods = KEROSENE_MOD_CTRL;
        r.flags = KEROSENE_HOTKEY_OFF_BY_DEFAULT;           // no key until the player gives it one (Right: Ctrl+R)
        r.callback = onHotkey;
        g_resetKey = api->register_hotkey(c, &r);
        api->add_header(c, page, "Hotkeys");
        api->add_hotkey_row(c, page, g_pauseKey);           // the same rows as in Settings > Hotkeys > Addon Hotkeys
        api->add_hotkey_row(c, page, g_resetKey);
        if (g_hud) api->add_action(c, page, "Type a Name on Screen", "Opens a typing box in the counter widget: the "
                                   "keyboard is the addon's until Enter or Esc.", onTypeName, nullptr);
    }

    api->add_action(c, more, "Crash This Addon", "Tests the fault guard: three crashes in 30 seconds switch the addon off.", onCrash, nullptr);
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) { g_api = nullptr; }
}
