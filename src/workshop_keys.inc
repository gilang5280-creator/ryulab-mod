// Kerosene - the Workshop's signing keys (0.13.5): the Ed25519 public keys whose signature on index.json this build
// accepts, as 64 hex digits each. Written by `node tools/workshop/kws.mjs keygen` (the private key stays with you, out of
// this repository); a second key here lets the key be changed without breaking builds already out (sign with the new
// one, keep the old one listed until those builds are gone). With no key, the Workshop refuses every catalog: a
// developer build can still be tested against a local folder in the simulator (KEROSENE_SIM_WORKSHOP_KEY).
static const char* const kWorkshopKeys[] = {
    // "0123...cdef",  // kerosene.gg workshop key 1
    "ba414a005987c9aab18dcd5a91a7e04c7a791b0a57f1a7e5d6ef07800536e2cf",  // kerosene.gg workshop key, 2026-12-17
    nullptr,
};
