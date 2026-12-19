#pragma once

#include <cstdint>

namespace e3 {

constexpr uint16_t kSfxStep = 0;
constexpr uint16_t kSfxMiss = 2;
constexpr uint16_t kSfxSword = 3;
constexpr uint16_t kSfxBow = 4;
constexpr uint16_t kSfxHit = 5;
constexpr uint16_t kSfxDoor = 9;
constexpr uint16_t kSfxPotion = 10;
constexpr uint16_t kSfxMage = 11;
constexpr uint16_t kSfxFire = 12;
constexpr uint16_t kSfxDeath = 13;
constexpr uint16_t kSfxClick = 37;
constexpr uint16_t kSfxPriest = 51;
constexpr uint16_t kSfxHeal = 52;
constexpr uint16_t kSfxLevelUp = 58;

inline bool is_unlocked_door(uint8_t t) { return t == 103 || t == 120 || t == 135; }
inline bool is_locked_door(uint8_t t) {
    return (t >= 104 && t <= 106) || (t >= 121 && t <= 123) || (t >= 136 && t <= 138);
}
inline bool is_open_door(uint8_t t) { return t == 107 || t == 124 || t == 139; }
inline bool is_closed_port(uint8_t t) { return t == 108 || t == 125 || t == 140; }
inline bool is_open_port(uint8_t t) { return t == 109 || t == 126 || t == 141; }
inline bool is_container(uint8_t t) { return t == 155 || t == 167 || t == 174; }
inline bool is_sign(uint8_t t) { return t == 110 || t == 142 || t == 213 || t == 252; }
inline bool is_water_tile(uint8_t t) { return t >= 50 && t <= 62; }
inline bool is_equippable(int16_t v) {
    return (v == 1 || v == 2 || v == 5 || v == 6 || (v >= 12 && v <= 19));
}

inline uint8_t open_door_variant(uint8_t t) {
    if (t >= 103 && t <= 106) return 107;
    if (t >= 120 && t <= 123) return 124;
    if (t >= 135 && t <= 138) return 139;
    return t;
}

inline uint8_t closed_door_variant(uint8_t t) {
    if (t == 107) return 103;
    if (t == 124) return 120;
    if (t == 139) return 135;
    return t;
}


} // namespace e3
