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

void expect_error(Book &book, const Event &e,
                  const std::string &expected) {
    try {
        book.apply(e);
    } catch (const std::exception &error) {
        if (std::string(error.what()).find(expected) != std::string::npos) {
            return;
        }
        throw std::runtime_error(
            "unexpected error '" + std::string(error.what()) +
            "', wanted '" + expected + "'"
        );
    }
    throw std::runtime_error("expected exception containing: " + expected);
}

void invariant_and_edge_checks() {
    Book book;

    // 零股新增与不支持的事件类型均被拒绝，且不污染空簿
    expect_error(book, {'A', 1, Side::Buy, 1'000'000, 0}, "zero shares");
    expect_error(book, {'?', 1, Side::Buy, 1'000'000, 10}, "unsupported order event");
    expect_error(book, {'D', 999}, "unknown order ID 999");
    if (book.bbo() != Bbo{}) {
        throw std::runtime_error("failed operations mutated empty book");
    }

    // 同价两笔订单：验证重复 ID 拒绝、非法扣减拒绝，以及换单冲突时两张原单身份与余量均无损
    step(book, 101,
         {'A', 501, Side::Sell, 1'010'000, 30},
         {nullopt, Level{1'010'000, 30}});
    step(book, 102,
         {'F', 502, Side::Sell, 1'010'000, 20},
         {nullopt, Level{1'010'000, 50}});

    expect_error(book, {'A', 501, Side::Buy, 990'000, 10}, "duplicate active order ID 501");
    expect_error(book, {'E', 501, {}, 0, 0}, "invalid reduction for order ID 501");
    expect_error(book, {'X', 501, {}, 0, 31}, "invalid reduction for order ID 501");
    expect_error(book, {'U', 501, {}, 1'009'000, 25, 502}, "duplicate active order ID 502");

    if (book.bbo() != Bbo{nullopt, Level{1'010'000, 50}}) {
        throw std::runtime_error("failed replacement altered aggregated BBO");
    }

    // 依次删 501 与 502，证明换单失败未交换或破坏各自余量
    step(book, 103, {'D', 501}, {nullopt, Level{1'010'000, 20}});
    step(book, 104, {'D', 502}, {nullopt, nullopt});

    // 同价同量换单与 64 位单号高 32 位保留校验（1 与 (1ULL<<60)+1 低 32 位相同，同时在簿不冲突）
    constexpr std::uint64_t low_id = 1ULL;
    constexpr std::uint64_t large_id = (1ULL << 60) + 1ULL;
    step(book, 105,
         {'A', low_id, Side::Buy, 1'000'000, 3'000'000'000U},
         {Level{1'000'000, 3'000'000'000ULL}, nullopt});
    step(book, 106,
         {'F', 502, Side::Buy, 1'000'000, 2'000'000'000U},
         {Level{1'000'000, 5'000'000'000ULL}, nullopt});
    step(book, 107,
         {'U', 502, {}, 1'000'000, 2'000'000'000U, large_id},
         {Level{1'000'000, 5'000'000'000ULL}, nullopt});

    expect_error(book, {'D', 502}, "unknown order ID 502");
    step(book, 108,
         {'D', large_id},
         {Level{1'000'000, 3'000'000'000ULL}, nullopt});
    step(book, 109,
         {'D', low_id},
         {nullopt, nullopt});
}

int main() {
    try {
        hand_worked_example();
        invariant_and_edge_checks();

        std::cout << "Order book checks passed\n";

        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';

        return 1;
    }
}
