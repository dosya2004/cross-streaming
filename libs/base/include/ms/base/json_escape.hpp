#pragma once

// Writing JSON string contents. Used by the logger, which builds its lines by hand so it
// needs no JSON library in ms_base.

#include <string>
#include <string_view>

namespace ms::json {

// Appends `text` to `out` as the inside of a JSON string (without the quotes).
//
// - `"` and `\` are escaped; control characters become \n, \t, ... or \u00XX.
// - U+2028 and U+2029 are escaped too, so the output is also safe inside JavaScript.
// - Invalid UTF-8 (stray continuation bytes, overlong forms, surrogates, code points
//   above U+10FFFF, truncated sequences) becomes \ufffd, one per bad byte. Input often
//   comes from outside (libav messages, server error bodies), so it is never trusted.
void append_escaped(std::string& out, std::string_view text);

// The length of the valid UTF-8 sequence at the start of `text`, or 0 if the text is
// empty or does not start with one.
[[nodiscard]] std::size_t utf8_sequence_length(std::string_view text) noexcept;

}  // namespace ms::json
