cmake_minimum_required(VERSION 3.20)
project(nasdaq_itch_replay LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(itch_book src/book.cpp)
target_include_directories(itch_book PUBLIC include)

add_executable(itch-replay src/main.cpp src/replay.cpp)
target_link_libraries(itch-replay PRIVATE itch_book)

include(CTest)

if (BUILD_TESTING)

    add_executable(smoke tests/smoke.cpp)
    target_link_libraries(smoke PRIVATE itch_book)

    add_test(NAME first-quotes COMMAND smoke)

    add_executable(book-test tests/book_test.cpp)
    target_link_libraries(book-test PRIVATE itch_book)

    add_test(NAME order-book COMMAND book-test)

    find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)

    message(STATUS "Test Python = ${Python3_EXECUTABLE}")

    add_test(
            NAME replay-cli
            COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_replay.py"
            --binary "$<TARGET_FILE:itch-replay>"
    )

endif ()