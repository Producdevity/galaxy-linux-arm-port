#include "setup/prepare.hpp"
#include "setup/sha1.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace galaxy::setup;

namespace {
void require(bool value, const char* why) {
    if (!value) { std::fprintf(stderr, "setup: %s\n", why); std::exit(1); }
}
using Bytes = std::vector<std::uint8_t>;
void put32(Bytes& b, std::size_t at, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) b[at + i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
void put64(Bytes& b, std::size_t at, std::uint64_t v) { put32(b, at, static_cast<std::uint32_t>(v >> 32)); put32(b, at + 4, static_cast<std::uint32_t>(v)); }
void append32(Bytes& b, std::uint32_t v) { b.resize(b.size() + 4); put32(b, b.size() - 4, v); }
std::array<std::uint8_t, 20> digest(const std::uint8_t* data, std::size_t size) { Sha1 h; h.update(data, size); return h.finish(); }
std::string hex(const Bytes& b) { Sha1 h; h.update(b.data(), b.size()); return h.hex(); }
Bytes pattern(std::size_t size, unsigned salt) {
    Bytes b(size);
    for (std::size_t i = 0; i < size; ++i) b[i] = static_cast<std::uint8_t>((i * 31 + salt) ^ (i >> 7));
    return b;
}
Bytes read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(in), {});
}

void sha1_vectors() {
    Sha1 empty;
    require(empty.hex() == "da39a3ee5e6b4b0d3255bfef95601890afd80709", "SHA-1 of empty input");
    Sha1 abc;
    abc.update("abc", 3);
    require(abc.hex() == "a9993e364706816aba3e25717850c26c9cd0d89d", "SHA-1 of abc");
    Sha1 million;
    const std::string chunk(1000, 'a');
    for (unsigned i = 0; i < 1000; ++i) million.update(chunk.data(), 7), million.update(chunk.data() + 7, chunk.size() - 7);
    require(million.hex() == "34aa973cd4c4daa4f61eeb2bdbad27316534016f", "SHA-1 of a million a across splits");
}

void junk_offsets() {
    std::uint8_t seed[68];
    for (unsigned i = 0; i < 68; ++i) seed[i] = static_cast<std::uint8_t>(i * 7 + 1);
    JunkGenerator full(seed);
    Bytes stream(5000);
    full.generate(stream.data(), stream.size());
    JunkGenerator skipped(seed);
    skipped.skip(2085);
    Bytes tail(5000 - 2085);
    skipped.generate(tail.data(), tail.size());
    require(std::equal(tail.begin(), tail.end(), stream.begin() + 2085), "skipping matches generating, across a refill");
}

// Synthetic RVZ (compression NONE, 32 KiB chunks): raw disc header area with a
// partition table, a raw partition header, and eight partition data sectors.
struct Disc {
    static constexpr std::uint32_t partition = 0x50000, data = partition + 0x20000, sectors = 8;
    Bytes raw = Bytes(partition + 0x20000), part = Bytes(sectors * 0x7c00);
    std::uint8_t seed[68];
    Bytes file_a = pattern(0x1234, 1), file_b = pattern(0x9000, 2), file_c = pattern(0x100, 3), table_bytes;

