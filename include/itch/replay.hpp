#pragma once

#include <iosfwd>
#include <string>

namespace itch {
    struct ReplayOptions {
        std::string symbol;
        bool summary_only = false;
    };

    void replay(std::istream &input,
                const ReplayOptions &options,
                std::ostream &csv,
                std::ostream &diagnostics);
}
