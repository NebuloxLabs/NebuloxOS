#pragma once
// FIX7.56O: TWO INDEPENDENT exact-source files in RAM. NO merge or dedup.
// No filesystem writes. Caller initializes sockets/curl and validates live TID/BID/PID.
#include "ui/nebulox_MultiSource56N.hpp" // reuse strict source validation only
#include <array>
#include <utility>
#include <string>
#include <vector>

namespace nebulox { namespace sourcefiles56o {
enum class Provider : unsigned { Hamlet = 0, IbNux = 1 };
struct File {
    Provider provider = Provider::Hamlet;
    fetch51::Result response;
    bool valid = false;
    std::string filename; // exact BID.txt, same filename allowed from different providers
};
struct Batch {
    std::array<File, 2> files;
    unsigned available = 0;
};
inline const char *Label(Provider p) {
    return p == Provider::Hamlet ? "HamletDuFromage" : "ibNux";
}
// Always call each source exactly once, even when the first source succeeds or fails.
template<class First, class Second>
inline Batch Collect(const std::string &tid, const std::string &bid,
                     First fetch_primary, Second fetch_secondary) {
    Batch result;
    if(!fetch51::IsHex16(tid) || !fetch51::IsHex16(bid)) return result;
    result.files[0].provider = Provider::Hamlet;
    result.files[1].provider = Provider::IbNux;
    result.files[0].filename = bid + ".txt";
    result.files[1].filename = bid + ".txt";
    result.files[0].response = fetch_primary();
    result.files[1].response = fetch_secondary();
    for(auto &file : result.files) {
        file.valid = dual56n::ValidSource(file.response);
        if(file.valid) ++result.available;
        else {
            // A successfully downloaded file can still fail structural validation.
            // Never misreport this as a TLS/network failure.
            if (file.response.status == fetch51::Status::Ready)
                file.response.status = fetch51::Status::InvalidCheats;
            file.response.entries.clear(); // no partial display or import
        }
    }
    return result;
}
inline Batch FetchBothExact(const std::string &tid, const std::string &bid,
                            const std::atomic_bool* cancelled = nullptr,
                            fetch51::FilterPolicy policy = fetch51::FilterPolicy::Strict) {
    return Collect(tid, bid,
        [&] { return fetch51::FetchExact(tid, bid, cancelled, policy); },
        [&] { return ibnux56m::FetchExact(tid, bid, cancelled, policy); });
}
// A response from either source is usable regardless of the other source's error.
// Failure is reported only when both independent source slots are unusable.
inline fetch51::Status SummaryStatus(const Batch &batch) {
    if(batch.available) return fetch51::Status::Ready;
    const auto a = batch.files[0].response.status;
    const auto b = batch.files[1].response.status;
    if((a == fetch51::Status::NoExactBid || a == fetch51::Status::SourceMissing) &&
       (b == fetch51::Status::NoExactBid || b == fetch51::Status::SourceMissing))
        return fetch51::Status::NoExactBid;
    // An HTTP 200 with bad content must not be mislabeled "network error".
    const auto malformed = [](fetch51::Status s) {
        return s == fetch51::Status::InvalidJson ||
               s == fetch51::Status::InvalidBuildGroup ||
               s == fetch51::Status::InvalidCheats ||
               s == fetch51::Status::TooLarge;
    };
    if (malformed(a) || malformed(b)) return fetch51::Status::InvalidCheats;
    return fetch51::Status::NetworkError;
}
}} // namespace nebulox::sourcefiles56o
