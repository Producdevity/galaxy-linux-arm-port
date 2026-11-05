#include "setup/prepare.hpp"
#include "assets/fst.hpp"
#include "setup/sha1.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sstream>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace galaxy::setup {
namespace {
constexpr std::size_t copy_block = 1 << 20;

std::uint32_t be32(const std::uint8_t* p) {
    return std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | p[3];
}
void make_directory(const std::string& path) {
    if (::mkdir(path.c_str(), 0755)) throw SetupError("cannot create " + path + ": " + std::strerror(errno));
}
class Output {
public:
    explicit Output(const std::string& path) : path_(path), fd_(::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644)) {
        if (fd_ < 0) throw SetupError("cannot create " + path + ": " + std::strerror(errno));
    }
    ~Output() { if (fd_ >= 0) ::close(fd_); }
    void write(const std::uint8_t* data, std::size_t size) {
        hash_.update(data, size);
        while (size) {
            const auto count = ::write(fd_, data, size);
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) throw SetupError("cannot write " + path_ + " (is the card full?)");
            data += count; size -= static_cast<std::size_t>(count);
        }
    }
    std::string close() {
        const auto fd = fd_;
        fd_ = -1;
        if (::close(fd)) throw SetupError("cannot finish writing " + path_);
        return hash_.hex();
    }
private:
    std::string path_;
    int fd_;
    Sha1 hash_;
};
bool safe_component(const std::string& name) {
    return !name.empty() && name != "." && name != ".." && name.find_first_of("/\\") == std::string::npos;
}
std::string lower(std::string text) {
    for (auto& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return text;
}
bool ends_with(const std::string& text, const char* suffix) {
    const auto n = std::strlen(suffix);
    return text.size() >= n && text.compare(text.size() - n, n, suffix) == 0;
}
}

std::string find_disc_image(const std::string& directory) {
    DIR* dir = ::opendir(directory.c_str());
    if (!dir) throw SetupError(directory + " is missing");
    std::vector<std::string> supported, other, unknown;
    while (const auto* entry = ::readdir(dir)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.' || name == "README.txt") continue;
        const auto path = directory + "/" + name;
        struct stat info {};
        if (::stat(path.c_str(), &info)) continue;
        const auto key = lower(name);
        if (S_ISDIR(info.st_mode)) unknown.push_back(name + "/");
        else if (!S_ISREG(info.st_mode)) continue;
        else if (ends_with(key, ".rvz") || ends_with(key, ".wia")) supported.push_back(path);
        else if (ends_with(key, ".iso") || ends_with(key, ".wbfs") || ends_with(key, ".ciso") || ends_with(key, ".gcz"))
            other.push_back(name);
        else unknown.push_back(name);
    }
    ::closedir(dir);
    if (supported.size() > 1) throw SetupError("put only one disc image in " + directory);
    if (supported.empty() && !other.empty())
        throw SetupError(other.front() + ": only RVZ (or WIA) disc images are supported so far");
    if (supported.empty()) {
        std::sort(unknown.begin(), unknown.end());
        throw SetupError("put your Super Mario Galaxy (USA or Europe) disc image (.rvz) in " + directory +
                         (unknown.empty() ? std::string(" (it is empty)") : " (it holds " + unknown.front() + ")"));
    }
    return supported.front();
}

Manifest parse_manifest(const std::string& text) {
    Manifest manifest;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        if (line.empty()) continue;
        if (line.size() < 43 || line[40] != ' ' || line[41] != ' ' ||
            !std::all_of(line.begin(), line.begin() + 40, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }))
            throw SetupError("damaged file manifest");
        if (!manifest.emplace(line.substr(42), line.substr(0, 40)).second) throw SetupError("duplicate file manifest entry");
    }
    return manifest;
}

std::size_t data_partition(WiaImage& image) {
    std::uint8_t info[32];
    image.read_disc(0x40000, info, sizeof info);
    for (unsigned g = 0; g < 4; ++g) {
        const auto count = be32(info + g * 8);
        if (count > 64) throw SetupError("damaged disc partition table");
        std::vector<std::uint8_t> entries(count * 8);
        if (count) image.read_disc(std::uint64_t{be32(info + g * 8 + 4)} << 2, entries.data(), entries.size());
        for (std::uint32_t e = 0; e < count; ++e) {
            if (be32(entries.data() + e * 8 + 4) != 0) continue;
            const auto offset = std::uint64_t{be32(entries.data() + e * 8)} << 2;
            std::uint8_t header[0x2c0];
            image.read_disc(offset, header, sizeof header);
            const auto data = offset + (std::uint64_t{be32(header + 0x2b8)} << 2);
            const auto& parts = image.partitions();
            for (std::size_t i = 0; i < parts.size(); ++i)
                if (std::uint64_t{parts[i].data[0].first_sector} * 0x8000 == data) return i;
            throw SetupError("disc image lacks the game partition data");
        }
    }
    throw SetupError("disc has no game partition");
}

std::string prepared_marker(const char* id) { return std::string(id) + " revision 0, setup 1\n"; }

bool valid_prepared_marker(const std::string& text) {
    return std::any_of(std::begin(supported_discs), std::end(supported_discs),
                       [&](const SupportedDisc& disc) { return text == prepared_marker(disc.id); });
}

