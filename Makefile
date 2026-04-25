CC = emcc
CFLAGS = -O2 -DUSE_SDL_MIXER -s USE_SDL=2 -s USE_SDL_MIXER=2 -s SDL2_MIXER_FORMATS='["ogg","mp3"]' -s ALLOW_MEMORY_GROWTH=1 -s EXPORTED_FUNCTIONS='["_main","_loadGameDataBinary","_showChunkInput","_receivePasteText","_malloc","_free"]' -s EXPORTED_RUNTIME_METHODS='["ccall","cwrap","HEAPU8","UTF8ToString"]' -s TOTAL_MEMORY=67108864 -s SINGLE_FILE=1
SRC = src/main.cpp
OUT = build/game.html
SHELL_FILE = shell.html

# Optional: embed game data binary (e.g. make GAME_DATA=mygame.bin)
ifdef GAME_DATA
EMBEDDED_HDR = src/embedded_data.h
CFLAGS += -DEMBEDDED_GAME_DATA
endif

.PHONY: all clean serve

all: $(OUT)

build:
	mkdir -p build

ifdef GAME_DATA
$(EMBEDDED_HDR): $(GAME_DATA)
	xxd -i $(GAME_DATA) | sed 's/unsigned char [a-zA-Z0-9_]*/const unsigned char embedded_game_data/;s/unsigned int [a-zA-Z0-9_]*_len/const unsigned int embedded_game_data_len/' > $(EMBEDDED_HDR)

$(OUT): $(SRC) $(SHELL_FILE) $(EMBEDDED_HDR) | build
	$(CC) $(CFLAGS) --shell-file $(SHELL_FILE) -o $(OUT) $(SRC)
else
$(OUT): $(SRC) $(SHELL_FILE) | build
	$(CC) $(CFLAGS) --shell-file $(SHELL_FILE) -o $(OUT) $(SRC)
endif

clean:
	rm -rf build src/embedded_data.h

serve: $(OUT)
	cd build && python3 -m http.server 8080
