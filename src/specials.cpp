#include "specials.hpp"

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

} // namespace e3::specials
