# Wallet and Bounties: a library, and an addon that needs it

Two small addons that show addons working together (addon API 1.3, Kerosene 0.13.5 or later):

- **Wallet** (`wallet_addon.cpp`) is a **library**: it keeps the player's cash (saved in its data folder) and lets every
  other addon use it. It **publishes** three services (`wallet.balance`, `wallet.give`, `wallet.take`), sends the
  **named event** `wallet.changed` whenever the cash changes, and offers an **interface** (`wallet.api`) for addons
  that need the cash every frame. It does little by itself: it's there to be needed.
- **Bounties** (`bounties_addon.cpp`) **requires** Wallet 1.2 or later:
  `KEROSENE_ADDON_REQUIRES("kerosene >= 0.13.5", "io.github.you.wallet >= 1.2")`. Lose the police and it pays you
  $250 a star through `wallet.give`; *Buy a Snack* spends $20 through `wallet.take` (which says no, with its own code,
  when there isn't enough); its *Cash* row reads the interface; *Last Change* shows `wallet.changed`, whoever changed it.
- **wallet.h** is what a library ships for other addons: its id, its services and what they answer, its own codes, and
  the interface's struct.

## Build and install

Double-click `build.bat` (Visual Studio 2022 or newer, or its Build Tools, with *Desktop development with C++*). It
builds `Wallet.asi` and `Bounties.asi`. Copy both next to `Kerosene.asi` and start the game (or press **Insert**).

## Try it

- Both start, Wallet first, whatever order they were found in. *Addons > Wallet > Give Yourself $100*; *Addons >
  Bounties* shows the cash, and *Last Change* says why.
- Get a wanted level, then lose it: "Bounty: $250 for losing the police" per star.
- Switch Wallet off in *Settings > Advanced > Addon Settings*: Bounties stops first ("Also stopped: Bounties"), and its
  row says *Waiting: Needs Wallet, which is switched off*. Switch Wallet on: both come back.
- Take `Wallet.asi` out and reload: Bounties waits, its row says Wallet isn't installed, with a row to get it from
  the Workshop when the Workshop lists it.

`docs\ADDONS.md`, *Services and dependencies*, has every call. Kerosene's simulator builds these two from this folder
and runs them (`tests\sim\services_test.cpp`).
