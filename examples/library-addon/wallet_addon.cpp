// Wallet: a library addon. It keeps the player's cash (saved in its data folder) and lets every other addon use it:
// three services, an event when the cash changes, and an interface for addons that need it every frame. It does little
// by itself: it's there to be needed. Bounties (bounties_addon.cpp) needs it. See docs\ADDONS.md, "Services and
// dependencies". Build with build.bat; copy Wallet.asi (and any addon that uses it) next to Kerosene.asi.
#include "wallet.h"

#include <stdio.h>
#include <stdlib.h>
#include <string>

namespace {
const KeroseneApiV1* g_api = nullptr;
void* g_ctx = nullptr;
int64_t g_cash = 0;
std::string g_file;  // wallet.txt in our data folder

void save() {
    if (FILE* f = fopen(g_file.c_str(), "w")) {
        fprintf(f, "%lld\n", static_cast<long long>(g_cash));
        fclose(f);
    }
}

// Every change goes through here: saved, and told to whoever listens (wallet.changed).
void change(int64_t by, const char* why, const char* from) {
    g_cash += by;
    save();
    char quotedWhy[200], quotedFrom[100], json[400];
    g_api->json_quote(g_ctx, why ? why : "", quotedWhy, sizeof quotedWhy);  // any text, made safe for JSON
    g_api->json_quote(g_ctx, from ? from : "", quotedFrom, sizeof quotedFrom);
    snprintf(json, sizeof json, "{\"cash\":%lld,\"by\":%lld,\"why\":%s,\"from\":%s}", static_cast<long long>(g_cash),
             static_cast<long long>(by), quotedWhy, quotedFrom);
    g_api->emit_event(g_ctx, "wallet.changed", json);
}

// Reads "amount" (a whole number above 0) and "why" from a call's arguments. False: they aren't right.
bool readArgs(const KeroCallV1* call, int64_t* amount, char* why, uint32_t whySize) {
    char text[32];
    if (g_api->json_get(g_ctx, call->json, "amount", text, sizeof text) != KEROSENE_JSON_NUMBER) return false;
    *amount = atoll(text);
    if (g_api->json_get(g_ctx, call->json, "why", why, whySize) != KEROSENE_JSON_STRING) snprintf(why, whySize, "%s", "");
    return *amount > 0;
}

void replyCash(const KeroCallV1* call) {
    char json[64];
    snprintf(json, sizeof json, "{\"cash\":%lld}", static_cast<long long>(g_cash));
    g_api->call_reply(g_ctx, call, json);
}

// ---- the services ----
int32_t KEROSENE_CALL balance(void*, const KeroCallV1* call) {
    replyCash(call);
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL give(void*, const KeroCallV1* call) {
    int64_t amount = 0;
    char why[128];
    if (!readArgs(call, &amount, why, sizeof why)) return KEROSENE_BAD_ARG;  // the caller sees it: they called it wrongly
    change(amount, why, call->caller);
    replyCash(call);
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL take(void*, const KeroCallV1* call) {
    int64_t amount = 0;
    char why[128];
    if (!readArgs(call, &amount, why, sizeof why)) return KEROSENE_BAD_ARG;
    if (amount > g_cash) {  // our own answer, with what they'd need to know
        char json[96];
        snprintf(json, sizeof json, "{\"cash\":%lld,\"error\":\"not enough\"}", static_cast<long long>(g_cash));
        g_api->call_reply(g_ctx, call, json);
        return WALLET_NOT_ENOUGH;
    }
    change(-amount, why, call->caller);
    replyCash(call);
    return KEROSENE_OK;
}

// ---- the interface: the same, as plain functions ----
int64_t KEROSENE_CALL apiBalance(void) { return g_cash; }
int64_t KEROSENE_CALL apiGive(int64_t amount, const char* why) {
    if (amount > 0) change(amount, why, "");
    return g_cash;
}
int32_t KEROSENE_CALL apiTake(int64_t amount, const char* why) {
    if (amount <= 0 || amount > g_cash) return WALLET_NOT_ENOUGH;
    change(-amount, why, "");
    return KEROSENE_OK;
}
const WalletApiV1 kApi = {sizeof(WalletApiV1), apiBalance, apiGive, apiTake};

// ---- its page: the cash, and a way to get some ----
void KEROSENE_CALL cashText(void*, char* out, uint32_t capacity) { snprintf(out, capacity, "$%lld", static_cast<long long>(g_cash)); }
void KEROSENE_CALL addHundred(void*) { change(100, "a gift to yourself", WALLET_ID); }
void KEROSENE_CALL reset(void*) { change(-g_cash, "reset", WALLET_ID); }
}  // namespace

extern "C" {
KEROSENE_ADDON_MANIFEST(WALLET_ID, "Wallet", "1.2.0", 3);
KEROSENE_ADDON_REQUIRES("kerosene >= 0.13.5");  // it needs only Kerosene

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 3;
    snprintf(out->id, sizeof out->id, "%s", WALLET_ID);
    snprintf(out->name, sizeof out->name, "%s", "Wallet");
    snprintf(out->version, sizeof out->version, "%s", "1.2.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (!KEROSENE_API_HAS(api, publish)) return KEROSENE_UNSUPPORTED_ABI;  // services need Kerosene 0.13.5
    g_api = api, g_ctx = api->context;

    char dir[1024];
    api->get_data_dir(g_ctx, dir, sizeof dir);
    g_file = std::string(dir) + "wallet.txt";
    if (FILE* f = fopen(g_file.c_str(), "r")) {
        long long v = 0;
        if (fscanf(f, "%lld", &v) == 1) g_cash = v;
        fclose(f);
    }

    // Published in init: the addons that need Wallet start after this returns, and can call these from their own init.
    api->publish(g_ctx, "wallet.balance", balance, nullptr);
    api->publish(g_ctx, "wallet.give", give, nullptr);
    api->publish(g_ctx, "wallet.take", take, nullptr);
    api->publish_interface(g_ctx, "wallet.api", &kApi);

    const KeroMenu page = api->menu_create(g_ctx, "Wallet");
    api->add_info(g_ctx, page, "Cash", "Kept by Wallet for every addon that uses it.", cashText, nullptr);
    api->add_action(g_ctx, page, "Give Yourself $100", "For trying it out.", addHundred, nullptr);
    api->add_action(g_ctx, page, "Reset to $0", "Every addon that uses Wallet sees it.", reset, nullptr);
    return KEROSENE_OK;
}

// Its services go by themselves when it stops (the addons that need it have stopped already, before this runs).
KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) { save(); }
}
