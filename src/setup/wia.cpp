#include "setup/wia.hpp"
#include "setup/sha1.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace galaxy::setup {
namespace {
constexpr std::uint32_t compression_none = 0, compression_zstd = 5;
constexpr std::uint64_t sector = 0x8000, sector_data = 0x7c00, hash_block = 0x200000;

std::uint16_t be16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] << 8 | p[1]); }
std::uint32_t be32(const std::uint8_t* p) {
    return std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | p[3];
}
std::uint64_t be64(const std::uint8_t* p) { return std::uint64_t{be32(p)} << 32 | be32(p + 4); }
bool digest_matches(const std::uint8_t* data, std::size_t size, const std::uint8_t* expected) {
    Sha1 hash;
    hash.update(data, size);
    const auto digest = hash.finish();
    return std::equal(digest.begin(), digest.end(), expected);
}
}

JunkGenerator::JunkGenerator(const std::uint8_t* seed) {
    for (unsigned i = 0; i < 17; ++i) buffer_[i] = be32(seed + i * 4);
    for (unsigned i = 17; i < buffer_.size(); ++i)
        buffer_[i] = (buffer_[i - 17] << 23) ^ (buffer_[i - 16] >> 9) ^ buffer_[i - 1];
    for (unsigned i = 0; i < 4; ++i) forward();
}
void JunkGenerator::forward() {
    for (unsigned i = 0; i < 32; ++i) buffer_[i] ^= buffer_[i + buffer_.size() - 32];
    for (unsigned i = 32; i < buffer_.size(); ++i) buffer_[i] ^= buffer_[i - 32];
}
void JunkGenerator::generate(std::uint8_t* output, std::size_t bytes) {
    static constexpr unsigned shifts[4] = {24, 18, 8, 0};
    for (std::size_t i = 0; i < bytes; ++i) {
        const auto word = buffer_[position_ / 4];
        if (output) output[i] = static_cast<std::uint8_t>(word >> shifts[position_ % 4]);
        if (++position_ == buffer_.size() * 4) { forward(); position_ = 0; }
    }
}
void JunkGenerator::skip(std::size_t bytes) { generate(nullptr, bytes); }

