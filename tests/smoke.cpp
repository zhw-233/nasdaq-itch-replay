#include "itch/book.hpp"
#include <iostream>

int main() {
    itch::Book book;

    book.apply({'A',101,itch::Side::Buy,1'000'000,100});
    book.apply({'F',102,itch::Side::Buy,1'000'000,50});

    const auto quote = book.bbo();

    if (quote.bid != itch::Level{1'000'000,150} || quote.ask) {
        std::cerr << "expected 150 shares at 100.0000\n";
        return 1;
    }

    std::cout << quote.bid->size << '\n';
    return 0;
}