    explicit Disc(const char* id = "RMGE01") {
        std::memcpy(raw.data(), id, 6);
        put32(raw, 0x40000, 1); put32(raw, 0x40004, 0x40020 >> 2);
        put32(raw, 0x40020, partition >> 2); put32(raw, 0x40024, 0);
        put32(raw, partition + 0x2b8, 0x20000 >> 2);
        std::memcpy(part.data(), id, 6);
        put32(part, 0x420, 0x2440 >> 2); put32(part, 0x424, 0x3000 >> 2);
        // main.dol: one section of 0x40 bytes at 0x80004000.
        put32(part, 0x2440, 0x100); put32(part, 0x2440 + 0x48, 0x80004000); put32(part, 0x2440 + 0x90, 0x40);
        for (unsigned i = 0; i < 0x40; ++i) part[0x2540 + i] = static_cast<std::uint8_t>(i + 1);
        // Root, "Data" directory holding b.arc, then a.bin and c.bin at the root.
        const char names[] = "Data\0b.arc\0a.bin\0c.bin";
        const std::uint32_t entries = 5, table = entries * 12;
        Bytes fst(table + sizeof names);
        const auto entry = [&](unsigned i, std::uint8_t type, std::uint32_t name, std::uint32_t a, std::uint32_t b) {
            fst[i * 12] = type; fst[i * 12 + 1] = static_cast<std::uint8_t>(name >> 16);
            fst[i * 12 + 2] = static_cast<std::uint8_t>(name >> 8); fst[i * 12 + 3] = static_cast<std::uint8_t>(name);
            put32(fst, i * 12 + 4, a); put32(fst, i * 12 + 8, b);
        };
        entry(0, 1, 0, 0, entries);
        entry(1, 1, 0, 0, 3);
        entry(2, 0, 5, 0x8000 >> 2, static_cast<std::uint32_t>(file_b.size()));
        entry(3, 0, 11, 0x4000 >> 2, static_cast<std::uint32_t>(file_a.size()));
        entry(4, 0, 17, (5 * 0x7c00) >> 2, static_cast<std::uint32_t>(file_c.size()));
        std::memcpy(fst.data() + table, names, sizeof names);
        fst.resize((fst.size() + 3) & ~std::size_t{3});
        put32(part, 0x428, static_cast<std::uint32_t>(fst.size() >> 2));
        std::copy(fst.begin(), fst.end(), part.begin() + 0x3000);
        table_bytes = fst;
        std::copy(file_a.begin(), file_a.end(), part.begin() + 0x4000);
        std::copy(file_b.begin(), file_b.end(), part.begin() + 0x8000);
        std::copy(file_c.begin(), file_c.end(), part.begin() + 5 * 0x7c00);
        for (unsigned i = 0; i < 68; ++i) seed[i] = static_cast<std::uint8_t>(0xa5 ^ i);
        JunkGenerator junk(seed);
        junk.skip((5 * 0x7c00 + 0x100) % 0x8000);
        junk.generate(part.data() + 5 * 0x7c00 + 0x100, 0x7c00 - 0x100);
    }
    const Bytes& fst() const { return table_bytes; }
    Bytes dol() const { return Bytes(part.begin() + 0x2440, part.begin() + 0x2580); }

    std::string write(const std::string& path, bool damage = false) const {
        Bytes file(0x48 + 0xdc), groups, payload;
        const std::uint32_t raw_groups = static_cast<std::uint32_t>(raw.size() / 0x8000);
        const auto group = [&](const Bytes& bytes, std::uint32_t packed) {
            while (payload.size() % 4) payload.push_back(0);
            append32(groups, static_cast<std::uint32_t>((0x1000 + payload.size()) / 4));
            append32(groups, static_cast<std::uint32_t>(bytes.size()));
            append32(groups, packed);
            payload.insert(payload.end(), bytes.begin(), bytes.end());
        };
        for (std::uint32_t g = 0; g < raw_groups; ++g) group(Bytes(raw.begin() + g * 0x8000, raw.begin() + (g + 1) * 0x8000), 0);
        for (std::uint32_t s = 0; s < sectors; ++s) {
            Bytes bytes = {0, 0, 0, 0}; // empty exception list, padded to 4 bytes
            if (s == 5) {
                append32(bytes, 0x100);
                bytes.insert(bytes.end(), file_c.begin(), file_c.end());
                append32(bytes, 0x80000000u | (0x7c00 - 0x100));
                bytes.insert(bytes.end(), seed, seed + 68);
                group(bytes, static_cast<std::uint32_t>(bytes.size()));
            } else {
                bytes.insert(bytes.end(), part.begin() + s * 0x7c00, part.begin() + (s + 1) * 0x7c00);
                group(bytes, 0);
            }
        }
        Bytes parts(0x30), raws(2 * 0x18);
        put32(parts, 0x10, data / 0x8000); put32(parts, 0x14, sectors); put32(parts, 0x18, raw_groups); put32(parts, 0x1c, sectors);
        put32(parts, 0x20, data / 0x8000 + sectors);
        put64(raws, 0, 0x80); put64(raws, 8, partition - 0x80); put32(raws, 16, 0); put32(raws, 20, partition / 0x8000);
        put64(raws, 0x18, partition); put64(raws, 0x20, 0x20000); put32(raws, 0x28, partition / 0x8000); put32(raws, 0x2c, 4);
        const std::uint64_t parts_at = 0x200, raws_at = 0x300, groups_at = 0x400;
        auto& disc = file;
        const std::size_t d = 0x48;
        put32(disc, d, 2); put32(disc, d + 4, 0); put32(disc, d + 0x0c, 0x8000);
        std::memcpy(disc.data() + d + 0x10, raw.data(), 0x80);
        put32(disc, d + 0x90, 1); put32(disc, d + 0x94, 0x30); put64(disc, d + 0x98, parts_at);
        const auto parts_hash = digest(parts.data(), parts.size());
        std::copy(parts_hash.begin(), parts_hash.end(), disc.begin() + d + 0xa0);
        put32(disc, d + 0xb4, 2); put64(disc, d + 0xb8, raws_at); put32(disc, d + 0xc0, static_cast<std::uint32_t>(raws.size()));
        put32(disc, d + 0xc4, static_cast<std::uint32_t>(groups.size() / 12)); put64(disc, d + 0xc8, groups_at);
        put32(disc, d + 0xd0, static_cast<std::uint32_t>(groups.size()));
        file.resize(0x1000);
        std::copy(parts.begin(), parts.end(), file.begin() + parts_at);
        std::copy(raws.begin(), raws.end(), file.begin() + raws_at);
        require(groups.size() <= 0xc00, "group table fits its slot");
        std::copy(groups.begin(), groups.end(), file.begin() + groups_at);
        file.insert(file.end(), payload.begin(), payload.end());
        std::memcpy(file.data(), "RVZ\x01", 4);
        put32(file, 4, 0x01000000); put32(file, 8, 0x00030000); put32(file, 0x0c, 0xdc);
        const auto disc_hash = digest(file.data() + 0x48, 0xdc);
        std::copy(disc_hash.begin(), disc_hash.end(), file.begin() + 0x10);
        put64(file, 0x24, data + std::uint64_t{sectors} * 0x8000); put64(file, 0x2c, file.size());
        const auto head_hash = digest(file.data(), 0x34);
        std::copy(head_hash.begin(), head_hash.end(), file.begin() + 0x34);
        if (damage) file[0x30] ^= 1;
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
        return path;
    }
};

