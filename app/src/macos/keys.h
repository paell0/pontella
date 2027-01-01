#pragma once
#include <array>
#include <cstdint>

namespace Mac {
// Physical macOS key to evdev. The receiving computer chooses the keyboard layout.
constexpr std::array<uint16_t, 128> keys{
    30, 31, 32, 33, 35, 34, 44, 45, 46, 47, 86, 48, 16, 17, 18, 19,  // 00
    21, 20,  2,  3,  4,  5,  7,  6, 13, 10,  8, 12,  9, 11, 27, 24,  // 10
    22, 26, 23, 25, 28, 38, 36, 40, 37, 39, 43, 51, 53, 49, 50, 52,  // 20
    15, 57, 41, 14,  0,  1,126,125, 42, 58, 56, 29, 54,100, 97,  0,  // 30
   183, 83,  0, 55,  0, 78,  0, 69,115,114,113, 98, 96,  0, 74,184,  // 40
   185,117, 82, 79, 80, 81, 75, 76, 77, 71,186, 72, 73,124, 89,121,  // 50
    63, 64, 65, 61, 66, 67,  0, 87,  0, 99,  0, 70,  0, 68,  0, 88,  // 60
     0,119,110,102,104,111, 62,107, 60,109, 59,105,106,108,103,  0   // 70
};
// On European (ISO) keyboards, macOS swaps the codes of the key left of 1 and the one next to left Shift
constexpr int isoCode(int code, bool iso) { return iso && (code == 10 || code == 50) ? 60 - code : code; }
constexpr int macKey(uint16_t evdev, bool iso = false)
{
    if (evdev) for (int i = 0; i < int(keys.size()); ++i) if (keys[i] == evdev) return isoCode(i, iso);
    return -1;
}
constexpr bool isShortcut(bool ctrl, bool option, bool bothCtrl, int code)
{
    return (bothCtrl && (code == 29 || code == 97)) || (ctrl && option && code == 1);
}
}
