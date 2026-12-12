#include "moldudp64.hpp"
#include "udp_socket.hpp"

#include <array>
#include <iostream>

int main(int argc, char* argv[]) {
    const bool truncate = argc == 2 && std::string_view{argv[1]} == "--truncated";
    if (argc != 1 && !truncate) {
        std::cerr << "Usage: phase1_demo [--truncated]\n";
        return 2;
    }

    try {
        // The payloads are plain text so we can see exactly what the receiver decoded.
        const std::array<std::string_view, 2> updates{"ABC", "ABCDEFGHIJKL"};
        auto outgoing = moldudp64::encode_data_packet("DEMO      ", 100, updates);
        if (truncate) {
            // Remove bytes while leaving the declared message length intact.
            outgoing.resize(outgoing.size() - 7);
        }

        // The exchange and receiver use separate sockets inside one process for this demo.
        const UdpSocket receiver;
        const UdpSocket exchange;
        exchange.send_to(receiver.port(), outgoing);

        std::array<std::uint8_t, 65'507> incoming;
        const auto received = receiver.receive(incoming);
        const auto packet = moldudp64::decode_data_packet(
            moldudp64::Bytes{incoming}.first(received));

        auto cursor = packet.messages;
        for (std::size_t index = 0; index < packet.messages.size(); ++index) {
            const auto message = cursor.pop_front();
            std::cout << packet.first_sequence + index << " -> "
                      << std::string_view{reinterpret_cast<const char*>(message.data()),
                                          message.size()}
                      << '\n';
        }
    } catch (const moldudp64::PacketError& error) {
        std::cerr << "Rejected packet: " << error.what() << '\n';
        return 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
