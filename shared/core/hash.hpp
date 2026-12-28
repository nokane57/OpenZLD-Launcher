#pragma once
#include "bytes.hpp"
#include <string>

namespace ozld {

// Empreintes en hexadécimal minuscule. MD5 et SHA-1 servent uniquement à comparer avec
// les empreintes publiées par la communauté ; SHA-256 est l'empreinte de référence du projet.
std::string md5(ByteView data);
std::string sha1(ByteView data);
std::string sha256(ByteView data);

} // namespace ozld
