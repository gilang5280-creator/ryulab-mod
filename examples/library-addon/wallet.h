// Wallet's header: what other addons need to use it. A library ships one like this (with its .asi), so the addons that
// use it know its services, what they take and give back, and its interface. Wallet's own code is wallet_addon.cpp.
//
//   KEROSENE_ADDON_REQUIRES("io.github.you.wallet >= 1.2");   // in the addon that uses it: Wallet starts first
//
// Services (JSON in, JSON out, with api->call):
//   wallet.balance  {}                                   -> {"cash": 1250}
//   wallet.give     {"amount": 250, "why": "a bounty"}   -> {"cash": 1500}
//   wallet.take     {"amount": 20, "why": "a snack"}     -> {"cash": 1480}, or WALLET_NOT_ENOUGH and {"cash": 10, "error": "not enough"}
// Event (api->subscribe_named): wallet.changed {"cash": 1480, "by": -20, "why": "a snack", "from": "io.github.you.bounties"}
// Interface (api->get_interface("wallet.api")): WalletApiV1, the same without JSON, for every frame.
#ifndef WALLET_H
#define WALLET_H

#include <stdint.h>

#include "kerosene_addon.h"

#define WALLET_ID "io.github.you.wallet"
enum { WALLET_NOT_ENOUGH = 100 };  // a code of Wallet's own: 100 and above are a service's to give

typedef struct WalletApiV1 {
    uint32_t size;  // sizeof(WalletApiV1) in Wallet's build: newer versions only add to the end (check before using new ones)
    int64_t(KEROSENE_CALL* balance)(void);
    int64_t(KEROSENE_CALL* give)(int64_t amount, const char* why);  // the new balance
    int32_t(KEROSENE_CALL* take)(int64_t amount, const char* why);  // KEROSENE_OK, or WALLET_NOT_ENOUGH (nothing taken)
} WalletApiV1;

#endif
