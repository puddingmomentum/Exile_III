#pragma once

// Special-encounter dispatch rules recovered from EXILE3.EXE.
//
// Exile III has no special-node scripts in its data files. TOWN.DAT and
// OUTDOOR.DAT store only (location, id) pairs; what an id does is compiled
// into the executable:
//   - Town specials:    dispatcher FUN_10c0_0000 (Code25), which switches on
//                        the town number into one handler per town (Code16/18/24).
//   - Outdoor specials: dispatcher FUN_10c0_0c97 (Code25), which calls one of
//                        four handlers by sector index (Code21/Code22).
//
// Both dispatchers apply the same generic rules before any per-map code runs:
//   id 50..59   -> nothing happens
//   id 100..199 -> show text (list, id - 100)
//   id >= 200   -> show text (list, id - 200) followed by (list, id - 199)
//   other ids   -> per-map scripted handler
// A text special is one-shot (erased from the map) unless the party is in
// combat or it sits on special terrain (town >= 237, outdoors >= 209).
// Town ids 0..9 are also skipped while stuff_done[town][id] == 20.
//
// Text ids: the EXE's string list L, index I is RT_STRING id L * 300 + I.
// See docs/specials.md for the porting reference.

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_set>
#include <utility>

namespace e3::specials {

enum class Kind {
    None,          // no special, or one that does nothing
    Disabled,      // switched off by a quest flag (stuff_done == 20)
    Message,       // single text block
    DoubleMessage, // two consecutive text blocks
    Scripted,      // needs the per-town / per-sector handler from the EXE
};

struct Resolution {
    Kind kind = Kind::None;
    int list = 0;           // EXE string list used for this map's text
    int idx1 = 0;           // first string index in that list
    int idx2 = 0;           // second string index (DoubleMessage only)
    int id = 0;             // raw special id, for Scripted dispatch
};

constexpr uint8_t kDisabledFlag = 20;
constexpr uint8_t kTownSpecialTerrainMin = 237;    // 0xed
constexpr uint8_t kOutdoorSpecialTerrainMin = 209; // 0xd1

// EXE string list that holds a town's special text (FUN_10c0_0000).
constexpr int town_text_list(int town) {
    if (town < 20) return (town - town % 4) / 5 + 52;
    if (town < 40) return town / 5 + 52;
    return (town - 40) / 10 + 60;
}

// EXE string list that holds an outdoor sector's special text.
// sector = sector_y * 9 + sector_x.
constexpr int outdoor_text_list(int sector) { return sector / 10 + 80; }

constexpr int text_id(int list, int idx) { return list * 300 + idx; }

Resolution resolve(int list, int id);
Resolution resolve_town(int town, int id, const std::array<uint8_t, 3000>& stuff_done);
Resolution resolve_outdoor(int sector, int id);

// Whether a text special should be erased after it fires.
constexpr bool is_one_shot(bool in_town, bool in_combat, uint8_t terrain) {
    if (in_combat) return false;
    return terrain < (in_town ? kTownSpecialTerrainMin : kOutdoorSpecialTerrainMin);
}

// Key for remembering erased specials: map kind, map index and location.
constexpr uint32_t spent_key(bool in_town, int map_idx, int x, int y) {
    return (in_town ? 0x80000000u : 0u) | (static_cast<uint32_t>(map_idx & 0x7fff) << 16) |
           (static_cast<uint32_t>(x & 0xff) << 8) | static_cast<uint32_t>(y & 0xff);
}

// ---- Remembered towns (FUN_10d8_* in Code28, save writer in Code9) ----
//
// The EXE keeps one 64x64 byte array of per-tile flags (misc_i) for the current
// town; bit 0x02 marks a live special and FUN_1038_0282 clears it when a
// one-shot special fires. On leaving a town the array is copied into one of
// four slots (setup[4][64][64]), tagged with the town number in the party
// record (creature_save[i].which_town). On entering a town with a slot, bits
// other than 0x18 come back from that slot; any other town starts fresh.
// Slots are reused round-robin. Outdoor erasures live only in the loaded
// sector data and are never saved.
constexpr uint8_t kMiscSpecialBit = 0x02;
constexpr int16_t kNoTown = 200; // value the EXE leaves in unused slots
constexpr int kTownMemorySlots = 4;
constexpr int kMiscDim = 64;
constexpr size_t kMiscBytes = kMiscDim * kMiscDim;

struct TownMemory {
    std::array<int16_t, kTownMemorySlots> towns{kNoTown, kNoTown, kNoTown, kNoTown};
    int16_t next = 0; // party + 0x831c

    int slot_of(int town) const {
        for (int i = 0; i < kTownMemorySlots; ++i) {
            if (towns[static_cast<size_t>(i)] == town) return i;
        }
        return -1;
    }
    // Town exit: keep the town's slot, or take the next one round-robin.
    // Returns the town that lost its slot, or -1.
    int remember(int town);
};

using SpecialLocs = std::array<std::pair<uint8_t, uint8_t>, 40>;
using SpecialIds = std::array<uint8_t, 40>;

// Adds spent_key()s for the town's specials whose bit 0x02 is clear in misc.
void erased_from_misc(int town, const SpecialLocs& locs, const SpecialIds& ids, const uint8_t* misc,
                      std::unordered_set<uint32_t>& spent);
// Sets bit 0x02 at each of the town's specials unless it is in spent, as the
// EXE's town loader does (FUN_1038_0245 for every non-zero id).
void erased_to_misc(int town, const SpecialLocs& locs, const SpecialIds& ids,
                    const std::unordered_set<uint32_t>& spent, uint8_t* misc);
// Removes every spent key belonging to the town.
void forget_town(int town, std::unordered_set<uint32_t>& spent);

} // namespace e3::specials
