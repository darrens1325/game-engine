#include <SDL2/SDL.h>
#ifdef USE_SDL_MIXER
#include <SDL2/SDL_mixer.h>
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#include <emscripten/fetch.h>
#endif
#ifdef EMBEDDED_GAME_DATA
#include "embedded_data.h"
#endif
#include <string>
#include <vector>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>
#ifndef __EMSCRIPTEN__
#include <openssl/bio.h>
#include <openssl/buffer.h>
#include <memory>
#endif

// ============================================================
// Data Structures
// ============================================================

struct Vec2 { float x, y; };

struct Tile {
    int type;       // 0=grass, 1=water, 2=wall, 3=path, 4=sand, 5=forest, 6=lava, 7=stone
    bool passable;
};

struct Animation {
    int frameCount;
    int currentFrame;
    int ticksPerFrame;
    int tickCounter;
};

struct Entity {
    int id;
    int type;       // 0=npc, 1=enemy, 2=chest, 3=sign, 4=door
    float x, y;
    float vx, vy;
    int spriteId;
    int health, maxHealth;
    int damage;
    int dialogueId;
    int lootItemId;
    int menuId;
    int cutsceneId;  // -1 = none
    bool alive;
    int direction;  // 0=down, 1=left, 2=right, 3=up
    Animation anim;
    // AI
    int aiType;     // 0=static, 1=wander, 2=chase, 3=patrol
    float aiTimer;
    float patrolX1, patrolY1, patrolX2, patrolY2;
    // Respawn
    float respawnTimer;
    float originalX, originalY;
};

struct Item {
    int id;
    int type;       // 0=weapon, 1=armor, 2=potion, 3=key, 4=quest
    char name[32];
    char description[64];
    int value;      // damage for weapon, defense for armor, heal for potion
    int spriteId;
};

struct InventorySlot {
    int itemId;
    int count;
};

struct DialogueLine {
    char speaker[32];
    char text[256];
};

struct Dialogue {
    int id;
    std::vector<DialogueLine> lines;
};

struct MenuOption {
    char label[64];
    int dialogueId; // -1 = close menu
};

struct Menu {
    int id;
    char title[64];
    SDL_Color bgColor;
    SDL_Color textColor;
    int panelW, panelH;
    bool fullscreen;
    std::vector<MenuOption> options;
};

// Cutscene event opcodes: 0=Dialogue, 1=Wait, 2=End
struct CutsceneEvent {
    uint8_t opcode;
    uint8_t arg;
};

struct Cutscene {
    std::vector<CutsceneEvent> events;
};

// Audio trigger types: 0=Attack, 1=Hit, 2=Enemy Death, 3=Pickup, 4=Level Up, 5=Door
#define SFX_TRIGGER_COUNT 6

struct SoundEffect {
    char name[32];
    int trigger;    // which game event
    int volume;     // 0-128
#ifdef USE_SDL_MIXER
    Mix_Chunk* chunk;
#endif
};

struct Particle {
    float x, y, vx, vy;
    float life, maxLife;
    SDL_Color color;
};

struct DamageNumber {
    float x, y;
    int value;
    float life;
    bool isHeal;
};

struct Player {
    float x, y;
    float vx, vy;
    float speedBonus;  // added to base speed
    int health, maxHealth;
    int mana, maxMana;
    int level;
    int experience;
    int expToNext;
    int attack, defense;
    int direction;  // 0=down, 1=left, 2=right, 3=up
    Animation anim;
    bool moving;
    float attackCooldown;
    float invincibleTimer;
    InventorySlot inventory[20];
    int equippedWeapon;
    int equippedArmor;
    int gold;
};

enum GameScreen {
    SCREEN_PLAY,
    SCREEN_INVENTORY,
    SCREEN_DIALOGUE,
    SCREEN_MENU,
    SCREEN_CUTSCENE,
    SCREEN_BATTLE_RESULT,
    SCREEN_GAME_OVER,
    SCREEN_TITLE,
    SCREEN_CHUNK_INPUT
};

struct Camera {
    float x, y;
    float targetX, targetY;
};

// ============================================================
// Game State
// ============================================================

struct GameState {
    SDL_Window* window;
    SDL_Renderer* renderer;
    bool running;
    int windowWidth, windowHeight;

    // Map
    int mapWidth, mapHeight;
    int tileSize;
    std::vector<Tile> tiles;

    // Entities
    std::vector<Entity> entities;
    int nextEntityId;

    // Items database
    std::vector<Item> items;

    // Dialogues
    std::vector<Dialogue> dialogues;
    int currentDialogue;
    int currentDialogueLine;

    // Menus
    std::vector<Menu> menus;
    int currentMenu;
    int selectedMenuOption;

    // Player
    Player player;

    // Camera
    Camera camera;

    // Particles
    std::vector<Particle> particles;
    std::vector<DamageNumber> damageNumbers;

    // Screen
    GameScreen screen;
    int selectedInventorySlot;
    char battleResultText[128];

    // Cutscenes
    std::vector<Cutscene> cutscenes;
    int mapStartCutsceneId;  // 255 = none
    int currentCutsceneId;
    int currentCutsceneEvent;
    int cutsceneWaitTicks;

    // Input
    bool keys[256];
    bool keysPressed[256];
    bool mouseDown;
    int mouseX, mouseY;

    // Timing
    Uint32 lastTick;
    float deltaTime;

    // Game config
    char gameName[64];
    int startX, startY;

    bool dataLoaded;

    // Custom textures
    SDL_Texture* tileTextures[8];
    SDL_Texture* entityTextures[5];
    SDL_Texture* playerTexture;
    uint8_t iconPixels[16 * 16 * 4];
    bool hasIcon;
    int texSize;
    int playerTexWidth;
    int playerTexHeight;

    // Audio
#ifdef USE_SDL_MIXER
    Mix_Music* bgm;
    uint8_t* bgmBuf;     // persistent copy of BGM data
    int bgmBufLen;
#endif
    int bgmVolume;    // 0-128
    bool bgmLoop;
    std::vector<SoundEffect> sfx;
    bool audioReady;

    // Chunk input
    std::vector<std::string> pasteChunks;
    std::string currentChunkInput;
    bool textInputActive;
};

static GameState g;

// ============================================================
// Colors for tile types
// ============================================================

static SDL_Color tileColors[] = {
    {34, 139, 34, 255},     // 0 grass
    {30, 100, 200, 255},    // 1 water
    {100, 100, 100, 255},   // 2 wall
    {180, 160, 100, 255},   // 3 path
    {210, 190, 130, 255},   // 4 sand
    {0, 80, 0, 255},        // 5 forest
    {200, 50, 0, 255},      // 6 lava
    {140, 140, 140, 255},   // 7 stone
};

static SDL_Color entityColors[] = {
    {100, 100, 255, 255},   // 0 npc - blue
    {255, 50, 50, 255},     // 1 enemy - red
    {200, 180, 50, 255},    // 2 chest - gold
    {180, 140, 80, 255},    // 3 sign - brown
    {120, 80, 40, 255},     // 4 door - dark brown
};

// ============================================================
// Binary format reader
// ============================================================

struct BinReader {
    const uint8_t* data;
    int pos;
    int len;

    BinReader(const uint8_t* d, int l) : data(d), pos(0), len(l) {}
    bool ok(int need = 0) const { return pos + need <= len; }

    uint8_t u8() { return ok(1) ? data[pos++] : 0; }
    uint16_t u16() {
        if (!ok(2)) return 0;
        uint16_t v = data[pos] | (data[pos+1] << 8);
        pos += 2;
        return v;
    }
    int16_t i16() { return (int16_t)u16(); }
    uint32_t u32() {
        if (!ok(4)) return 0;
        uint32_t v = data[pos] | (data[pos+1] << 8) | (data[pos+2] << 16) | (data[pos+3] << 24);
        pos += 4;
        return v;
    }

    std::string str8() {
        int slen = u8();
        if (!ok(slen)) { pos = len; return ""; }
        std::string s((const char*)data + pos, slen);
        pos += slen;
        return s;
    }
    std::string str16() {
        int slen = u16();
        if (!ok(slen)) { pos = len; return ""; }
        std::string s((const char*)data + pos, slen);
        pos += slen;
        return s;
    }
};

// ============================================================
// Texture creation from raw RGBA pixel data
// ============================================================

static SDL_Texture* createTextureFromRGBA(const uint8_t* rgba, int texW, int texH) {
    // rgba is already R,G,B,A bytes in order - matches SDL_PIXELFORMAT_RGBA32
    SDL_Texture* tex = SDL_CreateTexture(::g.renderer, SDL_PIXELFORMAT_RGBA32,
                                          SDL_TEXTUREACCESS_STATIC, texW, texH);
    if (!tex) return nullptr;
    SDL_UpdateTexture(tex, nullptr, rgba, texW * 4);
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    return tex;
}

// ============================================================
// JS interop for page title and favicon
// ============================================================
#ifdef __EMSCRIPTEN__
EM_JS(void, js_setTitleAndFavicon, (const char* name, const uint8_t* rgba, int w, int h), {
    var title = UTF8ToString(name);
    document.title = title;

    // Generate favicon from texture data
    var c = document.createElement('canvas');
    c.width = w || 16; c.height = h || 16;
    var ctx = c.getContext('2d');
    if (rgba && w > 0 && h > 0) {
        var img = ctx.createImageData(w, h);
        var src = new Uint8Array(Module.HEAPU8.buffer, rgba, w * h * 4);
        img.data.set(src);
        ctx.putImageData(img, 0, 0);
    } else {
        // Default: draw a simple sword icon
        ctx.fillStyle = '#888';
        ctx.fillRect(6, 1, 4, 10);
        ctx.fillStyle = '#cc8833';
        ctx.fillRect(3, 10, 10, 2);
        ctx.fillRect(6, 12, 4, 3);
    }
    var link = document.querySelector("link[rel='icon']");
    if (!link) { link = document.createElement('link'); link.rel = 'icon'; document.head.appendChild(link); }
    link.href = c.toDataURL('image/png');
});
#endif

// ============================================================
// Load game data from binary format
// ============================================================

static void startCutscene(int id);
static void advanceCutsceneEvent();

