// See game_select.h.
#include "game_select.h"
#include "StadionPort.h"

// clang-format off
#define GAME_NAMES(X)                                                              \
    extern "C" {                                                                   \
    void X(Main)(void);                                                            \
    extern PortMemoryMap X(gSegments)[16];                                         \
    extern PortMemoryMap X(gFragments)[240];                                       \
    uintptr_t X(Memmap_GetSegmentVaddr)(uintptr_t mask);                           \
    uintptr_t X(Memmap_GetFragmentVaddr)(void* addr);                              \
    size_t X(Port_PoolBlockSize)(void* data);                                      \
    int X(Port_VIsRaw)(const void* p);                                             \
    void* X(Port_VResolve)(uintptr_t addr);                                        \
    int X(Port_FontHasGlyph)(uint16_t code);                                       \
    extern const size_t X(Port_GbEmuOffsets)[11];                                  \
    void X(GbApu_QueueRegisterWrite)(uint16_t reg, uint8_t value, uint16_t time);  \
    uint8_t X(GbMem_ReadIoRegister)(uint16_t reg);                                 \
    void X(PortEnh_HealBellMix)(int16_t* samples, int frames, int rate);           \
    void X(Port_GuRandomSeed)(unsigned int seed);                                  \
    extern unsigned int X(sParticleFrameCounter);                                  \
    extern unsigned short X(D_8006F084);                                           \
    extern short X(D_800AF7AE);                                                    \
    }

#define GAME(X, init)                                                              \
    { X(Main), init, X(gSegments), X(gFragments), X(Memmap_GetSegmentVaddr),       \
      X(Memmap_GetFragmentVaddr), X(Port_PoolBlockSize), X(Port_VIsRaw),           \
      X(Port_VResolve), X(Port_FontHasGlyph), X(Port_GbEmuOffsets),                \
      X(GbApu_QueueRegisterWrite), X(GbMem_ReadIoRegister),                        \
      X(PortEnh_HealBellMix), X(Port_GuRandomSeed),                                \
      &X(sParticleFrameCounter), &X(D_8006F084), &X(D_800AF7AE) }
// clang-format on

#define WESTERN(name) name
#define JAPANESE(name) name##_cp2j

GAME_NAMES(WESTERN)
static const PortGame kWestern = GAME(WESTERN, nullptr);

#if defined(PORT_JAPANESE_GAME)
GAME_NAMES(JAPANESE)
extern "C" void Port_JpGbDataInit_cp2j(void);
static const PortGame kJapanese = GAME(JAPANESE, Port_JpGbDataInit_cp2j);
#else
#define kJapanese kWestern // (rom_check.cpp accepts no Japanese ROM then)
#endif

extern "C" const PortGame* gPortGame = &kWestern;

void Port::SelectGame(bool japanese) {
    gPortGame = japanese ? &kJapanese : &kWestern;
}
