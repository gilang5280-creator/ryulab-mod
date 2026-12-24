// RYULAB fork: Subtitle Bahasa Indonesia (offline EN->ID).
//
// Dialogue subtitles: ViceHook exposes the engine function by name, gameFn("uilog.subtitle.add")
// (the subtitle_add pattern in ViceHook.log), and hookInstall for detours. ViceHook's own
// hudSubtitle calls it as add(data, ms, text) -> handle (verified in ViceHook.dll 0.31.0), so the
// detour below intercepts every dialogue subtitle the game adds, translates the text offline
// (phrase table first, then a word dictionary) and passes the Indonesian line to the original:
// the English line is replaced, not overlaid. Extra register/stack args are forwarded untouched.
// The objective line is still polled via hudObjectiveGet and shown translated via hudSubtitle.
#include "kerosene.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <utility>
#include <vector>

namespace subtitleid {
namespace {

bool g_enabled = false;
double g_nextPoll = 0;
std::string g_lastSource;
uint32_t g_handle = 0;

using FnObjectiveGet = int (*)(char*, int);
using FnSubtitle = uint32_t (*)(const char*, int);
using FnSubtitleClear = BOOL (*)(uint32_t);
FnObjectiveGet g_objectiveGet = nullptr;
FnSubtitle g_subtitle = nullptr;
FnSubtitleClear g_subtitleClear = nullptr;
bool g_resolved = false;

void resolve() {
    if (g_resolved) return;
    g_resolved = true;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (!vh) return;
    g_objectiveGet = reinterpret_cast<FnObjectiveGet>(reinterpret_cast<void*>(GetProcAddress(vh, "hudObjectiveGet")));
    g_subtitle = reinterpret_cast<FnSubtitle>(reinterpret_cast<void*>(GetProcAddress(vh, "hudSubtitle")));
    g_subtitleClear = reinterpret_cast<FnSubtitleClear>(reinterpret_cast<void*>(GetProcAddress(vh, "hudSubtitleClear")));
    util::log("ryulab subtitle-id: hudObjectiveGet=%p hudSubtitle=%p", (void*)g_objectiveGet, (void*)g_subtitle);
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

// Whole-phrase translations (lowercase keys), checked before word-by-word. Common ambient NPC
// reactions, greetings, warnings and objective verbs.
const std::pair<const char*, const char*> kPhrases[] = {
    {"watch out", "awas"}, {"watch it", "hati-hati"}, {"look out", "awas"},
    {"get out of the way", "minggir"}, {"move it", "minggir"}, {"out of my way", "minggir dari jalanku"},
    {"what the hell", "apa-apaan ini"}, {"what the fuck", "apa-apaan ini"},
    {"oh my god", "ya ampun"}, {"oh god", "ya Tuhan"}, {"holy shit", "astaga"},
    {"are you crazy", "kamu gila ya"}, {"are you insane", "kamu gila ya"},
    {"leave me alone", "tinggalkan aku sendiri"}, {"go away", "pergi sana"},
    {"help me", "tolong aku"}, {"somebody help", "tolong, siapa saja"},
    {"call the police", "panggil polisi"}, {"call the cops", "panggil polisi"},
    {"he's got a gun", "dia punya senjata"}, {"she's got a gun", "dia punya senjata"},
    {"don't shoot", "jangan tembak"}, {"put the gun down", "letakkan senjatanya"},
    {"hands up", "angkat tangan"}, {"get down", "merunduk"}, {"get on the ground", "tengkurap di tanah"},
    {"stop right there", "berhenti di situ"}, {"freeze", "jangan bergerak"},
    {"you're under arrest", "kamu ditangkap"}, {"you are under arrest", "kamu ditangkap"},
    {"get in the car", "masuk ke mobil"}, {"get out of the car", "keluar dari mobil"},
    {"get in", "masuk"}, {"get out", "keluar"}, {"come on", "ayo"}, {"let's go", "ayo pergi"},
    {"hurry up", "cepat"}, {"follow me", "ikuti aku"}, {"stay here", "tetap di sini"},
    {"wait here", "tunggu di sini"}, {"over here", "di sini"}, {"over there", "di sana"},
    {"this way", "lewat sini"}, {"that way", "lewat sana"},
    {"thank you", "terima kasih"}, {"thanks", "makasih"}, {"sorry", "maaf"},
    {"excuse me", "permisi"}, {"good morning", "selamat pagi"}, {"good afternoon", "selamat siang"},
    {"good evening", "selamat sore"}, {"good night", "selamat malam"},
    {"how are you", "apa kabar"}, {"what's up", "apa kabar"}, {"hey there", "hei"},
    {"shut up", "diam"}, {"knock it off", "hentikan itu"}, {"cut it out", "hentikan"},
    {"if my husband were alive, you'd be fuckin' dead", "kalau suamiku masih hidup, kamu sudah mati"},
    {"in spanish: knock it off", "dalam bahasa Spanyol: hentikan itu"},
    {"go to", "pergi ke"}, {"drive to", "berkendara ke"}, {"head to", "menuju ke"},
    {"meet", "temui"}, {"talk to", "bicara dengan"}, {"speak to", "bicara dengan"},
    {"pick up", "ambil"}, {"drop off", "antarkan"}, {"get rid of", "singkirkan"},
    {"take out", "habisi"}, {"escape", "melarikan diri"}, {"lose the cops", "hilangkan polisi"},
    {"lose the police", "hilangkan polisi"}, {"evade the police", "hindari polisi"},
    {"return to", "kembali ke"}, {"enter", "masuk ke"}, {"exit", "keluar dari"},
    {"press", "tekan"}, {"hold", "tahan"}, {"mission passed", "misi berhasil"},
    {"mission failed", "misi gagal"}, {"wasted", "kamu mati"}, {"busted", "tertangkap"},
    {"you're scum", "kamu sampah"}, {"you are scum", "kamu sampah"}, {"scum", "sampah"},
    {"you know that", "kamu tahu itu"}, {"not worth my spit", "tidak layak kuludahi"},
    {"you're not worth", "kamu tidak layak"}, {"get lost", "enyah sana"},
    {"piss off", "pergi sana"}, {"fuck off", "pergi sana"}, {"fuck you", "persetan kamu"},
    {"son of a bitch", "keparat"}, {"bitch", "jalang"}, {"asshole", "brengsek"},
    {"bastard", "bajingan"}, {"idiot", "idiot"}, {"stupid", "bodoh"}, {"moron", "tolol"},
    {"jerk", "brengsek"}, {"loser", "pecundang"}, {"coward", "pengecut"},
    {"what's your problem", "apa masalahmu"}, {"what is your problem", "apa masalahmu"},
    {"watch where you're going", "lihat jalanmu"}, {"watch where you are going", "lihat jalanmu"},
    {"hey watch it", "hei hati-hati"}, {"i'm calling the police", "aku panggil polisi"},
    {"i will call the police", "aku akan panggil polisi"}, {"get away from me", "jauh-jauh dariku"},
    {"don't touch me", "jangan sentuh aku"}, {"do not touch me", "jangan sentuh aku"},
    {"leave her alone", "jangan ganggu dia"}, {"leave him alone", "jangan ganggu dia"},
    {"i don't want any trouble", "aku tidak mau masalah"}, {"no trouble", "tidak ada masalah"},
    {"take it easy", "santai saja"}, {"calm down", "tenang"}, {"relax", "santai"},
    {"nice car", "mobil bagus"}, {"nice ride", "kendaraan bagus"}, {"beautiful day", "hari yang indah"},
    {"i love this place", "aku suka tempat ini"}, {"this is amazing", "ini luar biasa"},
    {"unbelievable", "tidak bisa dipercaya"}, {"incredible", "luar biasa"},
    {"you almost hit me", "kamu hampir menabrakku"}, {"you could have killed me", "kamu bisa membunuhku"},
    {"are you blind", "kamu buta ya"}, {"learn to drive", "belajar menyetir"},
    {"get a job", "cari kerja"}, {"get out of here", "pergi dari sini"},
    {"i'm out of here", "aku pergi dari sini"}, {"see you later", "sampai jumpa"},
    {"see you", "sampai jumpa"}, {"good luck", "semoga beruntung"}, {"be careful", "hati-hati"},
    {"stay safe", "jaga dirimu"}, {"take care", "jaga dirimu"}, {"have a nice day", "semoga harimu menyenangkan"},
};

// Word dictionary for the rule-based fallback. Unknown words (names, places) pass through.
const std::map<std::string, std::string> kWords = {
    {"the", ""}, {"a", ""}, {"an", ""}, {"to", "ke"}, {"of", "dari"}, {"in", "di"}, {"on", "di"},
    {"at", "di"}, {"for", "untuk"}, {"with", "dengan"}, {"and", "dan"}, {"or", "atau"},
    {"you", "kamu"}, {"your", "kamu"}, {"i", "aku"}, {"me", "aku"}, {"my", "aku"}, {"we", "kita"},
    {"he", "dia"}, {"she", "dia"}, {"they", "mereka"}, {"him", "dia"}, {"her", "dia"}, {"them", "mereka"},
    {"is", "adalah"}, {"are", "adalah"}, {"was", "adalah"}, {"were", "adalah"}, {"be", "jadi"},
    {"not", "tidak"}, {"no", "tidak"}, {"yes", "ya"}, {"don't", "jangan"}, {"dont", "jangan"},
    {"can't", "tidak bisa"}, {"cannot", "tidak bisa"}, {"won't", "tidak akan"}, {"will", "akan"},
    {"go", "pergi"}, {"come", "datang"}, {"get", "ambil"}, {"take", "ambil"}, {"give", "beri"},
    {"kill", "bunuh"}, {"shoot", "tembak"}, {"run", "lari"}, {"stop", "berhenti"}, {"wait", "tunggu"},
    {"drive", "berkendara"}, {"car", "mobil"}, {"vehicle", "kendaraan"}, {"bike", "motor"},
    {"police", "polisi"}, {"cops", "polisi"}, {"cop", "polisi"}, {"gun", "senjata"},
    {"money", "uang"}, {"cash", "uang tunai"}, {"house", "rumah"}, {"home", "rumah"},
    {"beach", "pantai"}, {"city", "kota"}, {"street", "jalan"}, {"road", "jalan"},
    {"man", "pria"}, {"woman", "wanita"}, {"guy", "pria"}, {"girl", "gadis"}, {"kid", "anak"},
    {"friend", "teman"}, {"brother", "saudara"}, {"sister", "saudara"}, {"husband", "suami"},
    {"wife", "istri"}, {"alive", "hidup"}, {"dead", "mati"}, {"die", "mati"}, {"death", "kematian"},
    {"now", "sekarang"}, {"here", "di sini"}, {"there", "di sana"}, {"where", "di mana"},
    {"what", "apa"}, {"who", "siapa"}, {"why", "kenapa"}, {"how", "bagaimana"}, {"when", "kapan"},
    {"this", "ini"}, {"that", "itu"}, {"it", "itu"}, {"all", "semua"}, {"every", "setiap"},
    {"good", "baik"}, {"bad", "buruk"}, {"big", "besar"}, {"small", "kecil"}, {"new", "baru"},
    {"fast", "cepat"}, {"slow", "lambat"}, {"careful", "hati-hati"}, {"dangerous", "berbahaya"},
    {"help", "tolong"}, {"please", "tolong"}, {"look", "lihat"}, {"see", "lihat"}, {"watch", "awas"},
    {"out", "keluar"}, {"up", "atas"}, {"down", "bawah"}, {"back", "kembali"}, {"away", "pergi"},
    {"off", "mati"}, {"over", "selesai"}, {"again", "lagi"}, {"never", "tidak pernah"},
    {"always", "selalu"}, {"really", "sungguh"}, {"very", "sangat"}, {"too", "terlalu"},
    {"fucking", ""}, {"fuckin'", ""}, {"shit", "sial"}, {"damn", "sial"}, {"hell", "neraka"},
    {"bro", "bro"}, {"dude", "kawan"}, {"okay", "oke"}, {"ok", "oke"}, {"right", "benar"},
    {"left", "kiri"}, {"north", "utara"}, {"south", "selatan"}, {"east", "timur"}, {"west", "barat"},
    {"area", "area"}, {"place", "tempat"}, {"location", "lokasi"}, {"point", "titik"},
    {"weapon", "senjata"}, {"enemy", "musuh"}, {"enemies", "musuh"}, {"target", "target"},
    {"objective", "tujuan"}, {"mission", "misi"}, {"job", "pekerjaan"}, {"work", "kerja"},
    {"time", "waktu"}, {"day", "hari"}, {"night", "malam"}, {"morning", "pagi"},
    {"know", "tahu"}, {"think", "pikir"}, {"want", "mau"}, {"need", "butuh"}, {"like", "suka"},
    {"love", "cinta"}, {"hate", "benci"}, {"say", "bilang"}, {"said", "bilang"}, {"tell", "ceritakan"},
    {"spit", "ludah"}, {"worth", "layak"}, {"trash", "sampah"}, {"garbage", "sampah"},
    {"crazy", "gila"}, {"insane", "gila"}, {"mad", "marah"}, {"angry", "marah"}, {"scared", "takut"},
    {"afraid", "takut"}, {"happy", "senang"}, {"sad", "sedih"}, {"tired", "lelah"}, {"hungry", "lapar"},
    {"beautiful", "indah"}, {"pretty", "cantik"}, {"hot", "panas"}, {"cold", "dingin"},
    {"baby", "sayang"}, {"honey", "sayang"}, {"sweetheart", "sayang"}, {"darling", "sayang"},
    {"sir", "pak"}, {"madam", "bu"}, {"officer", "pak polisi"}, {"lady", "nona"},
    {"people", "orang"}, {"everyone", "semua orang"}, {"someone", "seseorang"}, {"nobody", "tidak ada orang"},
    {"something", "sesuatu"}, {"nothing", "tidak ada apa-apa"}, {"everything", "segalanya"},
    {"thing", "hal"}, {"things", "hal"}, {"way", "cara"}, {"place", "tempat"}, {"world", "dunia"},
    {"life", "hidup"}, {"god", "Tuhan"}, {"lord", "Tuhan"}, {"jesus", "Yesus"}, {"christ", "Kristus"},
    {"yeah", "iya"}, {"yep", "iya"}, {"nah", "tidak"}, {"hey", "hei"}, {"hi", "hai"}, {"hello", "halo"},
    {"bye", "dadah"}, {"welcome", "selamat datang"}, {"congratulations", "selamat"},
    {"amazing", "luar biasa"}, {"awesome", "keren"}, {"cool", "keren"}, {"great", "hebat"},
    {"terrible", "mengerikan"}, {"awful", "buruk sekali"}, {"horrible", "mengerikan"},
    {"serious", "serius"}, {"seriously", "serius"}, {"kidding", "bercanda"}, {"joke", "lelucon"},
    {"funny", "lucu"}, {"weird", "aneh"}, {"strange", "aneh"}, {"different", "berbeda"},
    {"same", "sama"}, {"other", "lain"}, {"another", "lain"}, {"first", "pertama"}, {"last", "terakhir"},
    {"long", "lama"}, {"short", "pendek"}, {"high", "tinggi"}, {"low", "rendah"},
    {"young", "muda"}, {"old", "tua"}, {"rich", "kaya"}, {"poor", "miskin"}, {"free", "bebas"},
    {"ready", "siap"}, {"sure", "yakin"}, {"maybe", "mungkin"}, {"probably", "mungkin"},
    {"actually", "sebenarnya"}, {"just", "saja"}, {"only", "hanya"}, {"even", "bahkan"},
    {"still", "masih"}, {"already", "sudah"}, {"yet", "belum"}, {"soon", "segera"},
    {"today", "hari ini"}, {"tomorrow", "besok"}, {"yesterday", "kemarin"}, {"tonight", "malam ini"},
    {"money", "uang"}, {"dollar", "dolar"}, {"dollars", "dolar"}, {"price", "harga"},
    {"buy", "beli"}, {"sell", "jual"}, {"pay", "bayar"}, {"cost", "biaya"}, {"cheap", "murah"},
    {"expensive", "mahal"}, {"food", "makanan"}, {"drink", "minuman"}, {"beer", "bir"}, {"coffee", "kopi"},
    {"water", "air"}, {"beach", "pantai"}, {"ocean", "laut"}, {"sea", "laut"}, {"boat", "perahu"},
    {"party", "pesta"}, {"music", "musik"}, {"dance", "menari"}, {"song", "lagu"},
};

bool isWordChar(char c) { return std::isalnum((unsigned char)c) || c == '\''; }

}  // namespace

std::string translate(const std::string& src) {
    std::string s = lower(src);
    // Phrase pass: longest keys first so "get out of the car" beats "get out".
    std::vector<std::pair<const char*, const char*>> phrases(kPhrases, kPhrases + sizeof(kPhrases) / sizeof(kPhrases[0]));
    std::sort(phrases.begin(), phrases.end(),
              [](const auto& a, const auto& b) { return std::strlen(a.first) > std::strlen(b.first); });
    for (const auto& p : phrases) {
        const std::string key = p.first;
        size_t at = 0;
        while ((at = s.find(key, at)) != std::string::npos) {
            const bool leftOk = at == 0 || !isWordChar(s[at - 1]);
            const size_t end = at + key.size();
            const bool rightOk = end >= s.size() || !isWordChar(s[end]);
            if (leftOk && rightOk) {
                s.replace(at, key.size(), p.second);
                at += std::strlen(p.second);
            } else {
                at = end;
            }
        }
    }
    // Word pass over what is left.
    std::string out;
    for (size_t i = 0; i < s.size();) {
        if (isWordChar(s[i])) {
            size_t j = i;
            while (j < s.size() && isWordChar(s[j])) ++j;
            const std::string w = s.substr(i, j - i);
            auto it = kWords.find(w);
            out += (it == kWords.end() ? w : it->second);
            i = j;
        } else {
            out += s[i++];
        }
    }
    // Collapse double spaces left by dropped words; capitalise the first letter.
    std::string clean;
    for (char c : out) {
        if (c == ' ' && (clean.empty() || clean.back() == ' ')) continue;
        clean += c;
    }
    while (!clean.empty() && clean.back() == ' ') clean.pop_back();
    if (!clean.empty()) clean[0] = char(std::toupper((unsigned char)clean[0]));
    return clean;
}

bool& enabled() { return g_enabled; }


// ---- Dialogue subtitle detour (uilog.subtitle.add) -------------------------------------------
// Signature as ViceHook's hudSubtitle calls it: add(data, ms, text) -> handle. Extra args the
// game itself may pass are forwarded untouched.
using FnSubtitleAdd = int (*)(void*, int, const char*, void*, void*, void*, void*, void*);
FnSubtitleAdd g_origSubtitleAdd = nullptr;
int g_hookId = 0;
bool g_hookTried = false;

bool looksOursOrIndonesian(const std::string& t) {
    const std::string l = lower(t);
    return l.rfind("ryulab", 0) == 0 || l.rfind("[e]", 0) == 0 ||
           l.find("subtitle bahasa indonesia") != std::string::npos ||
           l.find("kamu ") != std::string::npos || l.find("aku ") != std::string::npos;
}

int subtitleAddDetour(void* data, int ms, const char* text, void* a4, void* a5, void* a6, void* a7, void* a8) {
    if (g_enabled && text && text[0] && g_origSubtitleAdd) {
        const std::string src(text);
        if (src.size() <= 511 && !looksOursOrIndonesian(src)) {
            const std::string id = translate(src);
            if (!id.empty() && lower(id) != lower(src)) {
                thread_local std::string buf;
                buf = id;
                util::log("ryulab subtitle-id dialog: \"%s\" -> \"%s\"", src.c_str(), id.c_str());
                return g_origSubtitleAdd(data, ms, buf.c_str(), a4, a5, a6, a7, a8);
            }
        }
    }
    return g_origSubtitleAdd ? g_origSubtitleAdd(data, ms, text, a4, a5, a6, a7, a8) : 0;
}

void installDialogHook() {
    if (g_hookTried) return;
    g_hookTried = true;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (!vh) return;
    using FnGameFn = void* (*)(const char*);
    using FnHookInstall = int (*)(HMODULE, void*, void*, void**, const void*, int);
    auto gameFn = reinterpret_cast<FnGameFn>(reinterpret_cast<void*>(GetProcAddress(vh, "gameFn")));
    auto hookInstall = reinterpret_cast<FnHookInstall>(reinterpret_cast<void*>(GetProcAddress(vh, "hookInstall")));
    if (!gameFn || !hookInstall) { util::log("ryulab subtitle-id: gameFn/hookInstall tidak ada di ViceHook ini"); return; }
    void* target = gameFn("uilog.subtitle.add");
    if (!target) { util::log("ryulab subtitle-id: gameFn uilog.subtitle.add = null (build game tidak dikenal)"); return; }
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&subtitleAddDetour), &self);
    void* orig = nullptr;
    g_hookId = hookInstall(self, target, reinterpret_cast<void*>(&subtitleAddDetour), &orig, nullptr, 0);
    g_origSubtitleAdd = reinterpret_cast<FnSubtitleAdd>(orig);
    util::log("ryulab subtitle-id: hook uilog.subtitle.add id=%d target=%p orig=%p", g_hookId, target, orig);
    if (!g_hookId) g_origSubtitleAdd = nullptr;
}

