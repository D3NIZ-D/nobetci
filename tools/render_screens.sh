#!/bin/sh
# Requires: g++, libsdl2-dev, python3-pil. LGFX: LovyanGFX source folder (default: the copy PlatformIO downloaded).
set -e
cd "$(dirname "$0")/.."
LGFX="${LGFX:-.pio/libdeps/cyd/LovyanGFX}/src"
B=build/render; mkdir -p "$B" docs/img
CXX="g++ -std=c++17 -O1 -w -DLGFX_SDL -Ilib/core/src -Ilib/ui/src -I$LGFX $(sdl2-config --cflags)"
if [ ! -f "$B/liblgfx.a" ]; then
  for f in "$LGFX"/lgfx/v1/*.cpp "$LGFX"/lgfx/v1/misc/*.cpp "$LGFX"/lgfx/v1/panel/Panel_Device.cpp \
           "$LGFX"/lgfx/v1/panel/Panel_FrameBufferBase.cpp "$LGFX"/lgfx/v1/platforms/sdl/*.cpp; do
    $CXX -c "$f" -o "$B/$(basename "$f" .cpp).o"
  done
  for f in "$LGFX"/lgfx/utility/*.c "$LGFX"/lgfx/Fonts/efont/*.c "$LGFX"/lgfx/Fonts/IPA/*.c; do
    gcc -O1 -w -DLGFX_SDL -I"$LGFX" -c "$f" -o "$B/c_$(basename "$f" .c).o"
  done
  ar rcs "$B/liblgfx.a" "$B"/*.o
fi
$CXX -DLGFX_USE_V1 -include text.h tools/render_screens.cpp lib/ui/src/screens.cpp lib/core/src/*.cpp "$B/liblgfx.a" $(sdl2-config --libs) -lpthread -o "$B/render"
"$B/render" "$B"
python3 - "$B" <<'P'
import glob, os, sys
from PIL import Image
for p in glob.glob(sys.argv[1] + "/*.ppm"):
    Image.open(p).resize((640, 480), Image.NEAREST).save("docs/img/" + os.path.basename(p)[:-4] + ".png")
P
