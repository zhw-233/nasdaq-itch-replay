#include "itch/book.hpp"
#include "itch/replay.hpp"

#include <iomanip>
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

    char checked_type(std::string_view body,
                      const Position &pos) {
        if (body.empty()) {
            pos.fail("empty ITCH message");
        }

        const char type = body.front();
        const auto expected = message_size(type);

        if (expected == 0) {
            pos.fail(
                "unknown ITCH message type (byte " +
                std::to_string(static_cast<unsigned char>(type)) +
                ")"
            );
        }

        if (body.size() != expected) {
            pos.fail(
                std::string("invalid length for ") + type +
                ": expected " + std::to_string(expected) +
                ", got " + std::to_string(body.size())
            );
        }

        return type;
    }

    std::optional<Event> decode_order(
        std::string_view body,
        const Position &pos
    ) {
        const char *data = body.data();

        Event event{};
        event.type = body.front();

        switch (event.type) {
            case 'A':
            case 'F':
                if (body[19] != 'B' && body[19] != 'S') {
                    pos.fail("invalid buy/sell indicator");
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

    void write_level(
        std::ostream &out,
        const std::optional<Level> &level
    ) {
        if (!level) {
            out << ',';
            return;
        }

        out << level->price / 10'000 << '.'
                << std::setfill('0')
                << std::setw(4)
                << level->price % 10'000
                << ',' << level->size;
    }

    const char *yes_no(bool value) {
        return value ? "yes" : "no";
    }

    void replay(
        std::istream &input,
        const ReplayOptions &options,
        std::ostream &csv,
        std::ostream &diagnostics
    ) {
        FrameReader reader(input);

        Book book;
        Bbo previous;

        std::optional<std::uint16_t> target;

        std::uint64_t records = 0;
        std::uint64_t order_events = 0;
        std::uint64_t changes = 0;

        bool itch_start = false;
        bool itch_end = false;

        if (!options.summary_only) {
            csv << "record_no,timestamp_ns,bid_price,"
                    "bid_size,ask_price,ask_size\n";
        }

        std::string_view body;

        while (reader.next(body)) {
            const auto &pos = reader.position;

            const char type = checked_type(body, pos);

            records++;

            if (itch_end) {
                pos.fail("message after ITCH end of messages");
            }

            if (type == 'S') {
                if (body[11] == 'O') {
                    itch_start = true;
                }

                if (body[11] == 'C') {
                    itch_end = true;
                }

                continue;
            }

            const auto locate = static_cast<std::uint16_t>(
                big_endian(body.data() + 1, 2)
            );

            if (type == 'R') {
                auto symbol = body.substr(11, 8);

                while (!symbol.empty() && symbol.back() == ' ') {
                    symbol.remove_suffix(1);
                }

                if (symbol == options.symbol) {
                    if (target && *target != locate) {
                        pos.fail("conflicting stock locate for symbol");
                    }

                    target = locate;
                }

                continue;
            }

            if (!target || *target != locate) {
                continue;
            }

            const auto event = decode_order(body, pos);

            if (!event) {
                continue;
            }

            order_events++;

            try {
                book.apply(*event);
            } catch (const std::exception &error) {
                pos.fail(error.what());
            }

            const auto current = book.bbo();

            if (current == previous) {
                continue;
            }

            previous = current;
            changes++;

            if (options.summary_only) {
                continue;
            }

            const auto timestamp = big_endian(
                body.data() + 5, 6
            );

            csv << pos.record_no << ',' << timestamp << ',';

            write_level(csv, current.bid);

            csv << ',';

            write_level(csv, current.ask);

            csv << '\n';
        }

        if (!target) {
            reader.position.fail(
                "symbol not found: " + options.symbol
            );
        }

        if (!options.summary_only && !csv.flush()) {
            throw std::runtime_error("CSV output write failed");
        }

        const bool complete = itch_start && itch_end && reader.binary_end;

        diagnostics << "records=" << records
                << " order_events=" << order_events
                << " bbo_changes=" << changes
                << " itch_start=" << yes_no(itch_start)
                << " itch_end=" << yes_no(itch_end)
                << " binary_end=" << yes_no(reader.binary_end)
                << " status="
                << (complete ? "complete" : "incomplete")
                << '\n';

        if (!diagnostics.flush()) {
            throw std::runtime_error("summary output write failed");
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

        itch::ReplayOptions options{.symbol = "TEST"};

        itch::replay(input, options, std::cout, std::cerr);

        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