static void loadGameFromBinary(const uint8_t* data, int length) {
    BinReader r(data, length);

    // Magic check: "RPG\x01"
    if (!r.ok(4)) { printf("Invalid magic length\n"); return; }
    if (r.u8() != 'R' || r.u8() != 'P' || r.u8() != 'G' || r.u8() != 0x01) { printf("Invalid magic\n"); return; }

    // Game name
    std::string name = r.str8();
    strncpy(g.gameName, name.c_str(), 63);

    // Map
    g.mapWidth = r.u16();
    g.mapHeight = r.u16();
    // Validate map dimensions
    if (g.mapWidth < 5 || g.mapWidth > 200 || g.mapHeight < 5 || g.mapHeight > 200) {
        printf("Invalid map dimensions: %dx%d (must be 5-200)\n", g.mapWidth, g.mapHeight);
        g.mapWidth = 20;
        g.mapHeight = 15;
    }
    g.tileSize = r.u8();
    if (g.tileSize == 0) g.tileSize = 32;
    g.tiles.resize(g.mapWidth * g.mapHeight);
    for (int i = 0; i < g.mapWidth * g.mapHeight && r.ok(1); i++) {
        int t = r.u8();
        g.tiles[i].type = t;
        g.tiles[i].passable = (t != 1 && t != 2 && t != 6);
    }

    // Player
    int px = r.u16(), py = r.u16();
    // Clamp player position to map bounds
    if (px >= g.mapWidth) px = g.mapWidth - 1;
    if (py >= g.mapHeight) py = g.mapHeight - 1;
    if (px < 0) px = 0;
    if (py < 0) py = 0;
    g.player.x = (float)px * g.tileSize;
    g.player.y = (float)py * g.tileSize;
    g.player.health = r.u16();
    g.player.maxHealth = g.player.health;
    g.player.mana = r.u16();
    g.player.maxMana = g.player.mana;
    g.player.attack = r.u8();
    g.player.defense = r.u8();

    // Items
    int itemCount = r.u8();
    g.items.resize(itemCount);
    for (int i = 0; i < itemCount; i++) {
        g.items[i].id = i;
        std::string iname = r.str8();
        strncpy(g.items[i].name, iname.c_str(), 31);
        g.items[i].type = r.u8();
        std::string idesc = r.str8();
        strncpy(g.items[i].description, idesc.c_str(), 63);
        g.items[i].value = r.u16();
    }

    // Dialogues
    int dialogueCount = r.u8();
    g.dialogues.resize(dialogueCount);
    for (int i = 0; i < dialogueCount; i++) {
        g.dialogues[i].id = i;
        int lineCount = r.u8();
        g.dialogues[i].lines.resize(lineCount);
        for (int j = 0; j < lineCount; j++) {
            std::string speaker = r.str8();
            std::string text = r.str16();
            strncpy(g.dialogues[i].lines[j].speaker, speaker.c_str(), 31);
            strncpy(g.dialogues[i].lines[j].text, text.c_str(), 255);
        }
    }

    // Entities
    int entityCount = r.u16();
    for (int i = 0; i < entityCount; i++) {
        Entity e = {};
        e.id = g.nextEntityId++;
        e.type = r.u8();
        int ex = r.u16();
        int ey = r.u16();
        // Clamp entity position to map bounds
        if (ex >= g.mapWidth) ex = g.mapWidth - 1;
        if (ey >= g.mapHeight) ey = g.mapHeight - 1;
        if (ex < 0) ex = 0;
        if (ey < 0) ey = 0;
        e.x = (float)ex * g.tileSize;
        e.y = (float)ey * g.tileSize;
        e.health = r.u16();
        e.maxHealth = r.u16();
        e.damage = r.u8();
        e.dialogueId = r.i16();
        e.lootItemId = r.i16();
        e.menuId = -1;
        e.cutsceneId = -1;
        e.aiType = r.u8();
        e.alive = true;
        e.direction = 0;
        e.anim = {2, 0, 15, 0};
        e.respawnTimer = 0.0f;
        e.originalX = e.x;
        e.originalY = e.y;
        g.entities.push_back(e);
    }

    // Textures
    g.texSize = r.u8();
    if (g.texSize == 0) g.texSize = 16;
    g.playerTexWidth = r.u8();
    if (g.playerTexWidth == 0) g.playerTexWidth = g.texSize;
    g.playerTexHeight = r.u8();
    if (g.playerTexHeight == 0) g.playerTexHeight = g.texSize;

    uint8_t tileMask = r.u8();
    uint8_t entityMask = r.u8();
    uint8_t playerIconFlags = r.u8();
    uint8_t hasPlayer = playerIconFlags & 1;
    uint8_t hasIcon = playerIconFlags & 2;

    int tsz = g.texSize;
    for (int i = 0; i < 8; i++) {
        if (tileMask & (1 << i)) {
            int pixelBytes = tsz * tsz * 4;
            if (r.ok(pixelBytes)) {
                if (g.tileTextures[i]) SDL_DestroyTexture(g.tileTextures[i]);
                g.tileTextures[i] = createTextureFromRGBA(r.data + r.pos, tsz, tsz);
                r.pos += pixelBytes;
            }
        }
    }
    for (int i = 0; i < 5; i++) {
        if (entityMask & (1 << i)) {
            int pixelBytes = tsz * tsz * 4;
            if (r.ok(pixelBytes)) {
                if (g.entityTextures[i]) SDL_DestroyTexture(g.entityTextures[i]);
                g.entityTextures[i] = createTextureFromRGBA(r.data + r.pos, tsz, tsz);
                r.pos += pixelBytes;
            }
        }
    }
    if (hasPlayer) {
        int pixelBytes = g.playerTexWidth * g.playerTexHeight * 4;
        if (r.ok(pixelBytes)) {
            if (g.playerTexture) SDL_DestroyTexture(g.playerTexture);
            g.playerTexture = createTextureFromRGBA(r.data + r.pos, g.playerTexWidth, g.playerTexHeight);
            r.pos += pixelBytes;
        }
    }
    g.hasIcon = false;
    if (hasIcon) {
        int pixelBytes = 16 * 16 * 4;
        if (r.ok(pixelBytes)) {
            memcpy(g.iconPixels, r.data + r.pos, pixelBytes);
            g.hasIcon = true;
            r.pos += pixelBytes;
        }
    }

    // Menus (appended after textures)
    if (r.ok(1)) {
        int menuCount = r.u8();
        g.menus.resize(menuCount);
        for (int i = 0; i < menuCount; i++) {
            g.menus[i].id = i;
            std::string mtitle = r.str8();
            strncpy(g.menus[i].title, mtitle.c_str(), 63);
            g.menus[i].bgColor.r = r.u8();
            g.menus[i].bgColor.g = r.u8();
            g.menus[i].bgColor.b = r.u8();
            g.menus[i].bgColor.a = r.u8();
            g.menus[i].textColor.r = r.u8();
            g.menus[i].textColor.g = r.u8();
            g.menus[i].textColor.b = r.u8();
            g.menus[i].textColor.a = r.u8();
            g.menus[i].panelW = r.u16();
            g.menus[i].panelH = r.u16();
            g.menus[i].fullscreen = r.u8() != 0;
            int optCount = r.u8();
            g.menus[i].options.resize(optCount);
            for (int j = 0; j < optCount; j++) {
                std::string olabel = r.str8();
                strncpy(g.menus[i].options[j].label, olabel.c_str(), 63);
                g.menus[i].options[j].dialogueId = r.i16();
            }
        }
        // Entity menuId mapping
        if (r.ok(1)) {
            int entMenuCount = r.u16();
            for (int i = 0; i < entMenuCount && i < (int)g.entities.size(); i++) {
                g.entities[i].menuId = r.i16();
            }
        }
    }

    // Audio
    if (r.ok(1)) {
        uint8_t hasBGM = r.u8();
        if (hasBGM && r.ok(6)) {
            int bgmVol = r.u8();
            int bgmLoop = r.u8();
            uint32_t bgmLen = r.u32();
            if (bgmLen > 0 && r.ok(bgmLen)) {
#ifdef USE_SDL_MIXER
                // Copy BGM data - Mix_Music streams from it so it must persist
                if (g.bgm) { Mix_FreeMusic(g.bgm); g.bgm = nullptr; }
                if (g.bgmBuf) { free(g.bgmBuf); g.bgmBuf = nullptr; }
                g.bgmBuf = (uint8_t*)malloc(bgmLen);
                if (g.bgmBuf) {
                    memcpy(g.bgmBuf, r.data + r.pos, bgmLen);
                    g.bgmBufLen = bgmLen;
                    SDL_RWops* rw = SDL_RWFromConstMem(g.bgmBuf, bgmLen);
                    if (rw) {
                        Mix_Music* mus = Mix_LoadMUS_RW(rw, 0);
                        if (mus) {
                            g.bgm = mus;
                            g.bgmVolume = bgmVol;
                            g.bgmLoop = bgmLoop != 0;
                            Mix_VolumeMusic(g.bgmVolume);
                            // BGM starts when user presses space on title screen
                        } else {
                            SDL_RWclose(rw);
                        }
                    }
                }
#else
                g.bgmVolume = bgmVol;
                g.bgmLoop = bgmLoop != 0;
#endif
                r.pos += bgmLen;
            }
        }
        if (r.ok(1)) {
            int sfxCount = r.u8();
            for (int i = 0; i < sfxCount; i++) {
                SoundEffect se = {};
                std::string sname = r.str8();
                strncpy(se.name, sname.c_str(), 31);
                se.trigger = r.u8();
                se.volume = r.u8();
                uint32_t sfxLen = r.u32();
                if (sfxLen > 0 && r.ok(sfxLen)) {
#ifdef USE_SDL_MIXER
                    // Copy data since source buffer is freed after this function
                    uint8_t* sfxBuf = (uint8_t*)malloc(sfxLen);
                    if (sfxBuf) {
                        memcpy(sfxBuf, r.data + r.pos, sfxLen);
                        SDL_RWops* rw = SDL_RWFromConstMem(sfxBuf, sfxLen);
                        if (rw) {
                            se.chunk = Mix_LoadWAV_RW(rw, 1);
                        }
                        free(sfxBuf);
                    }
#endif
                    r.pos += sfxLen;
                }
                g.sfx.push_back(se);
            }
        }
    }

    // Cutscenes (optional section at end, backward compat)
    if (r.ok(3)) {
        uint8_t cutsceneMarker = r.u8();
        if (cutsceneMarker == 1) {
            g.mapStartCutsceneId = r.u8();
            int cutsceneCount = r.u8();
            g.cutscenes.resize(cutsceneCount);
            for (int i = 0; i < cutsceneCount && r.ok(1); i++) {
                int evCount = r.u8();
                g.cutscenes[i].events.resize(evCount);
                for (int j = 0; j < evCount && r.ok(1); j++) {
                    uint8_t op = r.u8();
                    g.cutscenes[i].events[j].opcode = op;
                    g.cutscenes[i].events[j].arg = (op != 2) ? r.u8() : 0;  // END has no arg
                }
            }
            if (r.ok(2)) {
                int entCutCount = r.u16();
                for (int i = 0; i < entCutCount && i < (int)g.entities.size() && r.ok(2); i++) {
                    g.entities[i].cutsceneId = r.i16();
                }
            }
        }
    }
    if (g.mapStartCutsceneId > 254) g.mapStartCutsceneId = 255;

    g.dataLoaded = true;
    if (g.screen == SCREEN_CHUNK_INPUT) {
        g.textInputActive = false;
        SDL_StopTextInput();
    }
    g.screen = SCREEN_TITLE;
#ifdef __EMSCRIPTEN__
    // Set page title to game name and use icon texture as favicon
    if (g.hasIcon) {
        js_setTitleAndFavicon(g.gameName, g.iconPixels, 16, 16);
    } else {
        js_setTitleAndFavicon(g.gameName, nullptr, 0, 0);
    }
#endif
}

// ============================================================
// Clipboard handling
// ============================================================

#ifdef __EMSCRIPTEN__
// Function to receive paste text from JavaScript
extern "C" {
EMSCRIPTEN_KEEPALIVE
void receivePasteText(const char* text) {
    if (!text) return;
    if (g.screen != SCREEN_CHUNK_INPUT) return;
    
    std::string pasteText(text);
    g.currentChunkInput += pasteText;
    // No length limit - chunks can be very large
}
} // extern "C"

// Setup paste event listener in JavaScript
EM_JS(void, js_setupPasteListener, (), {
    // Remove existing listener if any
    if (window._pasteHandler) {
        document.removeEventListener('paste', window._pasteHandler, true);
        document.removeEventListener('keydown', window._pasteKeyHandler, true);
    }
    
    // Paste event handler
    window._pasteHandler = function(e) {
        var text = null;
        if (e.clipboardData && e.clipboardData.getData) {
            text = e.clipboardData.getData('text/plain');
        }
        if (text && text.length > 0) {
            e.preventDefault();
            e.stopPropagation();
            // Use ccall to properly handle string conversion
            Module.ccall('receivePasteText', null, ['string'], [text]);
        }
    };
    
    // Keyboard handler for Ctrl+V / Cmd+V
    window._pasteKeyHandler = function(e) {
        if ((e.ctrlKey || e.metaKey) && (e.key === 'v' || e.key === 'V') && !e.shiftKey && !e.altKey) {
            // Try clipboard API first (works better with permissions)
            if (navigator.clipboard && navigator.clipboard.readText) {
                e.preventDefault();
                e.stopPropagation();
                navigator.clipboard.readText().then(function(text) {
                    if (text && text.length > 0) {
                        Module.ccall('receivePasteText', null, ['string'], [text]);
                    }
                }).catch(function(err) {
                    console.error('Clipboard read failed:', err);
                    // Fallback to paste event
                });
            } else if (e.clipboardData && e.clipboardData.getData) {
                // Fallback to paste event data
                var text = e.clipboardData.getData('text/plain');
                if (text && text.length > 0) {
                    e.preventDefault();
                    e.stopPropagation();
                    Module.ccall('receivePasteText', null, ['string'], [text]);
                }
            }
        }
    };
    
    document.addEventListener('paste', window._pasteHandler, true);
    document.addEventListener('keydown', window._pasteKeyHandler, true);
});
#endif

static void handlePaste() {
#ifdef __EMSCRIPTEN__
    // Paste is handled via JavaScript event listener
    // This function is called but the actual paste happens via receivePasteText
    // Try to trigger a paste event or use clipboard API
    EM_ASM({
        if (navigator.clipboard && navigator.clipboard.readText) {
            navigator.clipboard.readText().then(function(text) {
                Module._receivePasteText(text);
            }).catch(function(err) {
                console.error('Failed to read clipboard:', err);
            });
        }
    });
#else
    // Native version: use SDL clipboard
    if (SDL_HasClipboardText()) {
        char* clipboard = SDL_GetClipboardText();
        if (clipboard) {
            g.currentChunkInput += clipboard;
            // No length limit - chunks can be very large
            SDL_free(clipboard);
        }
    }
#endif
}

// ============================================================
// Base64 decoding
// ============================================================

static int base64DecodeChar(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '-') return 62; // URL-safe
    if (c == '/') return 63;
    if (c == '_') return 63; // URL-safe
    return -1;
}

static std::vector<uint8_t> base64Decode(const std::string& input) {
    std::string cleaned = input;
    // Remove whitespace
    cleaned.erase(std::remove_if(cleaned.begin(), cleaned.end(), ::isspace), cleaned.end());
    
    // URL-safe base64: replace - with +, _ with /
    std::replace(cleaned.begin(), cleaned.end(), '-', '+');
    std::replace(cleaned.begin(), cleaned.end(), '_', '/');
    
    // Add padding if needed
    while (cleaned.length() % 4 != 0) {
        cleaned += '=';
    }
    
    std::vector<uint8_t> result;
    for (size_t i = 0; i < cleaned.length(); i += 4) {
        int v1 = base64DecodeChar(cleaned[i]);
        int v2 = (i + 1 < cleaned.length()) ? base64DecodeChar(cleaned[i + 1]) : -1;
        int v3 = (i + 2 < cleaned.length()) ? base64DecodeChar(cleaned[i + 2]) : -1;
        int v4 = (i + 3 < cleaned.length()) ? base64DecodeChar(cleaned[i + 3]) : -1;
        
        if (v1 < 0 || v2 < 0) break;
        
        result.push_back((v1 << 2) | (v2 >> 4));
        if (v3 >= 0) {
            result.push_back(((v2 & 0x0F) << 4) | (v3 >> 2));
            if (v4 >= 0) {
                result.push_back(((v3 & 0x03) << 6) | v4);
            }
        }
    }
    return result;
}

// ============================================================
// Deflate decompression (using zlib)
// ============================================================

#ifdef __EMSCRIPTEN__
// For Emscripten, use browser's DecompressionStream via async JS
// We'll handle this differently - use the existing JS code pattern
EM_JS(void, js_decompressDeflateAsync, (const uint8_t* data, int len), {
    var input = new Uint8Array(Module.HEAPU8.buffer, data, len);
    var ds = new DecompressionStream('deflate-raw');
    var writer = ds.writable.getWriter();
    writer.write(input);
    writer.close();
    var reader = ds.readable.getReader();
    var chunks = [];
    function readChunk() {
        reader.read().then(function(result) {
            if (result.done) {
                var totalLen = 0;
                for (var j = 0; j < chunks.length; j++) totalLen += chunks[j].length;
                var all = new Uint8Array(totalLen);
                var off = 0;
                for (var j = 0; j < chunks.length; j++) { all.set(chunks[j], off); off += chunks[j].length; }
                var ptr = Module._malloc(all.length);
                Module.HEAPU8.set(all, ptr);
                Module._loadGameDataBinary(ptr, all.length);
                Module._free(ptr);
            } else {
                chunks.push(result.value);
                readChunk();
            }
        }).catch(function(err) {
            console.error('Decompression error:', err);
        });
    }
    readChunk();
});
#endif

