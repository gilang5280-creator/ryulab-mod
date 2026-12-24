# API Test

Two addons that put Kerosene's addon API 1.3 through everything it has, to its limits. Kerosene 0.13.5 or later.
It's a test, not an example to copy: it calls things wrongly on purpose. `examples\example-addon` is the example.

- **APITest.asi** (*Addons > API Test*): the tests, a checklist of what only you can do, and stress tests.
- **APITestPartner.asi** (*Addons > API Test Partner*): a second addon that answers API Test's named events, so events
  between two addons are tested for real. It also asks for the same hotkey as API Test: only one of them may get it.
  And it's a small library: it offers services (add, echo, one that fails on purpose, one that crashes on purpose, one
  that calls back into API Test, one that publishes another) and an interface, which API Test calls. API Test lists it
  as an optional dependency (`? kerosene.apitest.partner >= 1.0`), so the partner starts first.

## Build and install

Double-click `build.bat` (Visual Studio 2022 or newer, or its Build Tools, with *Desktop development with C++*). It
builds both `.asi` files next to it. Copy both next to `Kerosene.asi` in the game's mods folder and start the game (or
press **Insert**).

## 1. The automatic run (a few seconds)

*Addons > API Test > Run All Automatic Tests*. It checks every 1.3 call with good and bad arguments, each limit (event
subscriptions, HUD widgets, pictures, hotkeys, the named-event queue), JSON reading and writing, named events with the
partner (a ping, a burst of 50 that must come back in order, a flood the partner counts), services and dependencies
(finding addons and versions, Kerosene's own services, publishing and its limit, calls with good and bad arguments up
to 1 MiB, a call loop stopped at 16, interfaces, the partner's services and interface, a fault in one of them blamed on
the partner, a service that comes and goes) and drawing with every call, badly too, inside a widget. *Result* shows the count, *Failures* lists what failed, and every check is in:

    <mods folder>\Kerosene\addons\kerosene.apitest\results.txt

Run it with the menu open; widgets must be showing (*Settings > HUD Widgets > Show HUD Widgets* on, clean recording
mode off), or the drawing checks are skipped.

## 2. By hand

Each page shows what it has seen. When you're done, *Save Results Now* adds all of it to results.txt.

**Game Events**: each row says "not yet" until it arrives, then what came with it.

- [ ] Die, then respawn.
- [ ] Get into a vehicle as the driver, get out; then as a passenger. *Get Out of It* must name the same vehicle.
- [ ] Get a wanted level, let it grow, lose it.
- [ ] Wait for a free-roam autosave (started and done).
- [ ] Turn on *Listen for Story Missions*, then start and end a story mission (game build 1.0.2.1 and ViceHook 0.14.1
      or later; while it's on, expect a short hitch every few seconds: that's ViceHook looking for missions).
- [ ] Open and close the menu, teleport, spawn a car, change model, Turn Everything Off, Reload Data Files, clean
      recording mode on and off.

**Drawing**: switch each widget on (and place them in *Settings > HUD Widgets*).

- [ ] *Gallery*: eight fonts, shapes, a spinning star, gauges, a wave, a moving picture from pixels, a BMP (two sizes),
      a glow, a round clip, wrapped text cut with "...", shadow and outline, accented letters. Nothing looks broken.
- [ ] Open the Gallery in *Settings > HUD Widgets*: it says EDITING; move, resize and fade it.
- [ ] *Make the Gallery Smaller / Bigger* resizes it.
- [ ] *World Markers*: diamonds on you and 10 m north, 10 m east, 5 m ahead; they stay on those spots as you turn.
- [ ] *Click Me*: it lights up under the mouse and counts clicks (under larp, Vodka and SHADDER, F6 frees the mouse).
- [ ] *On Demand* (turn it on in Settings > HUD Widgets): its count goes up by one per *Change the On-Demand Widget*.
- [ ] Clean recording mode hides every widget.

**Hotkeys and Input**

- [ ] *Test Hotkey* (Ctrl+Shift+T, LB + X): press, hold, let go: down, repeated and up counts. Turn *Test Hotkey
      Enabled* off: nothing counts. (If the partner got Ctrl+Shift+T first, give this one a key.)
- [ ] *In a Vehicle* (Ctrl+Shift+J) only in a vehicle; *On Foot* (Ctrl+Shift+K) only on foot.
- [ ] *Off by Default* has no key until you give it one; *Polled* (Ctrl+Shift+P); *In the Menu Too* (Ctrl+Shift+M)
      works with the menu open.
- [ ] Rebind one in *Settings > Hotkeys > Addon Hotkeys*; try to give it Kerosene's menu key: refused, with whose it is.
- [ ] *Last Key*, *Held*, *Typed* (in your keyboard layout: try accents), *Pad*, *Mouse* follow what you do.
- [ ] *Keep the Keyboard* / *Pad* / *D-Pad, A and B* / *Mouse* / *Everything* (close the menu): the game doesn't get
      them for 10 s, Esc ends it early. *Block W Only*: you can't walk forward, every other key works.

**Named Events**

- [ ] *Ping the Partner*: answered in a frame or two.
- [ ] With ViceHook 0.14.1 or later: reload a ViceMenu Lua mod, and `mod_loaded` shows in the list (from "a plugin
      or Lua mod"). On 0.14.0 nothing comes in from Lua mods: Kerosene doesn't listen there, as that made the game stutter.
- [ ] *Send a Named Event*: `chat.message={"text":"hi"}` is OK; `player_died={}` and `chat.message={bad` aren't.

**Stress** (with the *Stress Widget* on): watch *Frame Time*.

- [ ] *Shapes Each Frame* 20,000 and *Texts Each Frame* 2,000.
- [ ] *Live Picture Size* 1024 (with the Gallery on).
- [ ] *Flood Named Events*, *Churn Hotkeys*, *Churn Widgets*, *Churn Pictures*: *Churned* never fails.
- [ ] Then run the automatic tests again: still nothing failed.

**Workshop**: *What the Workshop Knows*; *Open Heavy Weight's Page* jumps to it (with the Workshop on).

**Services**

- [ ] *Services Offered* and *Addons* count what's there; *Partner* says running.
- [ ] *Call the Partner: 2 + 40* answers 42.
- [ ] *Partner: Publish or Take Away a Service*, twice: *A Service Added*, then *A Service Removed*, tick off.
- [ ] Switch *API Test Partner* off in *Settings > Advanced > Addon Settings*: *Another Addon Stopped* (switched off)
      and *A Service Removed* tick off at once, and API Test keeps running (the partner is optional). Its *Services*
      row there lists API Test's services and how often each was called.
- [ ] Switch it back on: *Another Addon Started* and *A Service Added*.
- [ ] Run the automatic tests again with the partner off: the partner's checks are skipped, nothing fails.
- [ ] Remove `APITest.asi` only, reload (Insert): nothing changes for the partner. Put it back, remove the partner,
      reload: API Test starts without it.

Send results.txt with any report.
