#pragma once

#include <iosfwd>

namespace pokedb {

int run_cli(int argc, char* argv[], std::istream& input, std::ostream& output,
            std::ostream& errors, bool interactive);

} // namespace pokedb