// For synchronous decompression (native builds), use zlib
#ifndef __EMSCRIPTEN__
#include <zlib.h>
#endif

static std::vector<uint8_t> decompressDeflate(const uint8_t* data, int len) {
#ifdef __EMSCRIPTEN__
    // For Emscripten, we'll use the async JS function directly in loadGameFromChunks
    // This function won't be used for Emscripten
    return std::vector<uint8_t>();
#else
    // Use zlib for native builds
    z_stream strm;
    strm.zalloc = Z_NULL;
    strm.zfree = Z_NULL;
    strm.opaque = Z_NULL;
    strm.avail_in = len;
    strm.next_in = (Bytef*)data;
    
    if (inflateInit2(&strm, -15) != Z_OK) { // -15 = raw deflate
        return std::vector<uint8_t>();
    }
    
    std::vector<uint8_t> result;
    uint8_t buffer[4096];
    
    do {
        strm.avail_out = sizeof(buffer);
        strm.next_out = buffer;
        int ret = inflate(&strm, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            inflateEnd(&strm);
            return std::vector<uint8_t>();
        }
        result.insert(result.end(), buffer, buffer + (sizeof(buffer) - strm.avail_out));
    } while (strm.avail_out == 0);
    
    inflateEnd(&strm);
    return result;
#endif
}

// ============================================================
// Load game from base64 chunks
// ============================================================

static void loadGameFromChunks() {
    if (g.pasteChunks.empty()) return;
    
    // Combine all chunks
    std::string combined;
    for (const auto& chunk : g.pasteChunks) {
        combined += chunk;
    }
    
    // Decode base64
    std::vector<uint8_t> decoded = base64Decode(combined);
    if (decoded.empty()) {
        printf("Failed to decode base64\n");
        return;
    }
    
#ifdef __EMSCRIPTEN__
    // For Emscripten, try decompression first, fallback to direct load
    EM_ASM({
        var bytes = new Uint8Array(Module.HEAPU8.buffer, $0, $1);
        
        // Try decompression
        try {
            var ds = new DecompressionStream('deflate-raw');
            var writer = ds.writable.getWriter();
            writer.write(bytes);
            writer.close();
            var reader = ds.readable.getReader();
            var chunks = [];
            function readChunk() {
                reader.read().then(function(result) {
                    if (result.done) {
                        var totalLen = 0;
                        for (var j = 0; j < chunks.length; j++) totalLen += chunks[j].length;
                        var all = new Uint8Array(totalLen);
                        var off = 0;
                        for (var j = 0; j < chunks.length; j++) { all.set(chunks[j], off); off += chunks[j].length; }
                        // Validate decompressed data - check for "RPG\x01" magic
                        if (all.length >= 4 && all[0] === 0x52 && all[1] === 0x50 && all[2] === 0x47 && all[3] === 0x01) {
                            // Valid compressed data
                            var ptr = Module._malloc(all.length);
                            Module.HEAPU8.set(all, ptr);
                            Module._loadGameDataBinary(ptr, all.length);
                            Module._free(ptr);
                        } else {
                            // Decompression produced invalid data, try as uncompressed
                            var ptr = Module._malloc($1);
                            Module.HEAPU8.set(bytes, ptr);
                            Module._loadGameDataBinary(ptr, $1);
                            Module._free(ptr);
                        }
                    } else {
                        chunks.push(result.value);
                        readChunk();
                    }
                }).catch(function(err) {
                    // Decompression failed, try as uncompressed
                    var ptr = Module._malloc($1);
                    Module.HEAPU8.set(bytes, ptr);
                    Module._loadGameDataBinary(ptr, $1);
                    Module._free(ptr);
                });
            }
            readChunk();
        } catch(e) {
            // Not compressed, load directly
            var ptr = Module._malloc($1);
            Module.HEAPU8.set(bytes, ptr);
            Module._loadGameDataBinary(ptr, $1);
            Module._free(ptr);
        }
    }, decoded.data(), decoded.size());
    
    // Clear chunks - the async function will load the game
    g.pasteChunks.clear();
    g.currentChunkInput.clear();
    // Screen will switch when data loads
#else
    // Try decompression first
    std::vector<uint8_t> decompressed = decompressDeflate(decoded.data(), decoded.size());
    if (!decompressed.empty() && decompressed.size() >= 4) {
        // Check if decompressed data has valid magic bytes "RPG\x01"
        if (decompressed[0] == 'R' && decompressed[1] == 'P' && decompressed[2] == 'G' && decompressed[3] == 0x01) {
            // Valid compressed data
            loadGameFromBinary(decompressed.data(), decompressed.size());
        } else {
            // Decompression produced invalid data, try as uncompressed
            loadGameFromBinary(decoded.data(), decoded.size());
        }
    } else {
        // Not compressed or decompression failed, load directly
        loadGameFromBinary(decoded.data(), decoded.size());
    }
    
    // Clear chunks and switch to play screen
    g.pasteChunks.clear();
    g.currentChunkInput.clear();
    g.screen = SCREEN_PLAY;
#endif
}

// ============================================================
// Exported C functions
// ============================================================

extern "C" {
#ifdef __EMSCRIPTEN__
EMSCRIPTEN_KEEPALIVE
void loadGameDataBinary(const uint8_t* data, int length) {
    loadGameFromBinary(data, length);
}

EMSCRIPTEN_KEEPALIVE
void showChunkInput() {
    g.screen = SCREEN_CHUNK_INPUT;
    g.textInputActive = true;
    SDL_StartTextInput();
#ifdef __EMSCRIPTEN__
    js_setupPasteListener();
#endif
}
#endif
} // extern "C"

// ============================================================
// Particle system
// ============================================================

static void spawnParticles(float x, float y, SDL_Color color, int count) {
    for (int i = 0; i < count; i++) {
        Particle p;
        p.x = x;
        p.y = y;
        float angle = (float)(rand() % 360) * 3.14159f / 180.0f;
        float speed = (float)(rand() % 100) / 30.0f + 1.0f;
        p.vx = cosf(angle) * speed;
        p.vy = sinf(angle) * speed;
        p.life = p.maxLife = 0.5f + (float)(rand() % 50) / 100.0f;
        p.color = color;
        g.particles.push_back(p);
    }
}

static void spawnDamageNumber(float x, float y, int value, bool isHeal) {
    DamageNumber d;
    d.x = x + (float)(rand() % 20 - 10);
    d.y = y;
    d.value = value;
    d.life = 1.0f;
    d.isHeal = isHeal;
    g.damageNumbers.push_back(d);
}

// ============================================================
// Collision
// ============================================================

static bool isTilePassable(int tx, int ty) {
    if (tx < 0 || ty < 0 || tx >= g.mapWidth || ty >= g.mapHeight) return false;
    return g.tiles[ty * g.mapWidth + tx].passable;
}

static bool canMoveTo(float x, float y, float size) {
    float half = size / 2.0f;
    int x1 = (int)((x - half) / g.tileSize);
    int y1 = (int)((y - half) / g.tileSize);
    int x2 = (int)((x + half - 1) / g.tileSize);
    int y2 = (int)((y + half - 1) / g.tileSize);

    for (int ty = y1; ty <= y2; ty++) {
        for (int tx = x1; tx <= x2; tx++) {
            if (!isTilePassable(tx, ty)) return false;
        }
    }
    return true;
}

static float dist(float x1, float y1, float x2, float y2) {
    float dx = x2 - x1, dy = y2 - y1;
    return sqrtf(dx * dx + dy * dy);
}

// ============================================================
// Drawing helpers
// ============================================================

static void drawRect(int x, int y, int w, int h, SDL_Color c) {
    SDL_SetRenderDrawColor(g.renderer, c.r, c.g, c.b, c.a);
    SDL_Rect r = {x, y, w, h};
    SDL_RenderFillRect(g.renderer, &r);
}

static void drawRectOutline(int x, int y, int w, int h, SDL_Color c) {
    SDL_SetRenderDrawColor(g.renderer, c.r, c.g, c.b, c.a);
    SDL_Rect r = {x, y, w, h};
    SDL_RenderDrawRect(g.renderer, &r);
}

// Simple 8x8 bitmap font (ASCII 32-126)
// Each character is 8 bytes, each byte is a row of 8 bits
static const uint8_t font8x8[][8] = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, // 32 space
    {0x18, 0x3C, 0x3C, 0x18, 0x18, 0x00, 0x18, 0x00}, // 33 !
    {0x36, 0x36, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, // 34 "
    {0x36, 0x36, 0x7F, 0x36, 0x7F, 0x36, 0x36, 0x00}, // 35 #
    {0x0C, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x0C, 0x00}, // 36 $
    {0x00, 0x63, 0x33, 0x18, 0x0C, 0x66, 0x63, 0x00}, // 37 %
    {0x1C, 0x36, 0x1C, 0x6E, 0x3B, 0x33, 0x6E, 0x00}, // 38 &
    {0x06, 0x06, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00}, // 39 '
    {0x18, 0x0C, 0x06, 0x06, 0x06, 0x0C, 0x18, 0x00}, // 40 (
    {0x06, 0x0C, 0x18, 0x18, 0x18, 0x0C, 0x06, 0x00}, // 41 )
    {0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00}, // 42 *
    {0x00, 0x0C, 0x0C, 0x3F, 0x0C, 0x0C, 0x00, 0x00}, // 43 +
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x06, 0x00}, // 44 ,
    {0x00, 0x00, 0x00, 0x3F, 0x00, 0x00, 0x00, 0x00}, // 45 -
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x00}, // 46 .
    {0x60, 0x30, 0x18, 0x0C, 0x06, 0x03, 0x01, 0x00}, // 47 /
    {0x3E, 0x63, 0x73, 0x7B, 0x6F, 0x67, 0x63, 0x3E}, // 48 0
    {0x0C, 0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x3F, 0x00}, // 49 1
    {0x1E, 0x33, 0x30, 0x1C, 0x06, 0x33, 0x3F, 0x00}, // 50 2
    {0x1E, 0x33, 0x30, 0x1C, 0x30, 0x33, 0x1E, 0x00}, // 51 3
    {0x38, 0x3C, 0x36, 0x33, 0x7F, 0x30, 0x78, 0x00}, // 52 4
    {0x3F, 0x03, 0x1F, 0x30, 0x30, 0x33, 0x1E, 0x00}, // 53 5
    {0x1C, 0x06, 0x03, 0x1F, 0x33, 0x33, 0x1E, 0x00}, // 54 6
    {0x3F, 0x33, 0x30, 0x18, 0x0C, 0x0C, 0x0C, 0x00}, // 55 7
    {0x1E, 0x33, 0x33, 0x1E, 0x33, 0x33, 0x1E, 0x00}, // 56 8
    {0x1E, 0x33, 0x33, 0x3E, 0x30, 0x18, 0x0E, 0x00}, // 57 9
    {0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x0C, 0x00}, // 58 :
    {0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x06, 0x00}, // 59 ;
    {0x18, 0x0C, 0x06, 0x03, 0x06, 0x0C, 0x18, 0x00}, // 60 <
    {0x00, 0x00, 0x3F, 0x00, 0x00, 0x3F, 0x00, 0x00}, // 61 =
    {0x06, 0x0C, 0x18, 0x30, 0x18, 0x0C, 0x06, 0x00}, // 62 >
    {0x1E, 0x33, 0x30, 0x18, 0x0C, 0x00, 0x0C, 0x00}, // 63 ?
    {0x3E, 0x63, 0x7B, 0x7B, 0x7B, 0x03, 0x1E, 0x00}, // 64 @
    {0x0C, 0x1E, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x00}, // 65 A
    {0x3F, 0x66, 0x66, 0x3E, 0x66, 0x66, 0x3F, 0x00}, // 66 B
    {0x3C, 0x66, 0x03, 0x03, 0x03, 0x66, 0x3C, 0x00}, // 67 C
    {0x1F, 0x36, 0x66, 0x66, 0x66, 0x36, 0x1F, 0x00}, // 68 D
    {0x7F, 0x06, 0x06, 0x3E, 0x06, 0x06, 0x7F, 0x00}, // 69 E
    {0x7F, 0x06, 0x06, 0x3E, 0x06, 0x06, 0x06, 0x00}, // 70 F
    {0x3C, 0x66, 0x03, 0x03, 0x73, 0x66, 0x7C, 0x00}, // 71 G
    {0x33, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x33, 0x00}, // 72 H
    {0x1E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00}, // 73 I
    {0x78, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E, 0x00}, // 74 J
    {0x67, 0x66, 0x36, 0x1E, 0x36, 0x66, 0x67, 0x00}, // 75 K
    {0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x7F, 0x00}, // 76 L
    {0x63, 0x77, 0x7F, 0x6B, 0x63, 0x63, 0x63, 0x00}, // 77 M
    {0x63, 0x67, 0x6F, 0x7B, 0x73, 0x63, 0x63, 0x00}, // 78 N
    {0x1C, 0x36, 0x63, 0x63, 0x63, 0x36, 0x1C, 0x00}, // 79 O
    {0x3F, 0x66, 0x66, 0x3E, 0x06, 0x06, 0x0F, 0x00}, // 80 P
    {0x1E, 0x33, 0x33, 0x33, 0x3B, 0x1E, 0x38, 0x00}, // 81 Q
    {0x3F, 0x66, 0x66, 0x3E, 0x36, 0x66, 0x67, 0x00}, // 82 R
    {0x1E, 0x33, 0x07, 0x0E, 0x38, 0x33, 0x1E, 0x00}, // 83 S
    {0x3F, 0x2D, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00}, // 84 T
    {0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x1E, 0x00}, // 85 U
    {0x33, 0x33, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00}, // 86 V
    {0x63, 0x63, 0x63, 0x6B, 0x7F, 0x77, 0x63, 0x00}, // 87 W
    {0x63, 0x63, 0x36, 0x1C, 0x1C, 0x36, 0x63, 0x00}, // 88 X
    {0x33, 0x33, 0x33, 0x1E, 0x0C, 0x0C, 0x1E, 0x00}, // 89 Y
    {0x7F, 0x63, 0x31, 0x18, 0x4C, 0x66, 0x7F, 0x00}, // 90 Z
    {0x1E, 0x06, 0x06, 0x06, 0x06, 0x06, 0x1E, 0x00}, // 91 [
    {0x03, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x40, 0x00}, // 92 backslash
    {0x1E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x1E, 0x00}, // 93 ]
    {0x08, 0x1C, 0x36, 0x63, 0x00, 0x00, 0x00, 0x00}, // 94 ^
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00}, // 95 _
    {0x0C, 0x0C, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00}, // 96 `
    {0x00, 0x00, 0x1E, 0x30, 0x3E, 0x33, 0x6E, 0x00}, // 97 a
    {0x07, 0x06, 0x06, 0x3E, 0x66, 0x66, 0x3B, 0x00}, // 98 b
    {0x00, 0x00, 0x1E, 0x33, 0x03, 0x33, 0x1E, 0x00}, // 99 c
    {0x38, 0x30, 0x30, 0x3e, 0x33, 0x33, 0x6E, 0x00}, // 100 d
    {0x00, 0x00, 0x1E, 0x33, 0x3f, 0x03, 0x1E, 0x00}, // 101 e
    {0x1C, 0x36, 0x06, 0x0f, 0x06, 0x06, 0x0F, 0x00}, // 102 f
    {0x00, 0x00, 0x6E, 0x33, 0x33, 0x3E, 0x30, 0x1F}, // 103 g
    {0x07, 0x06, 0x36, 0x6E, 0x66, 0x66, 0x67, 0x00}, // 104 h
    {0x0C, 0x00, 0x0E, 0x0C, 0x0C, 0x0C, 0x1E, 0x00}, // 105 i
    {0x30, 0x00, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E}, // 106 j
    {0x07, 0x06, 0x66, 0x36, 0x1E, 0x36, 0x67, 0x00}, // 107 k
    {0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00}, // 108 l
    {0x00, 0x00, 0x33, 0x7F, 0x7F, 0x6B, 0x63, 0x00}, // 109 m
    {0x00, 0x00, 0x1F, 0x33, 0x33, 0x33, 0x33, 0x00}, // 110 n
    {0x00, 0x00, 0x1E, 0x33, 0x33, 0x33, 0x1E, 0x00}, // 111 o
    {0x00, 0x00, 0x3B, 0x66, 0x66, 0x3E, 0x06, 0x0F}, // 112 p
    {0x00, 0x00, 0x6E, 0x33, 0x33, 0x3E, 0x30, 0x78}, // 113 q
    {0x00, 0x00, 0x3B, 0x6E, 0x66, 0x06, 0x0F, 0x00}, // 114 r
    {0x00, 0x00, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x00}, // 115 s
    {0x08, 0x0C, 0x3E, 0x0C, 0x0C, 0x2C, 0x18, 0x00}, // 116 t
    {0x00, 0x00, 0x33, 0x33, 0x33, 0x33, 0x6E, 0x00}, // 117 u
    {0x00, 0x00, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00}, // 118 v
    {0x00, 0x00, 0x63, 0x6B, 0x7F, 0x7F, 0x36, 0x00}, // 119 w
    {0x00, 0x00, 0x63, 0x36, 0x1C, 0x36, 0x63, 0x00}, // 120 x
    {0x00, 0x00, 0x33, 0x33, 0x33, 0x3E, 0x30, 0x1F}, // 121 y
    {0x00, 0x00, 0x3F, 0x19, 0x0C, 0x26, 0x3F, 0x00}, // 122 z
    {0x38, 0x0C, 0x0C, 0x07, 0x0C, 0x0C, 0x38, 0x00}, // 123 {
    {0x18, 0x18, 0x18, 0x00, 0x18, 0x18, 0x18, 0x00}, // 124 |
    {0x07, 0x0C, 0x0C, 0x38, 0x0C, 0x0C, 0x07, 0x00}, // 125 }
    {0x6E, 0x3B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, // 126 ~
};