WiaImage::WiaImage(const std::string& path, std::unique_ptr<Decompressor> decompressor)
    : decompressor_(std::move(decompressor)) {
    fd_ = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    struct stat info {};
    if (fd_ < 0 || ::fstat(fd_, &info) || !S_ISREG(info.st_mode)) {
        if (fd_ >= 0) ::close(fd_);
        throw SetupError("cannot open the disc image");
    }
    file_size_ = static_cast<std::uint64_t>(info.st_size);
    try {
        std::uint8_t head[0x48];
        read_file(0, head, sizeof head);
        if (!std::memcmp(head, "RVZ\x01", 4)) rvz_ = true;
        else if (std::memcmp(head, "WIA\x01", 4)) throw SetupError("not a WIA or RVZ disc image");
        if (!digest_matches(head, 0x34, head + 0x34)) throw SetupError("disc image header is damaged");
        if (be32(head + 8) > 0x01000000) throw SetupError("disc image needs a newer reader");
        const auto disc_struct = be32(head + 0x0c);
        disc_size_ = be64(head + 0x24);
        if (disc_struct < 0xdc || disc_struct > 0x1000 || be64(head + 0x2c) != file_size_)
            throw SetupError("disc image size fields are inconsistent (incomplete copy?)");
        std::vector<std::uint8_t> disc(disc_struct);
        read_file(0x48, disc.data(), disc.size());
        if (!digest_matches(disc.data(), disc.size(), head + 0x10)) throw SetupError("disc image description is damaged");
        wii_ = be32(disc.data()) == 2;
        compression_ = be32(disc.data() + 4);
        chunk_size_ = be32(disc.data() + 0x0c);
        if (compression_ != compression_none && !(rvz_ && compression_ == compression_zstd))
            throw SetupError("unsupported compression; convert the image to RVZ with Zstandard");
        if (compression_ != compression_none && !decompressor_) throw SetupError("this build cannot decompress Zstandard");
        const bool small = rvz_ && chunk_size_ >= sector && chunk_size_ < hash_block && !(chunk_size_ & (chunk_size_ - 1));
        if (!small && (!chunk_size_ || chunk_size_ % hash_block)) throw SetupError("unsupported chunk size");
        std::memcpy(header_.data(), disc.data() + 0x10, header_.size());

        const auto part_count = be32(disc.data() + 0x90), part_size = be32(disc.data() + 0x94);
        if (part_count > 16 || part_size > 0x100) throw SetupError("unsupported partition table");
        std::vector<std::uint8_t> parts(std::size_t{part_count} * part_size);
        read_file(be64(disc.data() + 0x98), parts.data(), parts.size());
        if (!digest_matches(parts.data(), parts.size(), disc.data() + 0xa0)) throw SetupError("partition table is damaged");
        for (std::uint32_t i = 0; i < part_count; ++i) {
            std::uint8_t entry[0x30] = {};
            std::memcpy(entry, parts.data() + std::size_t{i} * part_size, std::min<std::size_t>(part_size, sizeof entry));
            WiaPartition partition;
            for (unsigned d = 0; d < 2; ++d) {
                const auto* p = entry + 0x10 + d * 0x10;
                partition.data[d] = {be32(p), be32(p + 4), be32(p + 8), be32(p + 12)};
            }
            partitions_.push_back(partition);
        }

        const auto raw_count = be32(disc.data() + 0xb4);
        if (raw_count > 0x10000) throw SetupError("unsupported raw data table");
        const auto raw = table(be64(disc.data() + 0xb8), be32(disc.data() + 0xc0), std::size_t{raw_count} * 0x18);
        for (std::uint32_t i = 0; i < raw_count; ++i) {
            const auto* p = raw.data() + std::size_t{i} * 0x18;
            Raw entry{be64(p), be64(p + 8), be32(p + 16), be32(p + 20)};
            // The first entry starts at 0x80; groups begin on sector boundaries.
            const auto aligned = entry.offset & ~(sector - 1);
            entry.size += entry.offset - aligned;
            entry.offset = aligned;
            raw_.push_back(entry);
        }

        const auto group_count = be32(disc.data() + 0xc4);
        const std::size_t group_bytes = rvz_ ? 12 : 8;
        if (group_count > 0x1000000) throw SetupError("unsupported group table");
        const auto groups = table(be64(disc.data() + 0xc8), be32(disc.data() + 0xd0), std::size_t{group_count} * group_bytes);
        for (std::uint32_t i = 0; i < group_count; ++i) {
            const auto* p = groups.data() + std::size_t{i} * group_bytes;
            groups_.push_back({be32(p), be32(p + 4), rvz_ ? be32(p + 8) : 0});
        }
    } catch (...) {
        ::close(fd_);
        fd_ = -1;
        throw;
    }
}

WiaImage::~WiaImage() { if (fd_ >= 0) ::close(fd_); }

void WiaImage::read_file(std::uint64_t offset, std::uint8_t* output, std::size_t size) const {
    if (offset > file_size_ || size > file_size_ - offset) throw SetupError("disc image is truncated");
    std::size_t done = 0;
    while (done < size) {
        const auto count = ::pread(fd_, output + done, size - done, static_cast<off_t>(offset + done));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) throw SetupError("cannot read the disc image");
        done += static_cast<std::size_t>(count);
    }
}

std::vector<std::uint8_t> WiaImage::table(std::uint64_t offset, std::uint32_t stored, std::size_t expected) {
    std::vector<std::uint8_t> bytes(stored);
    read_file(offset, bytes.data(), bytes.size());
    if (compression_ != compression_none) bytes = decompressor_->decompress(bytes.data(), bytes.size(), expected);
    if (bytes.size() < expected) throw SetupError("disc image table is truncated");
    return bytes;
}

