#include "graphics/gx_vertex_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace galaxy::gx {
namespace {
constexpr std::size_t numeric_size[] = {1, 1, 2, 2, 4};
constexpr std::size_t color_size[] = {2, 3, 4, 2, 3, 4};

std::uint16_t be16(const std::uint8_t* p) { return static_cast<std::uint16_t>((unsigned{p[0]} << 8) | p[1]); }
std::uint32_t be32(const std::uint8_t* p) {
    return (std::uint32_t{p[0]} << 24) | (std::uint32_t{p[1]} << 16) | (std::uint32_t{p[2]} << 8) | p[3];
}
bool indexed(const Attribute& a) { return a.mode == AttributeMode::index8 || a.mode == AttributeMode::index16; }
std::uint8_t expand(unsigned value, unsigned width) {
    return static_cast<std::uint8_t>((value << (8 - width)) | (value >> (2 * width - 8)));
}

// One consumed attribute: FIFO bytes for direct data or indices, and an output slot.
struct Input {
    enum Kind : std::uint8_t { numbers, color } kind = numbers;
    const Attribute* attribute = nullptr;
    unsigned array = 0;
    unsigned components = 0; // Per index vector.
    unsigned vectors = 1;
    float scale = 1;
    std::size_t element_bytes = 0;
    std::uint16_t output = 0;
};

struct Arrays {
    const State& state;
    MemoryReader& memory;
    StreamArraySpans* spans;
    struct View { MemoryArrayView view; std::uint32_t base = 0; std::uint32_t stride = 0; bool initialized = false; };
    std::array<View, 12> views{};
    std::array<std::uint8_t, 36> scratch{};
    // Returns element bytes and whether they are native-endian words.
    const std::uint8_t* read(unsigned array, std::uint16_t element, std::size_t offset, std::size_t size,
                             unsigned unit, bool& native) {
        auto& v = views[array];
        if (!v.initialized) {
            v.base = state.cp(static_cast<std::uint8_t>(0xa0 + array));
            v.stride = state.cp(static_cast<std::uint8_t>(0xb0 + array)) & 255;
            v.view = memory.array_view(v.base);
            v.initialized = true;
        }
        const std::uint64_t relative = std::uint64_t{element} * v.stride + offset;
        const auto& view = v.view;
        if (view.bytes.data && relative <= view.bytes.size && size <= view.bytes.size - relative &&
            (!view.native_unit || (view.native_unit == unit && relative % unit == 0 && size % unit == 0))) {
            native = view.native_unit != 0;
            if (spans) {
                auto& span = spans->arrays[array];
                if (span.first == span.end) { span.first = relative; span.end = relative + size; }
                else { span.first = std::min<std::size_t>(span.first, relative); span.end = std::max<std::size_t>(span.end, relative + size); }
                span.native_unit = view.native_unit;
            }
            return view.bytes.data + relative;
        }
        if (spans) spans->viewed = false;
        if (std::uint64_t{v.base} + relative + size > (std::uint64_t{1} << 32) ||
            !memory.copy(static_cast<std::uint32_t>(v.base + relative), scratch.data(), size))
            return nullptr;
        native = false;
        return scratch.data();
    }
};

void convert(const std::uint8_t* p, unsigned format, unsigned count, float scale, bool native, float* out) {
    switch (format) {
    case 0: for (unsigned i = 0; i < count; ++i) out[i] = p[i] * scale; break;
    case 1: for (unsigned i = 0; i < count; ++i) out[i] = static_cast<std::int8_t>(p[i]) * scale; break;
    case 2: case 3:
        for (unsigned i = 0; i < count; ++i) {
            std::uint16_t word;
            if (native) std::memcpy(&word, p + i * 2, 2);
            else word = be16(p + i * 2);
            out[i] = (format == 3 ? int{static_cast<std::int16_t>(word)} : int{word}) * scale;
        }
        break;
    case 4:
        if (native) std::memcpy(out, p, count * 4);
        else for (unsigned i = 0; i < count; ++i) { const auto w = be32(p + i * 4); std::memcpy(out + i, &w, 4); }
        break;
    }
}
void convert_color(const std::uint8_t* p, unsigned format, std::uint8_t* out) {
    switch (format) {
    case 0: { const auto w = be16(p); out[0] = expand(w >> 11, 5); out[1] = expand((w >> 5) & 63, 6); out[2] = expand(w & 31, 5); out[3] = 255; break; }
    case 1: case 2: out[0] = p[0]; out[1] = p[1]; out[2] = p[2]; out[3] = 255; break;
    case 3: { const auto w = be16(p); out[0] = expand(w >> 12, 4); out[1] = expand((w >> 8) & 15, 4); out[2] = expand((w >> 4) & 15, 4); out[3] = expand(w & 15, 4); break; }
    case 4: { const auto w = (std::uint32_t{p[0]} << 16) | (std::uint32_t{p[1]} << 8) | p[2];
        out[0] = expand(w >> 18, 6); out[1] = expand((w >> 12) & 63, 6); out[2] = expand((w >> 6) & 63, 6); out[3] = expand(w & 63, 6); break; }
    case 5: std::memcpy(out, p, 4); break;
    }
}
bool primitive_count(std::uint8_t primitive, std::size_t n, std::size_t& count) {
    switch (primitive) {
    case 0x80: count = (n / 4) * 6; return n % 4 == 0;
    case 0x90: count = n; return n % 3 == 0;
    case 0x98: case 0xa0: count = n >= 3 ? (n - 2) * 3 : 0; return n == 0 || n >= 3;
    default: return false;
    }
}
}

