// The simulator's hands for workshop_test.cpp (0.13.5): sim.cpp fills these in.
#pragma once
#include <functional>
#include <string>
#include <vector>
struct WsHarness {
    std::string root;  // the run folder (mods/ is under it)
    std::function<void(int)> frames, tap;
    std::function<bool(const std::string&)> open;             // select a row of the page by its label, then Enter
    std::function<bool(const std::string&, int)> select;     // select a row (within n steps)
    std::function<std::vector<std::string>()> labels;        // the page's rows
    std::function<std::string()> title;                      // the page's title
    std::vector<std::string>* notes = nullptr;               // notifications so far
    std::vector<std::string>* logs = nullptr;                // ViceHook.log lines so far
    std::function<void(bool, const std::string&)> check;
    std::function<void()> attach;                            // the player in the world, Kerosene loaded, 400 frames
    std::function<void(const std::string&)> shot;            // the frame's drawing to <root>/<name>.txt (render.py)
    // input_test.cpp (0.13.5): a key down or up on the next frame, the pad (through getPadState), what was kept from the
    // game in the last frame (ViceHook's flags, the keys the key filter kept, frames the pad was kept), the key filter on
    std::function<void(int, bool)> key;
    std::function<void(int buttons, int lx, int ly, int lt, int rt)> pad;
    std::function<uint32_t()> blocked;
    std::function<std::vector<int>()> blockedKeys;
    std::function<int()> padKept;
    std::function<void(bool)> keyFilter;
    // events_test.cpp (0.13.5): the player into a new car (its entity id) or out of it (0); the player's id and model
    std::function<uint64_t(bool)> vehicle;
    std::function<uint64_t()> playerId, playerModel;
    std::function<void(bool)> playerDead;  // the player dead (or alive again)
    std::function<void(int)> wanted;       // the wanted level now
};
bool workshopTest(int phase, WsHarness& h);  // workshop_test.cpp; false: no fixture
