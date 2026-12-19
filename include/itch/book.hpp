#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <unordered_map>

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
        struct Order {
            Side side;
            std::uint32_t price;
            std::uint32_t remaining;
        };

        using Levels = std::map<std::uint32_t, std::uint64_t>;
        using Orders = std::unordered_map<std::uint64_t, Order>;

        Orders orders_;
        Levels bids_;
        Levels asks_;

        Levels &levels(Side side);

        void add(std::uint64_t id, Order order);

        Orders::iterator find_order(std::uint64_t id);

        void reduce(Orders::iterator entry, std::uint32_t shares);
    };
}
