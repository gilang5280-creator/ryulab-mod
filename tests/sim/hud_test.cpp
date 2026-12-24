// The simulator's HUD widgets run (KEROSENE_SIM_HUD=1, 0.13.5, addon API 1.3): a fake addon that draws a speedometer,
// a round minimap, a full-screen marker and wrapped text, and the player's side in Settings > HUD Widgets.
// ViceHook's newer overlay calls (drawTextFont, drawPoly, drawLine, masks, glows, pictures from pixels) are the
// simulator's: they count what is drawn and write it into the frame's drawing (h.shot) for render.py.
#include "kerosene.h"
#include "workshop_harness.h"

FILE* simDrawFile();                            // sim.cpp: the frame's drawing while h.shot records it
int simAddTexturePath(const std::string& path);  // sim.cpp: a texture id drawImage writes as that file

namespace {
struct Counts { int polys = 0, lines = 0, texts = 0, masks = 0, unmasks = 0, glows = 0, maxPolyPts = 0; std::vector<int> fonts; } gC;
std::vector<std::vector<uint32_t>> gPx;  // textures made from pixels (premultiplied BGRA)
std::vector<int> gPxIds;                 // their ids
void writePpm(size_t i, int w, int h) {  // for render.py
    if (FILE* f = fopen(("/tmp/hud_px" + std::to_string(i) + ".ppm").c_str(), "wb")) {
        fprintf(f, "P6 %d %d 255\n", w, h);
        for (uint32_t p : gPx[i]) { unsigned char rgb[3] = {(unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p}; fwrite(rgb, 1, 3, f); }
        fclose(f);
    }
}

void vhTextFont(const char* s, float x, float y, float sz, uint32_t c, int a, int font) {
    ++gC.texts;
    gC.fonts.push_back(font);
    if (FILE* f = simDrawFile()) fprintf(f, "T %f %f %f %08x %d %s\n", x, y, sz, c, a, s);
}
void vhPoly(const float* xy, int n, uint32_t c) {
    ++gC.polys;
    gC.maxPolyPts = std::max(gC.maxPolyPts, n);
    if (FILE* f = simDrawFile()) {
        fprintf(f, "P %08x %d", c, n);
        for (int i = 0; i < 2 * n; ++i) fprintf(f, " %f", xy[i]);
        fprintf(f, "\n");
    }
}
void vhLine(float x0, float y0, float x1, float y1, float w, uint32_t c) {
    ++gC.lines;
    if (FILE* f = simDrawFile()) fprintf(f, "L %f %f %f %f %f %08x\n", x0, y0, x1, y1, w, c);
}
void vhMask(const uint8_t* g, int w, int h) {
    ++gC.masks;
    if (FILE* f = simDrawFile()) {  // its box: the cells let through
        int x0 = w, y0 = h, x1 = -1, y1 = -1;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (g[y * w + x] > 127) x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
        fprintf(f, "M %d %d %d %d %d %d\n", w, h, x0, y0, x1, y1);
    }
}
void vhUnmask() { ++gC.unmasks; if (FILE* f = simDrawFile()) fprintf(f, "E\n"); }
void vhGlow(int, float, float, float, float, uint32_t) { ++gC.glows; }
void vhRelease(int) {}
int vhCreatePx(const uint32_t* px, int w, int h) {
    gPx.emplace_back(px, px + size_t(w) * h);
    writePpm(gPx.size() - 1, w, h);
    gPxIds.push_back(simAddTexturePath("/tmp/hud_px" + std::to_string(gPx.size() - 1) + ".ppm"));
    return gPxIds.back();
}
BOOL vhSetPx(int id, const uint32_t* px, int w, int h) {
    for (size_t i = 0; i < gPxIds.size(); ++i)
        if (gPxIds[i] == id) { gPx[i].assign(px, px + size_t(w) * h); writePpm(i, w, h); return TRUE; }
    return FALSE;
}

// ---- the fake addon ----
struct Hud {
    const KeroseneApiV1* api = nullptr;
    KeroHud speedo = 0, map = 0, marker = 0, notes = 0, dup = 0, bad = 0;
    KeroTexture tex = 0, file = 0;
    int speedoDraws = 0, mapDraws = 0, markerDraws = 0, notesDraws = 0;
    uint32_t lastFlags = 0;
    float lastScale = 0, lastW = 0, wrapW = 0, wrapH = 0, oneH = 0, mapW = 0;
    int32_t worldResult = -1;
    bool boom = false;
    float speed = 88;
} gH;

void KEROSENE_CALL drawSpeedo(void*, const KeroHudFrameV1* f) {
    const KeroseneApiV1* a = gH.api;
    void* c = a->context;
    ++gH.speedoDraws;
    gH.lastFlags = f->flags, gH.lastScale = f->scale, gH.lastW = f->width;
    if (gH.boom) throw 1;
    KeroBoxStyleV1 panel{sizeof panel};
    panel.fill = 0x14101CE6, panel.fill_to = 0x0A0713F0, panel.radius = 18, panel.border = 0xFFFFFF30, panel.border_width = 2;
    panel.shadow = 0x00000080, panel.shadow_size = 12, panel.shadow_y = 4;
    a->draw_box(c, 0, 0, f->width, f->height, &panel);
    a->draw_arc(c, 70, 74, 54, 8, -130, 130, 0xFFFFFF30);                            // the dial
    a->draw_arc(c, 70, 74, 54, 8, -130, -130 + 260 * gH.speed / 200.f, 0xFF4FA3FF);  // the speed on it
    const float ang = (-130 + 260 * gH.speed / 200.f) * 3.14159265f / 180.f;
    a->draw_line(c, 70, 74, 70 + 44 * std::sin(ang), 74 - 44 * std::cos(ang), 3, 0xFFFFFFFF);  // the needle
    a->draw_circle(c, 70, 74, 6, 0, 0xFFFFFFFF);
    KeroTextStyleV1 big = KEROSENE_TEXT_STYLE(56, 0xFFFFFFFF);
    big.font = KEROSENE_FONT_CONDENSED, big.flags = KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_MIDDLE | KEROSENE_TEXT_SHADOW;
    char num[16];
    snprintf(num, sizeof num, "%d", int(gH.speed));
    a->draw_text_ex(c, f->width - 20, 58, num, &big);
    a->draw_text(c, f->width - 20, 100, "MPH", 18, 0xFF4FA3FF, KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_MIDDLE);
    const float pts[] = {140, 120, 180, 112, 220, 124, 260, 108};
    a->draw_lines(c, pts, 4, 4, 0xFFFFFF80, 0);
}
void KEROSENE_CALL drawMap(void*, const KeroHudFrameV1* f) {
    const KeroseneApiV1* a = gH.api;
    void* c = a->context;
    ++gH.mapDraws;
    gH.mapW = f->width;
    a->clip_begin(c, 0, 0, f->width, f->height, f->width / 2);
    a->draw_image(c, gH.tex, -40, -40, 300, 0, 1.f);  // bigger than the circle: the clip trims it
    a->clip_end(c);
    a->draw_circle(c, f->width / 2, f->height / 2, f->width / 2, 6, 0xFFFFFFC0);
    const float arrow[] = {110, 92, 124, 126, 110, 118, 96, 126};
    a->draw_poly(c, arrow, 4, 0xFF4FA3FF);
}
void KEROSENE_CALL drawMarker(void*, const KeroHudFrameV1* f) {
    const KeroseneApiV1* a = gH.api;
    void* c = a->context;
    ++gH.markerDraws;
    const float world[3] = {100, 210, 31};
    float at[2] = {0, 0};
    gH.worldResult = a->world_to_screen(c, world, at);
    if (gH.worldResult == KEROSENE_OK) {
        a->draw_circle(c, at[0], at[1], 10, 3, 0xFFD34FFF);
        a->draw_text(c, at[0], at[1] - 16, "Stash", 20, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_BOTTOM | KEROSENE_TEXT_OUTLINE);
    }
    (void)f;
}
void KEROSENE_CALL drawNotes(void*, const KeroHudFrameV1* f) {
    const KeroseneApiV1* a = gH.api;
    void* c = a->context;
    ++gH.notesDraws;
    KeroTextStyleV1 s = KEROSENE_TEXT_STYLE(22, 0xFFFFFFFF);
    s.flags = KEROSENE_TEXT_WRAP, s.max_width = f->width - 24;
    a->draw_box(c, 0, 0, f->width, f->height, nullptr);  // a null style draws nothing (and doesn't crash)
    a->draw_rect(c, 0, 0, f->width, f->height, 0x000000A0);
    a->draw_text_ex(c, 12, 12, "Heists left: three. The vault opens at midnight, and the guards change at ten past.", &s);
    KeroTextStyleV1 title = KEROSENE_TEXT_STYLE(30, 0xFFFFFFFF);
    title.font = KEROSENE_FONT_PRICEDOWN;
    a->draw_text_ex(c, 12, f->height - 44, "Notes", &title);
}

int32_t KEROSENE_CALL hudInfo(KeroseneAddonInfoV1* o) {
    o->abi_major = 1, o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "test.hud"), snprintf(o->name, sizeof o->name, "HUD Tester"), snprintf(o->version, sizeof o->version, "1.0");
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL hudInit(const KeroseneApiV1* a) {
    gH.api = a;
    void* c = a->context;
    a->draw_rect(c, 0, 0, 10, 10, 0xFFFFFFFF);  // outside a draw: does nothing, logged once
    std::vector<uint32_t> px(64 * 64);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) px[size_t(y) * 64 + x] = ((x / 8 + y / 8) & 1) ? 0x2E6B4AFFu : 0x3F8A5EFFu;
    gH.tex = a->texture_create(c, 64, 64, px.data());
    KeroHudDescV1 d{sizeof d};
    d.id = "speedo", d.name = "Speedometer", d.description = "Speed in a dial.", d.width = 280, d.height = 140;
    d.anchor = KEROSENE_ANCHOR_BOTTOM_RIGHT, d.x = -40, d.y = -40, d.redraw_hz = 30, d.draw = drawSpeedo;
    gH.speedo = a->hud_create(c, &d);
    gH.dup = a->hud_create(c, &d);  // the same id again: refused
    KeroHudDescV1 m{sizeof m};
    m.id = "map", m.name = "Minimap", m.width = 220, m.height = 220, m.anchor = KEROSENE_ANCHOR_TOP_RIGHT, m.x = -30, m.y = 30;
    m.flags = KEROSENE_HUD_ON_DEMAND, m.draw = drawMap;
    gH.map = a->hud_create(c, &m);
    KeroHudDescV1 k{sizeof k};
    k.id = "marker", k.name = "Stash Marker", k.flags = KEROSENE_HUD_FULLSCREEN | KEROSENE_HUD_OFF_BY_DEFAULT, k.draw = drawMarker;
    gH.marker = a->hud_create(c, &k);
    KeroHudDescV1 n{sizeof n};
    n.id = "notes", n.name = "Notes", n.width = 300, n.height = 170, n.anchor = KEROSENE_ANCHOR_LEFT, n.x = 30, n.redraw_hz = 2;
    n.flags = KEROSENE_HUD_HIDE_IN_MENU, n.draw = drawNotes;
    gH.notes = a->hud_create(c, &n);
    KeroHudDescV1 b{sizeof b};
    b.id = "no way!", b.name = "Bad", b.width = 10, b.height = 10, b.draw = drawNotes;
    gH.bad = a->hud_create(c, &b);
    KeroTextStyleV1 s = KEROSENE_TEXT_STYLE(22, 0xFFFFFFFF);
    s.flags = KEROSENE_TEXT_WRAP, s.max_width = 276;
    gH.wrapW = a->measure_text(c, "Heists left: three. The vault opens at midnight, and the guards change at ten past.", &s, &gH.wrapH);
    a->measure_text(c, "One line", &s, &gH.oneH);
    return KEROSENE_OK;
}
void KEROSENE_CALL hudShutdown() {}
}  // namespace

