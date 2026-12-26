#pragma once

// Error handling at module boundaries (CLAUDE.md invariant 5, ARCHITECTURE.md):
// functions that can fail return ms::Result<T>; exceptions never cross a module.

#include <expected>
#include <string>
#include <utility>

namespace ms {

struct Error {
    // Stable, dotted, machine-readable code: "<area>.<reason>", for example
    // "youtube.quota_exceeded" or "ingest.port_in_use". Logs, metrics and the UI key
    // on it, so never change an existing code's meaning.
    std::string code;
    // Human-readable detail. Must never contain secrets (tokens, stream keys).
    std::string message;

    friend bool operator==(const Error&, const Error&) = default;
};

template <class T>
using Result = std::expected<T, Error>;

// Shorthand for returning an error: `return ms::fail("ingest.port_in_use", "...");`
[[nodiscard]] inline std::unexpected<Error> fail(std::string code, std::string message = {}) {
    return std::unexpected<Error>(Error{.code = std::move(code), .message = std::move(message)});
}

}  // namespace ms
