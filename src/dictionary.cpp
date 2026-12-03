#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "dictionary.hpp"
#include "macros/assert.hpp"

namespace mikan {
auto Dictionary::get_reading(const FileEntry& e) const -> std::string_view {
    return {strings + e.reading_offset, e.reading_length};
}

auto Dictionary::open(const char* const path) -> bool {
    const auto fd = ::open(path, O_RDONLY | O_CLOEXEC);
    ensure(fd >= 0, "failed to open {}", path);
    auto       st      = (struct stat){};
    const auto stat_ok = fstat(fd, &st) == 0;
    map_size           = st.st_size;
    map                = stat_ok && map_size >= sizeof(FileHeader) ? mmap(nullptr, map_size, PROT_READ, MAP_PRIVATE, fd, 0) : MAP_FAILED;
    close(fd);
    if(map == MAP_FAILED) {
        map = nullptr;
        bail("failed to map {}", path);
    }

    const auto base = (const char*)map;
    header          = (const FileHeader*)base;
    ensure(std::string_view(header->magic, 8) == dictionary_magic, "invalid dictionary {}", path);
    const auto matrix_bytes  = (size_t(header->matrix_size) * header->matrix_size * sizeof(int16_t) + 3) / 4 * 4;
    const auto entries_begin = sizeof(FileHeader) + matrix_bytes;
    const auto strings_begin = entries_begin + size_t(header->entry_count) * sizeof(FileEntry);
    ensure(strings_begin <= map_size, "truncated dictionary {}", path);
    matrix  = (const int16_t*)(base + sizeof(FileHeader));
    entries = {(const FileEntry*)(base + entries_begin), header->entry_count};
    strings = base + strings_begin;
    return true;
}

auto Dictionary::lookup(const std::string_view reading, std::vector<Entry>& out) const -> void {
    const auto [first, last] = std::ranges::equal_range(entries, reading, {}, [this](const FileEntry& e) { return get_reading(e); });
    for(const auto& e : std::span(first, last)) {
        out.push_back(Entry{get_reading(e), {strings + e.surface_offset, e.surface_length}, e.lid, e.rid, e.cost});
    }
    for(const auto& e : user_entries) {
        if(e.reading == reading) {
            out.push_back(Entry{e.reading, e.surface, 0, 0, 0});
        }
    }
}

auto Dictionary::connection(const uint16_t rid, const uint16_t lid) const -> int {
    const auto n = header->matrix_size;
    return rid < n && lid < n ? matrix[size_t(rid) * n + lid] : 0;
}

auto Dictionary::unknown() const -> Entry {
    return Entry{{}, {}, header->unk_lid, header->unk_rid, header->unk_cost};
}

auto Dictionary::sahen_id() const -> uint16_t {
    return header->sahen_id;
}

Dictionary::~Dictionary() {
    if(map != nullptr) {
        munmap(map, map_size);
    }
}

auto write_dictionary(const char* const path, std::vector<SourceEntry> entries, const std::span<const int16_t> matrix, const Entry unk, const uint16_t sahen_id) -> bool {
    const auto matrix_size = uint32_t(std::sqrt(matrix.size()));
    ensure(size_t(matrix_size) * matrix_size == matrix.size(), "matrix is not square");
    std::ranges::stable_sort(entries, {}, &SourceEntry::reading);

    auto file_entries = std::vector<FileEntry>();
    auto strings      = std::string();
    for(const auto& e : entries) {
        ensure(e.reading.size() <= 255 && e.surface.size() <= 255, "too long entry {}", e.reading);
        ensure(matrix_size == 0 || (e.lid < matrix_size && e.rid < matrix_size), "context id out of range {}", e.reading);
        file_entries.push_back(FileEntry{uint32_t(strings.size()), uint32_t(strings.size() + e.reading.size()), uint8_t(e.reading.size()), uint8_t(e.surface.size()), e.lid, e.rid, e.cost});
        strings += e.reading;
        strings += e.surface;
    }

    auto header = FileHeader{.matrix_size = matrix_size, .entry_count = uint32_t(entries.size()), .unk_lid = unk.lid, .unk_rid = unk.rid, .unk_cost = unk.cost, .sahen_id = sahen_id};
    std::memcpy(header.magic, dictionary_magic.data(), 8);

    auto file = std::ofstream(path, std::ios::binary);
    ensure(file, "failed to open {}", path);
    file.write((const char*)&header, sizeof(header));
    file.write((const char*)matrix.data(), matrix.size_bytes());
    if(matrix.size_bytes() % 4 != 0) {
        file.write("\0\0", 2);
    }
    file.write((const char*)file_entries.data(), file_entries.size() * sizeof(FileEntry));
    file.write(strings.data(), strings.size());
    ensure(file, "failed to write {}", path);
    return true;
}
} // namespace mikan
