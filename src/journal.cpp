#include "journal.hpp"

#include <array>
#include <cerrno>
#include <fcntl.h>
#include <limits>
#include <span>
#include <stdexcept>
#include <system_error>
#include <sys/file.h>
#include <unistd.h>
#include <vector>

namespace {

using Byte = std::uint8_t;

// This version belongs to the DEMO session and starts at sequence 100.
constexpr std::array<Byte, 8> magic{'M', 'D', 'J', '1', 'D', 'E', 'M', 'O'};
constexpr std::size_t header_size = 12;
constexpr std::size_t checksum_size = 4;
constexpr std::size_t max_payload = 65'535;

[[noreturn]] void io_error(const char* operation) {
    throw std::system_error(errno, std::generic_category(), operation);
}

std::size_t read_bytes(int fd, std::span<Byte> bytes) {
    std::size_t total = 0;
    while (total < bytes.size()) {
        const auto count = ::read(fd, bytes.data() + total, bytes.size() - total);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0) {
            io_error("read journal");
        }
        if (count == 0) {
            break;
        }
        total += static_cast<std::size_t>(count);
    }
    return total;
}

void write_bytes(int fd, std::span<const Byte> bytes) {
    while (!bytes.empty()) {
        const auto count = ::write(fd, bytes.data(), bytes.size());
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count < 0) {
            io_error("write journal");
        }
        if (count == 0) {
            throw std::runtime_error("journal write made no progress");
        }
        bytes = bytes.subspan(static_cast<std::size_t>(count));
    }
}

void sync_file(int fd) {
    while (::fdatasync(fd) < 0) {
        if (errno != EINTR) {
            io_error("sync journal");
        }
    }
}

void put_be(std::vector<Byte>& bytes, std::uint64_t value, unsigned width) {
    for (unsigned i = width; i != 0; --i) {
        bytes.push_back(static_cast<Byte>(value >> ((i - 1) * 8)));
    }
}

std::uint64_t read_be(std::span<const Byte> bytes) {
    std::uint64_t value = 0;
    for (const auto byte : bytes) {
        value = (value << 8) | byte;
    }
    return value;
}

std::uint32_t crc32(std::span<const Byte> bytes) {
    std::uint32_t crc = 0xffffffffu;
    for (const auto byte : bytes) {
        crc ^= byte;
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
        }
    }
    return ~crc;
}

} // namespace

Journal::Journal(const std::filesystem::path& path)
    : fd_(::open(path.c_str(), O_RDWR | O_CREAT | O_APPEND | O_CLOEXEC, 0600)) {
    if (fd_ < 0) {
        io_error("open journal");
    }
    try {
        if (::flock(fd_, LOCK_EX | LOCK_NB) < 0) {
            io_error("lock journal");
        }
        scan();
    } catch (...) {
        ::close(fd_);
        throw;
    }
}

Journal::~Journal() {
    ::close(fd_);
}

void Journal::scan() {
    std::array<Byte, magic.size()> file_header{};
    const auto header_bytes = read_bytes(fd_, file_header);
    if (header_bytes == 0) {
        write_bytes(fd_, magic);
        sync_file(fd_);
        return;
    }
    if (header_bytes != magic.size() || file_header != magic) {
        throw std::runtime_error("invalid journal file header");
    }

    for (;;) {
        const auto record_start = ::lseek(fd_, 0, SEEK_CUR);
        if (record_start < 0) {
            io_error("locate journal record");
        }
        std::array<Byte, header_size> header{};
        const auto received = read_bytes(fd_, header);
        if (received == 0) {
            return;
        }

        if (received == header.size()) {
            const auto length = read_be(std::span{header}.first(4));
            const auto sequence = read_be(std::span{header}.subspan(4));
            if (length > max_payload || sequence != next_ ||
                next_ == std::numeric_limits<std::uint64_t>::max()) {
                throw std::runtime_error("invalid journal record header");
            }

            // A checksum covers the length and sequence as well as the payload.
            std::vector<Byte> record(header.begin(), header.end());
            record.resize(header_size + length + checksum_size);
            auto tail = std::span{record}.subspan(header_size);
            if (read_bytes(fd_, tail) == tail.size()) {
                const auto data = std::span{record}.first(record.size() - checksum_size);
                const auto expected = read_be(std::span{record}.last(checksum_size));
                if (crc32(data) != expected) {
                    throw std::runtime_error("journal checksum mismatch");
                }
                ++next_;
                continue;
            }
        }

        // Only an incomplete record at EOF is removed. Complete corruption stops startup.
        if (::ftruncate(fd_, record_start) < 0) {
            io_error("remove incomplete journal tail");
        }
        sync_file(fd_);
        removed_partial_tail_ = true;
        return;
    }
}

void Journal::append(std::uint64_t sequence, std::string_view payload) {
    if (write_failed_) {
        throw std::runtime_error("reopen the journal after a failed write");
    }
    if (sequence != next_ || next_ == std::numeric_limits<std::uint64_t>::max() ||
        payload.size() > max_payload) {
        throw std::invalid_argument("invalid journal append");
    }

    // Each record stores a four-byte length, eight-byte sequence, payload, and CRC.
    std::vector<Byte> record;
    record.reserve(header_size + payload.size() + checksum_size);
    put_be(record, payload.size(), 4);
    put_be(record, sequence, 8);
    record.insert(record.end(), payload.begin(), payload.end());
    put_be(record, crc32(record), 4);

    write_failed_ = true;
    write_bytes(fd_, record);
    sync_file(fd_);
    ++next_;
    write_failed_ = false;
}