bool hudTest(WsHarness& h) {
    simVhExports()["drawTextFont"] = reinterpret_cast<FARPROC>(&vhTextFont);
    simVhExports()["drawPoly"] = reinterpret_cast<FARPROC>(&vhPoly);
    simVhExports()["drawLine"] = reinterpret_cast<FARPROC>(&vhLine);
    simVhExports()["beginMask"] = reinterpret_cast<FARPROC>(&vhMask);
    simVhExports()["endMask"] = reinterpret_cast<FARPROC>(&vhUnmask);
    simVhExports()["drawImageAdd"] = reinterpret_cast<FARPROC>(&vhGlow);
    simVhExports()["releaseTexture"] = reinterpret_cast<FARPROC>(&vhRelease);
    simVhExports()["createTextureFromPixels"] = reinterpret_cast<FARPROC>(&vhCreatePx);
    simVhExports()["setTexturePixels"] = reinterpret_cast<FARPROC>(&vhSetPx);
    h.attach();
    const std::string mods = h.root + "mods/";
    auto loggedSince = [&](const std::string& s, size_t from) { for (size_t i = from; i < h.logs->size(); ++i) if ((*h.logs)[i].find(s) != std::string::npos) return true; return false; };
    auto onScreen = [](const std::string& id) { for (auto& s : hud::testDrawn()) if (s == "test.hud/" + id) return true; return false; };
    auto hasLabel = [&](const std::string& s) { for (auto& x : h.labels()) if (x.rfind(s, 0) == 0) return true; return false; };
    auto slurp = [](const std::string& p) { std::string s; FILE* f = fopen(p.c_str(), "rb"); char b[4096]; size_t n; while (f && (n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); if (f) fclose(f); return s; };

    printf("== 0.13.5 HUD widgets (addon API 1.3)\n");
    const size_t l0 = h.logs->size();
    addons::Module mod{hudInfo, hudInit, hudShutdown, 0x7800, "HudTester.asi"};
    h.check(addons::load(mod), "an addon that draws loads");
    h.check(gH.speedo && gH.map && gH.marker && gH.notes, util::fmt("its four widgets are made (%u %u %u %u)", gH.speedo, gH.map, gH.marker, gH.notes));
    h.check(!gH.dup && !gH.bad, "a second widget with the same id, and a bad id, are refused");
    h.check(loggedSince("outside a HUD widget's draw function", l0), "a draw call outside a draw function does nothing, and the log says why");
    h.check(gH.tex != 0 && gPx.size() == 1 && gPx[0][0] == 0xFF3F8A5Eu, util::fmt("a picture from pixels, 0xRRGGBBAA turned into ViceHook's BGRA (%08x)", gPx.empty() ? 0u : gPx[0][0]));
    h.check(gH.wrapW > 0 && gH.wrapW <= 276.5f && gH.wrapH > gH.oneH * 2.f, util::fmt("measure_text wraps to fit (%.0f wide, %.0f tall; one line %.0f)", gH.wrapW, gH.wrapH, gH.oneH));
    {
        uint32_t sz[2] = {0, 0};
        h.check(gH.api->texture_size(gH.api->context, gH.tex, sz) == KEROSENE_OK && sz[0] == 64 && sz[1] == 64, "texture_size");
        h.check(gH.api->texture_load(gH.api->context, "no-such-picture.png") == 0, "texture_load of a missing file gives 0");
        FILE* f = fopen((mods + "Kerosene/addons/test.hud/pic.png").c_str(), "wb");
        if (!f) { mkdir((mods + "Kerosene/addons").c_str(), 0755); mkdir((mods + "Kerosene/addons/test.hud").c_str(), 0755); f = fopen((mods + "Kerosene/addons/test.hud/pic.png").c_str(), "wb"); }
        const unsigned char png[24] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 1, 0x40, 0, 0, 0, 0xB4};
        if (f) { fwrite(png, 1, sizeof png, f); fclose(f); }
        const KeroTexture t = gH.api->texture_load(gH.api->context, "pic.png");
        const int32_t sized = gH.api->texture_size(gH.api->context, t, sz);
        h.check(t != 0 && sized == KEROSENE_OK && sz[0] == 320 && sz[1] == 180,
                util::fmt("texture_load reads a PNG's size from its header (%ux%u)", sz[0], sz[1]));
        h.check(gH.api->texture_release(gH.api->context, t) == KEROSENE_OK && gH.api->texture_release(gH.api->context, t) == KEROSENE_BAD_HANDLE, "texture_release, once");
    }

    printf("-- drawn and shown\n");
    gC = Counts{};
    h.frames(60);
    h.check(onScreen("speedo") && onScreen("map") && onScreen("notes") && !onScreen("marker"), "shown: the speedometer, the map and the notes; the marker is off by default");
    h.check(gH.speedoDraws >= 25 && gH.speedoDraws <= 36, util::fmt("redraw_hz 30: about 30 draws in a second, not 60 (%d)", gH.speedoDraws));
    h.check(gH.mapDraws == 1, util::fmt("ON_DEMAND: drawn once (%d)", gH.mapDraws));
    h.check(gH.notesDraws >= 2 && gH.notesDraws <= 4, util::fmt("redraw_hz 2: a couple of draws (%d)", gH.notesDraws));
    h.check(gC.polys > 60 && gC.lines >= 60 && gC.texts >= 60 && gC.masks >= 60 && gC.masks == gC.unmasks,
            util::fmt("the last drawing is shown every frame: shapes %d, lines %d, text %d, clips %d/%d", gC.polys, gC.lines, gC.texts, gC.masks, gC.unmasks));
    h.check(gC.maxPolyPts <= 64, util::fmt("no polygon over ViceHook's 64 points (%d)", gC.maxPolyPts));
    h.check(std::find(gC.fonts.begin(), gC.fonts.end(), 2) != gC.fonts.end(), "the condensed font reaches ViceHook (drawTextFont 2)");
    h.check(std::fabs(gH.lastScale - 1.f) < 0.01f && gH.lastW == 280.f, util::fmt("at 1080p and 100%%, a unit is a pixel (%.3f)", gH.lastScale));
    h.shot("hud_all");
    {
        const std::string s = slurp(h.root + "hud_all.txt");
        h.check(s.find("\nM 512 288 ") != std::string::npos || s.rfind("M 512 288 ", 0) == 0, "the round map clips through a 512 x 288 mask");
        const size_t at = s.find(" Heists left:"), eol = s.find('\n', at), past = s.find(" ten past");
        h.check(at != std::string::npos && past != std::string::npos && past > eol, "the notes are wrapped into lines");
    }
    gH.api->hud_redraw(gH.api->context, gH.map);
    h.frames(2);
    h.check(gH.mapDraws == 2, util::fmt("hud_redraw draws it again (%d)", gH.mapDraws));
    KeroHudInfoV1 info{sizeof info};
    const int32_t got = gH.api->hud_get_info(gH.api->context, gH.speedo, &info);
    h.check(got == KEROSENE_OK && info.on_screen && info.enabled &&
                std::fabs(info.x + info.width - (1.f - 40.f / 1920.f)) < 0.002f && std::fabs(info.y + info.height - (1.f - 40.f / 1080.f)) < 0.002f,
            util::fmt("hud_get_info: bottom right, 40 px in (%.3f %.3f %.3f %.3f)", info.x, info.y, info.width, info.height));

    printf("-- the addon's own switch, the menu, clean recording mode\n");
    gH.api->hud_set_visible(gH.api->context, gH.speedo, 0);
    int before = gH.speedoDraws;
    h.frames(10);
    h.check(!onScreen("speedo") && gH.speedoDraws == before, "hud_set_visible 0: not drawn, and not asked to draw");
    gH.api->hud_set_visible(gH.api->context, gH.speedo, 1);
    h.frames(2);
    h.check(onScreen("speedo"), "and back");
    h.tap(VK_F7); h.frames(5);
    h.check(!onScreen("notes") && onScreen("speedo"), "with the menu open: HIDE_IN_MENU's notes go, the speedometer stays");
    h.tap(VK_F7); h.frames(5);
    ui::settings.cleanMode = true;
    h.frames(3);
    h.check(hud::testDrawn().empty(), "clean recording mode hides every widget");
    ui::settings.cleanMode = false;
    h.frames(3);

    printf("-- Settings > HUD Widgets\n");
    h.tap(VK_F7); h.frames(5);
    h.check(h.open("Settings") && h.open("HUD Widgets"), "Settings > HUD Widgets");
    h.check(hasLabel("Show HUD Widgets") && hasLabel("Speedometer") && hasLabel("Minimap") && hasLabel("Stash Marker"), "lists the switch for all and every widget");
    h.check(h.open("Speedometer"), "Speedometer");
    h.frames(3);
    h.check(gH.lastFlags & KEROSENE_FRAME_EDITING, "its page is open: the addon is told it's being placed (KEROSENE_FRAME_EDITING)");
    h.shot("hud_edit");
    h.check(h.select("Size", 12), "Size");
    for (int i = 0; i < 10; ++i) { h.tap(VK_RIGHT); h.frames(1); }
    h.frames(3);
    h.check(std::fabs(gH.lastScale - 1.5f) < 0.01f, util::fmt("Size 150%%: a unit is 1.5 pixels, and it's drawn again at that size (%.2f)", gH.lastScale));
    h.check(slurp(mods + "Kerosene/settings.ini").find("hud_widget.test.hud.speedo=1,8,-40,-40,150,100,0,0") != std::string::npos ||
                (h.frames(60), slurp(mods + "Kerosene/settings.ini").find("hud_widget.test.hud.speedo=1,8,-40,-40,150,100,0,0") != std::string::npos),
            "the layout is kept in settings.ini");
    h.check(h.select("Anchor", 12), "Anchor");
    for (int i = 0; i < 8; ++i) { h.tap(VK_LEFT); h.frames(1); }
    h.frames(3);
    gH.api->hud_get_info(gH.api->context, gH.speedo, &info);
    h.check(info.x < 0.03f && info.y < 0.03f, util::fmt("Anchor Top Left: it moves to the top left corner (%.3f %.3f)", info.x, info.y));
    h.check(h.select("Show", 24), "Show");
    h.tap(VK_RETURN); h.frames(3);
    h.check(gH.lastFlags & KEROSENE_FRAME_EDITING && onScreen("speedo"), "switched off while its page is open: still shown, framed, to place it");
    h.tap(VK_BACK); h.frames(3);
    h.check(!onScreen("speedo"), "off once its page is closed");
    h.check(h.open("Speedometer") && h.select("Reset", 14), "Reset");
    h.tap(VK_RETURN); h.frames(3);
    h.tap(VK_BACK); h.frames(3);
    h.check(onScreen("speedo") && slurp(mods + "Kerosene/settings.ini").find("hud_widget.test.hud.speedo=") == std::string::npos,
            "Reset: back where the addon put it, and its line gone from settings.ini");
    h.check(h.open("Stash Marker") && h.select("Show", 6), "Stash Marker > Show");
    h.tap(VK_RETURN); h.frames(3);
    h.tap(VK_BACK); h.tap(VK_F7); h.frames(5);
    h.check(onScreen("marker") && gH.markerDraws > 0 && gH.worldResult == KEROSENE_OK, util::fmt("a full-screen widget, turned on, marks a point of the world (%d)", gH.worldResult));
    h.shot("hud_world");

    printf("-- a fault, and the addon stopping\n");
    const size_t l1 = h.logs->size();
    gH.boom = true;
    h.frames(4);
    h.check(loggedSince("faulted in hud draw", l1), "a draw that throws is caught and counted as the addon's fault");
    h.frames(60);
    h.check(!onScreen("speedo") && !onScreen("map"), "three faults: the addon is switched off, and its widgets go with it");
    h.tap(VK_F7); h.frames(3);
    for (int i = 0; i < 4 && h.title() != "HUD Widgets"; ++i) { h.tap(VK_BACK); h.frames(2); }
    if (h.title() != "HUD Widgets") h.open("Settings"), h.open("HUD Widgets");
    h.frames(2);
    h.check(h.title() == "HUD Widgets" && !hasLabel("Speedometer") && hasLabel("No widgets yet"), util::fmt("and leave Settings > HUD Widgets (%s)", h.title().c_str()));
    return true;
}

