#include "itch/book.hpp"

#include <limits>
#include <stdexcept>
#include <string>

namespace itch {
    Book::Levels &Book::levels(Side side) {
        return side == Side::Buy ? bids_ : asks_;
    }

    void Book::add(std::uint64_t id, Order order) {
        if (order.remaining == 0) {
            throw std::runtime_error{
                "zero shares for order ID " + std::to_string(id)
            };
        }
        auto [entry, inserted] = orders_.emplace(id, order);

        if (!inserted) {
            throw std::runtime_error{
                "duplicate active order ID " + std::to_string(id)
            };
        }

        try {
            auto &total = levels(order.side)[order.price];

            if (total > std::numeric_limits<std::uint64_t>::max()
                - order.remaining) {
                throw std::overflow_error("level size overflow");
            }

            total += order.remaining;
        } catch (...) {
            orders_.erase(entry);
            throw;
        }
    }

    void Book::apply(const Event &e) {
        switch (e.type) {
            case 'A':
            case 'F':
                add(e.id, {e.side, e.price, e.shares});
                return;

            default:
                throw std::runtime_error("unsupported order event");
        }
    }

    Bbo Book::bbo() const {
        Bbo result;
        if (!bids_.empty()) {
            const auto &[price,size] = *bids_.rbegin();
            result.bid = Level{price, size};
        }

        if (!asks_.empty()) {
            const auto &[price,size] = *asks_.begin();
            result.ask = Level{price, size};
        }
        return result;
    }
}
