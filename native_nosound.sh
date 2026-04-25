export PKG_CONFIG_PATH="/opt/homebrew/lib/pkgconfig:$PKG_CONFIG_PATH"

EXTRA_FLAGS=""
if [ -n "$1" ]; then
    # Embed game data: ./build.sh mygame.bin
    xxd -i "$1" | sed 's/unsigned char [a-zA-Z0-9_]*/const unsigned char embedded_game_data/;s/unsigned int [a-zA-Z0-9_]*_len/const unsigned int embedded_game_data_len/' > src/embedded_data.h
    EXTRA_FLAGS="-DEMBEDDED_GAME_DATA"
fi
LIB_DIR=$(pkg-config --variable=libdir sdl2_mixer)
SDL2_MIXER_LIB="${LIB_DIR}/libSDL2_mixer.a"
SDL2_DIR=$(pkg-config --variable=libdir sdl2)
SDL2_LIB="${SDL2_DIR}/libSDL2.a"

clang++ $EXTRA_FLAGS -o sdl2-program src/main.cpp \
    `pkg-config --cflags sdl2` \
    ${SDL2_LIB} \
    -lz -liconv \
    -framework CoreVideo -framework Cocoa -framework IOKit -framework CoreAudio -framework AudioToolbox -framework Carbon -framework ForceFeedback -framework GameController -framework CoreHaptics -framework Metal -mmacosx-version-min=15.0 -arch arm64
