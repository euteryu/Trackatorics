#pragma once
// Host-side stub of <nds.h> — just enough to compile the DS drawing code
// (ds_gfx.cpp / ds_views.cpp) on desktop and render into fake VRAM.
#include <cstdint>

typedef std::uint8_t u8;
typedef std::uint16_t u16;
typedef std::uint32_t u32;
typedef std::uint64_t u64;

#define RGB15(r, g, b) ((u16)((r) | ((g) << 5) | ((b) << 10)))
#define BIT(n) (1 << (n))

enum { MODE_5_2D = 0, VRAM_A_MAIN_BG = 0, VRAM_C_SUB_BG = 0 };
enum { BgType_Bmp16 = 0, BgType_Bmp8 = 1, BgType_Text4bpp = 2 };
enum { BgSize_B16_256x256 = 0, BgSize_B8_256x256 = 1, BgSize_T_256x256 = 2 };

inline u16 FAKE_MAIN_VRAM[256 * 256];
inline u16 FAKE_SUB_VRAM[256 * 256 / 2];
inline u16 BG_PALETTE_SUB[256];

inline void videoSetMode(int) {}
inline void videoSetModeSub(int) {}
inline void vramSetBankA(int) {}
inline void vramSetBankC(int) {}
inline void lcdMainOnBottom() {}
inline int bgInit(int, int, int, int, int) { return 3; }
inline int bgInitSub(int, int, int, int, int) { return 103; }
inline u16* bgGetGfxPtr(int id) { return id < 100 ? FAKE_MAIN_VRAM : FAKE_SUB_VRAM; }
inline void* consoleInit(void*, int, int, int, int, int, bool, bool) { return nullptr; }
inline void consoleClear() {}