const std::vector<std::uint8_t>& WiaImage::group(std::uint32_t index, bool partition, std::uint64_t junk_offset, std::size_t expected) {
    if (index == cached_index_) return cached_;
    if (index >= groups_.size()) throw SetupError("disc image group index out of range");
    const auto& entry = groups_[index];
    const bool compressed = rvz_ ? (entry.size >> 31) != 0 : compression_ != compression_none;
    const std::size_t stored = rvz_ ? entry.size & 0x7fffffff : entry.size;
    cached_index_ = ~0u;
    cached_.assign(expected, 0);
    if (!stored) { cached_index_ = index; return cached_; }
    std::vector<std::uint8_t> data(stored);
    read_file(std::uint64_t{entry.offset4} * 4, data.data(), data.size());
    if (compressed) data = decompressor_->decompress(data.data(), data.size(), expected * 2 + 0x40000);
    std::size_t at = 0;
    if (partition) {
        // Hash exception lists only matter when re-creating encrypted sectors.
        const auto lists = chunk_size_ < hash_block ? 1 : chunk_size_ / hash_block;
        for (std::uint32_t i = 0; i < lists; ++i) {
            if (data.size() - at < 2) throw SetupError("disc image exception list is truncated");
            at += 2 + std::size_t{be16(data.data() + at)} * 22;
            if (at > data.size()) throw SetupError("disc image exception list is truncated");
        }
        if (!compressed) at = (at + 3) & ~std::size_t{3};
    }
    if (rvz_ && entry.packed) {
        std::size_t out = 0;
        while (out < expected) {
            if (data.size() - at < 4) throw SetupError("disc image packed data is truncated");
            const auto header = be32(data.data() + at);
            at += 4;
            const std::size_t size = header & 0x7fffffff;
            if (size > expected - out) throw SetupError("disc image packed data overruns its group");
            if (header >> 31) {
                if (data.size() - at < 68) throw SetupError("disc image padding seed is truncated");
                JunkGenerator junk(data.data() + at);
                at += 68;
                junk.skip((junk_offset + out) % sector);
                junk.generate(cached_.data() + out, size);
            } else {
                if (data.size() - at < size) throw SetupError("disc image packed data is truncated");
                std::memcpy(cached_.data() + out, data.data() + at, size);
                at += size;
            }
            out += size;
        }
    } else {
        if (data.size() - at < expected) throw SetupError("disc image group is truncated");
        std::memcpy(cached_.data(), data.data() + at, expected);
    }
    cached_index_ = index;
    return cached_;
}

void WiaImage::read_disc(std::uint64_t offset, std::uint8_t* output, std::size_t size) {
    while (size) {
        if (offset < header_.size()) {
            const auto take = std::min<std::size_t>(size, header_.size() - offset);
            std::memcpy(output, header_.data() + offset, take);
            offset += take; output += take; size -= take;
            continue;
        }
        const auto raw = std::find_if(raw_.begin(), raw_.end(), [&](const Raw& r) {
            return offset >= r.offset && offset - r.offset < r.size;
        });
        if (raw == raw_.end()) throw SetupError("disc area is not stored as raw data");
        const auto relative = offset - raw->offset;
        const auto index = relative / chunk_size_;
        if (index >= raw->groups) throw SetupError("disc image raw data group is missing");
        const auto start = index * chunk_size_;
        const auto expected = static_cast<std::size_t>(std::min<std::uint64_t>(chunk_size_, raw->size - start));
        const auto& data = group(raw->group + static_cast<std::uint32_t>(index), false, raw->offset + start, expected);
        const auto within = static_cast<std::size_t>(relative - start);
        const auto take = std::min<std::size_t>(size, expected - within);
        std::memcpy(output, data.data() + within, take);
        offset += take; output += take; size -= take;
    }
}

std::uint64_t WiaImage::partition_data_size(std::size_t partition) const {
    const auto& p = partitions_.at(partition);
    return (std::uint64_t{p.data[0].sectors} + p.data[1].sectors) * sector_data;
}

void WiaImage::read_partition(std::size_t partition, std::uint64_t offset, std::uint8_t* output, std::size_t size) {
    const auto& p = partitions_.at(partition);
    const auto sectors_per_group = std::max<std::uint64_t>(chunk_size_ / sector, 1);
    while (size) {
        const auto index = offset / sector_data;
        const WiaPartitionData* data = nullptr;
        std::uint64_t relative = 0;
        for (const auto& d : p.data) {
            const auto first = std::uint64_t{d.first_sector} - p.data[0].first_sector;
            if (d.sectors && index >= first && index - first < d.sectors) { data = &d; relative = index - first; break; }
        }
        if (!data) throw SetupError("read beyond the partition data");
        const auto group_index = relative / sectors_per_group;
        if (group_index >= data->groups) throw SetupError("disc image partition group is missing");
        const auto group_first = group_index * sectors_per_group;
        const auto group_sectors = std::min<std::uint64_t>(sectors_per_group, data->sectors - group_first);
        const auto junk_offset = (std::uint64_t{data->first_sector} - p.data[0].first_sector + group_first) * sector_data;
        const auto& bytes = group(data->group + static_cast<std::uint32_t>(group_index), true, junk_offset,
                                  static_cast<std::size_t>(group_sectors * sector_data));
        const auto within = static_cast<std::size_t>(offset - junk_offset);
        const auto take = std::min<std::size_t>(size, bytes.size() - within);
        std::memcpy(output, bytes.data() + within, take);
        offset += take; output += take; size -= take;
    }
}

} // namespace galaxy::setup