PreparedGame prepare_game(WiaImage& image, const std::string& work, const Manifest* manifest, const Progress& progress,
                          const SupportedDisc* discs, std::size_t disc_count) {
    if (!image.wii()) throw SetupError("not a Wii disc image");
    const auto partition = data_partition(image);
    std::uint8_t boot[0x440];
    image.read_partition(partition, 0, boot, sizeof boot);
    const auto found = std::string(reinterpret_cast<const char*>(boot), 6) + " revision " + std::to_string(boot[7]);
    const auto supported = std::find_if(discs, discs + disc_count, [&](const SupportedDisc& disc) { return !std::memcmp(boot, disc.id, 6); });
    if (supported == discs + disc_count || boot[6]) throw SetupError("this is not Super Mario Galaxy (USA or Europe): found " + found);
    const auto dol = std::uint64_t{be32(boot + 0x420)} << 2;
    std::uint8_t header[0x100];
    image.read_partition(partition, dol, header, sizeof header);
    std::uint64_t dol_size = sizeof header;
    for (unsigned s = 0; s < 18; ++s)
        if (be32(header + 0x90 + s * 4)) dol_size = std::max<std::uint64_t>(dol_size, std::uint64_t{be32(header + s * 4)} + be32(header + 0x90 + s * 4));
    if (dol_size > 64u << 20) throw SetupError("damaged main.dol");
    std::vector<std::uint8_t> executable(dol_size);
    image.read_partition(partition, dol, executable.data(), executable.size());
    Sha1 dol_hash;
    dol_hash.update(executable.data(), executable.size());
    const auto dol_digest = dol_hash.hex();
    if (dol_digest != supported->dol_sha1) throw SetupError("main.dol of " + found + " is not a supported release (SHA-1 " + dol_digest + ")");
    const auto fst_offset = std::uint64_t{be32(boot + 0x424)} << 2, fst_size = std::uint64_t{be32(boot + 0x428)} << 2;
    if (!fst_size || fst_size > 8 * 1024 * 1024) throw SetupError("damaged game file table");
    std::vector<std::uint8_t> fst(fst_size);
    image.read_partition(partition, fst_offset, fst.data(), fst.size());
    const assets::DiscTable table(assets::Bytes::copy(fst.data(), fst.size()));

    std::uint64_t total = 0;
    for (std::uint32_t i = 1; i < table.size(); ++i)
        if (!table.entry(i).directory) total += table.entry(i).length;
    const auto slash = work.find_last_of('/');
    struct statvfs space {};
    if (::statvfs(slash == std::string::npos ? "." : work.substr(0, slash).c_str(), &space) == 0 &&
        std::uint64_t{space.f_bavail} * space.f_frsize < total + (64u << 20))
        throw SetupError("not enough free space: " + std::to_string((total >> 20) + 64) + " MiB needed");

    make_directory(work);
    make_directory(work + "/gamedata");
    make_directory(work + "/gamedata/sys");
    make_directory(work + "/gamedata/files");
    make_directory(work + "/embedded");
    std::map<std::string, std::string> written;
    {
        Output out(work + "/gamedata/sys/fst.bin");
        out.write(fst.data(), fst.size());
        written["sys/fst.bin"] = out.close();
    }
    PreparedGame result;
    result.id = supported->id;
    std::vector<std::uint8_t> block(copy_block);
    for (std::uint32_t i = 1; i < table.size(); ++i) {
        const auto& entry = table.entry(i);
        if (!safe_component(entry.name)) throw SetupError("unsafe name in the game file table");
        const auto relative = "files" + table.path(i);
        const auto path = work + "/gamedata/" + relative;
        if (entry.directory) { make_directory(path); continue; }
        Output out(path);
        for (std::uint64_t done = 0; done < entry.length;) {
            const auto take = static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), entry.length - done));
            image.read_partition(partition, entry.byte_offset + done, block.data(), take);
            out.write(block.data(), take);
            done += take;
            result.bytes += take;
            if (progress) progress(result.bytes, total);
        }
        written[relative] = out.close();
        ++result.files;
    }

    if (manifest && supported->has_manifest) {
        for (const auto& [path, digest] : written) {
            const auto expected = manifest->find(path);
            if (expected == manifest->end() || expected->second != digest)
                throw SetupError("extracted file does not match the reference: " + path);
        }
        if (written.size() != manifest->size()) throw SetupError("disc image lacks files listed in the reference");
    }
    for (const auto& span : supported->spans) {
        const std::uint8_t* found = nullptr;
        for (unsigned s = 0; s < 18; ++s) {
            const auto offset = be32(header + s * 4), address = be32(header + 0x48 + s * 4), size = be32(header + 0x90 + s * 4);
            if (size && span.address >= address && std::uint64_t{span.address} + span.size <= std::uint64_t{address} + size) {
                if (found) throw SetupError("ambiguous embedded asset span");
                found = executable.data() + offset + (span.address - address);
            }
        }
        if (!found) throw SetupError("embedded asset outside main.dol sections");
        Output out(work + "/embedded/" + span.name);
        out.write(found, span.size);
        out.close();
    }

    return result;
}

} // namespace galaxy::setup
