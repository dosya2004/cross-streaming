#include "ms/base/error.hpp"

#include <gtest/gtest.h>

#include <string>

namespace {

ms::Result<int> parse_port(const std::string& text) {
    if (text.empty()) {
        return ms::fail("config.port_missing");
    }
    if (text == "1935") {
        return 1935;
    }
    return ms::fail("config.port_invalid", "not a supported port: " + text);
}

TEST(Result, CarriesValueOnSuccess) {
    const auto port = parse_port("1935");
    ASSERT_TRUE(port.has_value());
    EXPECT_EQ(*port, 1935);
}

TEST(Result, CarriesCodeAndMessageOnFailure) {
    const auto port = parse_port("abc");
    ASSERT_FALSE(port.has_value());
    EXPECT_EQ(port.error().code, "config.port_invalid");
    EXPECT_EQ(port.error().message, "not a supported port: abc");
}

TEST(Result, MessageIsOptional) {
    const auto port = parse_port("");
    ASSERT_FALSE(port.has_value());
    EXPECT_EQ(port.error(), (ms::Error{"config.port_missing", ""}));
}

TEST(Result, ComposesWithMonadicOperations) {
    const auto doubled = parse_port("1935").transform([](int p) { return p * 2; });
    ASSERT_TRUE(doubled.has_value());
    EXPECT_EQ(*doubled, 3870);

    const auto failed = parse_port("x").transform([](int p) { return p * 2; });
    EXPECT_EQ(failed.error().code, "config.port_invalid");
}

}  // namespace
