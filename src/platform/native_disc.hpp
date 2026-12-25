#pragma once

#include "assets/bytes.hpp"
#include "starlet/disc/fst.hpp"

namespace galaxy::platform {

class DiscFile {
public:
    ~DiscFile();
    DiscFile(DiscFile&& other) noexcept;
    DiscFile& operator=(DiscFile&& other) noexcept;
    DiscFile(const DiscFile&) = delete;
    DiscFile& operator=(const DiscFile&) = delete;
    std::uint32_t length() const noexcept { return length_; }
    // Positional reads do not share seek state. The SDK permits up to 31 bytes beyond EOF for
    // aligned transfers; that padding is zero-filled. Throws on errors, which may leave a partial
    // result.
    void read(void* output, std::size_t bytes, std::uint32_t offset) const;
private:
    friend class DiscFilesystem;
    DiscFile(int fd, std::uint32_t length) : fd_(fd), length_(length) {}
    int fd_ = -1;
    std::uint32_t length_ = 0;
};

// Reads extracted files. The table owns metadata; open files own descriptors.
class DiscFilesystem {
public:
    DiscFilesystem(const assets::Bytes& fst, const char* extracted_files);
    ~DiscFilesystem();
    DiscFilesystem(const DiscFilesystem&) = delete;
    DiscFilesystem& operator=(const DiscFilesystem&) = delete;
    const starlet::disc::FileTable& table() const noexcept { return table_; }
    DiscFile open(std::uint32_t entry) const;
private:
    starlet::disc::FileTable table_;
    int root_fd_ = -1;
};

} // namespace galaxy::platform
