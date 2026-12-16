#include "itch/book.hpp"

namespace itch {
    void Book::apply(const Event &) {
    }

    Bbo Book::bbo() const {
        Bbo result;
        if (!bids_.empty()) {
            const auto &[price,size] = *bids_.rbegin();
            result.bid = Level{price, size};
        }
        return result;
    }
}
