#include "itch/book.hpp"

#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

using itch::Bbo;
using itch::Book;
using itch::Event;
using itch::Level;
using itch::Side;
using std::nullopt;

void step(Book &book, int record,
          const Event &e, const Bbo &expected) {
    book.apply(e);

    const auto actual = book.bbo();

    if (actual != expected) {
        throw std::runtime_error(
            "BBO mismatch at record " + std::to_string(record) +
            ", type " + e.type +
            ", ID " + std::to_string(e.id)
        );
    }
}

void hand_worked_example() {
    Book book;

    const Level ask{1'001'000, 70};

    step(book, 3,
         {'A', 101, Side::Buy, 1'000'000, 100},
         {Level{1'000'000, 100}, nullopt});

    step(book, 4,
         {'F', 102, Side::Buy, 1'000'000, 50},
         {Level{1'000'000, 150}, nullopt});

    step(book, 5,
         {'A', 103, Side::Buy, 999'000, 80},
         {Level{1'000'000, 150}, nullopt});

    step(book, 6,
         {'A', 201, Side::Sell, 1'001'000, 70},
         {Level{1'000'000, 150}, ask});

    step(book, 7,
         {'E', 101, {}, 0, 40},
         {Level{1'000'000, 110}, ask});

    step(book, 8,
         {'X', 102, {}, 0, 20},
         {Level{1'000'000, 90}, ask});

    step(book, 9,
         {'U', 101, {}, 999'500, 25, 104},
         {Level{1'000'000, 30}, ask});

    step(book, 10,
         {'D', 102},
         {Level{999'500, 25}, ask});

    step(book, 11,
         {'C', 104, {}, 999'400, 25},
         {Level{999'000, 80}, ask});

    step(book, 12,
         {'D', 201},
         {Level{999'000, 80}, nullopt});
}

int main() {
    try {
        hand_worked_example();

        std::cout << "Order book checks passed\n";

        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';

        return 1;
    }
}
