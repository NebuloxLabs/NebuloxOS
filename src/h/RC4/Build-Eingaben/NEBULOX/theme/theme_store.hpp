#pragma once

#include "theme_model.hpp"

namespace themes {

struct Choice { Id id; bool invalid; };

Choice readChoice(const char* path);
bool writeChoice(const char* path, Id id);

} // namespace themes
