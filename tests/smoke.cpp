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

    book.apply({'E', 101, {}, 0, 40});
    const auto after_fill = book.bbo();

    book.apply({'X', 102, {}, 0, 20});
    const auto after_cancel = book.bbo();

    if (after_fill.bid != itch::Level{1'000'000, 110} ||
        after_cancel.bid != itch::Level{1'000'000, 90} ||
        after_fill.ask != both.ask ||
        after_cancel.ask != both.ask) {
        std::cerr << "unexpected quote after E or X\n";
        return 1;
    }

    std::cout << after_fill.bid->size << ' '
            << after_cancel.bid->size << '\n';

    book.apply({'U', 101, {}, 999'500, 25, 104});
    const auto after_replace = book.bbo();

    book.apply({'D', 102});
    const auto after_delete = book.bbo();

    if (after_replace.bid != itch::Level{1'000'000, 30} ||
        after_delete.bid != itch::Level{999'500, 25} ||
        after_replace.ask != both.ask ||
        after_delete.ask != both.ask) {
        std::cerr << "unexpected quote after U or D\n";
        return 1;
    }

    std::cout << after_replace.bid->size << ' '
            << after_delete.bid->size << '\n';

    const itch::Level expected_bid(999'000, 80);

    book.apply({
        .type = 'C',
        .id = 104,
        .price = 999'400,
        .shares = 25
    });

    const auto after_c = book.bbo();

    if (after_c != itch::Bbo{expected_bid, after_delete.ask}) {
        std::cerr << "unexpected quote after C\n";
        return 1;
    }

    book.apply({'D', 201});

    const auto final_quote = book.bbo();

    if (final_quote != itch::Bbo{expected_bid, std::nullopt}) {
        std::cerr << "unexpected quote after deleting 201\n";
        return 1;
    }

    std::cout << "bid_size: " << final_quote.bid->size
            << ", has_ask=" << std::boolalpha
            << final_quote.ask.has_value() << '\n';

    return 0;
}
