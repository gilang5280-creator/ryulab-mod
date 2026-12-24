// Bounties: an addon that uses another one. It needs Wallet (wallet_addon.cpp), so it says so with
// KEROSENE_ADDON_REQUIRES: Kerosene starts Wallet first, and if Wallet is missing, switched off or too old, Bounties waits
// and Addon Settings says why (with a link to get Wallet from the Workshop). Then it uses Wallet three ways:
//   - its services, with call: lose the police and Wallet pays you $250 a star; buy a snack and it takes $20
//   - its event, wallet.changed: whatever changed the cash (this addon, another, Wallet's own page) shows here
//   - its interface, for the cash row, which is drawn every frame the page is open
// See docs\ADDONS.md, "Services and dependencies". Build with build.bat; copy Bounties.asi and Wallet.asi to the mods folder.
#include "wallet.h"

#include <stdio.h>
#include <string.h>

namespace {
const KeroseneApiV1* g_api = nullptr;
void* g_ctx = nullptr;
const WalletApiV1* g_wallet = nullptr;  // Wallet's interface: kept, as we require Wallet (we stop before it does)
char g_last[160] = "nothing yet";

// Losing the police: $250 for each star, through Wallet's wallet.give.
void KEROSENE_CALL onWanted(void*, const KeroEventV1* e) {
    const KeroWantedEventV1* w = static_cast<const KeroWantedEventV1*>(e->data);
    if (w->level != 0 || w->was == 0) return;  // only when the stars go away
    char args[96];
    snprintf(args, sizeof args, "{\"amount\":%d,\"why\":\"escaped %d star(s)\"}", 250 * w->was, w->was);
    const char* reply = nullptr;
    if (g_api->call(g_ctx, "wallet.give", args, &reply) == KEROSENE_OK) {
        char cash[32];
        g_api->json_get(g_ctx, reply, "cash", cash, sizeof cash);  // the reply is JSON too
        char text[96];
        snprintf(text, sizeof text, "Bounty: $%d for losing the police. Cash: $%s", 250 * w->was, cash);
        g_api->notify(g_ctx, text);
    }
}

// Any change to the cash, from any addon: Wallet sends wallet.changed.
void KEROSENE_CALL onCashChanged(void*, const KeroEventV1* e) {
    const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
    char by[32], why[96];
    g_api->json_get(g_ctx, n->json, "by", by, sizeof by);
    g_api->json_get(g_ctx, n->json, "why", why, sizeof why);
    snprintf(g_last, sizeof g_last, "%s%s: %s", by[0] == '-' ? "" : "+", by, why);
}

// Buying something: wallet.take says no (WALLET_NOT_ENOUGH, its own code) when there isn't enough.
void KEROSENE_CALL buySnack(void*) {
    const char* reply = nullptr;
    const int32_t r = g_api->call(g_ctx, "wallet.take", "{\"amount\":20,\"why\":\"a snack\"}", &reply);
    if (r == KEROSENE_OK) {
        g_api->notify(g_ctx, "Bought a snack for $20");
    } else if (r == WALLET_NOT_ENOUGH) {
        char cash[32], text[96];
        g_api->json_get(g_ctx, reply, "cash", cash, sizeof cash);
        snprintf(text, sizeof text, "Not enough cash: you have $%s", cash);
        g_api->notify(g_ctx, text);
    } else {
        g_api->notify(g_ctx, "Wallet didn't answer");  // KEROSENE_NOT_FOUND if it had gone: it can't while we run
    }
}

void KEROSENE_CALL cashText(void*, char* out, uint32_t capacity) {
    snprintf(out, capacity, "$%lld", g_wallet ? static_cast<long long>(g_wallet->balance()) : 0LL);  // no JSON: every frame
}
void KEROSENE_CALL lastText(void*, char* out, uint32_t capacity) { snprintf(out, capacity, "%s", g_last); }
}  // namespace

extern "C" {
KEROSENE_ADDON_MANIFEST("io.github.you.bounties", "Bounties", "1.0.0", 3);
// What it needs: Wallet 1.2 or later (its wallet.take came in 1.2, say). One string a line; "?" in front would make it
// optional, "!" would mean it can't run beside it.
KEROSENE_ADDON_REQUIRES("kerosene >= 0.13.5", WALLET_ID " >= 1.2");

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 3;
    snprintf(out->id, sizeof out->id, "%s", "io.github.you.bounties");
    snprintf(out->name, sizeof out->name, "%s", "Bounties");
    snprintf(out->version, sizeof out->version, "%s", "1.0.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (!KEROSENE_API_HAS(api, call)) return KEROSENE_UNSUPPORTED_ABI;
    g_api = api, g_ctx = api->context;
    // Wallet is running already (we require it): its interface is there, and stays while we run.
    g_wallet = static_cast<const WalletApiV1*>(api->get_interface(g_ctx, "wallet.api"));
    if (!g_wallet || g_wallet->size < sizeof(WalletApiV1)) return KEROSENE_ERROR;  // a Wallet too old for us: we don't start

    api->subscribe(g_ctx, KEROSENE_EVENT_WANTED_CHANGED, onWanted, nullptr);
    api->subscribe_named(g_ctx, "wallet.changed", onCashChanged, nullptr);

    const KeroMenu page = api->menu_create(g_ctx, "Bounties");
    api->add_info(g_ctx, page, "Cash", "From Wallet, through its interface.", cashText, nullptr);
    api->add_info(g_ctx, page, "Last Change", "Wallet's wallet.changed: from this addon or any other.", lastText, nullptr);
    api->add_action(g_ctx, page, "Buy a Snack ($20)", "Wallet's wallet.take.", buySnack, nullptr);
    api->add_info(g_ctx, page, "How to Earn", "Get a wanted level, then lose it: $250 for each star.", nullptr, nullptr);
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) { g_wallet = nullptr; }
}
