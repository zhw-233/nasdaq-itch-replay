#include "itch/book.hpp"
#include <iostream>

int main() {
    itch::Book book;

    book.apply({'A', 101, itch::Side::Buy, 1'000'000, 100});
    book.apply({'F', 102, itch::Side::Buy, 1'000'000, 50});
    book.apply({'A', 103, itch::Side::Buy, 999'000, 80});

    const auto quote = book.bbo();

    if (quote.bid != itch::Level{1'000'000, 150} || quote.ask) {
        std::cerr << "expected 150 shares at 100.0000\n";
        return 1;
    }

    book.apply({'A', 201, itch::Side::Sell, 1'001'000, 70});

    const auto both = book.bbo();

    if (both.bid != quote.bid ||
        both.ask != itch::Level{1'001'000, 70}) {
        std::cerr << "expected unchanged bid and 70 shares at 100.1000\n";
        return 1;
    }

    std::cout << both.bid->size << ' '
            << both.ask->size << '\n';

    return 0;
}
