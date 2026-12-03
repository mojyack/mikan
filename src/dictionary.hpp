#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mikan {
// binary dictionary file layout (native endian):
//   FileHeader
//   int16_t   matrix[matrix_size * matrix_size] // connection cost, index = prev.rid * matrix_size + next.lid
//   (padding to 4 bytes)
//   FileEntry entries[entry_count]               // sorted by reading
//   char      strings[]
struct FileHeader {
    char     magic[8]; // "mikandc1"
    uint32_t matrix_size;
    uint32_t entry_count;
    uint16_t unk_lid;
    uint16_t unk_rid;
    int16_t  unk_cost;
    uint16_t sahen_id; // context id of nouns which can be followed by "する", 0: none
};
static_assert(sizeof(FileHeader) == 24);

struct FileEntry {
    uint32_t reading_offset;
    uint32_t surface_offset;
    uint8_t  reading_length;
    uint8_t  surface_length;
    uint16_t lid;
    uint16_t rid;
    int16_t  cost;
};
static_assert(sizeof(FileEntry) == 16);

constexpr auto dictionary_magic = std::string_view("mikandc1");

struct Entry {
    std::string_view reading;
    std::string_view surface;
    uint16_t         lid;
    uint16_t         rid;
    int16_t          cost;
};

struct UserEntry {
    std::string reading;
    std::string surface;
};

class Dictionary {
  private:
    void*                      map      = nullptr;
    size_t                     map_size = 0;
    const FileHeader*          header   = nullptr;
    const int16_t*             matrix   = nullptr;
    std::span<const FileEntry> entries;
    const char*                strings = nullptr;

    auto get_reading(const FileEntry& e) const -> std::string_view;

  public:
    std::vector<UserEntry> user_entries; // lid=rid=0, cost=0

    auto open(const char* path) -> bool;
    auto lookup(std::string_view reading, std::vector<Entry>& out) const -> void;
    auto connection(uint16_t rid, uint16_t lid) const -> int;
    auto unknown() const -> Entry;
    auto sahen_id() const -> uint16_t;

    Dictionary()                  = default;
    Dictionary(const Dictionary&) = delete;
    ~Dictionary();
};

struct SourceEntry {
    std::string reading;
    std::string surface;
    uint16_t    lid;
    uint16_t    rid;
    int16_t     cost;
};

auto write_dictionary(const char* path, std::vector<SourceEntry> entries, std::span<const int16_t> matrix, Entry unk, uint16_t sahen_id = 0) -> bool;
} // namespace mikan
