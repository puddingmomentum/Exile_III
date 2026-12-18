#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace e3 {

struct NeResourceEntry {
    uint16_t type_id = 0;
    uint16_t res_id = 0;
    uint32_t file_offset = 0;
    uint32_t size = 0;
};

class NeResources {
public:
    static constexpr uint16_t kRtCursor = 1;
    static constexpr uint16_t kRtIcon = 3;
    static constexpr uint16_t kRtMenu = 4;
    static constexpr uint16_t kRtDialog = 5;
    static constexpr uint16_t kRtString = 6;
    static constexpr uint16_t kRtWave = 100; // Exile III custom sound resource type

    bool load(const std::filesystem::path& exe_path, std::string& error);

    const std::string* get_string(uint16_t id) const;
    std::string get_string_or(uint16_t id, const std::string& fallback = "") const;

    std::vector<uint8_t> read_resource(const NeResourceEntry& entry) const;
    const std::vector<NeResourceEntry>& entries_of_type(uint16_t type_id) const;
    const NeResourceEntry* find_wave(uint16_t res_id) const;

    size_t string_count() const { return strings_.size(); }
    size_t wave_count() const { return entries_of_type(kRtWave).size(); }
    size_t dialog_count() const { return entries_of_type(kRtDialog).size(); }

private:
    std::filesystem::path exe_path_;
    std::unordered_map<uint16_t, std::vector<NeResourceEntry>> by_type_;
    std::unordered_map<uint16_t, std::string> strings_;
    std::unordered_map<uint16_t, size_t> wave_index_;
};

} // namespace e3
