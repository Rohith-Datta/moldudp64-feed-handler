#include "journal.hpp"
#include "replay.hpp"

#include <array>
#include <fcntl.h>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <unistd.h>

namespace {

[[noreturn]] void interrupt_write(const char* path) {
    // Fault injection: write a complete length and only two of the eight sequence bytes.
    constexpr std::array<unsigned char, 6> partial{0, 0, 0, 3, 0, 0};
    const int fd = ::open(path, O_WRONLY | O_APPEND | O_CLOEXEC);
    if (fd < 0) {
        ::_exit(43);
    }
    const auto count = ::write(fd, partial.data(), partial.size());
    ::_exit(count == static_cast<ssize_t>(partial.size()) ? 42 : 43);
}

} // namespace

int main(int argc, char** argv) {
    const std::string_view mode = argc == 3 ? argv[1] : "";
    if (mode != "crash" && mode != "resume") {
        std::cerr << "Usage: journal_demo {crash|resume} JOURNAL\n";
        return 2;
    }
    try {
        Journal journal{argv[2]};
        std::cout << "Next sequence: " << journal.next_sequence() << '\n'
                  << "Removed partial tail: "
                  << (journal.removed_partial_tail() ? "yes" : "no") << std::endl;

        const auto commit = [&](std::uint64_t sequence, std::string_view payload) {
            if (mode == "crash" && sequence == 102) {
                interrupt_write(argv[2]);
            }
            journal.append(sequence, payload);
            std::cout << "Committed " << sequence << '\n';
        };
        const auto result = replay(Scenario::lost, false, 0, true, 0,
                                   journal.next_sequence(), commit);
        return !result.timed_out && journal.next_sequence() == 104 ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