template <class F> std::string failure(F&& f) {
    try { f(); } catch (const SetupError& e) { return e.what(); }
    return {};
}

void image_search(const std::string& dir) {
    const auto folder = dir + "/gamefiles";
    const auto touch = [&](const char* name) { std::ofstream(folder + "/" + name) << "x"; };
    require(failure([&] { find_disc_image(folder); }) == folder + " is missing", "a missing folder is named");
    require(::mkdir(folder.c_str(), 0755) == 0, "gamefiles folder");
    touch("README.txt");
    touch("._game.rvz");
    const auto ask = "put your Super Mario Galaxy (USA or Europe) disc image (.rvz) in " + folder;
    require(failure([&] { find_disc_image(folder); }) == ask + " (it is empty)", "the README and hidden files don't count");
    touch("Galaxy.7z");
    require(failure([&] { find_disc_image(folder); }) == ask + " (it holds Galaxy.7z)", "an archive is named");
    require(::mkdir((folder + "/Galaxy").c_str(), 0755) == 0, "subfolder");
    require(failure([&] { find_disc_image(folder); }) == ask + " (it holds Galaxy.7z)", "the first entry is reported");
    touch("Galaxy.ISO");
    require(failure([&] { find_disc_image(folder); }) == "Galaxy.ISO: only RVZ (or WIA) disc images are supported so far", "ISO named");
    touch("Galaxy.RVZ");
    require(find_disc_image(folder) == folder + "/Galaxy.RVZ", "extensions ignore case");
    touch("other.wia");
    require(failure([&] { find_disc_image(folder); }) == "put only one disc image in " + folder, "two images rejected");
}

