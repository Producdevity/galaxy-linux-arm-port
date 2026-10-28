#include "platform/thp_video_decoder.hpp"
#include "compat/native_heap.hpp"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}
#include <cstring>
#include <dlfcn.h>
#include <limits>
#include <string>

#define GALAXY_STRING_INNER(x) #x
#define GALAXY_STRING(x) GALAXY_STRING_INNER(x)
#ifndef GALAXY_THP_CODEC_LIBRARY
#ifdef __APPLE__
#define GALAXY_THP_CODEC_LIBRARY "libavcodec." GALAXY_STRING(LIBAVCODEC_VERSION_MAJOR) ".dylib"
#else
#define GALAXY_THP_CODEC_LIBRARY "libavcodec.so." GALAXY_STRING(LIBAVCODEC_VERSION_MAJOR)
#endif
#endif

namespace galaxy::platform {
namespace {
struct CodecApi {
    void *library = nullptr;
#define FUNCTION(name) decltype(&::name) name = nullptr;
    FUNCTION(avcodec_version)
    FUNCTION(avutil_version) FUNCTION(avcodec_find_decoder_by_name) FUNCTION(avcodec_alloc_context3)
        FUNCTION(avcodec_free_context) FUNCTION(avcodec_open2) FUNCTION(avcodec_send_packet)
            FUNCTION(avcodec_receive_frame) FUNCTION(avcodec_flush_buffers) FUNCTION(av_packet_alloc)
                FUNCTION(av_packet_free) FUNCTION(av_new_packet) FUNCTION(av_packet_unref) FUNCTION(av_frame_alloc)
                    FUNCTION(av_frame_free) FUNCTION(av_frame_unref)
#undef FUNCTION
                        CodecApi() {
        library = dlopen(GALAXY_THP_CODEC_LIBRARY, RTLD_NOW | RTLD_LOCAL);
        if (!library)
            throw assets::AssetError("native THP requires the matching FFmpeg codec library");
        try {
#define FUNCTION(name)                                                                                                 \
    name = reinterpret_cast<decltype(name)>(dlsym(library, #name));                                                    \
    if (!name)                                                                                                         \
        throw assets::AssetError("missing FFmpeg API: " #name);
            FUNCTION(avcodec_version)
            FUNCTION(avutil_version) FUNCTION(avcodec_find_decoder_by_name) FUNCTION(avcodec_alloc_context3)
                FUNCTION(avcodec_free_context) FUNCTION(avcodec_open2) FUNCTION(avcodec_send_packet)
                    FUNCTION(avcodec_receive_frame) FUNCTION(avcodec_flush_buffers) FUNCTION(av_packet_alloc)
                        FUNCTION(av_packet_free) FUNCTION(av_new_packet) FUNCTION(av_packet_unref)
                            FUNCTION(av_frame_alloc) FUNCTION(av_frame_free) FUNCTION(av_frame_unref)
#undef FUNCTION
                                if ((avcodec_version() >> 16) != LIBAVCODEC_VERSION_MAJOR ||
                                    (avutil_version() >> 16) != LIBAVUTIL_VERSION_MAJOR) throw assets::
                                    AssetError("FFmpeg codec headers and runtime ABI differ");
        } catch (...) {
            dlclose(library);
            library = nullptr;
            throw;
        }
    }
    ~CodecApi() {
        if (library)
            dlclose(library);
    }
};
std::shared_ptr<CodecApi> api() {
    static auto shared = std::make_shared<CodecApi>();
    return shared;
}
void require(bool value, const char *message) {
    if (!value)
        throw assets::AssetError(message);
}
} // namespace
struct ThpVideoDecoder::Impl {
    std::shared_ptr<CodecApi> functions = api();
    AVCodecContext *context = nullptr;
    AVPacket *packet = nullptr;
    AVFrame *frame = nullptr;
    void release() noexcept {
        if (frame)
            functions->av_frame_free(&frame);
        if (packet)
            functions->av_packet_free(&packet);
        if (context)
            functions->avcodec_free_context(&context);
    }
    Impl() {
        try {
            const auto *codec = functions->avcodec_find_decoder_by_name("thp");
            require(codec, "FFmpeg was built without Nintendo THP video support");
            context = functions->avcodec_alloc_context3(codec);
            packet = functions->av_packet_alloc();
            frame = functions->av_frame_alloc();
            if (!context || !packet || !frame)
                throw std::bad_alloc();
            context->thread_count = 1;
            context->max_pixels = 1024 * 1024;
            require(functions->avcodec_open2(context, codec, nullptr) >= 0, "cannot open native THP decoder");
        } catch (...) {
            release();
            throw;
        }
    }
    ~Impl() { release(); }
};
ThpVideoDecoder::ThpVideoDecoder() {
    compat::HostAllocationScope host;
    impl_ = std::make_unique<Impl>();
}
ThpVideoDecoder::~ThpVideoDecoder() {
    compat::HostAllocationScope host;
    impl_.reset();
}
void ThpVideoDecoder::reset() {
    compat::HostAllocationScope host;
    auto &d = *impl_;
    d.functions->avcodec_flush_buffers(d.context);
    d.functions->av_packet_unref(d.packet);
    d.functions->av_frame_unref(d.frame);
}
void ThpVideoDecoder::decode(assets::ByteView source, unsigned width, unsigned height, std::array<ThpPlane, 3> planes) {
    compat::HostAllocationScope host;
    require(width && height && width <= 1024 && height <= 1024 && !(width % 16) && !(height % 8),
            "THP dimensions cannot fit the native tiled planes");
    require(source.size() && source.size() <= 4 * 1024 * 1024, "THP video packet exceeds its native bound");
    for (unsigned i = 0; i < 3; ++i) {
        const auto size = std::size_t(width >> (i != 0)) * (height >> (i != 0));
        const auto address = reinterpret_cast<std::uintptr_t>(planes[i].data);
        require(planes[i].data && planes[i].size >= size && size <= UINTPTR_MAX - address,
                "THP output plane is missing or too small");
    }
    auto &d = *impl_;
    auto &f = *d.functions;
    f.av_packet_unref(d.packet);
    f.av_frame_unref(d.frame);
    if (f.av_new_packet(d.packet, static_cast<int>(source.size())) < 0)
        throw std::bad_alloc();
    std::memcpy(d.packet->data, source.data(), source.size());
    require(f.avcodec_send_packet(d.context, d.packet) >= 0 && f.avcodec_receive_frame(d.context, d.frame) >= 0,
            "invalid or incomplete THP video frame");
    require(d.frame->width == int(width) && d.frame->height == int(height) &&
                (d.frame->format == AV_PIX_FMT_YUV420P || d.frame->format == AV_PIX_FMT_YUVJ420P),
            "THP decoded dimensions or pixel format differ from movie metadata");
    for (unsigned i = 0; i < 3; ++i) {
        const auto w = width >> (i != 0), h = height >> (i != 0);
        require(d.frame->data[i] &&
                    (std::int64_t(d.frame->linesize[i]) >= w || std::int64_t(d.frame->linesize[i]) <= -std::int64_t(w)),
                "invalid THP decoder plane stride");
        for (unsigned by = 0; by < h; by += 4)
            for (unsigned bx = 0; bx < w; bx += 8)
                for (unsigned row = 0; row < 4; ++row)
                    std::memcpy(planes[i].data + std::size_t(by / 4) * w * 4 + bx * 4 + row * 8,
                                d.frame->data[i] + std::ptrdiff_t(by + row) * d.frame->linesize[i] + bx, 8);
    }
}
} // namespace galaxy::platform
