#pragma once
// NEBULØX FIX7.56M – ibNux provider, strict TID/BID TXT parser + controlled fallback.
// ibNux fetches a *single* exact Atmosphere-format TID/BID TXT over TLS.
// No SD writes, no cheat execution, no offline restore, no engine changes.
// Caller must verify live TID/BID/PID first; worker owns curl/socket initialization.
#include "ui/nebulox_DynamicOnlineFetcher51.hpp"
#include <curl/curl.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <unordered_set>

namespace nebulox { namespace ibnux56m {
constexpr const char *kBase = "https://raw.githubusercontent.com/ibnux/switch-cheat/master/atmosphere/titles/";
constexpr size_t kMaxBytes = fetch51::kMaxResponse;

inline std::string CaseHex(std::string s, bool upper) {
    for (char &c : s) {
        const unsigned char x = static_cast<unsigned char>(c);
        c = static_cast<char>(upper ? std::toupper(x) : std::tolower(x));
    }
    return s;
}
inline bool ValidName(const std::string &s) {
    if (s.size() < 3 || s.size() > 200) return false;
    if (s.front()==' ' || s.back()==' ') return false;
    for (unsigned char c : s) if (c < 32 || c == 127) return false;
    return true;
}

// This parser is pure: no network, no SD, no Atmosphere access.
// Important: the TXT itself carries NO BID. The expected BID must come from
// the trusted filename constructed by the verified caller, NEVER a remote index.
inline fetch51::Result ParseExactTxt(const std::string &body,
                                    const std::string &verified_bid,
                                    const std::string &filename_bid,
                                    fetch51::FilterPolicy policy = fetch51::FilterPolicy::Strict) {
    fetch51::Result out;
    if (!fetch51::IsHex16(verified_bid) || !fetch51::IsHex16(filename_bid) ||
        CaseHex(verified_bid, true) != CaseHex(filename_bid, true)) {
        out.status = fetch51::Status::InvalidIdentity;
        return out;
    }
    if (body.find('\0') != std::string::npos) {
        out.status = fetch51::Status::InvalidCheats;
        return out;
    }
    if (body.empty() || body.size() > kMaxBytes) {
        out.status = body.size() > kMaxBytes ? fetch51::Status::TooLarge
                                            : fetch51::Status::InvalidCheats;
        return out;
    }
    std::string name, codes;
    std::unordered_set<std::string> seen;
    bool have_group = false;
    out.status = fetch51::Status::Ready;
    auto finish_group = [&]() -> bool {
        if (!have_group) return true;
        // The actual ibNux 891687F016A18F17.txt contains a descriptive
        // section separator, NOT an executable cheat. Skip only this exact
        // known marker; all other invalid groups remain fail-closed.
        if (name == "Only Bowsers Fury Below" && codes == "20000000\n")
            return true;
        const std::string full = "[" + name + "]\n" + codes;
        if (!seen.insert(name).second) return false;
        if (!fetch51::ValidCode(full.c_str())) {
            ++out.rejected_entries;
            return policy == fetch51::FilterPolicy::ValidEntriesOnly;
        }
        out.entries.push_back({name, full});
        return true;
    };
    size_t from = 0;
    while (from < body.size()) {
        size_t end = body.find('\n', from);
        if (end == std::string::npos) end = body.size();
        std::string line = body.substr(from, end - from);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        from = end == body.size() ? body.size() : end + 1;
        if (line.empty()) continue;
        if (line.front() == '[' && line.back() == ']') {
            if (!finish_group()) { out.status = fetch51::Status::InvalidCheats; break; }
            name = line.substr(1, line.size() - 2);
            if (!ValidName(name) || ++out.source_entries > fetch51::kMaxCheats) {
                out.status = fetch51::Status::InvalidCheats; break;
            }
            have_group = true;
            codes.clear();
        } else {
            if (!have_group || line.find('\0') != std::string::npos) {
                out.status = fetch51::Status::InvalidCheats; break;
            }
            if (line.size() + 1 > kMaxBytes ||
                codes.size() > kMaxBytes - line.size() - 1) {
                out.status = fetch51::Status::TooLarge; break;
            }
            codes += line;
            codes.push_back('\n');
        }
    }
    if (out.status == fetch51::Status::Ready && !finish_group())
        out.status = fetch51::Status::InvalidCheats;
    if (out.status != fetch51::Status::Ready || out.entries.empty()) {
        if (out.status == fetch51::Status::Ready) out.status = fetch51::Status::InvalidCheats;
        out.entries.clear();
    }
    return out;
}

// Strict one-URL lookup. Expected case convention: uppercase title,
// lowercase bid, matching the example from ibnux's GAMES.md.
// Called only when the primary provider has NoExactBid or SourceMissing.
inline fetch51::Result FetchExact(const std::string &live_tid,
                                  const std::string &live_bid,
                                  const std::atomic_bool* cancelled = nullptr,
                                  fetch51::FilterPolicy policy = fetch51::FilterPolicy::Strict) {
    fetch51::Result out;
    if (!fetch51::IsHex16(live_tid) || !fetch51::IsHex16(live_bid) || (cancelled && cancelled->load())) return out;
    const std::string lower_bid = CaseHex(live_bid, false);
    const std::string url = std::string(kBase) + CaseHex(live_tid, true) +
        "/cheats/" + lower_bid + ".txt";
    CURL *curl = curl_easy_init();
    if (!curl) { out.status = fetch51::Status::NetworkError; return out; }
    fetch51::HttpBuffer buffer;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    #if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
#endif
    fetch51::EnableCancellation(curl, cancelled);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "NEBULOX-Provider2/7.56M");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, fetch51::Receive);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buffer);
    out.curl_status = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &out.http_status);
    curl_easy_cleanup(curl);
    if (buffer.overflow) { out.status = fetch51::Status::TooLarge; return out; }
    if (out.curl_status != CURLE_OK) { out.status = fetch51::Status::NetworkError; return out; }
    if (out.http_status == 404) { out.status = fetch51::Status::NoExactBid; return out; }
    if (out.http_status != 200) { out.status = fetch51::Status::HttpError; return out; }
    fetch51::Result parsed = ParseExactTxt(buffer.body, live_bid, lower_bid, policy);
    parsed.http_status = out.http_status;
    parsed.curl_status = out.curl_status;
    return parsed;
}


// Pure decision logic: fail closed on network errors, bad JSON/code or auth.
inline bool IsExactMiss(fetch51::Status status) {
    return status == fetch51::Status::NoExactBid ||
           status == fetch51::Status::SourceMissing;
}
struct RoutedResult {
    fetch51::Result response;
    bool secondary_source = false;
};
// Test-injectable router. At most ONE ibNux request after a primary exact miss.
template <typename Primary, typename Secondary>
inline RoutedResult Route(Primary primary, Secondary secondary) {
    auto first = primary();
    if (!IsExactMiss(first.status)) return {std::move(first), false};
    auto second = secondary();
    return {std::move(second), true};
}
inline RoutedResult FetchWithFallback(const std::string &verified_tid,
                                      const std::string &verified_bid) {
    RoutedResult invalid;
    if (!fetch51::IsHex16(verified_tid) || !fetch51::IsHex16(verified_bid))
        return invalid;
    return Route(
        [&] { return fetch51::FetchExact(verified_tid, verified_bid); },
        [&] { return FetchExact(verified_tid, verified_bid); }
    );
}
}} // namespace nebulox::ibnux56m
