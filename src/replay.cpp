#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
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

        while (reader.next(body)) {
            const auto &pos = reader.position;

            std::cout << pos.record_no << ' '
                    << pos.byte_offset << ' '
                    << body.front() << '\n';

            count++;
        }

        std::cout << "records=" << count
                << " binary_end="
                << (reader.binary_end ? "yes" : "no")
                << '\n';

        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
