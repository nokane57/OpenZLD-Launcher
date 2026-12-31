#pragma once
// Programme lancé à côté, avec sa sortie dans un journal.
#include "platform.hpp"
#include <memory>
#include <optional>

namespace ozld {

class Process {
public:
    // Lève std::runtime_error si le programme ne peut pas démarrer.
    // `input` est donné sur son entrée, sans passer par la ligne de commande ni par un fichier : 64 Ko au plus.
    Process(const fs::path& program, const std::vector<std::string>& args, const fs::path& directory, const fs::path& log, const std::string& input = {});
    // Arrête le programme et tous ceux qu'il a lancés s'ils tournent encore.
    ~Process();
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;
    std::optional<int> exit_code(); // vide tant qu'il tourne

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ozld
