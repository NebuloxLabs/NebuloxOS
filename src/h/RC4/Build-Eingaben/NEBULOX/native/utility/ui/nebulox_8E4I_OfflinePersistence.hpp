#pragma once
// NEBULOX_8E4I_OFFLINE_PERSISTENCE
// Fail-closed native toggle persistence. Never writes if process state is ambiguous.
#include <switch.h>
#include <switch/services/pm.h>
#include <ui/nebulox_AtmosphereCheatIpc.hpp>
#include <ui/nebulox_AtmosphereToggleWriter.hpp>
#include <ui/nebulox_8E2P_AtmosphereTxtMerge.hpp>
#include <string>
#include <vector>
#include <cstdio>
#include <cerrno>
#include <sys/stat.h>

namespace nebulox::offlinepersist {
// Atmosphère 1.12.2 reserves the last byte of its 64 KiB text buffer for NUL.
inline constexpr std::size_t MaxDmntTextBytes = 64 * 1024 - 1;

struct Outcome { bool ok=false; std::string reason; };

// NEBULOX_8E4M_PM_NOT_FOUND
// Atmosphere PM GetApplicationProcessId returns 0x20F if no application exists.
// Any other failure, including PM initialization failure, remains unsafe.
inline bool NoApplicationRunning() {
    Result rc=pmdmntInitialize();
    if(R_FAILED(rc)) return false;
    u64 pid=~u64(0);
    rc=pmdmntGetApplicationProcessId(&pid);
    pmdmntExit();
    return (unsigned(rc)==0x0000020Fu) || (R_SUCCEEDED(rc) && pid==0);
}


template<class Guard>
inline Outcome SaveToggleStates(const std::string& path,
                                const std::vector<nebulox::togglewriter::Entry>& selected,
                                Guard mayWrite) {
    if (selected.empty() || !mayWrite()) return {false, "Spielstatus nicht frei"};
    bool exists=false;
    if(!nebulox::togglewriter::ExistsOrError(path,exists))
        return {false,"Toggle-Datei nicht pruefbar"};
    std::string original;
    if(exists && !nebulox::togglewriter::ReadText(path,original))
        return {false,"Toggle-Datei nicht lesbar"};
    for (const auto& entry : selected) {
        if (!nebulox::togglewriter::ValidName(entry.name)) return {false, "Ungueltiger Cheat-Name"};
    }
    // A differently spelled raw header must not silently become a second toggle.
    size_t line_begin=0;
    while(line_begin<original.size()) {
        const size_t end=original.find('\n',line_begin);
        std::string line=original.substr(line_begin,
            end==std::string::npos ? std::string::npos : end-line_begin);
        if(!line.empty() && line.back()=='\r') line.pop_back();
        if(line.size()>=3 && line.front()=='[' && line.back()==']') {
            const std::string raw=line.substr(1,line.size()-2);
            for (const auto& entry : selected)
                if (raw != entry.name &&
                    nebulox::atmospheremerge::Trim(raw) == nebulox::atmospheremerge::Trim(entry.name))
                    return {false, "Abweichende Toggle-Namensform; kein Schreibzugriff"};
        }
        if(end==std::string::npos) break;
        line_begin=end+1;
    }
    std::string updated = original;
    for (const auto& entry : selected) {
        auto merged = nebulox::togglewriter::UpdateExisting(updated, entry);
        if (!merged.valid) return {false, merged.error};
        updated = std::move(merged.content);
    }
    if (updated.size() > MaxDmntTextBytes) return {false, "Toggle-Datei zu gross."};
    if (exists && original == updated) return {true, "Unveraendert"};

    // Recheck immediately before filesystem modifications.
    if(!mayWrite())
        return {false,"Prozessstatus vor Speicherung geaendert"};

    // NEBULOX_8E4J_RECOVERABLE_COMMIT
    // Preserve old file, refuse unresolved transactions, and never overwrite
    // any recovery artifact. Do not touch an existing .nebulox.failed file.
    const std::string temp=path+".nebulox.8e4i.tmp";
    const std::string failed=path+".nebulox.failed";
    const std::string legacy_tmp=path+".nebulox.tmp";
    const std::string legacy_bak=path+".nebulox.bak";
    const std::string legacy_rollback=path+".nebulox.rollback";
    const std::string pending_commit=path+".nebulox.commit.old";
    bool occupied=false;
    for(const auto &sidecar:{temp,failed,legacy_tmp,legacy_bak,legacy_rollback,pending_commit}) {
        if(!nebulox::togglewriter::ExistsOrError(sidecar,occupied)||occupied)
            return {false,"Offene Wiederherstellungsdatei; manuell pruefen"};
    }

    // NEBULOX_8E4K_PRECOMMIT_CLEANUP
    // Only remove temp on a verified pre-commit abort. Never erase a backup
    // or an unverified recovery artifact. Cleanup failure stays visible.
    if(!nebulox::togglewriter::WriteExclusive(temp,updated))
        return {false,"Temp-Schreiben fehlgeschlagen; Dateireste manuell pruefen"};
    std::string check;
    if(!nebulox::togglewriter::ReadText(temp,check)||check!=updated)
        return {false,"Temp nicht verifiziert; Datei manuell pruefen"};

    auto abort_precommit = [&](const char *reason)->Outcome {
        if(::unlink(temp.c_str())!=0)
            return {false,std::string(reason)+"; Temp-Bereinigung fehlgeschlagen"};
        return {false,reason};
    };

    std::string backup;
    if(exists) {
        for(unsigned i=1;i<=9999;++i) {
            const auto candidate=path+".nebulox.backup."+std::to_string(i);
            if(!nebulox::togglewriter::ExistsOrError(candidate,occupied))
                return abort_precommit("Backup-Status nicht pruefbar");
            if(!occupied) {backup=candidate;break;}
        }
        if(backup.empty()) return abort_precommit("Kein freier Backup-Name");
        if(!nebulox::togglewriter::WriteExclusive(backup,original))
            return abort_precommit("Backup fehlgeschlagen; Backup-Datei pruefen");
        if(!nebulox::togglewriter::ReadText(backup,check)||check!=original)
            return abort_precommit("Backup nicht verifiziert; Backup manuell pruefen");
    }

    // Revalidate both services once more, after preparing the transaction.
    if(!mayWrite())
        return abort_precommit("Spielstatus vor Commit geaendert");

    // NEBULOX_8E4O_SAFE_COMMIT
    // On Switch FAT/exFAT rename(temp, existing_target) can fail with EEXIST.
    // Move the verified original to a reserved recovery name first, then
    // install the verified temp. This is recoverable, NOT power-loss atomic.
    // A recovery sidecar is never removed automatically after a failed commit.
    const std::string recovery=path+".nebulox.commit.old";
    if(!nebulox::togglewriter::ExistsOrError(recovery,occupied)||occupied)
        return abort_precommit("Offene Commit-Sicherung; manuell pruefen");
    if(exists) {
        // Refuse to move a destination modified since the snapshot.
        if(!nebulox::togglewriter::ReadText(path,check)||check!=original)
            return abort_precommit("Original vor Commit veraendert");
        if(::rename(path.c_str(),recovery.c_str())!=0) {
            const int e=errno;
            char msg[96];
            std::snprintf(msg,sizeof(msg),"Original nicht gesichert (errno=%d)",e);
            return abort_precommit(msg);
        }
    } else {
        // A file appearing after the initial probe must not be overwritten.
        bool appeared=false;
        if(!nebulox::togglewriter::ExistsOrError(path,appeared)||appeared)
            return abort_precommit("Toggle-Ziel vor Commit veraendert");
    }

    if(::rename(temp.c_str(),path.c_str())!=0) {
        const int e=errno;
        if(exists) {
            bool target_present=false;
            if(!nebulox::togglewriter::ExistsOrError(path,target_present) || target_present ||
               ::rename(recovery.c_str(),path.c_str())!=0)
                return {false,"Commit fehlgeschlagen; Recovery manuell pruefen"};
        }
        char msg[96];
        std::snprintf(msg,sizeof(msg),"Commit fehlgeschlagen (errno=%d); Original erhalten",e);
        return {false,msg};
    }

    if(!nebulox::togglewriter::ReadText(path,check)||check!=updated) {
        // Preserve both versions. Do not attempt a potentially destructive
        // automatic rollback on an unverified target.
        return {false,"Commit nicht verifiziert; Recovery manuell pruefen"};
    }
    // Verified commit: remove only our transient recovery sidecar.
    // A persistent verified numbered backup still preserves the old state.
    if(exists && ::unlink(recovery.c_str())!=0)
        return {true,"Gespeichert; Commit-Sicherung bitte pruefen"};
    return {true,"Gespeichert"};
}

inline Outcome TrySave(u64 tid, const std::string &bid,
                       const std::string &name,
                       const std::vector<u32> &opcodes, bool desired) {
    if(!tid || bid.size()!=16 || !nebulox::togglewriter::ValidName(name)
       || opcodes.empty()) return {false,"Ungueltige Identitaet"};
    for(char c:bid) if(!((c>='0'&&c<='9')||(c>='A'&&c<='F')||(c>='a'&&c<='f')))
        return {false,"Ungueltige Build-ID"};

    const auto mayWrite = [tid] {
        return NoApplicationRunning() && nebulox::buildid::ProbeAtmosphereCheatBuildId(tid).status ==
            nebulox::buildid::DmntProbeStatus::NoCheatProcess;
    };
    if (!mayWrite()) return {false, "Spielstatus nicht frei"};

    char tid_text[17]={};
    std::snprintf(tid_text,sizeof(tid_text),"%016llX",
                  static_cast<unsigned long long>(tid));
    const std::string dir="sdmc:/atmosphere/contents/"+
        std::string(tid_text)+"/cheats/";
    const std::string cheat_file=dir+bid+".txt";
    std::string cheat_text;
    if(!nebulox::togglewriter::ReadText(cheat_file,cheat_text))
        return {false,"Installierte Build-ID-Cheatdatei fehlt"};

    std::vector<nebulox::atmospheremerge::Section> sections;
    if(!nebulox::atmospheremerge::Parse(cheat_text,sections))
        return {false,"Cheatdatei nicht eindeutig lesbar"};
    // NEBULOX_FIX7_56B_TRAILING_SPACE_IDENTITY
    // atmospheremerge::Parse canonicalizes section titles by trimming
    // surrounding whitespace, while the original DB/Atmosphere toggle
    // header may retain a trailing space before the closing bracket.
    // Compare canonical names + all opcodes, but keep the ORIGINAL
    // requested header bytes when updating toggles.txt.
    const std::string canonical = nebulox::atmospheremerge::Trim(name);
    unsigned matches=0;
    for(const auto &section:sections) {
        if(nebulox::atmospheremerge::Trim(section.name)!=canonical)
            continue;
        ++matches;
        if(section.opcodes.size()!=opcodes.size())
            return {false,"Opcode-Anzahl stimmt nicht"};
        for(size_t i=0;i<opcodes.size();++i) {
            char word[9]={};
            std::snprintf(word,sizeof(word),"%08X",opcodes[i]);
            std::string actual=section.opcodes[i];
            for(char &c:actual) if(c>='a'&&c<='f') c=char(c-'a'+'A');
            if(actual!=word) return {false,"Opcode-Abgleich fehlgeschlagen"};
        }
    }
    if(matches!=1) return {false,"Cheat-Name fehlt oder ist mehrdeutig"};

    return SaveToggleStates(dir + "toggles.txt", {{name, desired}}, mayWrite);
}
} // namespace nebulox::offlinepersist
