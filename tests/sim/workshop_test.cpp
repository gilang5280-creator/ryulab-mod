// Kerosene simulator: the Workshop (0.13.5), KEROSENE_SIM_WORKSHOP=1 then =2 on the same folder (tests/sim/run_sim.sh).
// kerosene.gg is a folder the real publish tool made (workshop_fixture.mjs, KEROSENE_SIM_WORKSHOP_FIXTURE): web1, web2
// and web3 are the catalog over time; old, badsig and badfile a replayed, a forged and a tampered server.
// Session 1: nothing is fetched before the player says yes; browse; a theme tried on and taken off; a tampered file
// refused; installs; an addon put in by hand taken over (addon API 1.3 seen from a fake addon); Update All; an older
// catalog and a forged one refused; a revocation; removal; offline. Session 2: the saved catalog offline, the theme
// kept, leftovers cleaned at the start.
#include "kerosene.h"
#include "workshop_harness.h"

#include <filesystem>
#include <sys/stat.h>

namespace {
struct WsAddon { const KeroseneApiV1* api = nullptr; int updateEvents = 0, shutdowns = 0; std::string lastVersion; };
WsAddon gWs;
int32_t KEROSENE_CALL wsInfo(KeroseneAddonInfoV1* o) {
    o->abi_major = KEROSENE_ADDON_ABI_MAJOR; o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "test.hello-addon"); snprintf(o->name, sizeof o->name, "Hello Addon"); snprintf(o->version, sizeof o->version, "1.0.0");
    return KEROSENE_OK;
}
void KEROSENE_CALL wsEvent(void*, const KeroEventV1* e) {
    if (e->type != KEROSENE_EVENT_ADDON_UPDATE_READY || !e->data) return;
    const KeroAddonUpdateV1* u = static_cast<const KeroAddonUpdateV1*>(e->data);
    if (std::string(u->id) == "test.hello-addon") { ++gWs.updateEvents; gWs.lastVersion = u->version; }
}
int32_t KEROSENE_CALL wsInit(const KeroseneApiV1* a) {
    gWs.api = a;
    a->subscribe(a->context, KEROSENE_EVENT_ADDON_UPDATE_READY, wsEvent, nullptr);
    a->menu_create(a->context, "Hello Addon");
    return KEROSENE_OK;
}
void KEROSENE_CALL wsShutdown() { ++gWs.shutdowns; }
}  // namespace

