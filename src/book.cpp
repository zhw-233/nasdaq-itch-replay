#include "itch/book.hpp"

#include <limits>
#include <stdexcept>
#include <string>

namespace itch {
    Book::Levels &Book::levels(Side side) {
        return side == Side::Buy ? bids_ : asks_;
    }

    Book::Orders::iterator Book::find_order(std::uint64_t id) {
        auto entry = orders_.find(id);

        if (entry == orders_.end()) {
            throw std::runtime_error(
                "unknown order ID " + std::to_string(id)
            );
        }

        return entry;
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

    void Book::reduce(Orders::iterator entry, std::uint32_t shares) {
        Order &order = entry->second;

        if (shares == 0 || shares > order.remaining) {
            throw std::runtime_error(
                "invalid reduction for order ID " +
                std::to_string(entry->first)
            );
        }

        auto &side = levels(order.side);
        auto level = side.find(order.price);

        if (level == side.end() || level->second < order.remaining) {
            throw std::logic_error("inconsistent price level");
        }

        level->second -= shares;
        order.remaining -= shares;

        if (level->second == 0) {
            side.erase(level);
        }

        if (order.remaining == 0) {
            orders_.erase(entry);
        }
    }

    void Book::apply(const Event &e) {
        switch (e.type) {
            case 'D': {
                auto entry = find_order(e.id);
                reduce(entry, entry->second.remaining);
                return;
            }
            case 'A':
            case 'F':
                add(e.id, {e.side, e.price, e.shares});
                return;
            case 'U': {
                const Order old = find_order(e.id)->second;

                add(e.new_id, {old.side, e.price, e.shares});

                reduce(find_order(e.id), old.remaining);

                return;
            }
            case 'E':
            case 'C':
            case 'X':
                reduce(find_order(e.id), e.shares);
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
