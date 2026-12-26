#include "ms/base/json_escape.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace {

std::string escaped(std::string_view text) {
    std::string out;
    ms::json::append_escaped(out, text);
    return out;
}

TEST(JsonEscape, PlainTextIsUnchanged) {
    EXPECT_EQ(escaped("ingest.port_in_use 1935"), "ingest.port_in_use 1935");
    EXPECT_EQ(escaped(""), "");
}

TEST(JsonEscape, QuotesAndBackslashes) {
    EXPECT_EQ(escaped(R"(say "hi" \ bye)"), R"(say \"hi\" \\ bye)");
}

TEST(JsonEscape, ControlCharacters) {
    EXPECT_EQ(escaped("a\nb\rc\td\be\ff"), R"(a\nb\rc\td\be\ff)");
    EXPECT_EQ(escaped(std::string_view("\x01\x1f\x7f", 3)), R"(\u0001\u001f\u007f)");
    EXPECT_EQ(escaped(std::string_view("a\0b", 3)), R"(a\u0000b)");
}

TEST(JsonEscape, ValidUtf8PassesThrough) {
    EXPECT_EQ(escaped("Привет"), "Привет");
    EXPECT_EQ(escaped("日本語"), "日本語");
    EXPECT_EQ(escaped("🎮 gg"), "🎮 gg");
    EXPECT_EQ(escaped("\xF4\x8F\xBF\xBF"), "\xF4\x8F\xBF\xBF");  // U+10FFFF, the last one
}

TEST(JsonEscape, LineAndParagraphSeparatorsAreEscaped) {
    EXPECT_EQ(escaped("a\u2028b\u2029c"), R"(a\u2028b\u2029c)");
}

TEST(JsonEscape, InvalidUtf8BecomesReplacementCharacters) {
    EXPECT_EQ(escaped("\x80"), R"(\ufffd)");                      // stray continuation byte
    EXPECT_EQ(escaped("\xC0\xAF"), R"(\ufffd\ufffd)");            // overlong '/'
    EXPECT_EQ(escaped("\xE0\x80\xAF"), R"(\ufffd\ufffd\ufffd)");  // overlong, 3 bytes
    EXPECT_EQ(escaped("\xED\xA0\x80"), R"(\ufffd\ufffd\ufffd)");  // surrogate U+D800
    EXPECT_EQ(escaped("\xF4\x90\x80\x80"), R"(\ufffd\ufffd\ufffd\ufffd)");  // > U+10FFFF
    EXPECT_EQ(escaped("\xF5\x80"), R"(\ufffd\ufffd)");
    EXPECT_EQ(escaped("\xFF"), R"(\ufffd)");
    EXPECT_EQ(escaped("ok\xE2\x82"), R"(ok\ufffd\ufffd)");  // truncated at the end
    EXPECT_EQ(escaped("\xE2\x82z"), R"(\ufffd\ufffdz)");    // truncated in the middle
}

TEST(JsonEscape, SequenceLength) {
    using ms::json::utf8_sequence_length;
    EXPECT_EQ(utf8_sequence_length(""), 0U);
    EXPECT_EQ(utf8_sequence_length("a"), 1U);
    EXPECT_EQ(utf8_sequence_length("é"), 2U);
    EXPECT_EQ(utf8_sequence_length("€"), 3U);
    EXPECT_EQ(utf8_sequence_length("🎮"), 4U);
    EXPECT_EQ(utf8_sequence_length("\xC3"), 0U);
}

// Every byte value, alone, must produce output that is valid JSON string content:
// printable ASCII, or an escape.
TEST(JsonEscape, EverySingleByteIsSafe) {
    for (int b = 0; b < 256; ++b) {
        const char c = static_cast<char>(b);
        const std::string out = escaped(std::string_view(&c, 1));
        for (const char o : out) {
            const auto u = static_cast<unsigned char>(o);
            EXPECT_TRUE(u >= 0x20 && u < 0x7F) << "byte " << b << " -> " << out;
        }
    }
}

}  // namespace