void onToggled() {
    resolve();
    g_lastSource.clear();
    if (g_enabled) {
        installDialogHook();
        util::notify(g_hookId ? "RYULAB: Subtitle Bahasa Indonesia ON — dialog NPC diterjemahkan"
                              : "RYULAB: Subtitle ID ON (hook dialog gagal, lihat ViceHook.log)");
        if (g_subtitle) g_handle = g_subtitle("Subtitle Bahasa Indonesia aktif", 3500);
        util::log("ryulab subtitle-id: ON");
    } else {
        if (g_handle && g_subtitleClear) g_subtitleClear(g_handle);
        g_handle = 0;
        util::log("ryulab subtitle-id: OFF");
    }
}

void tick(double now) {
    if (!g_enabled || now < g_nextPoll) return;
    g_nextPoll = now + 0.25;
    if (!g_hookId) { g_hookTried = false; installDialogHook(); }
    resolve();
    if (!g_objectiveGet || !g_subtitle) return;
    char buf[512] = {};
    const int len = g_objectiveGet(buf, int(sizeof(buf)));
    if (len <= 0) { g_lastSource.clear(); return; }
    const std::string src(buf, size_t(std::min(len, int(sizeof(buf) - 1))));
    if (src == g_lastSource) return;
    g_lastSource = src;
    const std::string id = translate(src);
    if (id.empty() || lower(id) == lower(src)) return;
    if (g_handle && g_subtitleClear) g_subtitleClear(g_handle);
    g_handle = g_subtitle(id.c_str(), 6000);
    util::log("ryulab subtitle-id: \"%s\" -> \"%s\"", src.c_str(), id.c_str());
}

}  // namespace subtitleid
