#pragma once

#include <cstdint>
#include <map>
#include <optional>

namespace itch {
    enum class Side {
        Buy,
        Sell
    };

    struct Event {
        char type{};
        std::uint64_t id{};
        Side side{};
        std::uint32_t price{};
        std::uint32_t shares{};
        std::uint64_t new_id{};
    };

    struct Level {
        std::uint32_t price;
        std::uint64_t size;

        bool operator==(const Level &) const = default;
    };

    struct Bbo {
        std::optional<Level> bid, ask;

        bool operator==(const Bbo &) const = default;
    };

    class Book {
    public:
        void apply(const Event &e);

        Bbo bbo() const;

    private:
        std::map<std::uint32_t, std::uint64_t> bids_;
    };
}
