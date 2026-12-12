#pragma once

#include <cstddef>

namespace pyro_assets {
inline constexpr char Wallpaper[] = "sdmc:/NEBULOX/system/theme-assets/pyro-v1/wallpaper.jpg";
inline constexpr char Preview[] = "sdmc:/NEBULOX/system/theme-assets/pyro-v1/preview.jpg";
inline constexpr char Receipt[] = "sdmc:/NEBULOX/system/theme-assets/pyro-v1/installed.nbxm";
inline constexpr const char* ReceiptTarget = Receipt + sizeof("sdmc:/") - 1;
inline constexpr const char* WallpaperTarget = Wallpaper + sizeof("sdmc:/") - 1;
inline constexpr const char* PreviewTarget = Preview + sizeof("sdmc:/") - 1;
inline constexpr std::size_t MaxImage = 384 * 1024;
} // namespace pyro_assets