bool workshopTest(int phase, WsHarness& h) {
    const char* fxEnv = getenv("KEROSENE_SIM_WORKSHOP_FIXTURE");
    if (!fxEnv) return false;
    const std::string fx = fxEnv;
    { FILE* k = fopen((fx + "/PUBLIC_KEY").c_str(), "r"); char key[80] = {}; if (k) { fgets(key, sizeof key, k); fclose(k); } setenv("KEROSENE_SIM_WORKSHOP_KEY", key, 1); }
    auto webIs = [&](const char* n) { setenv("KEROSENE_SIM_NET_ROOT", (fx + "/" + n).c_str(), 1); };
    auto has = [](const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; };
    auto slurp = [](const std::string& p) { std::string s; FILE* f = fopen(p.c_str(), "rb"); char b[4096]; size_t n; while (f && (n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); if (f) fclose(f); return s; };
    auto isLabel = [](const std::vector<std::string>& v, const std::string& s) { for (auto& x : v) if (x == s) return true; return false; };
    auto hasLabel = [](const std::vector<std::string>& v, const std::string& s) { for (auto& x : v) if (x.rfind(s, 0) == 0) return true; return false; };
    auto loggedSince = [&](const std::string& s, size_t from) { for (size_t i = from; i < h.logs->size(); ++i) if ((*h.logs)[i].find(s) != std::string::npos) return true; return false; };
    auto notedSince = [&](const std::string& s, size_t from) { for (size_t i = from; i < h.notes->size(); ++i) if ((*h.notes)[i].find(s) != std::string::npos) return true; return false; };
    auto worn = [] { return ui::themeFile(ui::settings.accent); };
    auto namesHave = [](const std::string& n) { for (auto& t : ui::themeNames()) if (t == n) return true; return false; };
    auto kwLeft = [&](const std::string& dir) { std::error_code ec; for (auto it = std::filesystem::recursive_directory_iterator(dir, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) { const std::string n = it->path().filename().string(); if (n.find(".kwold") != std::string::npos || n.find(".kwdel") != std::string::npos) return true; } return false; };
    const std::string mods = h.root + "mods/", ws = mods + "Kerosene/workshop/";
    if (phase == 3) {  // the list the website makes from its own listings (website: npm run test:game with GAME_EXPORT)
        webIs("site");
        h.attach();
        printf("== 0.13.5 the Workshop: kerosene.gg's own list (the website's game.ts)\n");
        h.tap(VK_F7); h.frames(5);
        h.check(h.open("Workshop") && h.open("Turn On the Workshop"), util::fmt("Workshop > Turn On the Workshop"));
        h.frames(10);
        h.check(has(ws + "cache/index.json") && !loggedSince("catalog item", 0), util::fmt("the site's list is fetched, its signature checks out, and no item is skipped"));
        h.check(h.open("Addons"), util::fmt("Addons"));
        h.frames(5);
        for (const char* n : {"Heavy Weight", "Kerosene Multiplayer", "Spotify Radio", "Stash Bag", "No Filter", "Vehicle Additionals"})
            h.check(hasLabel(h.labels(), n), util::fmt("lists %s", n));
        h.check(h.open("Spotify Radio") && hasLabel(h.labels(), "Made for Another Download"), util::fmt("Spotify Radio (made for larp) warns under VIctory"));
        h.tap(VK_BACK); h.frames(3);
        h.check(h.open("Heavy Weight") && h.open("Install"), util::fmt("Heavy Weight > Install (asks once: an addon)"));
        h.tap(VK_RETURN); h.frames(30);
        h.check(has(mods + "HeavyWeight.asi") && has(mods + "Kerosene/addons/heavy-weight/faces.bin") && has(mods + "Kerosene/addons/heavy-weight/defaults/lucia_pear.ini"),
                util::fmt("installed where its release zip puts it: HeavyWeight.asi, Kerosene\\addons\\heavy-weight\\"));
        h.check(!has(mods + "README.txt") && !has(mods + "LICENSE.txt"), util::fmt("its documents stay out of the mods folder"));
        h.tap(VK_BACK); h.frames(3);
        h.check(h.open("Kerosene Multiplayer") && h.open("Install"), util::fmt("Kerosene Multiplayer > Install"));
        h.frames(30);
        h.check(has(mods + "Multi.asi") && has(mods + "Multi/settings.ini"), util::fmt("Multi.asi and Multi\\settings.ini"));
        { FILE* f = fopen((mods + "Multi/settings.ini").c_str(), "a"); if (f) { fputs("\n; mine\n", f); fclose(f); } }
        h.check(h.open("Remove") , util::fmt("Remove (asks)"));
        h.tap(VK_RETURN); h.frames(20);
        h.check(!has(mods + "Multi.asi") && has(mods + "Multi/settings.ini"), util::fmt("removed: the .asi goes, the settings the player changed stay"));
        return true;
    }
    if (phase == 2) {
        setenv("KEROSENE_SIM_NET_OFFLINE", "1", 1);
        FILE* f = fopen((mods + "test.old.asi.kwold").c_str(), "w"); if (f) { fputs("old", f); fclose(f); }
        f = fopen((ws + "themes/test.neon-nights/neon.ini.kwold").c_str(), "w"); if (f) { fputs("old", f); fclose(f); }
    } else {
        webIs("web1");
    }
    h.attach();
    if (phase == 2) {
        printf("== 0.13.5 the Workshop: a second session, offline\n");
        h.check(worn() == "ws:test.neon-nights/neon.ini", util::fmt("the Workshop theme worn last session is worn again (%s)", worn().c_str()));
        h.check(!has(mods + "test.old.asi.kwold") && !has(ws + "themes/test.neon-nights/neon.ini.kwold"), util::fmt("leftovers kept aside last session are deleted at the start"));
        h.tap(VK_F7); h.frames(5);
        h.check(h.open("Workshop"), util::fmt("Main Menu > Workshop"));
        h.check(h.open("Themes") && hasLabel(h.labels(), "Neon Nights"), util::fmt("offline: the saved, signed catalog still lists the themes"));
        h.check(h.open("Neon Nights") && hasLabel(h.labels(), "Use This Theme"), util::fmt("... and the installed one can be used"));
        return true;
    }
    printf("== 0.13.5 the Workshop\n");
    { FILE* f = fopen((mods + "Hello.asi").c_str(), "w"); if (f) { fputs("a copy put here by hand", f); fclose(f); } }
    addons::Module hello{wsInfo, wsInit, wsShutdown, 0x7700, "Hello.asi"};
    h.check(addons::load(hello), util::fmt("a copy of Hello Addon put in the mods folder by hand is running"));
    h.check(!has(ws + "cache"), util::fmt("before the player turns it on, the Workshop has fetched nothing"));
    h.tap(VK_F7); h.frames(5);
    h.check(h.open("Workshop"), util::fmt("Main Menu > Workshop"));
    h.shot("ws_consent");
    h.check(hasLabel(h.labels(), "Turn On the Workshop") && hasLabel(h.labels(), "What It Sends"), util::fmt("its first page explains and asks first"));
    h.frames(30);
    h.check(!has(ws + "cache"), util::fmt("opening it isn't saying yes: still nothing fetched"));
    h.check(h.open("Turn On the Workshop"), util::fmt("Turn On the Workshop"));
    h.frames(10);
    h.check(has(ws + "cache/index.json") && has(ws + "cache/index.json.sig"), util::fmt("turned on: the signed catalog is fetched and kept"));
    h.shot("ws_home");
    h.check(hasLabel(h.labels(), "Themes") && hasLabel(h.labels(), "Addons") && hasLabel(h.labels(), "Neon Nights"), util::fmt("Themes, Addons, and the featured theme"));
    h.check(slurp(mods + "Kerosene/settings.ini").find("workshop_consent=1") != std::string::npos || (h.frames(60), slurp(mods + "Kerosene/settings.ini").find("workshop_consent=1") != std::string::npos), util::fmt("the yes is kept in settings.ini"));

    printf("-- a theme\n");
    h.check(h.open("Themes") && h.open("Neon Nights"), util::fmt("Themes > Neon Nights"));
    h.check(h.title() == "Neon Nights" && hasLabel(h.labels(), "Install") && hasLabel(h.labels(), "Preview"), util::fmt("its page: Install, Preview (%s)", h.title().c_str()));
    h.frames(10);
    h.shot("ws_item");
    const int accentBefore = ui::settings.accent;
    h.check(h.open("Preview"), util::fmt("Preview"));
    h.frames(10);
    h.check(worn().rfind("wsp:test.neon-nights/", 0) == 0, util::fmt("Preview wears it without installing it (%s)", worn().c_str()));
    h.shot("ws_preview");
    h.check(!has(ws + "themes/test.neon-nights"), util::fmt("... and installs nothing"));
    h.tap(VK_BACK); h.frames(10);
    h.check(ui::settings.accent == accentBefore && worn().rfind("wsp:", 0) != 0, util::fmt("leaving its page puts the old theme back"));
    h.check(!has(ws + "preview/test.neon-nights"), util::fmt("... and the preview's files go"));
    webIs("badfile");
    size_t n0 = h.notes->size(), l0 = h.logs->size();
    h.check(h.open("Neon Nights") && h.open("Install"), util::fmt("Install, from a server whose copy of the theme was changed"));
    h.frames(10);
    h.check(!has(ws + "themes/test.neon-nights/neon.ini") && loggedSince("isn't the file the catalog lists", l0), util::fmt("a file whose hash isn't the catalog's is never installed"));
    h.check(notedSince("couldn't be installed", n0) && !has(ws + "staging/test.neon-nights"), util::fmt("said, and its downloads are gone"));
    webIs("web1");
    h.check(h.select("Install", 20), util::fmt("Install again, from the real server"));
    h.tap(VK_RETURN); h.frames(10);
    h.check(has(ws + "themes/test.neon-nights/neon.ini") && has(ws + "themes/test.neon-nights/img/banner.png"), util::fmt("installed: its .ini and its picture"));
    h.check(namesHave("Workshop: Neon Nights"), util::fmt("Settings > Appearance > Theme lists \"Workshop: Neon Nights\""));
    h.check(slurp(ws + "installed.json").find("\"test.neon-nights\"") != std::string::npos, util::fmt("installed.json lists it, file by file"));
    h.check(h.open("Use This Theme"), util::fmt("Use This Theme"));
    h.frames(3);
    h.check(worn() == "ws:test.neon-nights/neon.ini", util::fmt("it's worn (%s)", worn().c_str()));

    printf("-- an addon put in by hand\n");
    h.tap(VK_BACK); h.frames(3); h.tap(VK_BACK); h.frames(3);
    h.check(h.title() == "Workshop", util::fmt("back on the Workshop (%s)", h.title().c_str()));
    h.check(h.open("Addons") && h.open("Hello Addon"), util::fmt("Addons > Hello Addon"));
    h.check(hasLabel(h.labels(), "Installed by Hand") && !isLabel(h.labels(), "Install"), util::fmt("it knows the copy put in by hand, and won't add a second one"));
    KeroWorkshopInfoV1 w{}; w.size = sizeof w;
    h.check(gWs.api && KEROSENE_API_HAS(gWs.api, get_workshop_info) && gWs.api->get_workshop_info(gWs.api->context, &w) == KEROSENE_OK &&
          (w.flags & KEROSENE_WORKSHOP_LISTED) && !(w.flags & KEROSENE_WORKSHOP_INSTALLED), util::fmt("API 1.3: the addon sees it's listed, not installed by the Workshop (flags %u)", w.flags));
    h.check(h.open("Let the Workshop Manage It"), util::fmt("Let the Workshop Manage It (once: asks again)"));
    h.check(slurp(mods + "Hello.asi").find("by hand") != std::string::npos, util::fmt("one press only asks"));
    h.tap(VK_RETURN); h.frames(10);
    h.check(slurp(mods + "Hello.asi").find("by hand") == std::string::npos && has(mods + "Kerosene/addons/test.hello-addon/vehicles.txt"),
            util::fmt("the second: the Workshop's copy of its .asi, where the release puts it, and its data in Kerosene\\addons"));
    h.check(!has(mods + "README.md"), util::fmt("its README isn't installed"));
    h.frames(3);
    w = KeroWorkshopInfoV1{}; w.size = sizeof w;
    gWs.api->get_workshop_info(gWs.api->context, &w);
    h.check((w.flags & KEROSENE_WORKSHOP_INSTALLED) && (w.flags & KEROSENE_WORKSHOP_UPDATE_STAGED) && std::string(w.installed_version) == "1.0.0", util::fmt("API 1.3: now installed by the Workshop, ready at the next reload (flags %u, v%s)", w.flags, w.installed_version));
    h.check(gWs.updateEvents == 1 && gWs.lastVersion == "1.0.0", util::fmt("the addon was told KEROSENE_EVENT_ADDON_UPDATE_READY (%d)", gWs.updateEvents));
    h.check(hasLabel(h.labels(), "Reload Plugins Now") || hasLabel(h.labels(), "Reload to Start It"), util::fmt("its page offers the reload that starts it"));

    printf("-- updates\n");
    { FILE* f = fopen((mods + "Kerosene/addons/test.hello-addon/settings.ini").c_str(), "w"); if (f) { fputs("Speed=9\n", f); fclose(f); } }  // the player's own
    webIs("web2");
    h.tap(VK_BACK); h.frames(3); h.tap(VK_BACK); h.frames(3);
    n0 = h.notes->size();
    h.check(h.open("Check for New Items"), util::fmt("Check for New Items"));
    h.frames(10);
    h.check(workshop::updateCount() == 2, util::fmt("two updates (%d)", workshop::updateCount()));
    h.shot("ws_home_updates");
    h.check(h.open("Updates") && h.open("Update All"), util::fmt("Updates > Update All"));
    h.frames(20);
    h.check(slurp(ws + "themes/test.neon-nights/neon.ini").find("Ocean Cyan") != std::string::npos, util::fmt("the theme is 1.1.0"));
    h.check(slurp(mods + "Kerosene/addons/test.hello-addon/vehicles.txt").find("Hello 1.1.0") != std::string::npos, util::fmt("the addon is 1.1.0"));
    h.check(slurp(mods + "Kerosene/addons/test.hello-addon/settings.ini") == "Speed=9\n", util::fmt("a settings file the player changed is kept through the update"));
    h.check(workshop::updateCount() == 0 && !kwLeft(mods), util::fmt("nothing left to update, and nothing left aside"));
    h.check(worn() == "ws:test.neon-nights/neon.ini", util::fmt("the theme stays worn through its update"));
    h.check(gWs.updateEvents == 2 && gWs.lastVersion == "1.1.0", util::fmt("the addon heard about 1.1.0"));
    l0 = h.logs->size();
    webIs("old");
    h.tap(VK_BACK); h.frames(3);
    h.check(h.open("Check for New Items"), util::fmt("Check for New Items, from a server replaying catalog 1"));
    h.frames(10);
    h.check(loggedSince("older than one already seen", l0) && workshop::updateCount() == 0, util::fmt("an older catalog is refused (nothing goes back)"));
    l0 = h.logs->size();
    webIs("badsig");
    h.check(h.select("Check for New Items", 30), util::fmt("again, from a server with a forged catalog"));
    h.tap(VK_RETURN); h.frames(10);
    h.check(loggedSince("signature doesn't check out", l0), util::fmt("a catalog its signature doesn't match is refused"));

    printf("-- taken off the Workshop\n");
    webIs("web3");
    n0 = h.notes->size();
    h.check(h.select("Check for New Items", 30), util::fmt("Check for New Items: the addon was taken off"));
    h.tap(VK_RETURN); h.frames(10);
    h.check(notedSince("taken off the Workshop", n0), util::fmt("the player is told"));
    bool running = true;
    for (const auto& l : addons::loaded()) if (l.id == "test.hello-addon") running = l.running;
    h.check(!running && gWs.shutdowns >= 1, util::fmt("and the addon is switched off"));
    workshop::AddonInfo wi;
    h.check(workshop::addonInfo("Hello.asi", &wi) && wi.revoked && wi.fromWorkshop, util::fmt("the Workshop marks it revoked (an addon that's off can't ask: API calls need it running)"));

    printf("-- removing\n");
    h.check(h.open("Installed") && h.open("Hello Addon"), util::fmt("Installed > Hello Addon"));
    h.check(hasLabel(h.labels(), "Taken off the Workshop"), util::fmt("its page says it was taken off"));
    { FILE* f = fopen((mods + "Kerosene/addons/test.hello-addon/values.ini").c_str(), "w"); if (f) { fputs("Hello/Speed=3\n", f); fclose(f); } }  // what the addon saved
    h.check(h.open("Remove"), util::fmt("Remove (once: asks)"));
    h.check(has(mods + "Hello.asi"), util::fmt("one press only asks"));
    h.tap(VK_RETURN); h.frames(10);
    h.check(!has(mods + "Hello.asi") && slurp(ws + "installed.json").find("test.hello-addon") == std::string::npos, util::fmt("removed: its .asi and its record"));
    h.check(has(mods + "Kerosene/addons/test.hello-addon/values.ini") && !has(mods + "Kerosene/addons/test.hello-addon/vehicles.txt"),
            util::fmt("the data files it came with go; what it saved (values.ini) stays"));
    h.check(slurp(mods + "Kerosene/addons/test.hello-addon/settings.ini") == "Speed=9\n", util::fmt("... and so does the settings file the player changed"));
    h.tap(VK_BACK); h.frames(3);
    h.check(h.open("Neon Nights") && h.open("Remove"), util::fmt("Installed > Neon Nights > Remove"));
    h.tap(VK_RETURN); h.frames(10);
    h.check(!has(ws + "themes/test.neon-nights") && !namesHave("Workshop: Neon Nights"), util::fmt("the theme's folder and its entry in the Theme list are gone"));
    h.check(worn().rfind("ws:", 0) != 0 && ui::settings.accent >= 0, util::fmt("the menu wears a built-in theme again (%d)", ui::settings.accent));

    printf("-- offline, and a theme kept for the next session\n");
    setenv("KEROSENE_SIM_NET_OFFLINE", "1", 1);
    h.tap(VK_BACK); h.frames(3); h.tap(VK_BACK); h.frames(3);
    n0 = h.notes->size();
    h.check(h.open("Check for New Items"), util::fmt("Check for New Items, offline"));
    h.frames(10);
    h.check(notedSince("couldn't reach kerosene.gg", n0), util::fmt("offline: said plainly, nothing else changes"));
    unsetenv("KEROSENE_SIM_NET_OFFLINE");
    h.check(h.open("Themes") && h.open("Neon Nights") && h.open("Install"), util::fmt("Neon Nights installed again"));
    h.frames(10);
    h.check(h.open("Use This Theme"), util::fmt("and worn"));
    h.frames(90);  // settings.ini written
    h.check(slurp(mods + "Kerosene/settings.ini").find("theme_file=ws:test.neon-nights/neon.ini") != std::string::npos, util::fmt("settings.ini keeps it by its Workshop name"));
    h.check(slurp(mods + "Kerosene/settings.ini").find("workshop_sequence=3") != std::string::npos, util::fmt("the newest catalog seen (3) is kept"));

    printf("-- an addon that needs another (addon API 1.3): installing it brings what it needs\n");
    webIs("web4");
    h.tap(VK_BACK); h.frames(3); h.tap(VK_BACK); h.frames(3);
    h.check(h.open("Check for New Items"), util::fmt("Check for New Items: catalog 4"));
    h.frames(10);
    h.check(h.open("Addons") && h.open("Needs Lib"), util::fmt("Addons > Needs Lib"));
    auto rowValue = [](const char* label) {
        for (const auto& it : ui::get(ui::currentMenu()).items) if (it.label == label) return std::make_pair(it.value ? it.value() : std::string(), it.desc);
        return std::make_pair(std::string("(no row)"), std::string());
    };
    const auto needsRow = rowValue("Needs");
    h.check(needsRow.first == "1 installed with it", util::fmt("its Needs row: 1 installed with it (%s)", needsRow.first.c_str()));
    h.check(needsRow.second.find("test.lib-addon >= 1.0: Lib Addon, installed with it") != std::string::npos &&
                needsRow.second.find("? test.optional-thing: optional, not installed") != std::string::npos &&
                needsRow.second.find("! test.old-rival: can't run beside it") != std::string::npos &&
                needsRow.second.find("kerosene >= 0.13.5: this is " KEROSENE_VERSION_STRING) != std::string::npos,
            util::fmt("and each line, with what it means here"));
    n0 = h.notes->size();
    h.check(h.open("Install"), util::fmt("Install"));
    if (!has(mods + "NeedsLib.asi") && !notedSince("Needs Lib", n0)) { h.tap(VK_RETURN); }  // the first addon install asks once
    h.frames(40);
    h.check(has(mods + "NeedsLib.asi") && has(mods + "Lib.asi"), util::fmt("NeedsLib.asi and the library it needs, Lib.asi, are both installed"));
    h.check(notedSince("installing Lib Addon too (Needs Lib needs it)", n0), util::fmt("the player is told why the library came too"));
    const std::string inst = slurp(ws + "installed.json");
    h.check(inst.find("test.needs-lib") != std::string::npos && inst.find("test.lib-addon") != std::string::npos, util::fmt("both are the Workshop's to update and remove"));
    h.frames(3);
    h.check(rowValue("Needs").first == "all here", util::fmt("now its Needs row says: all here (%s)", rowValue("Needs").first.c_str()));
    return true;
}

