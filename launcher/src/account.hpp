#pragma once
// Compte du site : liaison par un code, puis envoi des trophées. Le launcher ne voit jamais le mot de passe.
// La file d'attente est le carnet du jeu lui-même : tout trophée gagné que le site n'a pas confirmé est à envoyer. Une coupure ne perd donc
// rien, et chaque trophée garde le même numéro d'un essai à l'autre : le site reconnaît un renvoi. Le carnet n'est que lu.
#include "platform.hpp"
#include "process.hpp"
#include <map>
#include <optional>
#include <set>

namespace ozld::launcher {

struct Unlocked {
    std::string id, date; // « ocarina/epee_kokiri », AAAA-MM-JJ ou vide
};
// Trophées gagnés dans les deux carnets, les platines à la fin : le site les refuse avant les autres.
std::vector<Unlocked> unlocked(const fs::path& data);

class Account {
public:
    enum class State { None, Asking, Waiting, Linked };

    // `site` : https://…, ou http:// vers ce PC pour les essais. Toute autre adresse vaut « pas de site ».
    Account(fs::path data, std::string site);
    ~Account();
    static std::string checked(std::string site); // vide si l'adresse est refusée

    bool available() const { return !site_.empty(); }
    State state() const { return state_; }
    const std::string& site() const { return site_; }
    const std::string& name() const { return name_; }       // pseudonyme
    const std::string& code() const { return code_; }       // à taper sur le site
    const std::string& notice() const { return notice_; }   // dernier incident, à montrer
    std::string link_page() const { return site_ + "/relier"; }
    size_t waiting() const { return waiting_; }             // gagnés, pas encore confirmés par le site
    size_t sent() const { return sent_.size(); }
    bool busy() const { return request_ != nullptr; }
    bool failing() const { return failures_ > 0; }

    void link();   // demande un code
    void cancel(); // abandonne la demande
    void unlink();
    void retry();
    std::optional<bool> sending() const { return sending_; } // vide : le joueur n'a pas encore répondu
    void set_sending(bool on);

    void update(double now); // à appeler souvent ; `now` en secondes. Ne bloque jamais.

private:
    enum class Ask { Code, Token, Me, Send, Leave };
    void ask(Ask what, const char* method, const std::string& path, const std::string& body, bool signed_in);
    void answer(int status, const std::string& body);
    void failed(const std::string& why, double at_least = 0);
    void forget(const std::string& why); // plus relié
    void save();
    void private_dir();
    void send_next();
    void look();

    fs::path data_, dir_;
    std::string site_, name_, code_, secret_, token_, book_id_, notice_;
    State state_ = State::None;
    std::optional<bool> sending_;
    std::set<std::string> sent_, held_; // held_ : refusés par le site, pas redemandés avant le prochain démarrage
    std::vector<std::string> batch_;
    std::unique_ptr<Process> request_;
    Ask asked_ = Ask::Me;
    bool checked_ = false; // le site a confirmé ce qu'il a déjà
    double now_ = 0, next_ = 0, look_ = 0, expires_ = 0, interval_ = 5;
    int failures_ = 0;
    size_t waiting_ = 0;
};

} // namespace ozld::launcher