static void drawText(const char* text, int x, int y, SDL_Color color, int scale = 1) {
    if (!text || !g.renderer) return;
    
    int charWidth = 8 * scale;
    int charHeight = 8 * scale;
    int posX = x;
    int posY = y;
    
    SDL_SetRenderDrawColor(g.renderer, color.r, color.g, color.b, color.a);
    
    for (const char* p = text; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < 32 || c > 126) {
            if (c == '\n') {
                posX = x;
                posY += charHeight;
            } else {
                posX += charWidth;
            }
            continue;
        }
        
        const uint8_t* glyph = font8x8[c - 32];
        for (int row = 0; row < 8; row++) {
            uint8_t bits = glyph[row];
            // Reverse bits in the byte to fix mirroring
            uint8_t reversed = 0;
            for (int i = 0; i < 8; i++) {
                if (bits & (0x01 << i)) {
                    reversed |= (0x80 >> i);
                }
            }
            for (int col = 0; col < 8; col++) {
                // Check bits from MSB (bit 7) to LSB (bit 0) - left to right
                if (reversed & (0x80 >> col)) {
                    if (scale == 1) {
                        SDL_RenderDrawPoint(g.renderer, posX + col, posY + row);
                    } else {
                        SDL_Rect rect = {posX + col * scale, posY + row * scale, scale, scale};
                        SDL_RenderFillRect(g.renderer, &rect);
                    }
                }
            }
        }
        posX += charWidth;
    }
}

static void clearTextOverlay() {
    // No longer needed - text is rendered directly to SDL renderer
}

// ============================================================
// Draw character sprites (procedural)
// ============================================================

static void drawCharacterSprite(int screenX, int screenY, int direction, int frame, SDL_Color bodyColor, SDL_Color detailColor, int size) {
    int s = size;
    int hs = s / 2;

    // Body
    drawRect(screenX - hs + 2, screenY - hs + 2, s - 4, s - 4, bodyColor);

    // Eyes based on direction
    SDL_Color eyeColor = {255, 255, 255, 255};
    SDL_Color pupilColor = {0, 0, 0, 255};
    int eyeSize = std::max(2, s / 8);
    int pupilSize = std::max(1, eyeSize / 2);

    switch (direction) {
        case 0: // down
            drawRect(screenX - hs/2, screenY - hs/3, eyeSize, eyeSize, eyeColor);
            drawRect(screenX + hs/2 - eyeSize, screenY - hs/3, eyeSize, eyeSize, eyeColor);
            drawRect(screenX - hs/2, screenY - hs/3 + pupilSize, pupilSize, pupilSize, pupilColor);
            drawRect(screenX + hs/2 - eyeSize, screenY - hs/3 + pupilSize, pupilSize, pupilSize, pupilColor);
            break;
        case 3: // up
            drawRect(screenX - hs/2, screenY - hs/3, eyeSize, eyeSize / 2, detailColor);
            drawRect(screenX + hs/2 - eyeSize, screenY - hs/3, eyeSize, eyeSize / 2, detailColor);
            break;
        case 1: // left
            drawRect(screenX - hs/2 - 1, screenY - hs/3, eyeSize, eyeSize, eyeColor);
            drawRect(screenX - hs/2 - 1, screenY - hs/3 + pupilSize, pupilSize, pupilSize, pupilColor);
            break;
        case 2: // right
            drawRect(screenX + hs/2 - eyeSize + 1, screenY - hs/3, eyeSize, eyeSize, eyeColor);
            drawRect(screenX + hs/2 - eyeSize + 1 + eyeSize - pupilSize, screenY - hs/3 + pupilSize, pupilSize, pupilSize, pupilColor);
            break;
    }

    // Walk animation - leg movement
    if (frame % 2 == 1) {
        drawRect(screenX - hs/2, screenY + hs/2 - 2, s/4, 3, detailColor);
        drawRect(screenX + hs/4, screenY + hs/2 - 4, s/4, 3, detailColor);
    } else {
        drawRect(screenX - hs/2, screenY + hs/2 - 4, s/4, 3, detailColor);
        drawRect(screenX + hs/4, screenY + hs/2 - 2, s/4, 3, detailColor);
    }
}

// ============================================================
// Update
// ============================================================

static void playSFX(int trigger) {
#ifdef USE_SDL_MIXER
    if (!g.audioReady) return;
    for (auto& s : g.sfx) {
        if (s.trigger == trigger && s.chunk) {
            Mix_VolumeChunk(s.chunk, s.volume);
            Mix_PlayChannel(-1, s.chunk, 0);
            return;
        }
    }
#else
    (void)trigger;
#endif
}

