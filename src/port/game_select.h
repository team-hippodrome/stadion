// The two games in the program: the western one (US Rev 2 code, for every western ROM) and the Japanese one
// (cmake/JapaneseGame.cmake). They define the same names, the Japanese one's with _cp2j at the end, and call the same
// port services. What those services use of the running game goes through gPortGame, which Port::SelectRomVersion
// points at the game the loaded ROM needs.
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct PortMemoryMap { // game/src/memmap.h: MemoryMap
    uintptr_t vaddr;
    size_t size;
};

typedef struct PortGame {
    void (*Main)(void); // game/src/main.c: starts libultra and the idle thread
    void (*Init)(void); // what the port fills in before Main, or NULL

    // memmap.c, memory.c, jpeg_stream.c
    struct PortMemoryMap* segments;  // [16]
    struct PortMemoryMap* fragments; // [240]
    uintptr_t (*GetSegmentVaddr)(uintptr_t mask);
    uintptr_t (*GetFragmentVaddr)(void* addr);
    size_t (*PoolBlockSize)(void* data);
    int (*VIsRaw)(const void* p);
    void* (*VResolve)(uintptr_t addr);

    int (*FontHasGlyph)(uint16_t code); // graphics_textures.c

    // the GB Tower's emulator context and sound (gb_tower_emulator_7F9A0.c, gb_tower_emulator_86CB0.c)
    const size_t* gbEmuOffsets; // [11]
    void (*QueueApuWrite)(uint16_t reg, uint8_t value, uint16_t time);
    uint8_t (*ReadGbIoRegister)(uint16_t reg);

    void (*HealBellMix)(int16_t* samples, int frames, int rate); // enhancements/heal_bell.c

    // the battle cross-check (xcheck.cpp)
    void (*GuRandomSeed)(unsigned int seed);
    unsigned int* particleFrameCounter; // particle_math: free-running effect frame counter
    unsigned short* sceneFrameCounter;  // geo_render: D_8006F084 (GeoRender_AdvanceFrameCounter)
    short* modelTextureCounter;         // battle_hud: D_800AF7AE, one per Pokemon model drawn
} PortGame;

extern const PortGame* gPortGame;

#ifdef __cplusplus
}

namespace Port {
void SelectGame(bool japanese);
}
#endif
