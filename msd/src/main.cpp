// msd: the headless core. M0 scaffolding: command-line handling only.

#include "ms/base/version.hpp"

#include <iostream>
#include <span>
#include <string_view>

namespace {

// Exit codes. Scripts and the desktop app's supervisor rely on them: never reuse one.
constexpr int kExitOk = 0;
constexpr int kExitUsage = 2;

constexpr std::string_view kUsage =
    "Usage: msd [options]\n"
    "\n"
    "Headless core of cross-streaming: relays one ingest to several platforms\n"
    "and runs the unified chat.\n"
    "\n"
    "Options:\n"
    "  --version   print the version and exit\n"
    "  --help      print this help and exit\n";

int run(std::span<char*> args) {
    for (const std::string_view arg : args.subspan(1)) {
        if (arg == "--version") {
            std::cout << ms::version_line("msd") << '\n';
            return kExitOk;
        }
        if (arg == "--help" || arg == "-h") {
            std::cout << kUsage;
            return kExitOk;
        }
        std::cerr << "msd: unknown option '" << arg << "'\n\n" << kUsage;
        return kExitUsage;
    }
    std::cerr << "msd: nothing to do yet (M0). Try --help.\n";
    return kExitUsage;
}

}  // namespace

int main(int argc, char* argv[]) {
    return run(std::span<char*>(argv, static_cast<std::size_t>(argc)));
}
