#include "home_boot.hpp"
#include "localization.hpp"
#include "sd_paths.hpp"
#include "release_version.hpp"

#include <cstdio>
#include <switch.h>

namespace native_home::boot {
namespace {

constinit Journal journal;
constinit bool trackingRuntime = true;
constexpr long MaxLogBytes = 512 * 1024;

const char* status(Outcome outcome) {
    switch (outcome) {
        case Outcome::Ok: return "OK";
        case Outcome::Failed: return "FAIL";
        case Outcome::Info: return "INFO";
        case Outcome::Deferred: return "DEFERRED";
    }
    return "";
}

bool writeStep(std::FILE* out, std::size_t index, const Step& step, bool compact = false) {
    if (std::fprintf(out, "%02zu %s %s %s%s", index + 1, step.phase, step.function, status(step.outcome),
                     step.required || compact ? "" : " optional") < 0) return false;
    int written = 0;
    if (step.codeKind == CodeKind::Horizon) {
        written = compact ? std::fprintf(out, " 0x%08X", step.code) :
            std::fprintf(out, " rc=0x%08X module=%u description=%u",
                         step.code, resultModule(step.code), resultDescription(step.code));
    } else if (step.codeKind == CodeKind::Native) {
        written = std::fprintf(out, " native-code=%d", static_cast<std::int32_t>(step.code));
    }
    return written >= 0 && std::fputc('\n', out) != EOF;
}

} // namespace

void result(const char* phase, const char* function, std::uint32_t code, bool required) {
    journal.add({phase, function, R_SUCCEEDED(code) ? Outcome::Ok : Outcome::Failed,
                 CodeKind::Horizon, code, required});
}

void native(const char* phase, const char* function, int code, bool okay, bool required) {
    journal.add({phase, function, okay ? Outcome::Ok : Outcome::Failed,
                 CodeKind::Native, static_cast<std::uint32_t>(code), required});
}

void note(const char* phase, const char* function, Outcome outcome) {
    journal.add({phase, function, outcome, CodeKind::None, 0, false});
}

void saveReport() {
    if (!fsdevGetDeviceFileSystem("sdmc") || !nebulox::sd::ensureDirectory(nebulox::sd::layout().logs)) return;
    const auto path = std::string(nebulox::sd::layout().logs) + "/home_boot.log";
    auto* out = std::fopen(path.c_str(), "ab");
    if (!out) return;
    if (std::fseek(out, 0, SEEK_END) == 0) {
        const long bytes = std::ftell(out);
        if (bytes >= 0 && bytes < MaxLogBytes) {
            std::fprintf(out, "\nNEBULOX HOME BOOT build=" NEBULOX_RELEASE_VERSION
                         " hos=0x%06X applet=%u focus=%u nso=%u\n", hosversionGet(),
                         static_cast<unsigned>(appletGetAppletType()), static_cast<unsigned>(appletGetFocusState()),
                         static_cast<unsigned>(envIsNso()));
            for (std::size_t i = 0; i < journal.count; ++i)
                if (!writeStep(out, i, journal.steps[i])) break;
        }
    }
    std::fclose(out);
}

void printFailure(localization::Language language, bool rendererHeapReady) {
    const auto print = [language](std::string_view message) {
        std::puts(localization::owned(message, language).c_str());
    };
    const auto version = hosversionGet();
    print("NEBULOX HOME " NEBULOX_RELEASE_DISPLAY ": Initialisierung fehlgeschlagen.");
    std::printf("Firmware: %u.%u.%u  Applet: %u\n", version >> 16, (version >> 8) & 0xff, version & 0xff,
                static_cast<unsigned>(appletGetAppletType()));
    if (const auto* failure = journal.failure()) {
        char message[192]{};
        std::snprintf(message, sizeof(message), "Abbruch in %s / %s", failure->phase, failure->function);
        print(message);
        if (failure->codeKind == CodeKind::Horizon) {
            std::snprintf(message, sizeof(message), "Result: 0x%08X  Modul: %u  Beschreibung: %u",
                          failure->code, resultModule(failure->code), resultDescription(failure->code));
            print(message);
        } else if (failure->codeKind == CodeKind::Native) {
            std::snprintf(message, sizeof(message), "Lokaler Fehlercode: %d", static_cast<std::int32_t>(failure->code));
            print(message);
        }
    }
    print("Ausschalten und HOME-Überschreibung wie dokumentiert deaktivieren.");
    print("Letzte Startschritte:");
    constexpr std::size_t RecentSteps = 14;
    const auto first = journal.count > RecentSteps ? journal.count - RecentSteps : 0;
    for (std::size_t i = first; i < journal.count; ++i) writeStep(stdout, i, journal.steps[i], true);
    if (!rendererHeapReady) print("Für den Grafiktest stehen weniger als 192 MiB Heap bereit.");
}

} // namespace native_home::boot

// Capture the real calls made by libnx __appInit() without reinitializing
// services or taking over that function and its fatal-error policy.
#define NBX_TRACE_RUNTIME_RESULT(function) \
    extern "C" Result __real_##function(); \
    extern "C" Result __wrap_##function() { \
        const Result rc = __real_##function(); \
        if (native_home::boot::trackingRuntime) native_home::boot::result("libnx", #function, rc); \
        return rc; \
    }

NBX_TRACE_RUNTIME_RESULT(smInitialize)
NBX_TRACE_RUNTIME_RESULT(appletInitialize)
NBX_TRACE_RUNTIME_RESULT(hidInitialize)
NBX_TRACE_RUNTIME_RESULT(timeInitialize)
NBX_TRACE_RUNTIME_RESULT(fsInitialize)
#undef NBX_TRACE_RUNTIME_RESULT

extern "C" Result __real_setsysInitialize();
extern "C" Result __wrap_setsysInitialize() {
    const Result rc = __real_setsysInitialize();
    if (native_home::boot::trackingRuntime)
        native_home::boot::result("libnx", "setsysInitialize (version fallback)", rc, false);
    return rc;
}

extern "C" Result __real_setsysGetFirmwareVersion(SetSysFirmwareVersion*);
extern "C" Result __wrap_setsysGetFirmwareVersion(SetSysFirmwareVersion* version) {
    const Result rc = __real_setsysGetFirmwareVersion(version);
    if (native_home::boot::trackingRuntime)
        native_home::boot::result("libnx", "setsysGetFirmwareVersion", rc, false);
    return rc;
}

extern "C" int __real_fsdevMountSdmc();
extern "C" int __wrap_fsdevMountSdmc() {
    const int rc = __real_fsdevMountSdmc();
    if (native_home::boot::trackingRuntime)
        native_home::boot::native("libnx", "fsdevMountSdmc", rc, rc == 0, false);
    return rc;
}

extern "C" void userAppInit() {
    native_home::boot::trackingRuntime = false;
    native_home::boot::note("runtime", "libnx __appInit", native_home::boot::Outcome::Ok);
}
