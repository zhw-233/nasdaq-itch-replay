#include "itch/replay.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
    constexpr std::string_view usage =
            "Usage: itch-replay --input FILE|- --symbol SYMBOL "
            "[--summary-only]\n";
}

int main(int argc, char *argv[]) {
    try {
        itch::ReplayOptions options;
        std::string path;

        for (int i = 1; i < argc; i++) {
            const std::string_view arg = argv[i];

            if (arg == "--help" || arg == "-h") {
                std::cout << usage;
                return 0;
            }

            if (arg == "--summary-only") {
                options.summary_only = true;
                continue;
            }

            if (arg != "--input" && arg != "--symbol") {
                throw std::invalid_argument(
                    "unknown argument: " + std::string(arg)
                );
            }

            if (i + 1 == argc) {
                throw std::invalid_argument(
                    "missing value for " + std::string(arg)
                );
            }

            const std::string_view value = argv[++i];

            if (value.empty() ||
                value.starts_with("--") ||
                value == "-h") {
                throw std::invalid_argument(
                    "missing value for " + std::string(arg)
                );
            }

            if (arg == "--input") {
                path = value;
            } else {
                options.symbol = value;
            }
        }

        if (path.empty() ||
            options.symbol.empty() ||
            options.symbol.size() > 8) {
            throw std::invalid_argument(
                "--input and a 1-8 byte --symbol are required"
            );
        }
        std::ifstream file;
        std::istream *input = &std::cin;

        if (path != "-") {
            file.open(path, std::ios::binary);

            if (!file) {
                throw std::runtime_error(
                    "cannot open path: " + path
                );
            }

            input = &file;
        }

        itch::replay(*input, options, std::cout, std::cerr);

        return 0;
    } catch (const std::invalid_argument &error) {
        std::cerr << "error: " << error.what()
                << '\n' << usage;
        return 1;
    } catch (const std::exception &error) {
        std::cerr << "error: " << error.what() << '\n';

        return 1;
    }
}