// KEROSENE_SIM_HUD=2 (0.13.5): pictures from pixels on a ViceHook without createTextureFromPixels (the official one):
// pixtex.cpp writes each as a PNG into Kerosene\cache\pictures and loads it with createTexture; new pixels go to the
// picture's other file. The PNG is read back here (chunks, CRCs, stored deflate, Adler-32) and its pixels compared.
namespace {
uint32_t simCrc(const unsigned char* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) { c ^= p[i]; for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; }
    return c ^ 0xFFFFFFFFu;
}
uint32_t rd32(const unsigned char* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
// The RGBA pixels of an uncompressed PNG, or empty when anything about it is wrong.
std::vector<uint8_t> readStoredPng(const std::string& path, uint32_t* w, uint32_t* h) {
    std::vector<unsigned char> f;
    if (FILE* fp = fopen(path.c_str(), "rb")) { unsigned char b[65536]; size_t n; while ((n = fread(b, 1, sizeof b, fp)) > 0) f.insert(f.end(), b, b + n); fclose(fp); }
    static const unsigned char sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    if (f.size() < 8 || memcmp(f.data(), sig, 8)) return {};
    std::vector<unsigned char> z;
    for (size_t at = 8; at + 12 <= f.size();) {
        const uint32_t len = rd32(&f[at]);
        if (at + 12 + len > f.size()) return {};
        if (simCrc(&f[at + 4], len + 4) != rd32(&f[at + 8 + len])) return {};
        const std::string type(reinterpret_cast<const char*>(&f[at + 4]), 4);
        if (type == "IHDR") { *w = rd32(&f[at + 8]), *h = rd32(&f[at + 12]); if (f[at + 16] != 8 || f[at + 17] != 6) return {}; }
        if (type == "IDAT") z.insert(z.end(), &f[at + 8], &f[at + 8 + len]);
        at += 12 + len;
    }
    if (z.size() < 6 || (z[0] * 256 + z[1]) % 31) return {};
    std::vector<uint8_t> raw;
    size_t at = 2;
    for (bool last = false; !last;) {
        if (at + 5 > z.size()) return {};
        last = z[at] & 1;
        if ((z[at] >> 1) & 3) return {};  // only stored blocks
        const size_t n = z[at + 1] | z[at + 2] << 8;
        if ((n ^ 0xFFFF) != size_t(z[at + 3] | z[at + 4] << 8) || at + 5 + n > z.size()) return {};
        raw.insert(raw.end(), &z[at + 5], &z[at + 5 + n]);
        at += 5 + n;
    }
    uint32_t s1 = 1, s2 = 0;
    for (uint8_t c : raw) s1 = (s1 + c) % 65521, s2 = (s2 + s1) % 65521;
    if (at + 4 > z.size() || rd32(&z[at]) != ((s2 << 16) | s1) || raw.size() != size_t(*h) * (*w * 4 + 1)) return {};
    std::vector<uint8_t> px;
    for (uint32_t y = 0; y < *h; ++y) {
        if (raw[y * (*w * 4 + 1)] != 0) return {};
        px.insert(px.end(), raw.begin() + y * (*w * 4 + 1) + 1, raw.begin() + (y + 1) * (*w * 4 + 1));
    }
    return px;
}
int gReleased = -1, gReleases = 0;
void vhRelease2(int id) { gReleased = id, ++gReleases; }
}  // namespace

