#pragma once

#include <cstdint>
#include <filesystem>
#include <string_view>

// One writer owns the journal. A successful append advances the restart position.
class Journal {
public:
    explicit Journal(const std::filesystem::path& path);
    ~Journal();
    Journal(const Journal&) = delete;
    Journal& operator=(const Journal&) = delete;

    std::uint64_t next_sequence() const { return next_; }
    bool removed_partial_tail() const { return removed_partial_tail_; }
    void append(std::uint64_t sequence, std::string_view payload);

private:
    void scan();
    int fd_;
    std::uint64_t next_ = 100;
    bool removed_partial_tail_ = false;
    bool write_failed_ = false;
};