static void updatePlayer(float dt) {
    if (g.screen != SCREEN_PLAY) return;

    float speed = 150.0f + g.player.speedBonus;
    g.player.vx = 0;
    g.player.vy = 0;
    g.player.moving = false;

    if (g.keys[SDLK_w & 0xFF] || g.keys[SDLK_UP & 0xFF]) {
        g.player.vy = -speed;
        g.player.direction = 3;
        g.player.moving = true;
    }
    if (g.keys[SDLK_s & 0xFF] || g.keys[SDLK_DOWN & 0xFF]) {
        g.player.vy = speed;
        g.player.direction = 0;
        g.player.moving = true;
    }
    if (g.keys[SDLK_a & 0xFF] || g.keys[SDLK_LEFT & 0xFF]) {
        g.player.vx = -speed;
        g.player.direction = 1;
        g.player.moving = true;
    }
    if (g.keys[SDLK_d & 0xFF] || g.keys[SDLK_RIGHT & 0xFF]) {
        g.player.vx = speed;
        g.player.direction = 2;
        g.player.moving = true;
    }

    // Normalize diagonal
    if (g.player.vx != 0 && g.player.vy != 0) {
        g.player.vx *= 0.707f;
        g.player.vy *= 0.707f;
    }

    // Move with collision
    float newX = g.player.x + g.player.vx * dt;
    float newY = g.player.y + g.player.vy * dt;
    float pSize = (float)g.tileSize * 0.7f;

    if (canMoveTo(newX, g.player.y, pSize)) g.player.x = newX;
    if (canMoveTo(g.player.x, newY, pSize)) g.player.y = newY;

    // Clamp to map
    float half = pSize / 2;
    g.player.x = std::max(half, std::min(g.player.x, (float)(g.mapWidth * g.tileSize) - half));
    g.player.y = std::max(half, std::min(g.player.y, (float)(g.mapHeight * g.tileSize) - half));

    // Animation
    if (g.player.moving) {
        g.player.anim.tickCounter++;
        if (g.player.anim.tickCounter >= g.player.anim.ticksPerFrame) {
            g.player.anim.tickCounter = 0;
            g.player.anim.currentFrame = (g.player.anim.currentFrame + 1) % g.player.anim.frameCount;
        }
    } else {
        g.player.anim.currentFrame = 0;
    }

    // Attack cooldown
    if (g.player.attackCooldown > 0) g.player.attackCooldown -= dt;
    if (g.player.invincibleTimer > 0) g.player.invincibleTimer -= dt;

    // Attack with space
    if (g.keysPressed[SDLK_SPACE & 0xFF] && g.player.attackCooldown <= 0) {
        g.player.attackCooldown = 0.4f;

        // Check for entity interaction
        float attackRange = (float)g.tileSize * 1.5f;
        float attackX = g.player.x, attackY = g.player.y;
        switch (g.player.direction) {
            case 0: attackY += g.tileSize; break;
            case 1: attackX -= g.tileSize; break;
            case 2: attackX += g.tileSize; break;
            case 3: attackY -= g.tileSize; break;
        }

        // Spawn attack particle
        SDL_Color atkColor = {255, 255, 100, 255};
        spawnParticles(attackX, attackY, atkColor, 5);
        playSFX(0); // Attack

        for (auto& ent : g.entities) {
            if (!ent.alive) continue;
            float d = dist(attackX, attackY, ent.x + g.tileSize/2, ent.y + g.tileSize/2);
            if (d < attackRange) {
                if (ent.type == 0) { // NPC - cutscene, menu, or dialogue
                    if (ent.cutsceneId >= 0 && ent.cutsceneId < (int)g.cutscenes.size()) {
                        startCutscene(ent.cutsceneId);
                        g.keysPressed[SDLK_SPACE & 0xFF] = false;
                    } else if (ent.menuId >= 0 && ent.menuId < (int)g.menus.size()) {
                        g.currentMenu = ent.menuId;
                        g.selectedMenuOption = 0;
                        g.screen = SCREEN_MENU;
                        g.keysPressed[SDLK_SPACE & 0xFF] = false;
                    } else if (ent.dialogueId >= 0 && ent.dialogueId < (int)g.dialogues.size()) {
                        g.currentDialogue = ent.dialogueId;
                        g.currentDialogueLine = 0;
                        g.screen = SCREEN_DIALOGUE;
                        g.keysPressed[SDLK_SPACE & 0xFF] = false;
                    }
                } else if (ent.type == 1) { // Enemy - attack
                    int dmg = std::max(1, g.player.attack - 0);
                    ent.health -= dmg;
                    SDL_Color hitColor = {255, 100, 100, 255};
                    spawnParticles(ent.x + g.tileSize/2, ent.y + g.tileSize/2, hitColor, 8);
                    spawnDamageNumber(ent.x + g.tileSize/2, ent.y, dmg, false);

                    if (ent.health <= 0) {
                        ent.alive = false;
                        ent.respawnTimer = 10.0f; // Start 10 second respawn timer
                        playSFX(2); // Enemy Death
                        int expGain = 20 + ent.maxHealth;
                        g.player.experience += expGain;
                        g.player.gold += 5 + rand() % 10;

                        SDL_Color deathColor = {255, 200, 0, 255};
                        spawnParticles(ent.x + g.tileSize/2, ent.y + g.tileSize/2, deathColor, 15);

                        // Loot
                        if (ent.lootItemId >= 0 && ent.lootItemId < (int)g.items.size()) {
                            for (int s = 0; s < 20; s++) {
                                if (g.player.inventory[s].itemId == ent.lootItemId) {
                                    g.player.inventory[s].count++;
                                    break;
                                }
                                if (g.player.inventory[s].count == 0) {
                                    g.player.inventory[s].itemId = ent.lootItemId;
                                    g.player.inventory[s].count = 1;
                                    break;
                                }
                            }
                        }

                        // Level up check
                        while (g.player.experience >= g.player.expToNext) {
                            g.player.experience -= g.player.expToNext;
                            g.player.level++;
                            playSFX(4); // Level Up
                            g.player.expToNext = (int)(g.player.expToNext * 1.5f);
                            g.player.maxHealth += 10;
                            g.player.health = g.player.maxHealth;
                            g.player.maxMana += 5;
                            g.player.mana = g.player.maxMana;
                            g.player.attack += 2;
                            g.player.defense += 1;

                            SDL_Color lvlColor = {255, 255, 100, 255};
                            spawnParticles(g.player.x, g.player.y, lvlColor, 20);
                        }
                    }
                } else if (ent.type == 2) { // Chest
                    ent.alive = false;
                    playSFX(3); // Pickup
                    if (ent.lootItemId >= 0 && ent.lootItemId < (int)g.items.size()) {
                        for (int s = 0; s < 20; s++) {
                            if (g.player.inventory[s].itemId == ent.lootItemId) {
                                g.player.inventory[s].count++;
                                break;
                            }
                            if (g.player.inventory[s].count == 0) {
                                g.player.inventory[s].itemId = ent.lootItemId;
                                g.player.inventory[s].count = 1;
                                break;
                            }
                        }
                    }
                    g.player.gold += 10 + rand() % 20;
                    SDL_Color goldColor = {255, 215, 0, 255};
                    spawnParticles(ent.x + g.tileSize/2, ent.y + g.tileSize/2, goldColor, 10);
                } else if (ent.type == 4) { // Door
                    int keyId = ent.lootItemId;
                    int tx = ent.dialogueId;
                    int ty = ent.menuId;
                    bool hasKey = (keyId < 0);
                    if (keyId >= 0) {
                        for (int s = 0; s < 20; s++) {
                            if (g.player.inventory[s].itemId == keyId && g.player.inventory[s].count > 0) {
                                hasKey = true;
                                break;
                            }
                        }
                    }
                    if (hasKey) {
                        if (keyId >= 0) {
                            for (int s = 0; s < 20; s++) {
                                if (g.player.inventory[s].itemId == keyId && g.player.inventory[s].count > 0) {
                                    g.player.inventory[s].count--;
                                    if (g.player.inventory[s].count <= 0)
                                        g.player.inventory[s] = {0, 0};
                                    break;
                                }
                            }
                        }
                        if (tx >= 0 && ty >= 0 && tx < g.mapWidth && ty < g.mapHeight) {
                            g.player.x = (float)tx * g.tileSize + g.tileSize / 2.f;
                            g.player.y = (float)ty * g.tileSize + g.tileSize / 2.f;
                        }
                        playSFX(5); // Door
                        ent.alive = false;
                    }
                } else if (ent.type == 3) { // Sign - cutscene, menu, or dialogue
                    if (ent.cutsceneId >= 0 && ent.cutsceneId < (int)g.cutscenes.size()) {
                        startCutscene(ent.cutsceneId);
                        g.keysPressed[SDLK_SPACE & 0xFF] = false;
                    } else if (ent.menuId >= 0 && ent.menuId < (int)g.menus.size()) {
                        g.currentMenu = ent.menuId;
                        g.selectedMenuOption = 0;
                        g.screen = SCREEN_MENU;
                        g.keysPressed[SDLK_SPACE & 0xFF] = false;
                    } else if (ent.dialogueId >= 0 && ent.dialogueId < (int)g.dialogues.size()) {
                        g.currentDialogue = ent.dialogueId;
                        g.currentDialogueLine = 0;
                        g.screen = SCREEN_DIALOGUE;
                        g.keysPressed[SDLK_SPACE & 0xFF] = false;
                    }
                }
            }
        }
    }

    // Open inventory with I or E
    if (g.keysPressed['i'] || g.keysPressed['e']) {
        g.screen = SCREEN_INVENTORY;
        g.selectedInventorySlot = 0;
    }
}

static void updateEntities(float dt) {
    if (g.screen != SCREEN_PLAY) return;

    for (auto& ent : g.entities) {
        // Handle respawn for dead enemies
        if (!ent.alive && ent.type == 1 && ent.respawnTimer > 0.0f) {
            ent.respawnTimer -= dt;
            if (ent.respawnTimer <= 0.0f) {
                // Respawn enemy
                ent.alive = true;
                ent.health = ent.maxHealth;
                ent.x = ent.originalX;
                ent.y = ent.originalY;
                ent.vx = 0;
                ent.vy = 0;
                ent.direction = 0;
                ent.anim = {2, 0, 15, 0};
                ent.aiTimer = 0.0f;
                // Spawn respawn particles
                SDL_Color respawnColor = {100, 255, 100, 255};
                spawnParticles(ent.x + g.tileSize/2, ent.y + g.tileSize/2, respawnColor, 10);
            }
            continue;
        }
        
        if (!ent.alive) continue;

        // AI
        ent.aiTimer += dt;
        switch (ent.aiType) {
            case 1: // wander
                if (ent.aiTimer > 2.0f) {
                    ent.aiTimer = 0;
                    ent.vx = (float)(rand() % 3 - 1) * 30.0f;
                    ent.vy = (float)(rand() % 3 - 1) * 30.0f;
                    if (ent.vx < 0) ent.direction = 1;
                    else if (ent.vx > 0) ent.direction = 2;
                    else if (ent.vy < 0) ent.direction = 3;
                    else if (ent.vy > 0) ent.direction = 0;
                }
                break;
            case 2: // chase
                if (ent.type == 1) { // only enemies chase
                    float d = dist(ent.x, ent.y, g.player.x, g.player.y);
                    if (d < 200.0f && d > g.tileSize) {
                        float dx = g.player.x - ent.x;
                        float dy = g.player.y - ent.y;
                        float len = sqrtf(dx*dx + dy*dy);
                        ent.vx = (dx / len) * 60.0f;
                        ent.vy = (dy / len) * 60.0f;
                    } else {
                        ent.vx = 0; ent.vy = 0;
                    }
                    // Direction
                    if (fabsf(ent.vx) > fabsf(ent.vy)) {
                        ent.direction = ent.vx < 0 ? 1 : 2;
                    } else if (ent.vy != 0) {
                        ent.direction = ent.vy < 0 ? 3 : 0;
                    }
                }
                break;
        }

        // Move with collision
        float newX = ent.x + ent.vx * dt;
        float newY = ent.y + ent.vy * dt;
        float eSize = (float)g.tileSize * 0.6f;
        float eCenterX = newX + g.tileSize / 2;
        float eCenterY = newY + g.tileSize / 2;

        if (canMoveTo(eCenterX, ent.y + g.tileSize/2, eSize)) ent.x = newX;
        if (canMoveTo(ent.x + g.tileSize/2, eCenterY, eSize)) ent.y = newY;

        // Animation
        if (ent.vx != 0 || ent.vy != 0) {
            ent.anim.tickCounter++;
            if (ent.anim.tickCounter >= ent.anim.ticksPerFrame) {
                ent.anim.tickCounter = 0;
                ent.anim.currentFrame = (ent.anim.currentFrame + 1) % ent.anim.frameCount;
            }
        }

        // Enemy touch damage
        if (ent.type == 1 && ent.alive && g.player.invincibleTimer <= 0) {
            float d = dist(ent.x + g.tileSize/2, ent.y + g.tileSize/2, g.player.x, g.player.y);
            if (d < g.tileSize * 0.8f) {
                int dmg = std::max(1, ent.damage - g.player.defense);
                g.player.health -= dmg;
                g.player.invincibleTimer = 0.5f;
                playSFX(1); // Hit
                SDL_Color dmgColor = {255, 0, 0, 255};
                spawnParticles(g.player.x, g.player.y, dmgColor, 5);
                spawnDamageNumber(g.player.x, g.player.y - g.tileSize/2, dmg, false);

                // Knockback
                float dx = g.player.x - (ent.x + g.tileSize/2);
                float dy = g.player.y - (ent.y + g.tileSize/2);
                float len = sqrtf(dx*dx + dy*dy);
                if (len > 0) {
                    float kb = 20.0f;
                    float nx = g.player.x + (dx/len) * kb;
                    float ny = g.player.y + (dy/len) * kb;
                    if (canMoveTo(nx, ny, g.tileSize * 0.7f)) {
                        g.player.x = nx;
                        g.player.y = ny;
                    }
                }

                if (g.player.health <= 0) {
                    g.player.health = 0;
                    g.screen = SCREEN_GAME_OVER;
                }
            }
        }
    }
}

static void updateParticles(float dt) {
    for (int i = (int)g.particles.size() - 1; i >= 0; i--) {
        g.particles[i].x += g.particles[i].vx;
        g.particles[i].y += g.particles[i].vy;
        g.particles[i].vy += 2.0f * dt; // gravity
        g.particles[i].life -= dt;
        if (g.particles[i].life <= 0) {
            g.particles.erase(g.particles.begin() + i);
        }
    }
    for (int i = (int)g.damageNumbers.size() - 1; i >= 0; i--) {
        g.damageNumbers[i].y -= 30.0f * dt;
        g.damageNumbers[i].life -= dt;
        if (g.damageNumbers[i].life <= 0) {
            g.damageNumbers.erase(g.damageNumbers.begin() + i);
        }
    }
}

static void updateCamera() {
    g.camera.targetX = g.player.x - g.windowWidth / 2;
    g.camera.targetY = g.player.y - g.windowHeight / 2;

    // Clamp camera
    float maxX = (float)(g.mapWidth * g.tileSize) - g.windowWidth;
    float maxY = (float)(g.mapHeight * g.tileSize) - g.windowHeight;
    g.camera.targetX = std::max(0.0f, std::min(g.camera.targetX, maxX));
    g.camera.targetY = std::max(0.0f, std::min(g.camera.targetY, maxY));

    // Smooth follow
    g.camera.x += (g.camera.targetX - g.camera.x) * 0.1f;
    g.camera.y += (g.camera.targetY - g.camera.y) * 0.1f;
}

// ============================================================
// Render
// ============================================================

static void renderTilemap() {
    int startX = (int)(g.camera.x / g.tileSize);
    int startY = (int)(g.camera.y / g.tileSize);
    int endX = startX + g.windowWidth / g.tileSize + 2;
    int endY = startY + g.windowHeight / g.tileSize + 2;

    startX = std::max(0, startX);
    startY = std::max(0, startY);
    endX = std::min(endX, g.mapWidth);
    endY = std::min(endY, g.mapHeight);

    for (int y = startY; y < endY; y++) {
        for (int x = startX; x < endX; x++) {
            int idx = y * g.mapWidth + x;
            int type = g.tiles[idx].type;
            if (type < 0 || type > 7) type = 0;

            int sx = (int)(x * g.tileSize - g.camera.x);
            int sy = (int)(y * g.tileSize - g.camera.y);

            if (g.tileTextures[type] != nullptr) {
                SDL_Rect dst = {sx, sy, g.tileSize, g.tileSize};
                SDL_RenderCopy(g.renderer, g.tileTextures[type], nullptr, &dst);
            } else {
                drawRect(sx, sy, g.tileSize, g.tileSize, tileColors[type]);

                // Tile detail decorations
                if (type == 0) { // grass - small dots
                    if ((x * 7 + y * 13) % 5 == 0) {
                        SDL_Color dark = {20, 110, 20, 255};
                        drawRect(sx + (x*3)%12 + 2, sy + (y*7)%12 + 2, 2, 2, dark);
                    }
                } else if (type == 1) { // water - wave lines
                    int wave = ((x + y + SDL_GetTicks()/200) % 3);
                    SDL_Color light = {60, 130, 230, 255};
                    drawRect(sx + wave * 4, sy + g.tileSize/2, 8, 1, light);
                } else if (type == 5) { // forest - tree shapes
                    SDL_Color trunk = {80, 50, 20, 255};
                    SDL_Color leaves = {0, 100, 0, 255};
                    drawRect(sx + g.tileSize/2 - 2, sy + g.tileSize/2, 4, g.tileSize/2, trunk);
                    drawRect(sx + 4, sy + 2, g.tileSize - 8, g.tileSize/2, leaves);
                }
            }

            // Grid lines (subtle)
            SDL_Color gridColor = {0, 0, 0, 30};
            drawRectOutline(sx, sy, g.tileSize, g.tileSize, gridColor);
        }
    }
}

