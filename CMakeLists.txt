cmake_minimum_required(VERSION 3.20)
project(nasdaq_itch_replay LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(itch_book src/book.cpp)
target_include_directories(itch_book PUBLIC include)

add_executable(smoke tests/smoke.cpp)
target_link_libraries(smoke PRIVATE itch_book)

enable_testing()
add_test(NAME first-quotes COMMAND smoke)