std::uint16_t StreamFormat::color_offset(unsigned channel) const {
    unsigned offset = 12 + normal_vectors * 12u;
    for (unsigned i = 0; i < channel; ++i) if (colors & (1u << i)) offset += 4;
    return static_cast<std::uint16_t>(offset);
}
std::uint16_t StreamFormat::texcoord_offset(unsigned coordinate) const {
    unsigned offset = color_offset(2);
    for (unsigned i = 0; i < coordinate; ++i) if (texcoords & (1u << i)) offset += 8;
    return static_cast<std::uint16_t>(offset);
}

StreamFormat stream_format(const VertexLayout& layout) {
    StreamFormat f;
    if (layout.normal.mode != AttributeMode::none) f.normal_vectors = layout.normal.components == 9 ? 3 : 1;
    for (unsigned i = 0; i < 2; ++i) if (layout.colors[i].mode != AttributeMode::none) f.colors |= 1u << i;
    for (unsigned i = 0; i < 8; ++i) if (layout.texcoords[i].mode != AttributeMode::none) f.texcoords |= 1u << i;
    for (bool explicit_index : layout.matrix_indices) f.matrices |= explicit_index;
    f.stride = f.texcoord_offset(8);
    if (f.matrices) f.stride = static_cast<std::uint16_t>(f.stride + 12);
    return f;
}

std::array<std::uint32_t, 3> stream_matrix_latches(const State& state) {
    std::array<std::uint32_t, 3> words{};
    for (unsigned i = 0; i < 9; ++i)
        words[i / 3] |= std::uint32_t{state.matrix_index(static_cast<std::uint8_t>(i))} << ((i % 3) * 8);
    return words;
}