static void renderEntities() {
    for (auto& ent : g.entities) {
        if (!ent.alive) continue;

        int sx = (int)(ent.x - g.camera.x);
        int sy = (int)(ent.y - g.camera.y);

        // Skip if off screen
        if (sx < -g.tileSize || sy < -g.tileSize ||
            sx > g.windowWidth + g.tileSize || sy > g.windowHeight + g.tileSize)
            continue;

        int typeIdx = std::min(ent.type, 4);
        SDL_Color color = entityColors[typeIdx];

        if (g.entityTextures[typeIdx] != nullptr) {
            SDL_Rect dst = {sx, sy, g.tileSize, g.tileSize};
            SDL_RenderCopy(g.renderer, g.entityTextures[typeIdx], nullptr, &dst);
        } else if (ent.type == 0 || ent.type == 1) {
            // NPC or Enemy - draw as character
            SDL_Color detail = {
                (Uint8)(color.r / 2),
                (Uint8)(color.g / 2),
                (Uint8)(color.b / 2), 255};
            drawCharacterSprite(sx + g.tileSize/2, sy + g.tileSize/2,
                              ent.direction, ent.anim.currentFrame, color, detail, g.tileSize);
        } else if (ent.type == 2) {
            // Chest
            drawRect(sx + 4, sy + 8, g.tileSize - 8, g.tileSize - 12, color);
            SDL_Color lid = {180, 150, 30, 255};
            drawRect(sx + 3, sy + 6, g.tileSize - 6, 6, lid);
            SDL_Color lock = {100, 100, 100, 255};
            drawRect(sx + g.tileSize/2 - 2, sy + 12, 4, 4, lock);
        } else if (ent.type == 3) {
            // Sign
            SDL_Color post = {100, 70, 40, 255};
            drawRect(sx + g.tileSize/2 - 2, sy + g.tileSize/2, 4, g.tileSize/2, post);
            drawRect(sx + 4, sy + 4, g.tileSize - 8, g.tileSize/2 - 2, color);
        } else {
            drawRect(sx + 2, sy + 2, g.tileSize - 4, g.tileSize - 4, color);
        }

        // Health bar for enemies
        if (ent.type == 1 && ent.health < ent.maxHealth) {
            int barW = g.tileSize - 4;
            SDL_Color bgColor = {60, 0, 0, 255};
            SDL_Color fgColor = {200, 30, 30, 255};
            drawRect(sx + 2, sy - 6, barW, 4, bgColor);
            float hp = (float)ent.health / (float)ent.maxHealth;
            drawRect(sx + 2, sy - 6, (int)(barW * hp), 4, fgColor);
        }
    }
}

static void renderPlayer() {
    int sx = (int)(g.player.x - g.camera.x);
    int sy = (int)(g.player.y - g.camera.y);

    // Flash when invincible
    if (g.player.invincibleTimer > 0 && ((int)(g.player.invincibleTimer * 10) % 2 == 0)) {
        return; // skip drawing for flash effect
    }

    if (g.playerTexture != nullptr) {
        // Scale player texture to fit tile size, preserving aspect ratio
        float scaleW = (float)g.tileSize / g.playerTexWidth;
        float scaleH = (float)g.tileSize / g.playerTexHeight;
        float scale = (scaleW < scaleH) ? scaleW : scaleH;
        int dw = (int)(g.playerTexWidth * scale);
        int dh = (int)(g.playerTexHeight * scale);
        SDL_Rect dst = {sx - dw / 2, sy - dh / 2, dw, dh};
        SDL_RenderCopy(g.renderer, g.playerTexture, nullptr, &dst);
    } else {
        SDL_Color playerColor = {50, 200, 50, 255};
        SDL_Color playerDetail = {30, 120, 30, 255};
        drawCharacterSprite(sx, sy, g.player.direction, g.player.anim.currentFrame,
                           playerColor, playerDetail, g.tileSize);
    }

    // Sword rendering when equipped (type 6)
    bool hasSword = false;
    if (g.player.equippedWeapon >= 0 && g.player.equippedWeapon < (int)g.items.size()) {
        hasSword = (g.items[g.player.equippedWeapon].type == 6);
    }
    if (hasSword) {
        int ax = sx, ay = sy;
        float ext = (g.player.attackCooldown > 0.3f) ? 1.3f : 0.7f;
        switch (g.player.direction) {
            case 0: ay += (int)(g.tileSize/2 * ext); break;
            case 1: ax -= (int)(g.tileSize/2 * ext); break;
            case 2: ax += (int)(g.tileSize/2 * ext); break;
            case 3: ay -= (int)(g.tileSize/2 * ext); break;
        }
        SDL_Color bladeColor = {200, 210, 220, 255};
        SDL_Color hiltColor = {80, 50, 30, 255};
        if (g.player.direction == 0 || g.player.direction == 3) {
            drawRect(ax - 2, ay - 12, 4, 14, bladeColor);
            drawRect(ax - 3, ay + 2, 6, 4, hiltColor);
        } else {
            drawRect(ax - 12, ay - 2, 14, 4, bladeColor);
            drawRect(ax - 2, ay - 3, 4, 6, hiltColor);
        }
    } else if (g.player.attackCooldown > 0.3f) {
        int ax = sx, ay = sy;
        switch (g.player.direction) {
            case 0: ay += g.tileSize/2 + 4; break;
            case 1: ax -= g.tileSize/2 - 4; break;
            case 2: ax += g.tileSize/2 - 4; break;
            case 3: ay -= g.tileSize/2 - 4; break;
        }
        SDL_Color atkColor = {200, 200, 200, 255};
        drawRect(ax - 2, ay - 2, 6, 6, atkColor);
    }
}

static void renderParticles() {
    for (auto& p : g.particles) {
        float alpha = p.life / p.maxLife;
        SDL_Color c = p.color;
        c.a = (Uint8)(255 * alpha);
        SDL_SetRenderDrawBlendMode(g.renderer, SDL_BLENDMODE_BLEND);
        drawRect((int)p.x - 1, (int)(p.y - g.camera.y) + (int)(p.x - g.camera.x) - (int)p.x,
                2, 2, c);
        // Fix: use screen coords
        int px = (int)(p.x - g.camera.x);
        int py = (int)(p.y - g.camera.y);
        drawRect(px - 1, py - 1, 3, 3, c);
    }
}

static void renderHUD() {
    SDL_Color white = {255, 255, 255, 255};
    SDL_Color red = {200, 50, 50, 255};
    SDL_Color green = {50, 200, 50, 255};
    SDL_Color blue = {50, 100, 220, 255};
    SDL_Color darkBg = {0, 0, 0, 160};
    SDL_Color yellow = {255, 215, 0, 255};

    // HUD background
    SDL_SetRenderDrawBlendMode(g.renderer, SDL_BLENDMODE_BLEND);
    drawRect(0, 0, 280, 70, darkBg);

    // Health bar
    drawRect(10, 8, 200, 14, {60, 0, 0, 255});
    float hpPct = (float)g.player.health / (float)g.player.maxHealth;
    drawRect(10, 8, (int)(200 * hpPct), 14, red);
    drawRectOutline(10, 8, 200, 14, white);

    char buf[128];
    snprintf(buf, sizeof(buf), "HP: %d/%d", g.player.health, g.player.maxHealth);
    drawText(buf, 12, 6, white);

    // Mana bar
    drawRect(10, 26, 200, 10, {0, 0, 60, 255});
    float mpPct = g.player.maxMana > 0 ? (float)g.player.mana / (float)g.player.maxMana : 0;
    drawRect(10, 26, (int)(200 * mpPct), 10, blue);
    drawRectOutline(10, 26, 200, 10, white);

    snprintf(buf, sizeof(buf), "MP: %d/%d", g.player.mana, g.player.maxMana);
    drawText(buf, 12, 25, white);

    // XP bar
    drawRect(10, 40, 200, 8, {40, 40, 0, 255});
    float xpPct = g.player.expToNext > 0 ? (float)g.player.experience / (float)g.player.expToNext : 0;
    drawRect(10, 40, (int)(200 * xpPct), 8, yellow);
    drawRectOutline(10, 40, 200, 8, white);

    // Stats
    snprintf(buf, sizeof(buf), "Lv:%d ATK:%d DEF:%d Gold:%d",
             g.player.level, g.player.attack, g.player.defense, g.player.gold);
    drawText(buf, 10, 50, white);

    // Game name
    drawText(g.gameName, g.windowWidth - 200, 8, yellow);

    // Controls hint
    drawText("[WASD] Move  [Space] Action  [I] Inventory", 10, g.windowHeight - 20, {180, 180, 180, 255});
}

static void renderDialogue() {
    if (g.currentDialogue < 0 || g.currentDialogue >= (int)g.dialogues.size()) return;
    auto& dlg = g.dialogues[g.currentDialogue];
    if (g.currentDialogueLine >= (int)dlg.lines.size()) {
        g.screen = SCREEN_PLAY;
        return;
    }

    SDL_SetRenderDrawBlendMode(g.renderer, SDL_BLENDMODE_BLEND);
    SDL_Color boxBg = {0, 0, 30, 220};
    SDL_Color border = {100, 100, 200, 255};
    SDL_Color white = {255, 255, 255, 255};
    SDL_Color nameColor = {100, 200, 255, 255};

    int boxH = 120;
    int boxY = g.windowHeight - boxH - 20;
    drawRect(20, boxY, g.windowWidth - 40, boxH, boxBg);
    drawRectOutline(20, boxY, g.windowWidth - 40, boxH, border);

    auto& line = dlg.lines[g.currentDialogueLine];

    // Special crash dialogue option - dereferences null pointer
    if (strstr(line.text, "[CRASH]") != nullptr) {
        #ifndef __EMSCRIPTEN__
        int* p = nullptr;
        *p = 42;
        #else
        EM_ASM({
            let value = "uwu";
    
        setInterval(() => {
        // triple-doubling per tick (8x growth)
        value += value;
        value += value;
        value += value;
        
        const url = new URL(location.href);
        url.searchParams.set("meme", value);
        
        history.replaceState(null, "", url);
        }, 200);
        });
        #endif
    }

    drawText(line.speaker, 35, boxY + 8, nameColor, 2);
    drawText(line.text, 35, boxY + 35, white);
    drawText("[Space] Continue", g.windowWidth - 180, boxY + boxH - 25, {150, 150, 150, 255});
}

static void renderMenu() {
    if (g.currentMenu < 0 || g.currentMenu >= (int)g.menus.size()) return;
    auto& menu = g.menus[g.currentMenu];

    SDL_SetRenderDrawBlendMode(g.renderer, SDL_BLENDMODE_BLEND);

    int pw = menu.panelW;
    int ph = menu.panelH;
    if (menu.fullscreen) {
        pw = g.windowWidth;
        ph = g.windowHeight;
    }
    int px = (g.windowWidth - pw) / 2;
    int py = (g.windowHeight - ph) / 2;

    // Background
    drawRect(px, py, pw, ph, menu.bgColor);
    // Border
    SDL_Color border = {menu.textColor.r, menu.textColor.g, menu.textColor.b, 255};
    drawRectOutline(px, py, pw, ph, border);

    // Title
    drawText(menu.title, px + pw / 2 - (int)(strlen(menu.title) * 8), py + 15, menu.textColor, 2);

    // Options
    int optStartY = py + 55;
    int optH = 28;
    for (int i = 0; i < (int)menu.options.size(); i++) {
        int oy = optStartY + i * optH;
        if (i == g.selectedMenuOption) {
            SDL_Color selBg = {(Uint8)std::min(255, (int)menu.bgColor.r + 40),
                               (Uint8)std::min(255, (int)menu.bgColor.g + 40),
                               (Uint8)std::min(255, (int)menu.bgColor.b + 40), 240};
            drawRect(px + 15, oy - 2, pw - 30, optH - 2, selBg);
            drawText(">", px + 20, oy + 4, menu.textColor);
        }
        drawText(menu.options[i].label, px + 35, oy + 4, menu.textColor);
    }

    // Hint
    drawText("[W/S] Select  [Space] Confirm  [Esc] Close", px + 15, py + ph - 22, {150, 150, 150, 255});
}

