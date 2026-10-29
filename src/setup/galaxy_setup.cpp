#include "assets/bytes.hpp"
#include "setup/prepare.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <ftw.h>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace galaxy::setup;

namespace {
constexpr char marker_text[] = "RMGE01 revision 0, setup 1\n";

bool exists(const std::string& path) { struct stat info {}; return ::lstat(path.c_str(), &info) == 0; }
std::string read_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}
void remove_tree(const std::string& path) {
    if (!exists(path)) return;
    const auto removed = ::nftw(path.c_str(), [](const char* name, const struct stat*, int, struct FTW*) {
        return ::remove(name);
    }, 16, FTW_DEPTH | FTW_PHYS);
    if (removed) throw SetupError("cannot remove " + path);
}
std::string lower(std::string text) {
    for (auto& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return text;
}
bool ends_with(const std::string& text, const char* suffix) {
    const auto n = std::strlen(suffix);
    return text.size() >= n && text.compare(text.size() - n, n, suffix) == 0;
}
std::string find_image(const std::string& directory) {
    DIR* dir = ::opendir(directory.c_str());
    if (!dir) throw SetupError("the gamefiles folder is missing");
    std::vector<std::string> supported, other;
    while (const auto* entry = ::readdir(dir)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.') continue;
        const auto path = directory + "/" + name;
        struct stat info {};
        if (::stat(path.c_str(), &info) || !S_ISREG(info.st_mode)) continue;
        const auto key = lower(name);
        if (ends_with(key, ".rvz") || ends_with(key, ".wia")) supported.push_back(path);
        else if (ends_with(key, ".iso") || ends_with(key, ".wbfs") || ends_with(key, ".ciso") || ends_with(key, ".gcz"))
            other.push_back(name);
    }
    ::closedir(dir);
    if (supported.size() > 1) throw SetupError("put only one disc image in the gamefiles folder");
    if (supported.empty() && !other.empty())
        throw SetupError(other.front() + ": only RVZ (or WIA) disc images are supported so far");
    if (supported.empty()) throw SetupError("put your Super Mario Galaxy (USA) disc image (.rvz) in the gamefiles folder");
    return supported.front();
}
void publish(const std::string& work, const std::string& port, const char* name) {
    const auto target = port + "/" + name, old = port + "/.setup-old-" + name;
    remove_tree(old);
    if (exists(target) && ::rename(target.c_str(), old.c_str())) throw SetupError("cannot replace " + target);
    if (::rename((work + "/" + name).c_str(), target.c_str())) throw SetupError("cannot publish " + target);
    remove_tree(old);
}
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    if (argc < 3 || argc > 4) {
        std::fprintf(stderr, "usage: %s GAMEFILES_DIR PORT_DIR [MANIFEST]\n", argv[0]);
        return 2;
    }
    const std::string gamefiles = argv[1], port = argv[2];
    const auto marker = port + "/gamedata/.prepared";
    try {
        if (exists(marker) && read_text(marker) == marker_text) {
            std::puts("Game files are already prepared.");
            return 0;
        }
        const auto path = find_image(gamefiles);
        std::printf("Reading %s\n", path.substr(path.find_last_of('/') + 1).c_str());
        Manifest manifest;
        if (argc == 4) manifest = parse_manifest(read_text(argv[3]));
        WiaImage image(path, make_zstd_decompressor());
        const auto work = port + "/.setup-work";
        remove_tree(work);
        int shown = -1;
        const auto game = prepare_game(image, work, argc == 4 ? &manifest : nullptr, [&](std::uint64_t done, std::uint64_t total) {
            const int percent = total ? static_cast<int>(done * 100 / total) : 100;
            if (percent == shown) return;
            shown = percent;
            std::printf("Extracting game files: %d%% (%llu of %llu MiB)\n", percent,
                        static_cast<unsigned long long>(done >> 20), static_cast<unsigned long long>(total >> 20));
        });
        {
            std::ofstream out(work + "/gamedata/.prepared", std::ios::binary);
            out << marker_text;
            if (!out.flush()) throw SetupError("cannot write the preparation marker");
        }
        ::sync();
        publish(work, port, "embedded");
        publish(work, port, "gamedata");
        remove_tree(work);
        ::sync();
        std::printf("Prepared %llu files (%llu MiB).\n", static_cast<unsigned long long>(game.files),
                    static_cast<unsigned long long>(game.bytes >> 20));
        return 0;
    } catch (const SetupError& error) {
        std::printf("ERROR: %s\n", error.what());
    } catch (const galaxy::assets::AssetError& error) {
        std::printf("ERROR: damaged game data (%s)\n", error.what());
    } catch (const std::exception& error) {
        std::printf("ERROR: %s\n", error.what());
    }
    return 1;
}
