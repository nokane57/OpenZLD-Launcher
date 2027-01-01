#include "account.hpp"
#include "hash.hpp"
#include "tools.hpp"
#include "trophies.hpp"
#include <algorithm>
#include <cctype>
#include <format>
#include <json/json.hpp>
#include <random>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#endif

namespace ozld::launcher {

namespace {
using json = nlohmann::json;
constexpr size_t kBatch = 50;
constexpr double kLook = 5; // secondes entre deux lectures du carnet
#ifdef _WIN32
constexpr const char* kPlatform = "windows";
#else
constexpr const char* kPlatform = "linux";
#endif

std::string hex(const uint8_t* p, size_t n) {
    std::string out;
    for (size_t i = 0; i < n; i++) out += std::format("{:02x}", p[i]);
    return out;
}
Bytes unhex(const std::string& s) {
    Bytes out;
    if (s.size() % 2 || s.find_first_not_of("0123456789abcdef") != std::string::npos) return out;
    for (size_t i = 0; i < s.size(); i += 2) out.push_back(uint8_t(std::stoul(s.substr(i, 2), nullptr, 16)));
    return out;
}
// Sous Windows, le jeton gardé ne peut être relu que dans la session de ce joueur. Ailleurs, son dossier lui est réservé.
std::string sealed(const std::string& text) {
#ifdef _WIN32
    DATA_BLOB in{DWORD(text.size()), reinterpret_cast<BYTE*>(const_cast<char*>(text.data()))}, out{};
    if (!CryptProtectData(&in, L"OpenZLD", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
    const std::string kept = hex(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return kept;
#else
    return hex(reinterpret_cast<const uint8_t*>(text.data()), text.size());
#endif
}
std::string unsealed(const std::string& kept) {
    Bytes data = unhex(kept);
    if (data.empty()) return {};
#ifdef _WIN32
    DATA_BLOB in{DWORD(data.size()), data.data()}, out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
    std::string text(reinterpret_cast<char*>(out.pbData), out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return text;
#else
    return {data.begin(), data.end()};
#endif
}
bool token_like(const std::string& s) {
    return s.size() == 43 && std::ranges::all_of(s, [](unsigned char c) { return std::isalnum(c) || c == '-' || c == '_'; });
}
std::string quoted(const std::string& s) { // valeur d'un fichier de réglages de curl
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (c != '\n' && c != '\r') out += c;
    }
    return out + '"';
}
std::string text_at(const json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}
// Ce que le site écrit finit dans la fenêtre : une ligne, sans caractère de contrôle, de longueur raisonnable.
std::string shown(std::string s, size_t most) {
    std::erase_if(s, [](unsigned char c) { return c < 32 || c == 127; });
    if (s.size() > most) {
        while (most && (uint8_t(s[most]) & 0xC0) == 0x80) most--;
        s.resize(most);
    }
    return s;
}
} // namespace

std::vector<Unlocked> unlocked(const fs::path& data) {
    std::vector<Unlocked> out, last;
    for (const char* game : {"Ocarina of Time", "Majora's Mask"}) {
        const auto& set = *trophies::find(game);
        const trophies::Book book(trophies::Book::file(data, set), set);
        const std::string prefix = fs::path(set.file).stem().string() + "/";
        for (auto& t : book.list()) if (book.has(t.id)) (std::string(t.id) == trophies::kPlatinum ? last : out).push_back({prefix + t.id, book.date(t.id)});
    }
    out.insert(out.end(), last.begin(), last.end());
    return out;
}

std::string Account::checked(std::string site) {
    while (site.ends_with('/')) site.pop_back();
    const bool secure = site.starts_with("https://");
    if (!secure && !site.starts_with("http://")) return {};
    const std::string host = site.substr(secure ? 8 : 7), name = host.substr(0, host.find(':')), port = name.size() == host.size() ? "" : host.substr(name.size() + 1);
    if (name.empty() || !std::ranges::all_of(name, [](unsigned char c) { return std::isalnum(c) || c == '.' || c == '-'; })) return {};
    if (name.size() != host.size() && (port.empty() || port.size() > 5 || port.find_first_not_of("0123456789") != std::string::npos)) return {};
    return secure || name == "127.0.0.1" || name == "localhost" ? site : std::string(); // en clair, seulement vers ce PC
}

Account::Account(fs::path data, std::string site) : data_(std::move(data)), dir_(data_ / "compte"), site_(checked(std::move(site))) {
    if (site_.empty()) return;
    std::error_code ec;
    fs::remove(dir_ / "reponse", ec); // laissée par un arrêt brutal
    const Values v = read_values(dir_ / "compte.cfg");
    const auto get = [&](const char* key) { const auto it = v.find(key); return it == v.end() ? std::string() : it->second; };
    if (get("site") != site_) return; // un jeton ne part jamais vers un autre site que le sien
    token_ = unsealed(get("jeton"));
    if (!token_like(token_)) { token_.clear(); return; }
    state_ = State::Linked;
    name_ = get("pseudo"), book_id_ = get("carnet");
    if (const std::string s = get("envoi"); s == "oui" || s == "non") sending_ = s == "oui";
    for (auto& [key, value] : v) if (key.starts_with("envoye.")) sent_.insert(key.substr(7));
}

Account::~Account() {
    if (!request_) return;
    // « Se déconnecter » puis fermer aussitôt : le site doit encore l'apprendre, sinon ce launcher y resterait relié.
    for (int i = 0; asked_ == Ask::Leave && i < 60 && !request_->exit_code(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    request_.reset(); // arrête curl, qui tient encore le fichier
    std::error_code ec;
    fs::remove(dir_ / "reponse", ec); // elle peut contenir le jeton
}

void Account::private_dir() {
    fs::create_directories(dir_);
#ifndef _WIN32
    fs::permissions(dir_, fs::perms::owner_all);
#endif
}

void Account::save() {
    private_dir();
    std::string text = "# Compte du site OpenZLD. Écrit par le launcher. Ne partagez pas ce fichier.\n";
    if (state_ == State::Linked) {
        text += "site = " + site_ + "\npseudo = " + name_ + "\njeton = " + sealed(token_) + "\ncarnet = " + book_id_ + "\n";
        if (sending_) text += std::string("envoi = ") + (*sending_ ? "oui" : "non") + "\n";
        for (auto& id : sent_) text += "envoye." + id + " = oui\n";
    }
    write_if_changed(dir_ / "compte.cfg", text);
}

void Account::set_sending(bool on) {
    sending_ = on, held_.clear(), look_ = 0, failures_ = 0, next_ = 0;
    save();
}

void Account::link() {
    if (!available() || state_ != State::None || busy()) return;
    state_ = State::Asking, notice_.clear();
    ask(Ask::Code, "POST", "liaison", json{{"plateforme", kPlatform}}.dump(), false);
}
void Account::cancel() {
    if (state_ != State::Asking && state_ != State::Waiting) return;
    request_.reset(), state_ = State::None, code_.clear(), secret_.clear();
}
void Account::unlink() {
    if (state_ != State::Linked) return;
    request_.reset();
    const std::string token = token_;
    forget({});
    token_ = token;
    ask(Ask::Leave, "POST", "deconnexion", "{}", true);
    token_.clear();
}
void Account::forget(const std::string& why) {
    state_ = State::None, token_.clear(), name_.clear(), sending_.reset(), sent_.clear(), held_.clear(), batch_.clear();
    checked_ = false, failures_ = 0, waiting_ = 0, next_ = 0, notice_ = why;
    save();
}
void Account::retry() { failures_ = 0, next_ = 0, look_ = 0, held_.clear(), notice_.clear(); }

void Account::failed(const std::string& why, double at_least) {
    failures_++;
    next_ = now_ + std::max(at_least, std::min(1800., 15. * double(1 << std::min(failures_, 8)))); // 30 s, 1 min, 2 min… jusqu'à 30 min
    notice_ = why;
}

// Tout passe par l'entrée de curl, le jeton compris : la ligne de commande d'un programme est visible des autres.
void Account::ask(Ask what, const char* method, const std::string& path, const std::string& body, bool signed_in) {
    const bool secure = site_.starts_with("https:");
    std::string in = "url = " + quoted(site_ + "/api/launcher/" + path) + "\nrequest = " + method + "\nsilent\nconnect-timeout = 10\nmax-time = 20\nmax-filesize = 262144\nproto = \"=" + (secure ? "https" : "http") +
                     "\"\nuser-agent = \"OpenZLD-Launcher/" OPENZLD_VERSION "\"\nwrite-out = \"\\n%{http_code}\"\n";
    if (!secure) in += "noproxy = \"*\"\n";
    if (signed_in) in += "header = " + quoted("Authorization: Bearer " + token_) + "\n";
    if (!body.empty()) in += "header = \"Content-Type: application/json\"\ndata-raw = " + quoted(body) + "\n";
    asked_ = what;
    try {
        private_dir(); // avant que curl y écrive
        request_ = std::make_unique<Process>(system_program("curl"), std::vector<std::string>{"-q", "--config", "-"}, dir_, dir_ / "reponse", in);
    } catch (const std::exception& e) {
        if (state_ == State::Asking) state_ = State::None;
        failed(e.what());
    }
}

void Account::answer(int status, const std::string& body) {
    const json j = json::parse(body, nullptr, false);
    const bool ok = status == 200 && j.is_object();
    const std::string said = j.is_object() ? shown(text_at(j, "erreur"), 200) : std::string();
    if (asked_ == Ask::Leave) {
        if (!ok && status != 401) notice_ = "Ce PC est déconnecté, mais le site n'a pas répondu. Retirez aussi ce launcher sur le site, page Mon compte.";
        return;
    }
    if (asked_ == Ask::Code) {
        code_ = ok ? shown(text_at(j, "code"), 16) : "", secret_ = ok ? text_at(j, "secret") : "";
        if (!token_like(secret_) || code_.empty()) {
            state_ = State::None, notice_ = !said.empty() ? said : status ? "Le site a répondu autre chose que prévu." : "Site injoignable. Vérifiez la connexion à Internet.";
            return;
        }
        const auto number = [&](const char* key, double low, double high) { const auto it = j.find(key); return it != j.end() && it->is_number() ? std::clamp(it->get<double>(), low, high) : low; };
        interval_ = number("intervalle", 2, 60), expires_ = now_ + number("duree", 60, 3600);
        state_ = State::Waiting, next_ = now_ + interval_;
        return;
    }
    if (asked_ == Ask::Token) {
        next_ = now_ + (ok ? interval_ : std::max(interval_, 15.)); // une coupure ne fait pas abandonner : le code reste bon
        const std::string state = ok ? text_at(j, "etat") : "";
        if (state == "refuse" || state == "expire") cancel(), notice_ = state == "refuse" ? "La demande a été refusée sur le site." : "Le code a expiré. Demandez-en un autre.";
        if (state != "relie" || !token_like(text_at(j, "jeton"))) return;
        token_ = text_at(j, "jeton"), name_ = shown(text_at(j, "pseudo"), 80);
        state_ = State::Linked, code_.clear(), secret_.clear(), notice_.clear(), sending_.reset(), sent_.clear(), held_.clear();
        std::random_device random;
        book_id_.clear();
        for (int i = 0; i < 4; i++) book_id_ += std::format("{:08x}", uint32_t(random()));
        checked_ = false, failures_ = 0, next_ = 0;
        look(); // le nombre de trophées en attente figure dans la question posée au joueur
        return save();
    }
    if (status == 401) return forget("Ce launcher n'est plus relié : il a été retiré sur le site. Vos trophées restent sur ce PC.");
    if (!ok) return failed(status == 0 ? "Site injoignable. Vos trophées attendent sur ce PC." : !said.empty() ? said : std::format("Le site a un problème (code {}). Vos trophées attendent sur ce PC.", status), status == 429 ? 900 : 0);
    if (asked_ == Ask::Me) {
        const auto list = j.find("trophees");
        if (list == j.end() || !list->is_array()) return failed("Le site a répondu autre chose que prévu.");
        // Le site fait foi : ce qu'il n'a pas, même déjà envoyé, repart.
        sent_.clear();
        for (auto& t : *list) if (t.is_string() && t.get_ref<const std::string&>().find_first_of("\r\n=") == std::string::npos) sent_.insert(t.get<std::string>());
        if (const std::string name = shown(text_at(j, "pseudo"), 80); !name.empty()) name_ = name;
        checked_ = true;
    } else {
        const auto list = j.find("resultats");
        if (list == j.end() || !list->is_array() || list->size() != batch_.size()) return failed("Le site a répondu autre chose que prévu.");
        for (size_t i = 0; i < batch_.size(); i++) {
            const std::string r = (*list)[i].is_string() ? (*list)[i].get<std::string>() : "";
            (r == "nouveau" || r == "deja" ? sent_ : held_).insert(batch_[i]);
        }
    }
    failures_ = 0, next_ = 0, look_ = 0;
    notice_ = held_.empty() ? "" : std::format("{} trophée{} refusé{} par le site pour l'instant.", held_.size(), held_.size() > 1 ? "s" : "", held_.size() > 1 ? "s" : "");
    save();
}

void Account::look() {
    look_ = now_ + kLook;
    waiting_ = size_t(std::ranges::count_if(unlocked(data_), [&](const Unlocked& u) { return !sent_.contains(u.id); }));
}

void Account::send_next() {
    json list = json::array();
    batch_.clear();
    for (auto& u : unlocked(data_)) {
        if (batch_.size() == kBatch || sent_.contains(u.id) || held_.contains(u.id)) continue;
        const std::string seed = book_id_ + "|" + u.id;
        json e{{"evenement", "carnet-" + sha256(ByteView(reinterpret_cast<const uint8_t*>(seed.data()), seed.size())).substr(0, 40)}, {"trophee", u.id}, {"version", OPENZLD_VERSION}, {"plateforme", kPlatform}};
        if (u.date.size() == 10 && u.date.find_first_not_of("0123456789-") == std::string::npos) e["jour"] = u.date;
        list.push_back(std::move(e)), batch_.push_back(u.id);
    }
    if (!batch_.empty()) ask(Ask::Send, "POST", "trophees", json{{"evenements", std::move(list)}}.dump(), true);
}

void Account::update(double now) {
    now_ = now;
    if (!available()) return;
    if (request_) {
        const auto code = request_->exit_code();
        if (!code) return;
        request_.reset();
        std::string said;
        try { const Bytes b = read_file(dir_ / "reponse"); said.assign(b.begin(), b.end()); } catch (const std::exception&) {}
        std::error_code ec;
        fs::remove(dir_ / "reponse", ec);
        const size_t cut = said.rfind('\n');
        const std::string status = cut == std::string::npos ? "" : said.substr(cut + 1);
        const bool read = *code == 0 && status.size() == 3 && status.find_first_not_of("0123456789") == std::string::npos;
        return answer(read ? std::stoi(status) : 0, read ? said.substr(0, cut) : "");
    }
    if (state_ == State::Waiting) {
        if (now > expires_) return cancel(), void(notice_ = "Le code a expiré. Demandez-en un autre.");
        if (now >= next_) ask(Ask::Token, "POST", "jeton", json{{"secret", secret_}}.dump(), false);
        return;
    }
    if (state_ != State::Linked) return;
    if (now >= look_) look();
    if (now < next_) return;
    if (!checked_) return ask(Ask::Me, "GET", "moi", "", true);
    if (sending_ == true && waiting_ > held_.size()) send_next();
}

} // namespace ozld::launcher