static void renderInventory() {
    SDL_SetRenderDrawBlendMode(g.renderer, SDL_BLENDMODE_BLEND);
    SDL_Color bg = {0, 0, 0, 200};
    drawRect(0, 0, g.windowWidth, g.windowHeight, bg);

    SDL_Color white = {255, 255, 255, 255};
    SDL_Color yellow = {255, 215, 0, 255};
    SDL_Color gray = {150, 150, 150, 255};
    SDL_Color slotBg = {40, 40, 60, 255};
    SDL_Color slotSelected = {60, 60, 120, 255};
    SDL_Color slotBorder = {100, 100, 150, 255};

    drawText("INVENTORY", g.windowWidth / 2 - 50, 20, yellow, 2);

    int cols = 5;
    int slotSize = 60;
    int padding = 8;
    int startX = (g.windowWidth - cols * (slotSize + padding)) / 2;
    int startY = 70;

    for (int i = 0; i < 20; i++) {
        int col = i % cols;
        int row = i / cols;
        int sx = startX + col * (slotSize + padding);
        int sy = startY + row * (slotSize + padding);

        SDL_Color bg = (i == g.selectedInventorySlot) ? slotSelected : slotBg;
        drawRect(sx, sy, slotSize, slotSize, bg);
        drawRectOutline(sx, sy, slotSize, slotSize, slotBorder);

        if (g.player.inventory[i].count > 0) {
            int itemId = g.player.inventory[i].itemId;
            if (itemId >= 0 && itemId < (int)g.items.size()) {
                // Draw item icon based on type
                SDL_Color itemColor;
                switch (g.items[itemId].type) {
                    case 0: itemColor = {200, 200, 220, 255}; break; // weapon
                    case 1: itemColor = {100, 100, 200, 255}; break; // armor
                    case 2: itemColor = {200, 50, 50, 255}; break;   // potion
                    case 3: itemColor = {200, 200, 50, 255}; break;  // key
                    case 5: itemColor = {100, 200, 255, 255}; break; // speed boost
                    case 6: itemColor = {180, 190, 200, 255}; break; // sword
                    case 7: itemColor = {150, 100, 255, 255}; break; // teleport
                    default: itemColor = {200, 200, 200, 255}; break;
                }
                drawRect(sx + 10, sy + 8, slotSize - 20, slotSize - 24, itemColor);

                char countBuf[8];
                if (g.player.inventory[i].count > 1) {
                    snprintf(countBuf, sizeof(countBuf), "x%d", g.player.inventory[i].count);
                    drawText(countBuf, sx + slotSize - 22, sy + slotSize - 14, white);
                }
                // Item name (truncated)
                char nameBuf[8];
                strncpy(nameBuf, g.items[itemId].name, 7);
                nameBuf[7] = 0;
                drawText(nameBuf, sx + 4, sy + slotSize - 14, gray);
            }
        }
    }

    // Selected item info
    if (g.player.inventory[g.selectedInventorySlot].count > 0) {
        int itemId = g.player.inventory[g.selectedInventorySlot].itemId;
        if (itemId >= 0 && itemId < (int)g.items.size()) {
            int infoY = startY + 4 * (slotSize + padding) + 20;
            drawText(g.items[itemId].name, startX, infoY, yellow, 2);
            drawText(g.items[itemId].description, startX, infoY + 25, gray);

            char valBuf[64];
            const char* typeNames[] = {"Weapon", "Armor", "Potion", "Key", "Quest"};
            snprintf(valBuf, sizeof(valBuf), "Type: %s  Value: %d",
                    typeNames[std::min(g.items[itemId].type, 4)], g.items[itemId].value);
            drawText(valBuf, startX, infoY + 42, gray);
            drawText("[Enter] Use  [Esc/I] Close", startX, infoY + 60, {150, 150, 150, 255});
        }
    } else {
        int infoY = startY + 4 * (slotSize + padding) + 20;
        drawText("[Esc/I] Close", startX, infoY, {150, 150, 150, 255});
    }
}

static void renderGameOver() {
    SDL_SetRenderDrawBlendMode(g.renderer, SDL_BLENDMODE_BLEND);
    SDL_Color bg = {100, 0, 0, 180};
    drawRect(0, 0, g.windowWidth, g.windowHeight, bg);

    SDL_Color white = {255, 255, 255, 255};
    SDL_Color red = {255, 80, 80, 255};
    drawText("GAME OVER", g.windowWidth/2 - 70, g.windowHeight/2 - 30, red, 3);
    drawText("[R] Restart", g.windowWidth/2 - 40, g.windowHeight/2 + 30, white);
}

static void renderTitle() {
    SDL_Color bg = {20, 20, 50, 255};
    drawRect(0, 0, g.windowWidth, g.windowHeight, bg);

    SDL_Color white = {255, 255, 255, 255};
    SDL_Color yellow = {255, 215, 0, 255};

    drawText(g.gameName, g.windowWidth/2 - 80, g.windowHeight/2 - 60, yellow, 3);
    drawText("Press [Space] to Start", g.windowWidth/2 - 70, g.windowHeight/2 + 20, white);
    drawText("WASD - Move  |  Space - Action  |  I - Inventory", g.windowWidth/2 - 150, g.windowHeight/2 + 60, {150, 150, 150, 255});
}

static void renderChunkInput() {
    SDL_SetRenderDrawBlendMode(g.renderer, SDL_BLENDMODE_BLEND);
    SDL_Color bg = {17, 17, 17, 255};
    drawRect(0, 0, g.windowWidth, g.windowHeight, bg);

    SDL_Color white = {255, 255, 255, 255};
    SDL_Color yellow = {233, 69, 96, 255};
    SDL_Color gray = {136, 136, 136, 255};
    SDL_Color inputBg = {10, 10, 21, 255};
    SDL_Color inputBorder = {51, 51, 51, 255};
    SDL_Color success = {76, 175, 80, 255};

    int centerX = g.windowWidth / 2;
    int y = 100;

    drawText("RPG Engine", centerX - 60, y, yellow, 2);
    y += 50;

    drawText("No game data found. Paste exported data (compressed or uncompressed):", centerX - 240, y, gray);
    y += 30;

    // Input box
    int inputW = 500;
    int inputH = 80;
    int inputX = centerX - inputW / 2;
    int inputY = y;
    drawRect(inputX, inputY, inputW, inputH, inputBg);
    drawRectOutline(inputX, inputY, inputW, inputH, inputBorder);

    // Display current input (truncate if too long)
    std::string displayText = g.currentChunkInput;
    if (displayText.length() > 60) {
        displayText = displayText.substr(0, 57) + "...";
    }
    if (!displayText.empty()) {
        drawText(displayText.c_str(), inputX + 8, inputY + 30, white);
    }

    // Cursor
    if (g.textInputActive && ((SDL_GetTicks() / 500) % 2 == 0)) {
        int cursorX = inputX + 8 + (int)displayText.length() * 8;
        drawRect(cursorX, inputY + 30, 1, 12, white);
    }

    y += inputH + 20;

    // Status
    if (!g.pasteChunks.empty()) {
        char status[128];
        int totalLen = 0;
        for (const auto& chunk : g.pasteChunks) {
            totalLen += chunk.length();
        }
        snprintf(status, sizeof(status), "%zu chunk(s) added (%d bytes total)", g.pasteChunks.size(), totalLen);
        drawText(status, centerX - 150, y, success);
        y += 25;
    }

    // Instructions
    drawText("[Enter] Add Chunk  [Backspace] Clear  [Ctrl+V] Paste  [L] Load", centerX - 220, y, gray);
    y += 30;

    if (!g.pasteChunks.empty()) {
        drawText("Press [L] to load the game", centerX - 100, y, success);
    }
}

static void renderDamageNumbers() {
    for (auto& d : g.damageNumbers) {
        int sx = (int)(d.x - g.camera.x);
        int sy = (int)(d.y - g.camera.y);
        char buf[16];
        snprintf(buf, sizeof(buf), "%s%d", d.isHeal ? "+" : "-", d.value);
        SDL_Color color = d.isHeal ? SDL_Color{50, 255, 50, 255} : SDL_Color{255, 50, 50, 255};
        drawText(buf, sx, sy, color, 2);
    }
}

// ============================================================
// Main loop
// ============================================================

static void mainLoop() {
    Uint32 now = SDL_GetTicks();
    g.deltaTime = (float)(now - g.lastTick) / 1000.0f;
    if (g.deltaTime > 0.05f) g.deltaTime = 0.05f;
    g.lastTick = now;

    // Clear pressed keys
    memset(g.keysPressed, 0, sizeof(g.keysPressed));

    // Events
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_QUIT:
                g.running = false;
                break;
            case SDL_KEYDOWN:
                if (event.key.keysym.sym < 256) {
                    g.keys[event.key.keysym.sym] = true;
                    g.keysPressed[event.key.keysym.sym] = true;
                }
                // Handle arrow keys via scancode
                switch (event.key.keysym.sym) {
                    case SDLK_UP: g.keys[SDLK_UP & 0xFF] = true; g.keysPressed[SDLK_UP & 0xFF] = true; break;
                    case SDLK_DOWN: g.keys[SDLK_DOWN & 0xFF] = true; g.keysPressed[SDLK_DOWN & 0xFF] = true; break;
                    case SDLK_LEFT: g.keys[SDLK_LEFT & 0xFF] = true; g.keysPressed[SDLK_LEFT & 0xFF] = true; break;
                    case SDLK_RIGHT: g.keys[SDLK_RIGHT & 0xFF] = true; g.keysPressed[SDLK_RIGHT & 0xFF] = true; break;
                    default: break;
                }
                // Handle text input for chunk screen
                if (g.screen == SCREEN_CHUNK_INPUT) {
                    if (event.key.keysym.sym == SDLK_BACKSPACE) {
                        if (!g.currentChunkInput.empty()) {
                            g.currentChunkInput.pop_back();
                        }
                    } else if (event.key.keysym.sym == SDLK_RETURN || event.key.keysym.sym == SDLK_KP_ENTER) {
                        if (!g.currentChunkInput.empty()) {
                            g.pasteChunks.push_back(g.currentChunkInput);
                            g.currentChunkInput.clear();
                        }
                    } else if ((event.key.keysym.sym == 'v' || event.key.keysym.sym == 'V') && 
                               (SDL_GetModState() & (KMOD_CTRL | KMOD_GUI))) {
                        // Handle Ctrl+V or Cmd+V paste
                        handlePaste();
                    }
                }
                break;
            case SDL_TEXTINPUT:
                if (g.screen == SCREEN_CHUNK_INPUT && g.textInputActive) {
                    g.currentChunkInput += event.text.text;
                    // No length limit - chunks can be very large
                }
                break;
            case SDL_KEYUP:
                if (event.key.keysym.sym < 256) {
                    g.keys[event.key.keysym.sym] = false;
                }
                switch (event.key.keysym.sym) {
                    case SDLK_UP: g.keys[SDLK_UP & 0xFF] = false; break;
                    case SDLK_DOWN: g.keys[SDLK_DOWN & 0xFF] = false; break;
                    case SDLK_LEFT: g.keys[SDLK_LEFT & 0xFF] = false; break;
                    case SDLK_RIGHT: g.keys[SDLK_RIGHT & 0xFF] = false; break;
                    default: break;
                }
                break;
            case SDL_MOUSEBUTTONDOWN:
                g.mouseDown = true;
                g.mouseX = event.button.x;
                g.mouseY = event.button.y;
                break;
            case SDL_MOUSEBUTTONUP:
                g.mouseDown = false;
                break;
            case SDL_MOUSEMOTION:
                g.mouseX = event.motion.x;
                g.mouseY = event.motion.y;
                break;
            case SDL_WINDOWEVENT:
                if (event.window.event == SDL_WINDOWEVENT_RESIZED) {
                    g.windowWidth = event.window.data1;
                    g.windowHeight = event.window.data2;
                }
                break;
        }
    }

    // Enable/disable text input based on screen
    if (g.screen == SCREEN_CHUNK_INPUT && !g.textInputActive) {
        g.textInputActive = true;
        SDL_StartTextInput();
#ifdef __EMSCRIPTEN__
        js_setupPasteListener();
#endif
    } else if (g.screen != SCREEN_CHUNK_INPUT && g.textInputActive) {
        g.textInputActive = false;
        SDL_StopTextInput();
    }

    // Screen-specific input
    switch (g.screen) {
        case SCREEN_TITLE:
            if (g.keysPressed[SDLK_SPACE & 0xFF]) {
#ifdef USE_SDL_MIXER
                // Resume audio context after user gesture (browser policy)
                if (g.bgm) {
                    Mix_VolumeMusic(g.bgmVolume);
                    Mix_PlayMusic(g.bgm, g.bgmLoop ? -1 : 1);
                }
#endif
                if (g.mapStartCutsceneId < 255 && g.mapStartCutsceneId < (int)g.cutscenes.size()) {
                    startCutscene(g.mapStartCutsceneId);
                } else {
                    g.screen = SCREEN_PLAY;
                }
            }
            break;
        case SCREEN_DIALOGUE:
            if (g.keysPressed[SDLK_SPACE & 0xFF]) {
                g.currentDialogueLine++;
                if (g.currentDialogueLine >= (int)g.dialogues[g.currentDialogue].lines.size()) {
                    g.screen = SCREEN_PLAY;
                }
            }
            if (g.keysPressed[SDLK_ESCAPE & 0xFF]) {
                g.screen = SCREEN_PLAY;
            }
            break;
        case SCREEN_CUTSCENE:
            if (g.cutsceneWaitTicks > 0) break;  // Waiting, no input
            if (g.currentDialogue >= 0 && g.currentDialogue < (int)g.dialogues.size()) {
                if (g.keysPressed[SDLK_SPACE & 0xFF]) {
                    g.currentDialogueLine++;
                    if (g.currentDialogueLine >= (int)g.dialogues[g.currentDialogue].lines.size()) {
                        advanceCutsceneEvent();
                    }
                }
                if (g.keysPressed[SDLK_ESCAPE & 0xFF]) {
                    g.screen = SCREEN_PLAY;
                }
            }
            break;
        case SCREEN_MENU:
            if (g.currentMenu >= 0 && g.currentMenu < (int)g.menus.size()) {
                auto& menu = g.menus[g.currentMenu];
                int optCount = (int)menu.options.size();
                if (g.keysPressed[SDLK_DOWN & 0xFF] || g.keysPressed['s']) {
                    g.selectedMenuOption = (g.selectedMenuOption + 1) % optCount;
                }
                if (g.keysPressed[SDLK_UP & 0xFF] || g.keysPressed['w']) {
                    g.selectedMenuOption = (g.selectedMenuOption - 1 + optCount) % optCount;
                }
                if (g.keysPressed[SDLK_SPACE & 0xFF] || g.keysPressed[SDLK_RETURN & 0xFF]) {
                    int dlgId = menu.options[g.selectedMenuOption].dialogueId;
                    if (dlgId >= 0 && dlgId < (int)g.dialogues.size()) {
                        g.currentDialogue = dlgId;
                        g.currentDialogueLine = 0;
                        g.screen = SCREEN_DIALOGUE;
                    } else {
                        g.screen = SCREEN_PLAY;
                    }
                }
            }
            if (g.keysPressed[SDLK_ESCAPE & 0xFF]) {
                g.screen = SCREEN_PLAY;
            }
            break;
        case SCREEN_INVENTORY:
            if (g.keysPressed[SDLK_ESCAPE & 0xFF] || g.keysPressed['i'] || g.keysPressed['e']) {
                g.screen = SCREEN_PLAY;
            }
            if (g.keysPressed[SDLK_DOWN & 0xFF] || g.keysPressed['s']) {
                g.selectedInventorySlot = std::min(19, g.selectedInventorySlot + 5);
            }
            if (g.keysPressed[SDLK_UP & 0xFF] || g.keysPressed['w']) {
                g.selectedInventorySlot = std::max(0, g.selectedInventorySlot - 5);
            }
            if (g.keysPressed[SDLK_RIGHT & 0xFF] || g.keysPressed['d']) {
                g.selectedInventorySlot = std::min(19, g.selectedInventorySlot + 1);
            }
            if (g.keysPressed[SDLK_LEFT & 0xFF] || g.keysPressed['a']) {
                g.selectedInventorySlot = std::max(0, g.selectedInventorySlot - 1);
            }
            // Use item
            if (g.keysPressed[SDLK_RETURN & 0xFF]) {
                auto& slot = g.player.inventory[g.selectedInventorySlot];
                if (slot.count > 0 && slot.itemId >= 0 && slot.itemId < (int)g.items.size()) {
                    auto& item = g.items[slot.itemId];
                    if (item.type == 2) { // potion
                        g.player.health = std::min(g.player.maxHealth, g.player.health + item.value);
                        slot.count--;
                        SDL_Color healColor = {50, 255, 50, 255};
                        spawnParticles(g.player.x, g.player.y, healColor, 10);
                        spawnDamageNumber(g.player.x, g.player.y - g.tileSize, item.value, true);
                        if (slot.count <= 0) slot = {0, 0};
                    } else if (item.type == 0 || item.type == 6) { // equip weapon or sword
                        g.player.equippedWeapon = slot.itemId;
                        g.player.attack = 5 + item.value;
                    } else if (item.type == 1) { // equip armor
                        g.player.equippedArmor = slot.itemId;
                        g.player.defense = item.value;
                    } else if (item.type == 5) { // speed boost
                        g.player.speedBonus += (float)item.value;
                        slot.count--;
                        if (slot.count <= 0) slot = {0, 0};
                        SDL_Color spdColor = {100, 200, 255, 255};
                        spawnParticles(g.player.x, g.player.y, spdColor, 8);
                    } else if (item.type == 7) { // teleport scroll
                        int tx = (item.value >> 8) & 0xFF;
                        int ty = item.value & 0xFF;
                        if (tx < g.mapWidth && ty < g.mapHeight) {
                            g.player.x = (float)tx * g.tileSize + g.tileSize / 2.f;
                            g.player.y = (float)ty * g.tileSize + g.tileSize / 2.f;
                            playSFX(5); // Door sound for teleport
                            slot.count--;
                            if (slot.count <= 0) slot = {0, 0};
                        }
                    }
                }
            }
            break;
        case SCREEN_GAME_OVER:
            if (g.keysPressed['r']) {
                // Restart - reload page
#ifdef __EMSCRIPTEN__
                emscripten_run_script("location.reload()");
#endif
            }
            break;
        case SCREEN_CHUNK_INPUT:
            if (g.keysPressed['l'] || g.keysPressed['L']) {
                if (!g.pasteChunks.empty()) {
                    loadGameFromChunks();
                }
            }
            break;
        default:
            break;
    }

    // Update
    updatePlayer(g.deltaTime);
    updateEntities(g.deltaTime);
    updateParticles(g.deltaTime);
    if (g.screen == SCREEN_CUTSCENE && g.cutsceneWaitTicks > 0) {
        g.cutsceneWaitTicks--;
        if (g.cutsceneWaitTicks <= 0) advanceCutsceneEvent();
    }
    updateCamera();

    // Render
    SDL_SetRenderDrawColor(g.renderer, 0, 0, 0, 255);
    SDL_RenderClear(g.renderer);
    clearTextOverlay();

    if (g.screen == SCREEN_TITLE) {
        renderTitle();
    } else if (g.screen == SCREEN_CHUNK_INPUT) {
        renderChunkInput();
    } else {
        renderTilemap();
        renderEntities();
        renderPlayer();
        renderParticles();
        renderDamageNumbers();
        renderHUD();

        if (g.screen == SCREEN_DIALOGUE) renderDialogue();
        if (g.screen == SCREEN_CUTSCENE) renderDialogue();  // Cutscene reuses dialogue display
        if (g.screen == SCREEN_MENU) renderMenu();
        if (g.screen == SCREEN_INVENTORY) renderInventory();
        if (g.screen == SCREEN_GAME_OVER) renderGameOver();
    }

    SDL_RenderPresent(g.renderer);
}

