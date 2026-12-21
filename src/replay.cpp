#include "itch/book.hpp"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace itch {
    std::uint64_t big_endian(const char *data, std::size_t n) {
        std::uint64_t value = 0;

        for (std::size_t i = 0; i < n; i++) {
            const auto byte = static_cast<unsigned char>(data[i]);

            value <<= 8;
            value |= byte;
        }

        return value;
    }

    struct Position {
        std::uint64_t record_no = 1;
        std::uint64_t byte_offset = 0;

        [[noreturn]] void fail(const std::string &reason) const {
            throw std::runtime_error(
                "record_no=" + std::to_string(record_no) +
                " byte_offset=" + std::to_string(byte_offset) +
                " " + reason
            );
        }
    };

    class FrameReader {
    public:
        explicit FrameReader(std::istream &source)
            : source_(source) {
        }

        Position position;
        bool binary_end = false;

        bool next(std::string_view &body) {
            position = next_position_;

            char length[2];
            source_.read(length, 2);

            if (source_.bad() ||
                (source_.fail() && !source_.eof())) {
                position.fail("input read error");
            }

            if (source_.gcount() == 0) {
                return false;
            }

            if (source_.gcount() != 2) {
                position.fail("truncated frame length");
            }

            const auto size = big_endian(length, 2);

            if (size == 0) {
                if (source_.peek() != std::istream::traits_type::eof()) {
                    position.fail("data after BinaryFILE end");
                }

                if (source_.bad() || !source_.eof()) {
                    position.fail("input read error");
                }

                binary_end = true;
                return false;
            }

            buffer_.resize(size);

            if (!source_.read(buffer_.data(), size)) {
                position.fail("truncated or unreadable frame body");
            }

            body = buffer_;

            next_position_.record_no++;
            next_position_.byte_offset += 2 + size;

            return true;
        }

    private:
        std::istream &source_;
        std::string buffer_;
        Position next_position_;
    };

    std::uint32_t u32(const char *data) {
        return static_cast<std::uint32_t>(itch::big_endian(data, 4));
    }

    std::size_t message_size(char type) {
        switch (type) {
            case 'S': return 12;
            case 'R': return 39;
            case 'H': return 25;
            case 'Y': return 20;
            case 'L': return 26;
            case 'V': return 35;
            case 'W': return 12;
            case 'K': return 28;
            case 'J': return 35;
            case 'h': return 21;
            case 'A': return 36;
            case 'F': return 40;
            case 'E': return 31;
            case 'C': return 36;
            case 'X': return 23;
            case 'D': return 19;
            case 'U': return 35;
            case 'P': return 44;
            case 'Q': return 40;
            case 'B': return 19;
            case 'I': return 50;
            case 'N': return 20;
            case 'O': return 48;
            default: return 0;
        }
    }

    std::optional<Event> decode_order(
        std::string_view body,
        const Position &position
    ) {
        if (body.empty()) {
            position.fail("empty ITCH message");
        }

        const char type = body.front();
        const auto expected = message_size(type);

        if (expected == 0) {
            position.fail(
                "unknown ITCH message type (byte " +
                std::to_string(static_cast<unsigned char>(type)) +
                ")"
            );
        }

        if (body.size() != expected) {
            position.fail(
                std::string("invalid length for ") + type +
                ": expected " + std::to_string(expected) +
                ", got " + std::to_string(body.size())
            );
        }

        const char *data = body.data();

        Event event{};
        event.type = type;

        switch (type) {
            case 'A':
            case 'F':
                if (body[19] != 'B' && body[19] != 'S') {
                    position.fail("invalid buy/sell indicator");
                }

                event.side = body[19] == 'B'
                                 ? Side::Buy
                                 : Side::Sell;

                event.shares = u32(data + 20);
                event.price = u32(data + 32);

                break;

            case 'E':
            case 'C':
            case 'X':
                event.shares = u32(data + 19);
                break;

            case 'D':
                break;

            case 'U':
                event.new_id = big_endian(data + 19, 8);
                event.shares = u32(data + 27);
                event.price = u32(data + 31);
                break;

            default:
                return std::nullopt;
        }

        event.id = big_endian(data + 11, 8);

        return event;
    }

    void print_order(const Event &event) {
        std::cout << " id=" << event.id;

        const bool is_add =
                event.type == 'A' || event.type == 'F';

        if (is_add) {
            std::cout << " side="
                    << (event.side == Side::Buy ? 'B' : 'S');
        }

        if (event.type == 'U') {
            std::cout << " new_id=" << event.new_id;
        }

        if (event.type != 'D') {
            std::cout << " shares=" << event.shares;
        }

        if (is_add || event.type == 'U') {
            std::cout << " price=" << event.price;
        }
    }
}

int main(int argc, char *argv[]) {
    try {
        const char *path = argc > 1
                               ? argv[1]
                               : "out/test.itch";

        std::ifstream input(path, std::ios::binary);

        if (!input) {
            throw std::runtime_error(
                std::string("cannot open ") + path
            );
        }

        itch::FrameReader reader(input);
        std::string_view body;

        std::size_t count = 0;
        std::size_t order_events = 0;

        while (reader.next(body)) {
            const auto &pos = reader.position;

            const auto event = itch::decode_order(body, pos);

            std::cout << pos.record_no << ' '
                    << pos.byte_offset << ' '
                    << body.front();

            if (event) {
                order_events++;
                itch::print_order(*event);
            }

            std::cout << '\n';

            count++;
        }

        std::cout << "records=" << count
                << " order_events=" << order_events
                << " binary_end="
                << (reader.binary_end ? "yes" : "no")
                << '\n';

        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
