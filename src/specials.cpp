#include "specials.hpp"

#include <algorithm>

namespace e3::specials {

Resolution resolve(int list, int id) {
    Resolution r;
    r.list = list;
    r.id = id;
    if (id <= 0 || (id >= 50 && id < 60)) {
        r.kind = Kind::None;
    } else if (id >= 200) {
        r.kind = Kind::DoubleMessage;
        r.idx1 = id - 200;
        r.idx2 = id - 199;
    } else if (id >= 100) {
        r.kind = Kind::Message;
        r.idx1 = id - 100;
    } else {
        r.kind = Kind::Scripted;
    }
    return r;
}

Resolution resolve_town(int town, int id, const std::array<uint8_t, 3000>& stuff_done) {
    if (id >= 0 && id < 10 && town >= 0 && town < 300 &&
        stuff_done[static_cast<size_t>(town * 10 + id)] == kDisabledFlag) {
        Resolution r;
        r.kind = Kind::Disabled;
        r.list = town_text_list(town);
        r.id = id;
        return r;
    }
    return resolve(town_text_list(town), id);
}

Resolution resolve_outdoor(int sector, int id) {
    return resolve(outdoor_text_list(sector), id);
}

int TownMemory::remember(int town) {
    if (slot_of(town) >= 0) return -1;
    const size_t slot = static_cast<size_t>(std::clamp<int>(next, 0, kTownMemorySlots - 1));
    const int evicted = towns[slot];
    towns[slot] = static_cast<int16_t>(town);
    next = static_cast<int16_t>((slot + 1) % kTownMemorySlots);
    return evicted == kNoTown ? -1 : evicted;
}

namespace {
bool usable_special(const SpecialLocs& locs, const SpecialIds& ids, size_t i) {
    const auto [x, y] = locs[i];
    return ids[i] != 0 && ids[i] != 255 && (x != 0 || y != 0) && x < kMiscDim && y < kMiscDim;
}
} // namespace

void erased_from_misc(int town, const SpecialLocs& locs, const SpecialIds& ids, const uint8_t* misc,
                      std::unordered_set<uint32_t>& spent) {
    for (size_t i = 0; i < locs.size(); ++i) {
        if (!usable_special(locs, ids, i)) continue;
        const auto [x, y] = locs[i];
        if ((misc[x * kMiscDim + y] & kMiscSpecialBit) == 0) spent.insert(spent_key(true, town, x, y));
    }
}

void erased_to_misc(int town, const SpecialLocs& locs, const SpecialIds& ids,
                    const std::unordered_set<uint32_t>& spent, uint8_t* misc) {
    for (size_t i = 0; i < locs.size(); ++i) {
        const auto [x, y] = locs[i];
        if (ids[i] == 0 || x >= kMiscDim || y >= kMiscDim) continue;
        uint8_t& b = misc[x * kMiscDim + y];
        if (usable_special(locs, ids, i) && spent.count(spent_key(true, town, x, y))) {
            b = static_cast<uint8_t>(b & ~kMiscSpecialBit);
        } else {
            b = static_cast<uint8_t>(b | kMiscSpecialBit);
        }
    }
}

void forget_town(int town, std::unordered_set<uint32_t>& spent) {
    std::erase_if(spent, [town](uint32_t k) {
        return (k & 0x80000000u) != 0 && static_cast<int>((k >> 16) & 0x7fff) == (town & 0x7fff);
    });
}

} // namespace e3::specials
