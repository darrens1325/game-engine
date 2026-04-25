EXTRA_FLAGS=""
if [ -n "$1" ]; then
    # Embed game data: ./build_web.sh mygame.bin
    xxd -i "$1" | sed 's/unsigned char [a-zA-Z0-9_]*/const unsigned char embedded_game_data/;s/unsigned int [a-zA-Z0-9_]*_len/const unsigned int embedded_game_data_len/' > src/embedded_data.h
    EXTRA_FLAGS="-DEMBEDDED_GAME_DATA"
fi

mkdir -p build
emcc -O2 -DUSE_SDL_MIXER $EXTRA_FLAGS -s USE_SDL=2 -s USE_SDL_MIXER=2 -s SDL2_MIXER_FORMATS='["ogg","mp3"]' -s ALLOW_MEMORY_GROWTH=1 -s EXPORTED_FUNCTIONS='["_main","_loadGameDataBinary","_showChunkInput","_receivePasteText","_malloc","_free"]' -s EXPORTED_RUNTIME_METHODS='["ccall","cwrap","HEAPU8","UTF8ToString"]' -s TOTAL_MEMORY=67108864 -s SINGLE_FILE=1 --shell-file shell.html -o build/game.html src/main.cpp
