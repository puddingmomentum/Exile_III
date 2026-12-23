// The town's object grid (DS 1160 - 0x19e4, x * 0x40 + y, one byte a square):
//   1 not used here, 2 a live special (kept as spent_specials_), 4 web,
//   8 crate, 0x10 barrel, 0x20 fire barrier, 0x40 force barrier, 0x80
//   quickfire.
// The engine keeps webs and quickfire as floor fields (kinds 1 and 7) and
// the other four in objects_. The grid goes to the save as the EXE has it:
// the current town's (misc_i) and the four remembered towns' (setup).
// See docs/specials.md, "Barriers, crates and barrels".
#include "engine.hpp"

#include <algorithm>

namespace e3 {

namespace {
constexpr int kGridDim = 64;
constexpr uint8_t kGridWeb = 0x04;
constexpr uint8_t kGridQuickfire = 0x80;
constexpr uint8_t kGridKept = Engine::kCrate | Engine::kBarrel | Engine::kFireBarrier | Engine::kForceBarrier;
size_t grid_index(int x, int y) { return static_cast<size_t>(x * kGridDim + y); }
bool on_grid(int x, int y) { return x >= 0 && y >= 0 && x < kGridDim && y < kGridDim; }

// FUN_10d8_600b (Data48 0x3c88): doors and portcullises, which are cleared of
// objects whenever a town is entered.
bool is_doorway(uint8_t t) {
    return (t >= 102 && t <= 106) || (t >= 119 && t <= 123) || (t >= 134 && t <= 138);
}
} // namespace

bool Engine::object_at(int x, int y, uint8_t mask) const {
    return on_grid(x, y) && (objects_[grid_index(x, y)] & mask) != 0;
}
void Engine::set_object(int x, int y, uint8_t bit) {
    if (on_grid(x, y)) objects_[grid_index(x, y)] |= static_cast<uint8_t>(bit & kGridKept);
}
void Engine::clear_object(int x, int y, uint8_t mask) {
    if (on_grid(x, y)) objects_[grid_index(x, y)] &= static_cast<uint8_t>(~mask);
}
bool Engine::fire_barrier_at(int x, int y) const { return object_at(x, y, kFireBarrier); }
bool Engine::force_barrier_at(int x, int y) const { return object_at(x, y, kForceBarrier); }

void Engine::erase_fields_at(int x, int y, bool webs_only) {
    // Kind 0 row 3 is blood, ash and scorch marks: another grid (DS 5cb1).
    fields_.erase(std::remove_if(fields_.begin(), fields_.end(), [&](const FloorField& f) {
                      if (f.x != x || f.y != y) return false;
                      return webs_only ? f.kind == 1 : !(f.kind == 0 && f.row == 3);
                  }),
                  fields_.end());
}

// The object half of the field makers' tests (Code8, on the object grid):
// webs, clouds, antimagic and blades (02f2, 0c06, 0f0e, 0b06, 0dfc) refuse
// 0xe0, a force wall (0906) 0xf8, an ice wall (0cf8) 0xfc, a fire wall (0a0b)
// 0xfe. Marks (FUN_1038_1185) need open terrain that hides nothing.
bool Engine::objects_allow_field(int x, int y, int kind, int row, int col) const {
    if (kind == 0 && row == 3) return square_obscurity(x, y) < 1 && tables_.terrain_blocked[current_tile(x, y)] == 0;
    if (object_at(x, y, kFireBarrier | kForceBarrier)) return false;
    if (kind == 7) return true;
    if (has_field_kind(x, y, 7)) return false;
    if (kind == 2 || kind == 3) {
        if (object_at(x, y, kCrate | kBarrel)) return false;
        if (kind == 2 && has_field_kind(x, y, 1)) return false;
        if (kind == 2 && col != 4 && live_special_at(x, y)) return false;
    }
    return true;
}

bool Engine::live_special_at(int x, int y) const {
    if (mode_ != GameMode::Town || encounter_.active) return false;
    const auto* t = world_.town(town_id_);
    return t && t->find_special_id(x, y) > 0 && !spent_specials_.count(specials::spent_key(true, town_id_, x, y));
}

// Where FUN_1090_2612 won't put a creature: object grid & 0xf8 or fields &
// 0xfe, which is anything but a web.
bool Engine::creature_avoids(int x, int y) const {
    if (object_at(x, y, kGridKept)) return true;
    return std::any_of(fields_.begin(), fields_.end(), [&](const FloorField& f) {
        return f.x == x && f.y == y && f.kind != 1 && !(f.kind == 0 && f.row == 3);
    });
}

// FUN_1038_0554 (fire) / 066e (force): in antimagic it only takes on
// get_ran(1, 0, 3) == 3 / get_ran(1, 0, 2) == 2; never on a crate, barrel,
// barrier or quickfire. The square's web and fields go.
bool Engine::make_barrier(int x, int y, bool fire) {
    if (!on_grid(x, y)) return false;
    if (has_field_kind(x, y, 6)) {
        const int top = fire ? 3 : 2;
        if (get_ran(1, 0, top) < top) return false;
    }
    if (object_at(x, y, kGridKept) || has_field_kind(x, y, 7)) return false;
    erase_fields_at(x, y, false);
    set_object(x, y, fire ? kFireBarrier : kForceBarrier);
    return true;
}

// FUN_1038_0788: terrain 0xcf becomes 0x6f; not on a solid wall, 1 time in 2
// in antimagic, not on a barrier. It burns up the square's crate, barrel, web
// and fields. (What the crate held stays marked as contained, and is lost.)
bool Engine::make_quickfire(int x, int y, int turns) {
    if (!on_grid(x, y)) return false;
    if (current_tile(x, y) == 0xcf) set_town_tile(x, y, 0x6f);
    if (tables_.is_solid_wall(current_tile(x, y))) return false;
    if (has_field_kind(x, y, 6) && get_ran(1, 0, 1) == 0) return false;
    if (object_at(x, y, kFireBarrier | kForceBarrier)) return false;
    clear_object(x, y, kGridKept);
    erase_fields_at(x, y, false);
    fields_.push_back({x, y, 1, 7, turns, 7});
    return true;
}

// FUN_1080_0917: how much a square hides. Terrain 0xed..0xf2 is 1 whatever
// is on it. Otherwise the terrain's (FUN_1080_1529), + 1 for a live special
// in town outside combat, + 2 for a web; 5 with a barrier, else + 1 for a
// crate or barrel.
int Engine::square_obscurity(int x, int y) const {
    const uint8_t t = current_tile(x, y);
    if (mode_ != GameMode::Town) return tables_.obscurity(t);
    if (t >= 0xed && t <= 0xf2) return 1;
    int v = tables_.obscurity(t);
    if (!combat_mode_ && live_special_at(x, y)) ++v;
    if (has_field_kind(x, y, 1)) v += 2;
    if (object_at(x, y, kFireBarrier | kForceBarrier)) return 5;
    if (object_at(x, y, kCrate | kBarrel)) ++v;
    return v;
}

// FUN_1080_1986(from, to): where a crate or barrel at (to) ends up when
// pushed from (from): one square further. Water, lava and pits (terrain 0x56,
// 0x32..0x40, 0x47, 0x4a..0x4e) swallow it (x 0). If the square hides
// anything, is blocked at all, is off the area, or holds a creature or (in
// combat) a PC, the answer is (from): the pusher and the crate trade places.
std::pair<int, int> Engine::push_target(int fx, int fy, int tx, int ty) const {
    const int nx = 2 * tx - fx, ny = 2 * ty - fy;
    const int dim = town_dim();
    if (nx < 0 || ny < 0 || nx >= dim || ny >= dim) return {fx, fy};
    const uint8_t t = current_tile(nx, ny);
    if (t == 0x56 || (t >= 0x32 && t <= 0x40) || t == 0x47 || (t >= 0x4a && t <= 0x4e)) return {0, ny};
    if (square_obscurity(nx, ny) > 0 || tables_.terrain_blocked[t] > 0 || outside_monster_area(nx, ny) ||
        monster_at(nx, ny) != nullptr || (combat_mode_ && pc_at_combat(nx, ny) != -1))
        return {fx, fy};
    return {nx, ny};
}

// Moves the object and what it holds (items with the contained byte set);
// x 0 loses both.
void Engine::move_object(int x, int y, uint8_t bit, std::pair<int, int> to) {
    clear_object(x, y, bit);
    if (to.first > 0) set_object(to.first, to.second, bit);
    for (auto& it : town_items_) {
        if (!it.contained || it.x != x || it.y != y) continue;
        it.x = static_cast<uint8_t>(to.first);
        it.y = static_cast<uint8_t>(to.second);
    }
}

// The step onto (x, y) from (fx, fy) (FUN_10c0:1339 on): pushes what is there.
void Engine::party_push_objects(int fx, int fy, int x, int y) {
    if (object_at(x, y, kCrate)) {
        log("  You push the crate.");
        move_object(x, y, kCrate, push_target(fx, fy, x, y));
    }
    if (object_at(x, y, kBarrel)) {
        log("  You push the barrel.");
        move_object(x, y, kBarrel, push_target(fx, fy, x, y));
    }
}

// FUN_10c0_19b2 (square, mode, PC) and the web after it, on the square
// stepped at, before the terrain is looked at, or waited on. Each field says its name. In combat the PC is hurt (FUN_10b0_9676);
// outside, walls and quickfire only show, but a fire barrier hurts everyone
// (FUN_10b0_958e), and clouds and webs reach everyone.
void Engine::party_enter_fields(int x, int y) {
    if (mode_ != GameMode::Town) return;
    bool fire = false, ice = false, stink = false, sleep = false;
    for (const auto& f : fields_) {
        if (f.x != x || f.y != y) continue;
        fire = fire || (f.kind == 2 && f.col != 4);
        ice = ice || (f.kind == 2 && f.col == 4);
        stink = stink || (f.kind == 0 && f.row == 0 && f.col == 2);
        sleep = sleep || (f.kind == 0 && f.row == 0 && f.col == 3);
    }
    const bool force = has_field_kind(x, y, 3), blades = has_field_kind(x, y, 8);
    const bool quick = has_field_kind(x, y, 7), web = has_field_kind(x, y, 1);
    const int pc = selected_pc_;
    auto hurt = [&](const char* text, int amount, int kind) {
        log(text);
        if (combat_mode_) damage_pc(pc, amount, kind);
    };
    if (fire) hurt("  Fire wall!", get_ran(1, 1, 6) + 1, 1);
    if (force) hurt("  Force wall!", get_ran(2, 1, 6), 3);
    if (ice) hurt("  Ice wall!", get_ran(2, 1, 6), 5);
    if (blades) hurt("  Blade wall!", get_ran(4, 1, 8), 0);
    if (quick) hurt("  Quickfire!", get_ran(2, 1, 8), 1);
    if (stink) {
        log("  Stinking cloud!");
        if (combat_mode_) curse_pc(pc, get_ran(1, 2, 3));
        else for (int i = 0; i < 6; ++i) curse_pc(i, get_ran(1, 2, 3));
    }
    if (sleep) {
        log("  Sleep cloud!");
        if (combat_mode_) sleep_or_paralyze_pc(pc, 3, 11, 0);
        else for (int i = 0; i < 6; ++i) sleep_or_paralyze_pc(i, 3, 11, 0);
    }
    if (fire_barrier_at(x, y)) {
        log("  Magic barrier!");
        const int amount = get_ran(2, 1, 10);
        if (combat_mode_) damage_pc(pc, amount, 3);
        else for (int i = 0; i < 6; ++i) damage_pc(i, amount, 3);
    }
    if (web) {
        log("  Webs!");
        if (combat_mode_) web_pc(pc, get_ran(1, 2, 3));
        else for (int i = 0; i < 6; ++i) web_pc(i, get_ran(1, 2, 3));
        erase_fields_at(x, y, true);
    }
    check_party_wipe();
}

// The end of FUN_1090_29b3: a creature that has moved breaks the crates and
// barrels under it, freeing what they held, and a fire barrier burns it, once
// for each square (FUN_10c0_4af4(creature, 7, get_ran(2, 1, 10), 0, 1)).
// FUN_1018_c979 calls it for every creature each turn as well.
void Engine::monster_crush_objects(size_t ci) {
    if (ci >= active_creatures_.size() || !active_creatures_[ci].active || active_creatures_[ci].species == 0) return;
    const uint8_t sp = active_creatures_[ci].species;
    const int w = tables_.monster_width(sp), h = tables_.monster_height(sp);
    const int cx = active_creatures_[ci].x, cy = active_creatures_[ci].y;
    for (int x = cx; x < cx + w; ++x) {
        for (int y = cy; y < cy + h; ++y) {
            if (object_at(x, y, kCrate | kBarrel)) {
                for (auto& it : town_items_) if (it.x == x && it.y == y) it.contained = false;
                clear_object(x, y, kCrate | kBarrel);
            }
            if (fire_barrier_at(x, y) && active_creatures_[ci].active) monster_take_damage(ci, 7, get_ran(2, 1, 10), 0, 1);
        }
    }
}

// FUN_1090_2e2b's object part, for a step onto (x, y); w is the creature's
// willingness. A hostile caster breaks a fire barrier when get_ran(1, 0, 100)
// < 10 x mage + 4 x priest level; else it takes w >= 6, get_ran(1, 0, 10) >= 8
// and a creature that isn't timid (FUN_1090_2960) to walk in. A force barrier
// is broken by the same roll, only in towns 20 and up, and otherwise stops it.
// Crates and barrels are pushed, and stop the timid. False: no entry (stop:
// at once, without looking further).
bool Engine::monster_meets_objects(size_t ci, int x, int y, int w, bool timid, bool& stop) {
    stop = false;
    const auto& m = active_creatures_[ci];
    const uint8_t sp = m.species;
    const int fx = m.x, fy = m.y;
    const int magic = sp < 200 ? tables_.monst_mu[sp] * 10 + tables_.monst_cl[sp] * 4 : 0;
    const bool hostile = m.attitude % 2 == 1;
    bool ok = true;
    auto broken = [&](uint8_t bit) {
        if (sfx_enabled_) assets_.play_sound(0x3c);
        log("Monster breaks barrier.");
        clear_object(x, y, bit);
    };
    if (fire_barrier_at(x, y)) {
        if (hostile && get_ran(1, 0, 100) < magic) {
            broken(kFireBarrier);
        } else {
            if (w < 6) { stop = true; return false; }
            if (get_ran(1, 0, 10) < 8 || timid) ok = false;
        }
    }
    if (force_barrier_at(x, y)) {
        if (hostile && get_ran(1, 0, 100) < magic && town_id_ >= 20) broken(kForceBarrier);
        else ok = false;
    }
    for (uint8_t bit : {kCrate, kBarrel}) {
        if (!object_at(x, y, bit)) continue;
        if (timid) ok = false;
        else move_object(x, y, bit, push_target(fx, fy, x, y));
    }
    return ok;
}

// The whole grid byte by byte, over what is in it (bits 1 and 2 are kept).
void Engine::write_object_grid(uint8_t* grid) const {
    for (size_t i = 0; i < objects_.size(); ++i) grid[i] = static_cast<uint8_t>((grid[i] & 3) | objects_[i]);
    for (const auto& f : fields_) {
        if (!on_grid(f.x, f.y)) continue;
        if (f.kind == 1) grid[grid_index(f.x, f.y)] |= kGridWeb;
        if (f.kind == 7) grid[grid_index(f.x, f.y)] |= kGridQuickfire;
    }
}

void Engine::read_object_grid(const uint8_t* grid) {
    for (int x = 0; x < kGridDim; ++x) {
        for (int y = 0; y < kGridDim; ++y) {
            const uint8_t b = grid[grid_index(x, y)];
            objects_[grid_index(x, y)] = b & kGridKept;
            if (b & kGridWeb) fields_.push_back({x, y, 0, 5, -1, 1});
            if (b & kGridQuickfire) fields_.push_back({x, y, 1, 7, -1, 7});
        }
    }
}

// Entering a town (FUN_1040 at 1040:2550, FUN_10d8_0107): the 50 presets of
// its header set bit (kind - 1). A remembered town brings back everything but
// its crates and barrels, which stand where they started. Doorways and the
// party's own square are cleared.
void Engine::load_town_objects(const Town& t) {
    std::array<uint8_t, kGridDim * kGridDim> grid{};
    for (const auto& p : t.preset_fields) {
        if (p.x < t.size && p.y < t.size) grid[grid_index(p.x, p.y)] |= static_cast<uint8_t>(1 << (p.kind - 1));
    }
    const int slot = town_memory_.slot_of(t.id);
    if (slot >= 0 && base_remembered_towns_[static_cast<size_t>(slot)] == t.id) {
        const uint8_t* saved = base_town_setup_.data() + static_cast<size_t>(slot) * grid.size();
        for (size_t i = 0; i < grid.size(); ++i) grid[i] = static_cast<uint8_t>((grid[i] & 0x18) | (saved[i] & 0xe7));
    }
    for (int x = 0; x < t.size; ++x) {
        for (int y = 0; y < t.size; ++y) {
            if (is_doorway(current_tile(x, y)) || (x == town_x_ && y == town_y_)) grid[grid_index(x, y)] &= 3;
        }
    }
    read_object_grid(grid.data());
}

} // namespace e3