std::string simTexturePath(int id);  // sim.cpp
bool hudFileTest(WsHarness& h) {
    simVhExports()["releaseTexture"] = reinterpret_cast<FARPROC>(&vhRelease2);  // and no createTextureFromPixels
    h.attach();
    printf("== 0.13.5 pictures from pixels on the official ViceHook (PNG files)\n");
    h.check(!pixtex::fromMemory(), "this ViceHook has no createTextureFromPixels: pictures go through files");
    std::vector<uint32_t> px(300 * 70);  // premultiplied BGRA: opaque red, then half-transparent green
    for (size_t i = 0; i < px.size(); ++i) px[i] = i < px.size() / 2 ? 0xFFFF0000u : 0x80008000u;
    const int id = pixtex::create(px.data(), 300, 70);
    const std::string file = id >= 0 ? simTexturePath(id) : std::string();
    h.check(id >= 0 && file.find("cache/pictures/p1a.png") != std::string::npos, util::fmt("a PNG in Kerosene\\cache\\pictures, loaded with createTexture (%s)", file.c_str()));
    uint32_t w = 0, hh = 0;
    std::vector<uint8_t> rgba = readStoredPng(file, &w, &hh);
    h.check(w == 300 && hh == 70 && rgba.size() == size_t(300) * 70 * 4, util::fmt("it reads back: chunks, CRCs, deflate and Adler-32 right, %ux%u", w, hh));
    h.check(rgba.size() > 4 && rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 255, "the first pixel: opaque red");
    const size_t last = rgba.size() - 4;
    h.check(rgba.size() > 4 && rgba[last] == 0 && rgba[last + 1] == 255 && rgba[last + 2] == 0 && rgba[last + 3] == 0x80,
            util::fmt("the last: green at half alpha, un-premultiplied (%d %d %d %d)", rgba.empty() ? -1 : rgba[last], rgba.empty() ? -1 : rgba[last + 1], rgba.empty() ? -1 : rgba[last + 2], rgba.empty() ? -1 : rgba[last + 3]));
    for (uint32_t& p : px) p = 0xFF0000FFu;
    const int releases = gReleases;
    const int id2 = pixtex::update(id, px.data(), 300, 70);
    const std::string file2 = id2 >= 0 ? simTexturePath(id2) : std::string();
    h.check(id2 >= 0 && id2 != id && file2.find("p1b.png") != std::string::npos && gReleased == id && gReleases > releases,
            util::fmt("new pixels: the picture's other file, a new id, the old one released (%s)", file2.c_str()));
    rgba = readStoredPng(file2, &w, &hh);
    h.check(rgba.size() > 4 && rgba[2] == 255 && rgba[0] == 0, "and it holds the new pixels (blue)");
    const int id3 = pixtex::update(id2, px.data(), 300, 70);
    h.check(id3 >= 0 && simTexturePath(id3).find("p1a.png") != std::string::npos, "the next update goes back to the first file");
    h.check(pixtex::update(12345, px.data(), 4, 4) < 0 && pixtex::create(nullptr, 4, 4) < 0 && pixtex::create(px.data(), 0, 4) < 0, "bad input refused");
    // Vehicle Pictures and addons' texture_create take this path too: an addon's picture from pixels is drawn.
    std::vector<uint32_t> tiny(16, 0x3F8A5EFFu);
    const uint32_t t = hud::textureCreate(reinterpret_cast<void*>(0x1), 4, 4, tiny.data());
    h.check(t != 0, "texture_create works on this ViceHook (0.13.4 and before: refused)");
    return true;
}
