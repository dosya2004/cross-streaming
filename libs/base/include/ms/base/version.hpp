#pragma once

#include <string>
#include <string_view>

namespace ms {

// Semantic version of this build, for example "0.1.0".
[[nodiscard]] std::string_view version();

// Short git commit of this build, or "unknown" when built outside a git checkout.
[[nodiscard]] std::string_view git_sha();

// "<program> <version> (<git sha>)", the line printed by `--version`.
[[nodiscard]] std::string version_line(std::string_view program);

}  // namespace ms
