#include "application/native_boot.hpp"
#include "platform/native_game_memory.hpp"
#include "platform/embedded_assets.hpp"
#include <JSystem/JKernel/JKRDisposer.hpp>
#include <JSystem/JKernel/JKRFileLoader.hpp>
#include <Game/System/HeapMemoryWatcher.hpp>
#include <JSystem/JKernel/JKRExpHeap.hpp>
#include <revolution/dvd.h>
#include <revolution/os.h>
#include <array>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <sys/resource.h>

namespace {
void require(bool ok, const char* reason) { if (!ok) throw std::runtime_error(reason); }
struct Video : galaxy::platform::VideoBackend {
    unsigned retraces = 0;
    void retrace(const galaxy::platform::VideoOutput& output) override {
        require(!output.configured && output.black, "check must not request display ownership");
        ++retraces;
    }
};
unsigned disposed = 0;
struct Consumer : JKRDisposer {
    ~Consumer() override {
        (void)VIGetRetraceCount();
        require(DVDConvertPathToEntrynum("/LayoutData/TitleLogo.arc") >= 0, "DVD remains live during heap disposal");
        require(galaxy::platform::embedded_asset(galaxy::platform::EmbeddedAsset::story_progress).size() != 0,
                "embedded storage remains live during heap disposal");
        ++disposed;
    }
};
void check() {
    DVDInit(); VIInit();
    require(!JKRFileLoader::getGlbResource("missing-bootstrap-resource", nullptr), "archive volume service initialized");
    HeapMemoryWatcher::createRootHeap();
    require(JKRHeap::sRootHeap && HeapMemoryWatcher::sRootHeapGDDR3, "Petari root heap startup");
    (void)new (JKRHeap::sRootHeap, 0) Consumer;
    auto* bytes = JKRHeap::sRootHeap->alloc(4096, 32);
    require(bytes, "root allocation"); JKRHeap::sRootHeap->free(bytes);
    DVDFileInfo file{};
    require(DVDOpen("/LayoutData/TitleLogo.arc", &file), "open actual title archive");
    alignas(32) std::array<unsigned char, 32> header{};
    const auto read = DVDReadPrio(&file, header.data(), header.size(), 0, 2);
    const bool closed = DVDClose(&file);
    require(read == static_cast<int>(header.size()) && closed, "DVD worker read/close");
    require((header[0]=='Y' && header[1]=='a' && header[2]=='z' && header[3]=='0') ||
            (header[0]=='R' && header[1]=='A' && header[2]=='R' && header[3]=='C'), "original title archive header");
    const auto before = OSGetTime();
    VIWaitForRetrace(); VIWaitForRetrace();
    require(OSGetTime() > before, "monotonic game clock");
}
}
int main(int argc, char** argv) {
    if (argc != 3) { std::fprintf(stderr, "usage: galaxy_bootstrap_check EXTRACTED_DISC EMBEDDED\n"); return 2; }
    try {
        struct FailingVideo : Video {
            std::uint64_t monotonic_ns() override { throw std::runtime_error("injected backend failure"); }
        } failing;
        bool rolled_back = false;
        try { galaxy::application::NativeBoot boot(argv[1], argv[2], failing); }
        catch (const std::runtime_error& error) { rolled_back = std::string(error.what()) == "injected backend failure"; }
        require(rolled_back && !JKRHeap::sRootHeap, "failed video startup rolls back DVD/assets/arenas");
        Video video;
        // Two lifetimes also exercise worker join, arena release and clock reuse.
        for (unsigned i = 0; i < 2; ++i) {
            galaxy::application::NativeBoot boot(argv[1], argv[2], video);
            bool duplicate = false;
            try { galaxy::application::NativeBoot second(argv[1], argv[2], video); }
            catch (const std::logic_error&) { duplicate = true; }
            require(duplicate, "duplicate application startup rejected");
            check();
        }
        require(!JKRHeap::sRootHeap && disposed == 2, "application shutdown disposes consumers and releases roots");
        rusage usage{}; require(!getrusage(RUSAGE_SELF, &usage), "memory measurement");
#ifdef __APPLE__
        const auto peak_kib = usage.ru_maxrss / 1024;
#else
        const auto peak_kib = usage.ru_maxrss;
#endif
        std::printf("platform_startup=PASS rollback=PASS lifetimes=2 retraces=%u arenas_mib=96 peak_rss_kib=%ld game_boot=NOT_TESTED display=UNTOUCHED audio=UNTOUCHED\n", video.retraces, peak_kib);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "startup failed: %s\n", error.what()); return 1;
    }
}