namespace {
// Appends one record per vertex; index-disabled vertices keep zeroed slots and are marked.
StreamResult convert_records(const State& state, const Draw& draw, MemoryReader& memory, const StreamFormat& format,
                             std::vector<std::uint8_t>& vertices, StreamArraySpans* spans, std::vector<std::uint8_t>& disabled) {
    StreamResult result;
    auto fail = [&](VertexError error, const char* message) { result.error = error; result.message = message; return result; };
    const auto& layout = draw.layout;
    if (stream_format(layout) != format) return fail(VertexError::invalid_layout, "stream format does not match draw layout");
    if ((draw.vertices.size && !draw.vertices.data) || draw.vertices.size != layout.stride * draw.vertex_count)
        return fail(VertexError::invalid_input, "GX draw byte count does not match its vertex layout");
    for (const auto& a : layout.colors)
        if (a.mode != AttributeMode::none && ((a.format < 3) != (a.components == 3)))
            return fail(VertexError::unsupported_layout, "GX color format and component count disagree");

    std::array<Input, 12> inputs;
    unsigned input_count = 0;
    auto add_numbers = [&](const Attribute& a, unsigned array, bool normal, std::uint16_t output) {
        if (a.mode == AttributeMode::none) return;
        auto& in = inputs[input_count++];
        in.kind = Input::numbers;
        in.attribute = &a;
        in.array = array;
        in.vectors = indexed(a) ? a.indices : 1;
        in.components = a.components / in.vectors;
        const unsigned fraction = !normal && a.format < 2 && !layout.byte_dequant ? 0 : a.fraction_bits;
        in.scale = std::ldexp(1.0f, -static_cast<int>(fraction));
        in.element_bytes = in.components * numeric_size[a.format];
        in.output = output;
    };
    add_numbers(layout.position, 0, false, 0);
    add_numbers(layout.normal, 1, true, format.normal_offset());
    for (unsigned c = 0; c < 2; ++c) {
        const auto& a = layout.colors[c];
        if (a.mode == AttributeMode::none) continue;
        auto& in = inputs[input_count++];
        in.kind = Input::color;
        in.attribute = &a;
        in.array = 2 + c;
        in.element_bytes = color_size[a.format];
        in.output = format.color_offset(c);
    }
    for (unsigned t = 0; t < 8; ++t) add_numbers(layout.texcoords[t], 4 + t, false, format.texcoord_offset(t));

    const auto vertex_start = vertices.size();
    vertices.resize(vertex_start + std::size_t{draw.vertex_count} * format.stride);
    auto restore = [&](VertexError error, const char* message) { vertices.resize(vertex_start); return fail(error, message); };
    disabled.clear();
    if (spans) *spans = {};
    Arrays arrays{state, memory, spans};
    const auto latches = stream_matrix_latches(state);
    const bool sentinel_possible = indexed(layout.position);
    const unsigned sentinel = layout.position.mode == AttributeMode::index8 ? 255 : 65535;
    for (std::size_t i = 0; i < draw.vertex_count; ++i) {
        auto* out = vertices.data() + vertex_start + i * format.stride;
        const auto* cursor = draw.vertices.data + i * layout.stride;
        if (format.matrices) {
            std::array<std::uint32_t, 3> words{};
            for (unsigned m = 0; m < 9; ++m) {
                const std::uint32_t row = layout.matrix_indices[m] ? (*cursor++ & 63u) : ((latches[m / 3] >> ((m % 3) * 8)) & 255u);
                words[m / 3] |= row << ((m % 3) * 8);
            }
            std::memcpy(out + format.matrix_offset(), words.data(), 12);
        }
        if (sentinel_possible) {
            const unsigned position = layout.position.mode == AttributeMode::index8 ? cursor[0] : be16(cursor);
            if (position == sentinel) {
                if (disabled.empty()) disabled.resize(draw.vertex_count);
                disabled[i] = 1;
                std::memset(out, 0, format.matrices ? format.matrix_offset() : format.stride);
                continue;
            }
        }
        for (unsigned k = 0; k < input_count; ++k) {
            const auto& in = inputs[k];
            const auto& a = *in.attribute;
            if (in.kind == Input::color) {
                const std::uint8_t* data = cursor;
                if (indexed(a)) {
                    bool native = false;
                    data = arrays.read(in.array, a.mode == AttributeMode::index8 ? cursor[0] : be16(cursor), 0, in.element_bytes, 0, native);
                    if (!data) return restore(VertexError::memory_read, "GX indexed color unavailable");
                }
                cursor += a.fifo_bytes;
                convert_color(data, a.format, out + in.output);
                continue;
            }
            float values[9] = {};
            if (indexed(a)) {
                const unsigned unit = a.format == 4 ? 4u : (a.format == 2 || a.format == 3 ? 2u : 0u);
                for (unsigned v = 0; v < in.vectors; ++v) {
                    const auto element = a.mode == AttributeMode::index8 ? cursor[0] : be16(cursor);
                    cursor += a.mode == AttributeMode::index8 ? 1 : 2;
                    bool native = false;
                    const auto* data = arrays.read(in.array, element, v * in.element_bytes, in.element_bytes, unit, native);
                    if (!data) return restore(VertexError::memory_read, "GX indexed vertex data unavailable");
                    convert(data, a.format, in.components, in.scale, native, values + v * in.components);
                }
            } else {
                convert(cursor, a.format, a.components, in.scale, false, values);
                cursor += a.fifo_bytes;
            }
            const unsigned width = in.array == 0 ? 3 : (in.array == 1 ? format.normal_vectors * 3u : 2);
            std::memcpy(out + in.output, values, width * 4);
        }
    }
    result.vertices = draw.vertex_count;
    return result;
}
}

