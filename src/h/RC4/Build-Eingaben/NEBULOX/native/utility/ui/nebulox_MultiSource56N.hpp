#pragma once
// FIX7.56N: exact TID/BID TWO-provider collection, code-level dedup in RAM.
// Does not write SD or change cheat state. Uses existing vetted HTTPS adapters.
#include "ui/nebulox_IbNuxProvider56M.hpp"
#include <string>
#include <vector>
#include <unordered_set>
#include <algorithm>
#include <cctype>
#include <utility>

namespace nebulox { namespace dual56n {
struct Combined {
    fetch51::Result response;
    unsigned primary_added = 0;
    unsigned secondary_added = 0;
    unsigned duplicates_removed = 0;
    unsigned same_name_variants = 0;
    unsigned capacity_skipped = 0;
    bool primary_valid = false;
    bool secondary_valid = false;
    fetch51::Status primary_status = fetch51::Status::InvalidIdentity;
    fetch51::Status secondary_status = fetch51::Status::InvalidIdentity;
};
inline std::string NormalizeName(std::string v) {
    while(!v.empty() && std::isspace(static_cast<unsigned char>(v.front()))) v.erase(v.begin());
    while(!v.empty() && std::isspace(static_cast<unsigned char>(v.back()))) v.pop_back();
    for(char &c:v) c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return v;
}
// Canonical instructions only (not display names): remove whitespace, uppercase
// hex, retain line order. This detects exact opcode sequences despite spacing
// and header differences; it DOES NOT prove semantic equivalence of code.
inline std::string CodeKey(const std::string &source) {
    const size_t eol=source.find('\n');
    if(eol==std::string::npos) return {};
    std::string key, line;
    for(size_t i=eol+1;i<=source.size();++i) {
        const char c=i==source.size()?'\n':source[i];
        if(c=='\n') {
            if(!line.empty()) { key+=line; key.push_back('|'); line.clear(); }
        } else if(!std::isspace(static_cast<unsigned char>(c))) {
            line.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        }
    }
    return key;
}
inline bool ValidEntry(const fetch51::Entry &e) {
    if(e.name.size()<3 || e.name.size()>160 || !fetch51::ValidCode(e.code.c_str())) return false;
    const size_t eol=e.code.find('\n');
    if(eol==std::string::npos || e.code.front()!='[' || eol<3 || e.code[eol-1]!=']') return false;
    // Hamlet JSON uses the fully bracketed header as the name,
    // whereas ibNux TXT parser stores the bare header name.
    // Accept both identities ONLY when they match the code's first line.
    std::string label = NormalizeName(e.name);
    if(label.size() >= 2 && label.front() == '[' && label.back() == ']')
        label = NormalizeName(label.substr(1, label.size()-2));
    return NormalizeName(e.code.substr(1,eol-2)) == label && !CodeKey(e.code).empty();
}
inline bool ValidSource(const fetch51::Result &r) {
    if(r.status!=fetch51::Status::Ready || r.entries.empty() ||
       r.entries.size()>fetch51::kMaxCheats) return false;
    for(const auto &e:r.entries) if(!ValidEntry(e)) return false;
    return true;
}

// Both functions are called EXACTLY ONCE, even when primary has matches.
// Primary entries retain order and name. Secondary is appended if its opcode
// sequence isn't identical. Name collisions with DIFFERENT opcodes receive a
// safe suffix, preserving both variants without conflating them.
template<class Primary, class Secondary>
inline Combined Combine(Primary primary, Secondary secondary) {
    Combined out;
    auto first=primary();
    auto second=secondary();
    out.primary_status=first.status;
    out.secondary_status=second.status;
    out.primary_valid=ValidSource(first);
    out.secondary_valid=ValidSource(second);
    if(!out.primary_valid && !out.secondary_valid) {
        out.response.status=first.status;
        if(first.status==fetch51::Status::Ready) out.response.status=fetch51::Status::InvalidCheats;
        else if(ibnux56m::IsExactMiss(first.status)) {
            out.response.status=second.status;
            if(second.status==fetch51::Status::Ready) out.response.status=fetch51::Status::InvalidCheats;
            else if(ibnux56m::IsExactMiss(second.status)) out.response.status=fetch51::Status::NoExactBid;
        }
        return out;
    }
    out.response.status=fetch51::Status::Ready;
    std::unordered_set<std::string> codekeys;
    std::unordered_set<std::string> names;
    auto insert=[&](const fetch51::Entry &e,bool from_second) {
        std::string key=CodeKey(e.code);
        if(codekeys.find(key)!=codekeys.end()) { ++out.duplicates_removed; return; }
        if(out.response.entries.size()>=fetch51::kMaxCheats) { ++out.capacity_skipped; return; }
        fetch51::Entry candidate=e;
        std::string namekey=NormalizeName(candidate.name);
        if(names.find(namekey)!=names.end()) {
            // Same label but different code: treat as distinct variation, not a duplicate.
            // Never silently replace the primary or put two cheats under one identity.
            unsigned variant=1;
            const std::string base=candidate.name;
            do {
                const std::string suffix=variant==1 ? " (ibNux variant)" :
                    " (ibNux variant " + std::to_string(variant) + ")";
                if(base.size()+suffix.size()>160) { ++out.capacity_skipped; return; }
                candidate.name=base+suffix;
                namekey=NormalizeName(candidate.name);
                if(++variant>fetch51::kMaxCheats+1) { ++out.capacity_skipped; return; }
            } while(names.find(namekey)!=names.end());
            const size_t eol=candidate.code.find('\n');
            candidate.code="["+candidate.name+"]"+candidate.code.substr(eol);
            if(!ValidEntry(candidate)) { ++out.capacity_skipped; return; }
            ++out.same_name_variants;
        }
        codekeys.insert(std::move(key));
        names.insert(namekey);
        out.response.entries.push_back(std::move(candidate));
        if(from_second) ++out.secondary_added; else ++out.primary_added;
    };
    if(out.primary_valid) for(const auto &e:first.entries) insert(e,false);
    if(out.secondary_valid) for(const auto &e:second.entries) insert(e,true);
    out.response.source_entries=static_cast<unsigned>(out.response.entries.size());
    if(out.response.entries.empty()) out.response.status=fetch51::Status::InvalidCheats;
    return out;
}
inline Combined FetchBothExact(const std::string &verified_tid,
                               const std::string &verified_bid) {
    if(!fetch51::IsHex16(verified_tid) || !fetch51::IsHex16(verified_bid)) return {};
    return Combine(
        [&]{return fetch51::FetchExact(verified_tid,verified_bid);},
        [&]{return ibnux56m::FetchExact(verified_tid,verified_bid);}
    );
}
}} // nebulox::dual56n
