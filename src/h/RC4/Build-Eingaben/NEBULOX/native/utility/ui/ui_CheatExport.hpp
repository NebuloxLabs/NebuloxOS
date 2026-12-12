#pragma once

#include <string>
#include <vector>

namespace ui::cheatexport {

struct Entry {
    std::string name;
    std::string code;
};

bool GeneratePreview(
    const std::string &build_id,
    const std::vector<Entry> &entries,
    std::string &output,
    std::string &error
);

}