void synthetic_disc(const std::string& dir) {
    const Disc disc;
    const auto path = disc.write(dir + "/game.rvz");
    WiaImage image(path, nullptr);
    require(image.rvz() && image.wii() && image.partitions().size() == 1, "synthetic image parses");
    require(data_partition(image) == 0, "DATA partition found through the disc partition table");
    Bytes all(Disc::sectors * 0x7c00);
    image.read_partition(0, 0, all.data(), all.size());
    require(all == disc.part, "partition data decodes across groups, exception lists and RVZ padding");
    Bytes header(0x100);
    image.read_disc(0, header.data(), header.size());
    require(std::equal(header.begin(), header.end(), disc.raw.begin()), "raw disc header and first group");

    Manifest manifest{{"sys/fst.bin", hex(disc.fst())}, {"files/Data/b.arc", hex(disc.file_b)},
                      {"files/a.bin", hex(disc.file_a)}, {"files/c.bin", hex(disc.file_c)}};
    const auto work = dir + "/work";
    const auto dol_hash = hex(disc.dol());
    const auto error = failure([&] { prepare_game(image, dir + "/unknown-dol", &manifest, {}); });
    require(error == "main.dol of RMGE01 revision 0 is not a supported release (SHA-1 " + dol_hash + ")", "unknown DOL named");
    require(read_file(dir + "/unknown-dol/gamedata/sys/fst.bin").empty(), "the DOL is checked before anything is extracted");

    const SupportedDisc discs[] = {
        {"RMGE01", dol_hash.c_str(), true, {{"one.bin", 0x80004000, 0x10}, {"two.bin", 0x80004010, 0x8}, {"three.bin", 0x80004038, 0x8}}},
        {"RMGP01", dol_hash.c_str(), false, {{"one.bin", 0x80004000, 0x10}, {"two.bin", 0x80004010, 0x8}, {"three.bin", 0x80004038, 0x8}}},
    };
    std::uint64_t reported = 0;
    const auto game = prepare_game(image, work, &manifest, [&](std::uint64_t done, std::uint64_t) { reported = done; }, discs, 2);
    require(!std::strcmp(game.id, "RMGE01"), "disc reported");
    require(read_file(work + "/embedded/three.bin") == Bytes(disc.part.begin() + 0x2578, disc.part.begin() + 0x2580), "embedded span carved");
    require(reported == disc.file_a.size() + disc.file_b.size() + disc.file_c.size(), "progress covers all file bytes");
    require(read_file(work + "/gamedata/files/Data/b.arc") == disc.file_b, "file spanning groups extracted");
    require(read_file(work + "/gamedata/files/c.bin") == disc.file_c, "file inside a packed group extracted");
    require(read_file(work + "/gamedata/sys/fst.bin") == disc.fst(), "FST written verbatim");

    manifest["files/a.bin"] = std::string(40, '0');
    WiaImage again(path, nullptr);
    const auto mismatch = failure([&] { prepare_game(again, dir + "/work2", &manifest, {}, discs, 2); });
    require(mismatch == "extracted file does not match the reference: files/a.bin", "manifest mismatch rejected");

    const Disc european("RMGP01");
    const auto european_path = european.write(dir + "/europe.rvz");
    WiaImage pal(european_path, nullptr);
    const auto pal_game = prepare_game(pal, dir + "/work3", &manifest, {}, discs, 2);
    require(!std::strcmp(pal_game.id, "RMGP01"), "the PAL disc is accepted without the USA file list");
    require(read_file(dir + "/work3/gamedata/files/a.bin") == european.file_a, "PAL file extracted");
    require(read_file(dir + "/work3/embedded/one.bin") == Bytes(european.part.begin() + 0x2540, european.part.begin() + 0x2550), "PAL embedded span carved");

    const Disc other("RMGJ01");
    WiaImage japanese(other.write(dir + "/japan.rvz"), nullptr);
    require(failure([&] { prepare_game(japanese, dir + "/work4", nullptr, {}, discs, 2); }) ==
            "this is not Super Mario Galaxy (USA or Europe): found RMGJ01 revision 0", "other discs are named and rejected");

    require(valid_prepared_marker("RMGE01 revision 0, setup 1\n") && valid_prepared_marker("RMGP01 revision 0, setup 1\n") &&
            !valid_prepared_marker("RMGJ01 revision 0, setup 1\n"), "both discs' markers are valid");

    disc.write(dir + "/damaged.rvz", true);
    require(failure([&] { WiaImage damaged(dir + "/damaged.rvz", nullptr); }) == "disc image header is damaged",
            "damaged header rejected");
    require(failure([&] { parse_manifest("not a manifest\n"); }) == "damaged file manifest", "manifest syntax checked");
}
}

int main() {
    sha1_vectors();
    junk_offsets();
    char dir[] = "/tmp/galaxy-setup-XXXXXX";
    require(::mkdtemp(dir) != nullptr, "temporary directory");
    synthetic_disc(dir);
    image_search(dir);
    std::string cleanup = std::string("rm -rf '") + dir + "'";
    std::system(cleanup.c_str());
    std::puts("setup tests passed");
    return 0;
}
