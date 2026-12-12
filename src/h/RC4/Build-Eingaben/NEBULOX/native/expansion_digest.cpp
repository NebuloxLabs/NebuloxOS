#include "expansion_backup.hpp"
#include <switch.h>

namespace expansion::backup {
Digest digest(std::string_view bytes) {
    Digest hash;
    sha256CalculateHash(hash.data(), bytes.data(), bytes.size());
    return hash;
}
}
