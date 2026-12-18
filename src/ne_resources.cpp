#include "ne_resources.hpp"

#include <cstring>
#include <fstream>

namespace e3 {

namespace {

uint16_t read_u16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

uint32_t read_u32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24));
}

} // namespace

bool NeResources::load(const std::filesystem::path& exe_path, std::string& error) {
    exe_path_ = exe_path;
    by_type_.clear();
    strings_.clear();
    wave_index_.clear();

    std::ifstream f(exe_path, std::ios::binary | std::ios::ate);
    if (!f) {
        error = "Failed to open executable: " + exe_path.string();
        return false;
    }
    const auto file_size = static_cast<size_t>(f.tellg());
    if (file_size < 0x40) {
        error = "Executable too small to contain MZ/NE header";
        return false;
    }

    std::vector<uint8_t> data(file_size);
    f.seekg(0);
    f.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(file_size));

    if (data[0] != 'M' || data[1] != 'Z') {
        error = "Missing MZ signature";
        return false;
    }

    const uint32_t ne_off = read_u32(data.data() + 0x3c);
    if (ne_off + 0x40 > file_size || data[ne_off] != 'N' || data[ne_off + 1] != 'E') {
        error = "Missing NE signature";
        return false;
    }

    const uint32_t rt_off = ne_off + read_u16(data.data() + ne_off + 0x24);
    if (rt_off + 4 > file_size) {
        error = "Invalid NE resource table offset";
        return false;
    }

    const uint16_t align_shift = read_u16(data.data() + rt_off);
    size_t pos = rt_off + 2;

    while (pos + 8 <= file_size) {
        const uint16_t raw_type = read_u16(data.data() + pos);
        if (raw_type == 0) {
            break;
        }
        const uint16_t count = read_u16(data.data() + pos + 2);
        pos += 8;

        const bool int_type = (raw_type & 0x8000) != 0;
        const uint16_t type_id = static_cast<uint16_t>(raw_type & 0x7fff);

        if (pos + static_cast<size_t>(count) * 12 > file_size) {
            error = "Truncated NE resource table";
            return false;
        }

        for (uint16_t i = 0; i < count; ++i) {
            const uint8_t* rp = data.data() + pos;
            pos += 12;

            const uint16_t raw_off = read_u16(rp);
            const uint16_t raw_len = read_u16(rp + 2);
            const uint16_t raw_id = read_u16(rp + 6);

            if (!int_type || (raw_id & 0x8000) == 0) {
                continue;
            }

            NeResourceEntry entry;
            entry.type_id = type_id;
            entry.res_id = static_cast<uint16_t>(raw_id & 0x7fff);
            entry.file_offset = static_cast<uint32_t>(raw_off) << align_shift;
            entry.size = static_cast<uint32_t>(raw_len) << align_shift;

            if (entry.file_offset + entry.size > file_size) {
                continue;
            }

            auto& vec = by_type_[type_id];
            if (type_id == kRtWave) {
                wave_index_[entry.res_id] = vec.size();
            }
            vec.push_back(entry);

            if (type_id == kRtString && entry.res_id >= 1) {
                const uint32_t base_id = static_cast<uint32_t>(entry.res_id - 1) * 16;
                size_t sp = entry.file_offset;
                const size_t send = entry.file_offset + entry.size;
                for (uint32_t j = 0; j < 16 && sp < send; ++j) {
                    const uint8_t slen = data[sp++];
                    if (sp + slen > send) {
                        break;
                    }
                    if (slen > 0 && base_id + j <= 0xffff) {
                        strings_[static_cast<uint16_t>(base_id + j)] =
                            std::string(reinterpret_cast<const char*>(data.data() + sp), slen);
                    }
                    sp += slen;
                }
            }
        }
    }

    return true;
}

const std::string* NeResources::get_string(uint16_t id) const {
    auto it = strings_.find(id);
    return it != strings_.end() ? &it->second : nullptr;
}

std::string NeResources::get_string_or(uint16_t id, const std::string& fallback) const {
    if (const auto* s = get_string(id)) {
        return *s;
    }
    return fallback;
}

std::vector<uint8_t> NeResources::read_resource(const NeResourceEntry& entry) const {
    std::vector<uint8_t> out;
    std::ifstream f(exe_path_, std::ios::binary);
    if (!f) {
        return out;
    }
    f.seekg(entry.file_offset);
    out.resize(entry.size);
    f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(entry.size));
    if (!f) {
        out.clear();
    }
    return out;
}

const std::vector<NeResourceEntry>& NeResources::entries_of_type(uint16_t type_id) const {
    static const std::vector<NeResourceEntry> kEmpty;
    auto it = by_type_.find(type_id);
    return it != by_type_.end() ? it->second : kEmpty;
}

const NeResourceEntry* NeResources::find_wave(uint16_t res_id) const {
    auto it = wave_index_.find(res_id);
    if (it == wave_index_.end()) {
        return nullptr;
    }
    return &entries_of_type(kRtWave)[it->second];
}

} // namespace e3
