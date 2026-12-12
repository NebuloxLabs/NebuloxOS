#!/usr/bin/env bash
# Run only under the temporary, space-free drive alias created by build-sdl2-b.ps1.
set -euo pipefail

root="$(pwd -P)"
if [[ "$root" != /w || ! -d "$root/sdk" || ! -f "$root/inputs/SDL2-2.28.5.tar.gz" ]]; then
    printf '%s\n' 'Unexpected Variant B workspace' >&2
    exit 1
fi

export LC_ALL=C TZ=UTC SOURCE_DATE_EPOCH=1785513600
export DEVKITPRO="$root/sdk" DEVKITA64="$root/sdk/devkitA64"
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:$DEVKITPRO/msys2/usr/bin"
export TMP="$root/temp" TEMP="$root/temp"
unset CONFIG_SITE CPP CFLAGS CXXFLAGS CPPFLAGS LDFLAGS LIBS CPATH C_INCLUDE_PATH
unset CPLUS_INCLUDE_PATH LIBRARY_PATH GCC_EXEC_PREFIX COMPILER_PATH PKG_CONFIG_PATH
unset CMAKE_PREFIX_PATH SDL_VIDEO_EGL_DRIVER

portlibs="$DEVKITPRO/portlibs/switch"
export CC=aarch64-none-elf-gcc CXX=aarch64-none-elf-g++
export AR=aarch64-none-elf-gcc-ar RANLIB=aarch64-none-elf-gcc-ranlib
export STRIP=aarch64-none-elf-strip PKG_CONFIG=pkg-config
portflags='-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC -ftls-model=local-exec'
export CFLAGS="$portflags -O2 -ffunction-sections -fdata-sections"
export CXXFLAGS="$CFLAGS"
export CPPFLAGS="-D__SWITCH__ -I$portlibs/include -isystem $DEVKITPRO/libnx/include"
export LDFLAGS="$portflags -L$portlibs/lib -L$DEVKITPRO/libnx/lib"
export LIBS=-lnx
export PKG_CONFIG_LIBDIR="$root/sdl-pkgconfig"

printf '%s\n' 'Verifying original SDL2 header and local toolchain'
(cd "$root/inputs" && sha256sum --strict -c <<'HASHES'
332cb37d0be20cb9541739c61f79bae5a477427d79ae85e352089afdaf6666e4 *SDL2-2.28.5.tar.gz
eb2da665a014dc540ad3dfeb62b3f7c5e15ae090ebdd631fe8b78c1f272c7aa0 *SDL2-2.28.5.patch
d0b8e802119217a24ada63c9b92c77b8561ad49d1e8954d32920f14b8a2b2bd0 *SDL_config.h
HASHES
)
(cd "$portlibs/lib" && sha256sum --strict -c <<'HASHES'
b3d7f3d5d8ad32c007321629f826e004e38cb95c08014c97308c153861dbf706 *libEGL.a
3ac255bb375405f49d075226e9496ff8bf9f14027af603ca8f02cd6e2d7de8a5 *libglapi.a
HASHES
)
cmp "$root/inputs/SDL_config.h" "$portlibs/include/SDL2/SDL_config.h"
"$CC" --version
make --version

mkdir "$PKG_CONFIG_LIBDIR" "$root/sdl-install"
for file in "$portlibs/lib/pkgconfig/"*.pc; do
    sed -e "s|/opt/devkitpro|$DEVKITPRO|g" \
        -e "s|\$(DEVKITPRO)|$DEVKITPRO|g" "$file" > "$PKG_CONFIG_LIBDIR/${file##*/}"
done
pkg-config --cflags --libs egl
tar -xzf "$root/inputs/SDL2-2.28.5.tar.gz" -C "$root/src"
cd "$root/src/SDL2-2.28.5"
patch --batch --forward --fuzz=0 --dry-run -p1 < "$root/inputs/SDL2-2.28.5.patch"
patch --batch --forward --fuzz=0 -p1 < "$root/inputs/SDL2-2.28.5.patch"

./configure --prefix=/opt/devkitpro/portlibs/switch --host=aarch64-none-elf \
    --disable-shared --enable-static --enable-audio --enable-joystick \
    --disable-power --disable-filesystem --enable-cpuinfo --enable-pthreads \
    --enable-timers --enable-video

sha256sum include/SDL_config.h
if ! cmp include/SDL_config.h "$root/inputs/SDL_config.h"; then
    diff -u "$root/inputs/SDL_config.h" include/SDL_config.h || true
    exit 1
fi
printf '%s\n' 'Generated SDL_config.h: byte-identical to frozen original'
make -j6
make DESTDIR="$root/sdl-install" install
cmp "$root/sdl-install/opt/devkitpro/portlibs/switch/include/SDL2/SDL_config.h" "$root/inputs/SDL_config.h"