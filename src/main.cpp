#include "Cli.h"

#include <cstdio>
#include <iostream>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

int main(int argc, char* argv[]) {
#ifdef _WIN32
    const bool interactive = _isatty(_fileno(stdin)) && _isatty(_fileno(stdout));
#else
    const bool interactive = isatty(fileno(stdin)) && isatty(fileno(stdout));
#endif
    return pokedb::run_cli(argc, argv, std::cin, std::cout, std::cerr, interactive);
}
