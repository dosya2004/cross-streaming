#include "ms/base/version.hpp"

#include <gtest/gtest.h>

#include <regex>
#include <string>

namespace {

TEST(Version, IsSemanticVersion) {
    const std::string v{ms::version()};
    EXPECT_TRUE(std::regex_match(v, std::regex(R"(\d+\.\d+\.\d+)"))) << v;
}

TEST(Version, GitShaIsHexOrUnknown) {
    const std::string sha{ms::git_sha()};
    EXPECT_TRUE(sha == "unknown" || std::regex_match(sha, std::regex("[0-9a-f]{7,40}"))) << sha;
}

TEST(Version, LineHasProgramVersionAndSha) {
    const auto line = ms::version_line("msd");
    EXPECT_EQ(line, "msd " + std::string(ms::version()) + " (" + std::string(ms::git_sha()) + ")");
}

}  // namespace
