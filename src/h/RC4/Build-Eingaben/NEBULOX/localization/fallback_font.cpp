#include "fallback_font.hpp"

namespace localization {
const unsigned char fallbackFont[] = {
#include "fallback_font.inc"
};
const int fallbackFontSize = sizeof(fallbackFont);
}
