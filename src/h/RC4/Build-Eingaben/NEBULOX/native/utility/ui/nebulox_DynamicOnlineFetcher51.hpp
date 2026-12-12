#pragma once
// FIX7.51: reusable dynamic TID/BID HTTPS adapter; NO filesystem operations.
// REQUIREMENTS: socketInitializeDefault() and curl_global_init() are owned
// by the caller. Invoke from a worker/job, NEVER from an SDL render frame.
// This API MUST receive a TID/BID verified against the selected live process.
// Exactly matching BID only; no cross-build fallback. Syntax != gameplay safety.
#include <atomic>
#include <curl/curl.h>
#include <json-c/json.h>
#include <string>
#include <vector>
#include <cctype>
#include <cstring>
#include <limits>
#include <cstdio>

namespace nebulox { namespace fetch51 {
constexpr size_t kMaxResponse = 512 * 1024;
constexpr unsigned kMaxCheats = 512;
constexpr const char *kSource =
    "https://raw.githubusercontent.com/HamletDuFromage/switch-cheats-db/master/cheats/";

enum class Status {
    Ready, InvalidIdentity, NoExactBid, SourceMissing, NetworkError,
    HttpError, TooLarge, InvalidJson, InvalidBuildGroup, InvalidCheats
};
enum class FilterPolicy { Strict, ValidEntriesOnly };
struct Entry {
    std::string name;
    std::string code;
};
struct Result {
    Status status = Status::InvalidIdentity;
    long http_status = 0;
    CURLcode curl_status = CURLE_OK;
    unsigned source_entries = 0;
    unsigned rejected_entries = 0;
    std::vector<Entry> entries;
};
inline bool IsHex16(const std::string& s) {
    if (s.size() != 16) return false;
    for (unsigned char c : s) if (!std::isxdigit(c)) return false;
    return true;
}
inline std::string UpperHex(std::string s) {
    for (char &c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
inline bool ValidCode(const char *body) {
    if (!body || !*body) return false;
    unsigned lines=0, codes=0, nesting=0;
    const char *start=body;
    for(const char *p=body;; ++p) {
        if(*p!='\n' && *p!='\0') continue;
        const char *a=start, *b=p;
        while(a<b && (*a==' ' || *a=='\r' || *a=='\t')) ++a;
        while(b>a && (b[-1]==' ' || b[-1]=='\r' || b[-1]=='\t')) --b;
        if(a!=b) {
            ++lines;
            if(lines>2048) return false;
            if(lines==1) {
                if(*a!='[' || b[-1]!=']' || b-a<3 || b-a>202) return false;
            } else {
                unsigned tokens=0, word=0;
                for(const char *s=a;s<b;++s) {
                    if(*s==' ' || *s=='\t') {
                        if(word) {if(word!=8) return false; ++tokens; word=0;}
                    } else if(std::isxdigit(static_cast<unsigned char>(*s))) {
                        ++word;
                        if(word>8) return false;
                    } else return false;
                }
                if(word) {if(word!=8) return false; ++tokens;}
                if(tokens==1) {
                    if(*a=='8') {
                        if(++nesting>16) return false;
                    } else if(b-a==8 && std::memcmp(a,"20000000",8)==0) {
                        if(nesting==0) return false;
                        --nesting;
                    } else return false;
                } else if(tokens<2 || tokens>3) return false;
                ++codes;
            }
        }
        if(*p=='\0') break;
        start=p+1;
    }
    return lines>=2 && codes>0 && nesting==0;
}


// Pure parse helper: unit-testable without internet, SD or Atmosphere.
inline Result ParseExact(const std::string& response, const std::string& bid,
                         FilterPolicy policy = FilterPolicy::Strict) {
    Result out;
    if (!IsHex16(bid)) return out;
    if (response.size() > kMaxResponse) { out.status = Status::TooLarge; return out; }
    json_tokener *tok = json_tokener_new_ex(64);
    if (!tok) { out.status = Status::InvalidJson; return out; }
    json_object *root = json_tokener_parse_ex(tok, response.data(),
                                               static_cast<int>(response.size()));
    const auto err = json_tokener_get_error(tok);
    const auto consumed = json_tokener_get_parse_end(tok);
    json_tokener_free(tok);
    if (err != json_tokener_success || !root ||
        response.find_first_not_of(" \t\r\n", consumed) != std::string::npos ||
        !json_object_is_type(root, json_type_object)) {
        if (root) json_object_put(root);
        out.status = Status::InvalidJson;
        return out;
    }
    json_object *found = nullptr;
    unsigned matches = 0;
    json_object_object_foreach(root, key, value) {
        if (IsHex16(key) && UpperHex(key) == UpperHex(bid)) {
            found = value;
            ++matches;
        }
    }
    if (!matches) {
        out.status = Status::NoExactBid;
        json_object_put(root);
        return out;
    }
    if (matches != 1 || !json_object_is_type(found, json_type_object)) {
        out.status = Status::InvalidBuildGroup;
        json_object_put(root);
        return out;
    }
    out.status = Status::Ready;
    json_object_object_foreach(found, name, body) {
        if (++out.source_entries > kMaxCheats) {
            out.status = Status::InvalidCheats; break;
        }
        const size_t n = std::strlen(name);
        if (!json_object_is_type(body, json_type_string)) {
            out.status = Status::InvalidCheats; break;
        }
        const auto text = json_object_get_string(body);
        if (n < 3 || n > 200 || !text ||
            std::strlen(text) != static_cast<std::size_t>(json_object_get_string_len(body)) ||
            !ValidCode(text)) {
            ++out.rejected_entries;
            if (policy == FilterPolicy::ValidEntriesOnly) continue;
            out.status = Status::InvalidCheats; break;
        }
        out.entries.push_back({name, text});
    }
    json_object_put(root);
    if (out.status != Status::Ready || out.entries.empty()) {
        if (out.status == Status::Ready) out.status = Status::InvalidCheats;
        out.entries.clear(); // never expose partial/ambiguous imports
    }
    return out;
}

struct HttpBuffer { std::string body; bool overflow = false; };
inline size_t Receive(char *p, size_t count, size_t num, void *userdata) {
    HttpBuffer *b = static_cast<HttpBuffer*>(userdata);
    if (!count || num > std::numeric_limits<size_t>::max()/count) {
        b->overflow = true; return 0;
    }
    const size_t len = count*num;
    if (b->body.size() > kMaxResponse || len > kMaxResponse-b->body.size()) {
        b->overflow = true; return 0;
    }
    b->body.append(p, len);
    return len;
}

// Caller has already verified the live TID/BID and initialized sockets/curl.
// This function never writes to files, the cheat DB or Atmosphere.
inline void EnableCancellation(CURL* curl, const std::atomic_bool* cancelled) {
    if (!cancelled) return;
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, cancelled);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION,
        +[](void* context, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
            return static_cast<int>(static_cast<const std::atomic_bool*>(context)->load());
        });
}

inline Result FetchExact(const std::string& title_id, const std::string& live_bid,
                         const std::atomic_bool* cancelled = nullptr,
                         FilterPolicy policy = FilterPolicy::Strict) {
    Result out;
    if (!IsHex16(title_id) || !IsHex16(live_bid) || (cancelled && cancelled->load())) return out;
    CURL *c = curl_easy_init();
    if (!c) {out.status = Status::NetworkError; out.curl_status = CURLE_FAILED_INIT; return out;}
    HttpBuffer buffer;
    const std::string url = std::string(kSource) + UpperHex(title_id) + ".json";
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTPS));
#endif
    EnableCancellation(c, cancelled);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 18L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "NEBULOX-DynamicFetcher/7.51");
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, Receive);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &buffer);
    out.curl_status = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &out.http_status);
    curl_easy_cleanup(c);
    if (buffer.overflow) {out.status = Status::TooLarge; return out;}
    if (out.curl_status != CURLE_OK) {out.status = Status::NetworkError; return out;}
    if (out.http_status == 404) {out.status = Status::SourceMissing; return out;}
    if (out.http_status != 200) {out.status = Status::HttpError; return out;}
    Result parsed = ParseExact(buffer.body, live_bid, policy);
    parsed.http_status = out.http_status;
    parsed.curl_status = out.curl_status;
    return parsed;
}
}} // namespace nebulox::fetch51