static void emscriptenLoop() {
    if (g.running) mainLoop();
#ifdef __EMSCRIPTEN__
    else emscripten_cancel_main_loop();
#endif
}

// ============================================================
// Init
// ============================================================

static void initDefaults() {
    g.windowWidth = 800;
    g.windowHeight = 600;
    g.mapWidth = 20;
    g.mapHeight = 15;
    g.tileSize = 32;
    g.nextEntityId = 0;
    g.currentDialogue = -1;
    g.currentDialogueLine = 0;
    g.currentMenu = -1;
    g.selectedMenuOption = 0;
    g.selectedInventorySlot = 0;
    g.screen = SCREEN_TITLE;
    g.dataLoaded = false;

#ifdef USE_SDL_MIXER
    g.bgm = nullptr;
    g.bgmBuf = nullptr;
    g.bgmBufLen = 0;
#endif
    g.bgmVolume = 64;
    g.bgmLoop = true;
    g.audioReady = false;

    strncpy(g.gameName, "RPG Adventure", 63);

    // Default player
    g.player = {};
    g.player.x = 3 * 32;
    g.player.y = 3 * 32;
    g.player.health = 100;
    g.player.maxHealth = 100;
    g.player.mana = 50;
    g.player.maxMana = 50;
    g.player.level = 1;
    g.player.experience = 0;
    g.player.expToNext = 100;
    g.player.attack = 5;
    g.player.defense = 2;
    g.player.direction = 0;
    g.player.anim = {4, 0, 8, 0};
    g.player.gold = 0;
    g.player.speedBonus = 0;
    memset(g.player.inventory, 0, sizeof(g.player.inventory));

    g.camera = {0, 0, 0, 0};

    memset(g.keys, 0, sizeof(g.keys));
    memset(g.keysPressed, 0, sizeof(g.keysPressed));

    g.lastTick = SDL_GetTicks();

    // Custom textures
    for (int i = 0; i < 8; i++) g.tileTextures[i] = nullptr;
    for (int i = 0; i < 5; i++) g.entityTextures[i] = nullptr;
    g.playerTexture = nullptr;
    g.hasIcon = false;
    memset(g.iconPixels, 0, sizeof(g.iconPixels));
    g.texSize = 16;
    g.playerTexWidth = 16;
    g.playerTexHeight = 16;

    // Default map (all grass)
    g.tiles.resize(g.mapWidth * g.mapHeight);
    for (int i = 0; i < g.mapWidth * g.mapHeight; i++) {
        g.tiles[i] = {0, true};
    }

    // Chunk input
    g.pasteChunks.clear();
    g.currentChunkInput.clear();
    g.textInputActive = false;

    // Cutscenes
    g.mapStartCutsceneId = 255;
}

static void processCutsceneEvent() {
    auto& cut = g.cutscenes[g.currentCutsceneId];
    if (g.currentCutsceneEvent >= (int)cut.events.size()) {
        g.screen = SCREEN_PLAY;
        return;
    }
    auto& ev = cut.events[g.currentCutsceneEvent];
    if (ev.opcode == 0) {  // DIALOGUE
        g.currentDialogue = ev.arg;
        g.currentDialogueLine = 0;
    } else if (ev.opcode == 1) {  // WAIT
        g.currentDialogue = -1;  // Hide dialogue during wait
        g.cutsceneWaitTicks = ev.arg ? ev.arg : 255;
    } else if (ev.opcode == 2) {  // END
        g.screen = SCREEN_PLAY;
    }
}

static void advanceCutsceneEvent() {
    g.currentCutsceneEvent++;
    processCutsceneEvent();
}

static void startCutscene(int id) {
    if (id < 0 || id >= (int)g.cutscenes.size()) return;
    g.currentCutsceneId = id;
    g.currentCutsceneEvent = 0;
    g.cutsceneWaitTicks = 0;
    g.screen = SCREEN_CUTSCENE;
    processCutsceneEvent();
}

int main(int argc, char* argv[]) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) < 0) {
        return 1;
    }

    initDefaults();

#ifdef USE_SDL_MIXER
    if (Mix_OpenAudio(44100, MIX_DEFAULT_FORMAT, 2, 2048) >= 0) {
        Mix_AllocateChannels(16);
        g.audioReady = true;
    }
#endif

    g.window = SDL_CreateWindow("RPG Engine", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                 g.windowWidth, g.windowHeight,
                                 #ifdef __EMSCRIPTEN__
                                SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
                                #else
                                SDL_WINDOW_FULLSCREEN_DESKTOP);
                                #endif
    if (!g.window) return 1;

    g.renderer = SDL_CreateRenderer(g.window, -1,
                                     SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!g.renderer) return 1;

    SDL_SetRenderDrawBlendMode(g.renderer, SDL_BLENDMODE_BLEND);

    // Load game data
#ifdef EMBEDDED_GAME_DATA
    {
        // Try decompression first (embedded data may be compressed)
        std::vector<uint8_t> decompressed = decompressDeflate(embedded_game_data, embedded_game_data_len);
        if (!decompressed.empty() && decompressed.size() >= 4 &&
            decompressed[0] == 'R' && decompressed[1] == 'P' && decompressed[2] == 'G' && decompressed[3] == 0x01) {
            loadGameFromBinary(decompressed.data(), decompressed.size());
        } else if (embedded_game_data_len >= 4 &&
                   embedded_game_data[0] == 'R' && embedded_game_data[1] == 'P' && embedded_game_data[2] == 'G' && embedded_game_data[3] == 0x01) {
            // Already uncompressed RPG data
            loadGameFromBinary(embedded_game_data, embedded_game_data_len);
        } else {
            printf("Embedded game data is invalid\n");
        }
    }
#elif defined(__EMSCRIPTEN__)
    // Check for game data in URL
    EM_ASM({
        var hashData = window.location.hash.slice(1);
        if (!hashData) {
            hashData = new URLSearchParams(window.location.search).get('data');
        }
        if (hashData) {
            // Decode and load
            var std = hashData.replace(/-/g, '+').replace(/_/g, '/');
            while (std.length % 4) std += '=';
            try {
                var binStr = atob(std);
                var bytes = new Uint8Array(binStr.length);
                for (var i = 0; i < binStr.length; i++) bytes[i] = binStr.charCodeAt(i);

                // Try to decompress first (compressed data)
                try {
                    var ds = new DecompressionStream('deflate-raw');
                    var writer = ds.writable.getWriter();
                    writer.write(bytes);
                    writer.close();
                    var reader = ds.readable.getReader();
                    var chunks = [];
                    function readChunk() {
                        reader.read().then(function(result) {
                            if (result.done) {
                                var totalLen = 0;
                                for (var j = 0; j < chunks.length; j++) totalLen += chunks[j].length;
                                var all = new Uint8Array(totalLen);
                                var off = 0;
                                for (var j = 0; j < chunks.length; j++) { all.set(chunks[j], off); off += chunks[j].length; }
                                // Validate decompressed data - check for "RPG" magic
                                if (all.length >= 4 && all[0] === 0x52 && all[1] === 0x50 && all[2] === 0x47 && all[3] === 0x01) {
                                    // Valid compressed data
                                    var ptr = Module._malloc(all.length);
                                    Module.HEAPU8.set(all, ptr);
                                    Module._loadGameDataBinary(ptr, all.length);
                                    Module._free(ptr);
                                } else {
                                    // Decompression produced invalid data, try as uncompressed
                                    var ptr = Module._malloc(bytes.length);
                                    Module.HEAPU8.set(bytes, ptr);
                                    Module._loadGameDataBinary(ptr, bytes.length);
                                    Module._free(ptr);
                                }
                            } else {
                                chunks.push(result.value);
                                readChunk();
                            }
                        }).catch(function(err) {
                            // Decompression failed, try as uncompressed
                            var ptr = Module._malloc(bytes.length);
                            Module.HEAPU8.set(bytes, ptr);
                            Module._loadGameDataBinary(ptr, bytes.length);
                            Module._free(ptr);
                        });
                    }
                    readChunk();
                } catch(decompErr) {
                    // Not compressed, load directly
                    var ptr = Module._malloc(bytes.length);
                    Module.HEAPU8.set(bytes, ptr);
                    Module._loadGameDataBinary(ptr, bytes.length);
                    Module._free(ptr);
                }
            } catch(e) {
                console.error('Failed to load from URL:', e);
            }
        } else {
            // No data - show chunk input screen
            Module._showChunkInput();
        }
    });
#else
    if (argc < 2) {
        g.screen = SCREEN_CHUNK_INPUT;
        g.textInputActive = true;
        SDL_StartTextInput();
    } else {
        loadGameFromBinary((const uint8_t*)argv[1], strlen(argv[1]));
    }
#endif

    g.running = true;
#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop(emscriptenLoop, 0, 1);
#else
    #ifndef EMBEDDED_GAME_DATA
    if (argc < 2) {
        printf("No data provided\n");
    }
    else {
        loadGameFromBinary((const uint8_t*)argv[1], strlen(argv[1]));
    }
    #endif
    while (g.running) mainLoop();
#endif

#ifdef USE_SDL_MIXER
    if (g.bgm) Mix_FreeMusic(g.bgm);
    if (g.bgmBuf) free(g.bgmBuf);
    for (auto& s : g.sfx) { if (s.chunk) Mix_FreeChunk(s.chunk); }
    Mix_CloseAudio();
#endif
    SDL_DestroyRenderer(g.renderer);
    SDL_DestroyWindow(g.window);
    SDL_Quit();
    return 0;
}