StreamResult append_stream_vertices(const State& state, const Draw& draw, MemoryReader& memory, const StreamFormat& format,
                                    std::vector<std::uint8_t>& vertices, std::vector<std::uint32_t>& indices,
                                    std::uint32_t first_index, StreamArraySpans* spans) {
    StreamResult result;
    auto fail = [&](VertexError error, const char* message) { result.error = error; result.message = message; return result; };
    std::size_t index_count = 0;
    if (draw.primitive == 0xa8 || draw.primitive == 0xb0 || draw.primitive == 0xb8) {
        result.topology = draw.primitive == 0xb8 ? Topology::points : Topology::lines;
        return fail(VertexError::unsupported_layout, "stream renderer admits triangle primitives only");
    }
    if (draw.primitive != 0x80 && draw.primitive != 0x90 && draw.primitive != 0x98 && draw.primitive != 0xa0)
        return fail(VertexError::invalid_primitive, "unsupported GX primitive opcode");
    if (!primitive_count(draw.primitive, draw.vertex_count, index_count))
        return fail(VertexError::partial_primitive, "GX draw has an incomplete primitive");
    const auto vertex_start = vertices.size();
    const auto index_start = indices.size();
    std::vector<std::uint8_t> disabled;
    result = convert_records(state, draw, memory, format, vertices, spans, disabled);
    if (!result) return result;
    auto restore = [&](VertexError error, const char* message) {
        vertices.resize(vertex_start); indices.resize(index_start); return fail(error, message);
    };
    indices.reserve(index_start + index_count);
    bool partial = false;
    const auto emit = [&](std::size_t a, std::size_t b, std::size_t c) {
        if (!disabled.empty()) {
            const unsigned off = unsigned(disabled[a]) + disabled[b] + disabled[c];
            if (off) { partial |= off != 3; return; }
        }
        indices.push_back(first_index + static_cast<std::uint32_t>(a));
        indices.push_back(first_index + static_cast<std::uint32_t>(b));
        indices.push_back(first_index + static_cast<std::uint32_t>(c));
    };
    const std::size_t n = draw.vertex_count;
    switch (draw.primitive) {
    case 0x80: for (std::size_t i = 0; i < n; i += 4) { emit(i, i + 1, i + 2); emit(i, i + 2, i + 3); } break;
    case 0x90: for (std::size_t i = 0; i < n; i += 3) emit(i, i + 1, i + 2); break;
    case 0x98: for (std::size_t i = 2; i < n; ++i) { if (i % 2 == 0) emit(i - 2, i - 1, i); else emit(i - 2, i, i - 1); } break;
    case 0xa0: for (std::size_t i = 2; i < n; ++i) emit(0, i - 1, i); break;
    }
    if (partial) return restore(VertexError::partially_disabled_primitive, "GX partially disabled primitive has undefined behavior");
    result.vertices = draw.vertex_count;
    result.indices = static_cast<std::uint32_t>(indices.size() - index_start);
    return result;
}


StreamResult append_stream_records(const State& state, const Draw& draw, MemoryReader& memory, const StreamFormat& format,
                                   std::vector<std::uint8_t>& vertices) {
    StreamResult result;
    if (draw.primitive != 0xa8 && draw.primitive != 0xb0 && draw.primitive != 0xb8) {
        result.error = VertexError::invalid_primitive; result.message = "stream records are for GX lines and points"; return result;
    }
    result.topology = draw.primitive == 0xb8 ? Topology::points : Topology::lines;
    if (draw.primitive == 0xa8 && draw.vertex_count % 2) {
        result.error = VertexError::partial_primitive; result.message = "GX line list has an odd vertex count"; return result;
    }
    const auto start = vertices.size();
    std::vector<std::uint8_t> disabled;
    const auto topology = result.topology;
    result = convert_records(state, draw, memory, format, vertices, nullptr, disabled);
    result.topology = topology;
    if (result && !disabled.empty()) {
        vertices.resize(start);
        result.error = VertexError::partially_disabled_primitive;
        result.message = "GX records with index-disabled vertices are not supported";
        result.vertices = 0;
    }
    return result;
}

} // namespace galaxy::gx
