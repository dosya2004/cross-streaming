#include "ms/base/redact.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <mutex>

namespace ms {

namespace {

constexpr std::string_view kMarker = Redactor::kSecretMarker;
constexpr auto kNpos = std::string_view::npos;

// ASCII only: <cctype> depends on the locale.
constexpr bool is_lower(char c) noexcept {
    return c >= 'a' && c <= 'z';
}
constexpr bool is_upper(char c) noexcept {
    return c >= 'A' && c <= 'Z';
}
constexpr bool is_digit(char c) noexcept {
    return c >= '0' && c <= '9';
}
constexpr bool is_alnum(char c) noexcept {
    return is_lower(c) || is_upper(c) || is_digit(c);
}
constexpr char to_lower(char c) noexcept {
    return is_upper(c) ? static_cast<char>(c - 'A' + 'a') : c;
}
constexpr bool is_space(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

constexpr bool iequals(std::string_view a, std::string_view b) noexcept {
    return a.size() == b.size() &&
           std::ranges::equal(a, b, [](char x, char y) { return to_lower(x) == to_lower(y); });
}

// --- sensitive names --------------------------------------------------------------

constexpr std::array<std::string_view, 12> kSensitiveWords = {
    "token",     "secret", "password",   "passwd",      "key",           "cookie",
    "signature", "apikey", "credential", "credentials", "authorization", "passphrase",
};

// Whole names that are sensitive although none of their words is: the OAuth
// authorization code, URL signatures, SRT stream IDs.
constexpr std::array<std::string_view, 5> kSensitiveNames = {
    "code", "sig", "pwd", "auth", "streamid",
};

bool is_sensitive_word(std::string_view word) noexcept {
    return std::ranges::any_of(kSensitiveWords,
                               [&](std::string_view w) { return iequals(word, w); });
}

// --- pattern passes -----------------------------------------------------------------
// Each pass edits the string in place and returns at once when its trigger is absent,
// so the common case costs one search per pass.

// Characters that end a URL in free text.
constexpr bool ends_url(char c) noexcept {
    return is_space(c) || c == '"' || c == '\'' || c == '<' || c == '>' || c == '`';
}

constexpr bool is_scheme_char(char c) noexcept {
    return is_alnum(c) || c == '+' || c == '-' || c == '.';
}

// URLs whose path carries a stream key: everything after the application name.
bool is_stream_scheme(std::string_view scheme) noexcept {
    constexpr std::array<std::string_view, 6> kSchemes = {"rtmp",  "rtmps",  "rtmpe",
                                                          "rtmpt", "rtmpts", "srt"};
    return std::ranges::any_of(kSchemes, [&](std::string_view s) { return iequals(scheme, s); });
}

// "/app/key/more" -> "/app/[secret]"; "/key" -> "/[secret]"; "" and "/" unchanged.
std::string redact_stream_path(std::string_view path) {
    if (path.size() <= 1) {
        return std::string(path);
    }
    const auto rest = path.substr(1);
    const auto slash = rest.find('/');
    if (slash == kNpos) {
        return std::string("/").append(kMarker);
    }
    if (slash + 1 == rest.size()) {
        return std::string(path);  // "/app/": no key
    }
    return std::string("/").append(rest.substr(0, slash + 1)).append(kMarker);
}

void scrub_urls(std::string& text) {
    if (text.find("://") == kNpos) {
        return;
    }
    const std::string_view in = text;
    std::string out;
    out.reserve(in.size());
    std::size_t copied = 0;
    std::size_t search = 0;
    while (true) {
        const auto sep = in.find("://", search);
        if (sep == kNpos) {
            break;
        }
        auto scheme_begin = sep;
        while (scheme_begin > copied && is_scheme_char(in[scheme_begin - 1])) {
            --scheme_begin;
        }
        const auto scheme = in.substr(scheme_begin, sep - scheme_begin);

        const auto authority_begin = sep + 3;
        auto authority_end = authority_begin;
        while (authority_end < in.size() && !ends_url(in[authority_end]) &&
               in[authority_end] != '/' && in[authority_end] != '?' && in[authority_end] != '#') {
            ++authority_end;
        }
        out.append(in.substr(copied, authority_begin - copied));
        const auto authority = in.substr(authority_begin, authority_end - authority_begin);
        if (const auto at = authority.rfind('@'); at != kNpos) {
            out.append(kMarker).append(authority.substr(at));
        } else {
            out.append(authority);
        }
        copied = authority_end;

        if (is_stream_scheme(scheme)) {
            auto path_end = authority_end;
            while (path_end < in.size() && !ends_url(in[path_end]) && in[path_end] != '?' &&
                   in[path_end] != '#') {
                ++path_end;
            }
            out.append(redact_stream_path(in.substr(authority_end, path_end - authority_end)));
            copied = path_end;
        }
        search = std::max(copied, authority_begin);
    }
    out.append(in.substr(copied));
    text = std::move(out);
}

constexpr bool is_param_name_char(char c) noexcept {
    return is_alnum(c) || c == '_' || c == '-' || c == '.';
}

// What may come right before a parameter name: start of a query, form or text.
constexpr bool starts_param(char c) noexcept {
    return c == '?' || c == '&' || c == ';' || c == ',' || c == '(' || c == '{' || c == '"' ||
           c == '\'' || is_space(c);
}

constexpr bool ends_param_value(char c) noexcept {
    return c == '&' || c == '#' || c == ';' || c == ',' || c == ')' || c == ']' || c == '}' ||
           c == '"' || c == '\'' || c == '<' || c == '>' || is_space(c);
}

// name=value pairs in query strings, form bodies and free text.
void scrub_params(std::string& text) {
    if (text.find('=') == kNpos) {
        return;
    }
    const std::string_view in = text;
    std::string out;
    out.reserve(in.size());
    std::size_t copied = 0;
    for (auto eq = in.find('='); eq != kNpos; eq = in.find('=', eq + 1)) {
        if (eq < copied) {
            continue;  // inside a value we already replaced
        }
        auto name_begin = eq;
        while (name_begin > 0 && is_param_name_char(in[name_begin - 1])) {
            --name_begin;
        }
        const bool at_boundary = name_begin == 0 || starts_param(in[name_begin - 1]);
        const auto name = in.substr(name_begin, eq - name_begin);
        auto value_end = eq + 1;
        while (value_end < in.size() && !ends_param_value(in[value_end])) {
            ++value_end;
        }
        if (at_boundary && !name.empty() && value_end > eq + 1 &&
            Redactor::is_sensitive_key(name)) {
            out.append(in.substr(copied, eq + 1 - copied)).append(kMarker);
            copied = value_end;
        }
    }
    if (copied == 0) {
        return;
    }
    out.append(in.substr(copied));
    text = std::move(out);
}

std::size_t skip_spaces(std::string_view in, std::size_t i) noexcept {
    while (i < in.size() && is_space(in[i])) {
        ++i;
    }
    return i;
}

// Index of the quote that closes a JSON string starting at `i`, or in.size().
std::size_t find_string_end(std::string_view in, std::size_t i) noexcept {
    while (i < in.size()) {
        if (in[i] == '\\') {
            i += 2;
            continue;
        }
        if (in[i] == '"') {
            return i;
        }
        ++i;
    }
    return in.size();
}

// "name": "value" members of JSON embedded in text (error bodies).
void scrub_json_members(std::string& text) {
    if (text.find('"') == kNpos) {
        return;
    }
    const std::string_view in = text;
    std::string out;
    out.reserve(in.size());
    std::size_t copied = 0;
    std::size_t search = 0;
    while (search < in.size()) {
        const auto name_open = in.find('"', search);
        if (name_open == kNpos) {
            break;
        }
        const auto name_close = find_string_end(in, name_open + 1);
        if (name_close >= in.size()) {
            break;
        }
        search = name_close + 1;
        auto p = skip_spaces(in, name_close + 1);
        if (p >= in.size() || in[p] != ':') {
            continue;
        }
        p = skip_spaces(in, p + 1);
        if (p >= in.size() || in[p] != '"') {
            continue;
        }
        const auto value_begin = p + 1;
        const auto value_end = find_string_end(in, value_begin);
        const auto name = in.substr(name_open + 1, name_close - name_open - 1);
        if (Redactor::is_sensitive_key(name) && value_end > value_begin) {
            out.append(in.substr(copied, value_begin - copied)).append(kMarker);
            copied = value_end;
        }
        // Skip the value, so its contents are not taken for a member name.
        search = value_end < in.size() ? value_end + 1 : in.size();
    }
    if (copied == 0) {
        return;
    }
    out.append(in.substr(copied));
    text = std::move(out);
}

constexpr bool is_token_char(char c) noexcept {
    return is_alnum(c) || c == '-' || c == '.' || c == '_' || c == '~' || c == '+' || c == '/' ||
           c == '=';
}

// "Bearer <token>", as in Authorization headers. Case-insensitive.
void scrub_bearer(std::string& text) {
    constexpr std::string_view kScheme = "bearer";
    const std::string_view in = text;
    std::string out;
    std::size_t copied = 0;
    for (std::size_t p = 0; p + kScheme.size() < in.size(); ++p) {
        if ((p > 0 && is_alnum(in[p - 1])) || !iequals(in.substr(p, kScheme.size()), kScheme)) {
            continue;
        }
        auto t = p + kScheme.size();
        if (!is_space(in[t])) {
            continue;
        }
        t = skip_spaces(in, t);
        auto e = t;
        while (e < in.size() && is_token_char(in[e])) {
            ++e;
        }
        if (e == t) {
            continue;
        }
        out.append(in.substr(copied, t - copied)).append(kMarker);
        copied = e;
        p = e - 1;
    }
    if (copied == 0) {
        return;
    }
    out.append(in.substr(copied));
    text = std::move(out);
}

void replace_all(std::string& text, std::string_view what, std::string_view with) {
    for (auto pos = text.find(what); pos != std::string::npos;
         pos = text.find(what, pos + with.size())) {
        text.replace(pos, what.size(), with);
    }
}

}  // namespace

bool Redactor::is_sensitive_key(std::string_view key) noexcept {
    if (std::ranges::any_of(kSensitiveNames, [&](std::string_view n) { return iequals(key, n); })) {
        return true;
    }
    // Split into words at separators and camelCase humps: "X-Api-Key", "accessToken" and
    // "APIKey" all yield a word "key"/"token".
    std::size_t start = 0;
    for (std::size_t i = 0; i < key.size(); ++i) {
        const char c = key[i];
        if (c == '_' || c == '-' || c == '.' || c == ' ') {
            if (is_sensitive_word(key.substr(start, i - start))) {
                return true;
            }
            start = i + 1;
            continue;
        }
        if (i > start && is_upper(c)) {
            const char prev = key[i - 1];
            const bool next_lower = i + 1 < key.size() && is_lower(key[i + 1]);
            if (is_lower(prev) || is_digit(prev) || (is_upper(prev) && next_lower)) {
                if (is_sensitive_word(key.substr(start, i - start))) {
                    return true;
                }
                start = i;
            }
        }
    }
    return is_sensitive_word(key.substr(start));
}

void Redactor::add_secret(std::string_view value) {
    if (value.size() < kMinSecretLength) {
        return;
    }
    const std::unique_lock lock(mutex_);
    if (std::ranges::any_of(secrets_, [&](const Entry& e) { return e.value == value; })) {
        return;
    }
    if (secrets_.size() >= kMaxSecrets) {
        const auto oldest = std::ranges::min_element(secrets_, {}, &Entry::seq);
        secrets_.erase(oldest);
    }
    const auto pos = std::ranges::upper_bound(secrets_, value.size(), std::greater<>{},
                                              [](const Entry& e) { return e.value.size(); });
    secrets_.insert(pos, Entry{.value = std::string(value), .seq = next_seq_++});
}

void Redactor::scrub_registered(std::string& text) const {
    const std::shared_lock lock(mutex_);
    for (const auto& secret : secrets_) {
        replace_all(text, secret.value, kMarker);
    }
}

std::string Redactor::scrub(std::string_view text) const {
    std::string out(text);
    scrub_registered(out);
    scrub_urls(out);
    scrub_params(out);
    scrub_json_members(out);
    scrub_bearer(out);
    return out;
}

}  // namespace ms
