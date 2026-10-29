#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace galaxy::setup {

class SetupError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Decompressor {
public:
    virtual ~Decompressor() = default;
    // One complete frame; fails if the output would exceed limit bytes.
    virtual std::vector<std::uint8_t> decompress(const std::uint8_t* data, std::size_t size, std::size_t limit) = 0;
};
// Defined only in builds that link Zstandard.
std::unique_ptr<Decompressor> make_zstd_decompressor();

// GameCube/Wii padding generator: lagged Fibonacci, f = xor, j = 32, k = 521.
class JunkGenerator {
public:
    explicit JunkGenerator(const std::uint8_t* seed);
    void skip(std::size_t bytes);
    void generate(std::uint8_t* output, std::size_t bytes);

private:
    void forward();
    std::array<std::uint32_t, 521> buffer_{};
    std::size_t position_ = 0;
};

struct WiaPartitionData {
    std::uint32_t first_sector = 0, sectors = 0, group = 0, groups = 0;
};
struct WiaPartition {
    WiaPartitionData data[2];
};

// WIA 1.00 and RVZ images (Dolphin docs/WiaAndRvz.md). Wii partition data is
// stored decrypted without hashes: 0x7C00 bytes for each 0x8000-byte sector.
class WiaImage {
public:
    WiaImage(const std::string& path, std::unique_ptr<Decompressor> decompressor);
    ~WiaImage();
    WiaImage(const WiaImage&) = delete;
    WiaImage& operator=(const WiaImage&) = delete;

    bool rvz() const noexcept { return rvz_; }
    bool wii() const noexcept { return wii_; }
    std::uint64_t disc_size() const noexcept { return disc_size_; }
    const std::vector<WiaPartition>& partitions() const noexcept { return partitions_; }
    // Disc bytes outside Wii partition data.
    void read_disc(std::uint64_t offset, std::uint8_t* output, std::size_t size);
    // Offsets exclude hashes and start at the partition's first data sector.
    void read_partition(std::size_t partition, std::uint64_t offset, std::uint8_t* output, std::size_t size);
    std::uint64_t partition_data_size(std::size_t partition) const;

private:
    struct Group { std::uint32_t offset4 = 0, size = 0, packed = 0; };
    struct Raw { std::uint64_t offset = 0, size = 0; std::uint32_t group = 0, groups = 0; };
    void read_file(std::uint64_t offset, std::uint8_t* output, std::size_t size) const;
    std::vector<std::uint8_t> table(std::uint64_t offset, std::uint32_t stored, std::size_t expected);
    const std::vector<std::uint8_t>& group(std::uint32_t index, bool partition, std::uint64_t junk_offset, std::size_t expected);

    int fd_ = -1;
    std::uint64_t file_size_ = 0, disc_size_ = 0;
    bool rvz_ = false, wii_ = false;
    std::uint32_t compression_ = 0, chunk_size_ = 0;
    std::array<std::uint8_t, 0x80> header_{};
    std::vector<WiaPartition> partitions_;
    std::vector<Raw> raw_;
    std::vector<Group> groups_;
    std::unique_ptr<Decompressor> decompressor_;
    std::uint32_t cached_index_ = ~0u;
    std::vector<std::uint8_t> cached_;
};

} // namespace galaxy::setup
