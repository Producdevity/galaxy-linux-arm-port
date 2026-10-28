#include "graphics/gles_direct.hpp"

#include <GLES3/gl31.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <list>
#include <map>
#include <unordered_map>

namespace galaxy::gx {
namespace {
void gl_check(const char* operation) {
    const auto error = glGetError();
    if (error != GL_NO_ERROR) throw std::runtime_error(std::string(operation) + ": GLES error " + std::to_string(error));
}
GLuint compile(GLenum kind, const std::string& source) {
    const auto shader = glCreateShader(kind);
    if (!shader) throw std::runtime_error("GLES shader allocation failed");
    const char* text = source.c_str(); glShaderSource(shader, 1, &text, nullptr); glCompileShader(shader);
    GLint ok = 0; glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096]{}; glGetShaderInfoLog(shader, sizeof log, nullptr, log); glDeleteShader(shader);
        throw std::runtime_error(std::string("GLES shader: ") + log);
    }
    return shader;
}
GLuint link(const std::string& vertex_source, const std::string& fragment_source) {
    GLuint vertex = 0, fragment = 0, program = 0;
    try {
        vertex = compile(GL_VERTEX_SHADER, vertex_source);
        fragment = compile(GL_FRAGMENT_SHADER, fragment_source);
        program = glCreateProgram();
        if (!program) throw std::runtime_error("GLES program allocation failed");
        glAttachShader(program, vertex); glAttachShader(program, fragment); glLinkProgram(program);
        GLint ok = 0; glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[4096]{}; glGetProgramInfoLog(program, sizeof log, nullptr, log);
            throw std::runtime_error(std::string("GLES link: ") + log);
        }
        glDeleteShader(vertex); glDeleteShader(fragment);
        return program;
    } catch (...) {
        if (vertex) glDeleteShader(vertex);
        if (fragment) glDeleteShader(fragment);
        if (program) glDeleteProgram(program);
        throw;
    }
}
std::uint64_t hash_words(const std::vector<std::uint32_t>& words) {
    std::uint64_t h = 14695981039346656037ull;
    for (auto w : words) { h ^= w; h *= 1099511628211ull; }
    return h;
}
// Four independent multiply-rotate lanes; collisions only matter against the
// same key's previous content, so a 64-bit non-cryptographic mix suffices.
std::uint64_t hash_bytes(const std::uint8_t* p, std::size_t n) {
    constexpr std::uint64_t k = 0x9e3779b97f4a7c15ull;
    std::uint64_t a = n, b = k, c = ~k, d = n * k;
    auto rotate = [](std::uint64_t x, unsigned r) { return (x << r) | (x >> (64 - r)); };
    std::size_t i = 0;
    for (; i + 32 <= n; i += 32) {
        std::uint64_t w[4]; std::memcpy(w, p + i, 32);
        a = rotate(a ^ w[0], 29) * k; b = rotate(b ^ w[1], 31) * k;
        c = rotate(c ^ w[2], 27) * k; d = rotate(d ^ w[3], 33) * k;
    }
    for (; i < n; ++i) a = rotate(a ^ p[i], 7) * k;
    return rotate(a, 1) ^ rotate(b, 7) ^ rotate(c, 13) ^ rotate(d, 19) ^ (a * b) ^ (c + d);
}
template<class T> struct Cached {
    GLint location = -1;
    T value{};
    bool set = false;
    bool update(const T& next) {
        if (location < 0 || (set && !std::memcmp(value.data(), next.data(), sizeof(T)))) return false;
        value = next; set = true; return true;
    }
};
GLenum wrap(TextureWrap value) {
    switch (value) {
    case TextureWrap::clamp: return GL_CLAMP_TO_EDGE;
    case TextureWrap::repeat: return GL_REPEAT;
    case TextureWrap::mirror: return GL_MIRRORED_REPEAT;
    }
    throw std::runtime_error("invalid admitted texture wrap");
}
GLenum min_filter(TextureMinFilter filter) {
    switch (filter) {
    case TextureMinFilter::nearest: return GL_NEAREST;
    case TextureMinFilter::nearest_mip_nearest: return GL_NEAREST_MIPMAP_NEAREST;
    case TextureMinFilter::nearest_mip_linear: return GL_NEAREST_MIPMAP_LINEAR;
    case TextureMinFilter::linear: return GL_LINEAR;
    case TextureMinFilter::linear_mip_nearest: return GL_LINEAR_MIPMAP_NEAREST;
    case TextureMinFilter::linear_mip_linear: return GL_LINEAR_MIPMAP_LINEAR;
    }
    throw std::runtime_error("invalid texture minification filter");
}
GLenum factor(unsigned value, bool source) {
    const GLenum factors[] = {GL_ZERO, GL_ONE, static_cast<GLenum>(source ? GL_DST_COLOR : GL_SRC_COLOR),
        static_cast<GLenum>(source ? GL_ONE_MINUS_DST_COLOR : GL_ONE_MINUS_SRC_COLOR), GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA};
    if (value >= 6) throw std::runtime_error("invalid admitted blend factor");
    return factors[value];
}
// Byte-identical vertices yield identical attributes, so every triangle has zero area.
bool zero_area(const Draw& draw) {
    const auto n = draw.vertex_count;
    const bool valid = (draw.primitive == 0x80 && n % 4 == 0) || (draw.primitive == 0x90 && n % 3 == 0) ||
                       ((draw.primitive == 0x98 || draw.primitive == 0xa0) && n >= 3);
    if (!valid || n < 3 || !draw.layout.stride || draw.vertices.size != draw.layout.stride * n) return false;
    for (std::size_t i = 1; i < n; ++i)
        if (std::memcmp(draw.vertices.data, draw.vertices.data + i * draw.layout.stride, draw.layout.stride)) return false;
    return true;
}
std::size_t palette_bytes(TextureFormat format) {
    return format == TextureFormat::ci4 ? 32 : format == TextureFormat::ci8 ? 512 : format == TextureFormat::ci14x2 ? 32768 : 0;
}
}

struct GlesDirect::Impl {
    struct Program {
        std::vector<std::uint32_t> words;
        std::uint64_t hash = 0;
        std::shared_ptr<const DirectProgram> plan;
        GLuint name = 0;
        std::array<Cached<TevSignedColor>, 4> registers{};
        std::array<Cached<TevColor>, 4> konst{};
        std::array<Cached<std::array<float, 2>>, 16> scales{}, image_sizes{};
        std::array<Cached<std::array<float, 4>>, 4> indirect_scales{};
        std::array<Cached<std::array<std::int32_t, 4>>, 6> indirect_rows{};
        std::array<Cached<std::array<float, 4>>, 8> sampler_lod{};
        Cached<std::array<std::uint8_t, 2>> alpha;
        Cached<std::array<std::uint32_t, 4>> pixel;
        std::uint64_t used = 0, segment = 0;
    };
    struct TextureKey {
        std::uint32_t address = 0, image = 0, levels = 0, palette = 0;
        std::uint64_t palette_hash = 0;
        TextureCmprModel model = TextureCmprModel::reject_unverified;
        bool operator==(const TextureKey& o) const {
            return address == o.address && image == o.image && levels == o.levels && palette == o.palette &&
                   palette_hash == o.palette_hash && model == o.model;
        }
    };
    struct Texture {
        TextureKey key;
        std::uint64_t key_hash = 0, content = 0, validated = 0, used = 0, segment = 0;
        GLuint name = 0;
        std::size_t bytes = 0, source_bytes = 0;
        const std::uint8_t* pointer = nullptr;
    };
    struct Run { StreamFormat format; std::uint32_t base = 0, vertices = 0; };
    struct Geometry {
        std::uint64_t hash = 0;
        std::vector<std::uint32_t> key;
        std::vector<std::uint8_t> fifo, vertices;
        std::vector<std::uint32_t> indices;
        struct Span { unsigned array; std::uint32_t base; std::size_t first, end; std::uint8_t native_unit; std::uint64_t hash; };
        std::vector<Span> spans;
        std::uint32_t vertex_count = 0;
        std::size_t bytes = 0;
    };
    std::list<Geometry> geometries;
    std::unordered_multimap<std::uint64_t, std::list<Geometry>::iterator> geometry_index;
    std::vector<std::uint32_t> geometry_key;
    StreamArraySpans spans;
    struct Record {
        Program* program;
        std::uint32_t state, uniform, run, first, count, low, high;
        std::array<GLuint, 8> textures, samplers;
        std::array<std::uint32_t, 3> latches;
    };

    GlesDirectLimits limits;
    FramebufferFetch fetch;
    Target target;
    GlesDirectStats stats;
    std::vector<std::unique_ptr<Program>> programs;
    std::unordered_multimap<std::uint64_t, Program*> program_index;
    std::vector<std::unique_ptr<Texture>> textures;
    std::unordered_multimap<std::uint64_t, Texture*> texture_index;
    std::vector<std::pair<std::uint32_t, GLuint>> samplers;
    std::map<std::uint32_t, GlesResidentCopy> copies;
    std::vector<GLuint> retired_textures, retired_programs;
    std::vector<std::uint8_t> vertices, uniforms, scratch;
    std::vector<std::uint32_t> indices, words;
    std::vector<Record> records;
    std::vector<DirectDrawState> states;
    std::vector<Run> runs;
    std::uint64_t segment = 1, frame = 1, sequence = 0;
    struct { bool valid = false; std::uint64_t bp = 0, cp = 0, xf = 0; std::uint8_t vat = 0; Program* program = nullptr; } last_program;
    struct { bool valid = false; std::uint64_t bp = 0, xf = 0, segment = 0; const Program* program = nullptr; std::uint32_t index = 0; } last_state;
    struct { bool valid = false; std::uint64_t memory = 0, registers = 0, segment = 0; std::uint32_t offset = 0; } last_uniform;
    struct { bool valid = false; std::uint64_t bp = 0, segment = 0, frame = 0; const Program* program = nullptr;
             std::array<GLuint, 8> textures{}, samplers{}; } last_textures;
    GLuint vao = 0, vbo = 0, ibo = 0, ubo = 0;
    GLint uniform_alignment = 256;

    Impl(GlesDirectLimits l, FramebufferFetch f, Target t) : limits(l), fetch(f), target(std::move(t)) {
        if (!target.format) throw std::invalid_argument("direct renderer requires an EFB format callback");
        glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &uniform_alignment);
        if (uniform_alignment <= 0) uniform_alignment = 256;
        glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ibo); glGenBuffers(1, &ubo);
        glBindVertexArray(vao); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo); glBindVertexArray(0);
        gl_check("direct renderer initialization");
    }
    ~Impl() {
        for (const auto& p : programs) if (p->name) glDeleteProgram(p->name);
        for (const auto& t : textures) if (t->name) glDeleteTextures(1, &t->name);
        for (const auto& s : samplers) glDeleteSamplers(1, &s.second);
        for (const auto& c : copies) glDeleteTextures(1, &c.second.texture);
        delete_retired();
        glDeleteBuffers(1, &vbo); glDeleteBuffers(1, &ibo); glDeleteBuffers(1, &ubo); glDeleteVertexArrays(1, &vao);
    }
    void delete_retired() {
        for (auto name : retired_textures) glDeleteTextures(1, &name);
        for (auto name : retired_programs) glDeleteProgram(name);
        retired_textures.clear(); retired_programs.clear();
    }
    Program& program(const State& state, const Draw& draw) {
        if (last_program.valid && last_program.bp == state.bp_revision() && last_program.cp == state.cp_revision() &&
            last_program.xf == state.xf_register_revision() && last_program.vat == draw.vat) {
            last_program.program->used = ++sequence; last_program.program->segment = segment;
            return *last_program.program;
        }
        direct_program_words(state, draw.layout, fetch, words);
        const auto hash = hash_words(words);
        Program* found = nullptr;
        const auto range = program_index.equal_range(hash);
        for (auto it = range.first; it != range.second; ++it) if (it->second->words == words) { found = it->second; break; }
        if (!found) {
            auto planned = plan_direct_program(state, draw.layout, fetch);
            if (!planned) throw std::runtime_error(planned.status.message);
            auto entry = std::make_unique<Program>();
            entry->words = words; entry->hash = hash; entry->plan = std::move(planned.program);
            entry->name = link(entry->plan->vertex, entry->plan->fragment);
            auto& p = *entry;
            const auto block = glGetUniformBlockIndex(p.name, "GXTransform");
            if (block == GL_INVALID_INDEX) { glDeleteProgram(p.name); throw std::runtime_error("missing GX transform uniform block"); }
            glUniformBlockBinding(p.name, block, 0); glUseProgram(p.name);
            auto location = [&](const std::string& name) { return glGetUniformLocation(p.name, name.c_str()); };
            for (unsigned i = 0; i < 4; ++i) {
                p.registers[i].location = location("uGxTevRegisters[" + std::to_string(i) + "]");
                p.konst[i].location = location("uGxTevKonst[" + std::to_string(i) + "]");
                p.indirect_scales[i].location = location("uGxIndirectScale[" + std::to_string(i) + "]");
            }
            for (unsigned i = 0; i < 16; ++i) {
                p.scales[i].location = location("uGxCoordinateScale[" + std::to_string(i) + "]");
                p.image_sizes[i].location = location("uGxImageSize[" + std::to_string(i) + "]");
            }
            for (unsigned i = 0; i < 6; ++i) p.indirect_rows[i].location = location("uGxIndirectRows[" + std::to_string(i) + "]");
            for (unsigned i = 0; i < 8; ++i) p.sampler_lod[i].location = location("uGxSamplerLod[" + std::to_string(i) + "]");
            p.alpha.location = location("uGxTevAlphaRef");
            p.pixel.location = location("uGxPixel");
            for (unsigned i = 0; i < 8; ++i) glUniform1i(location("uGxTexture" + std::to_string(i)), i);
            gl_check("direct GX program");
            found = entry.get();
            programs.push_back(std::move(entry));
            program_index.emplace(hash, found);
            ++stats.program_misses;
            evict_programs(found);
        }
        found->used = ++sequence; found->segment = segment;
        last_program = {true, state.bp_revision(), state.cp_revision(), state.xf_register_revision(), draw.vat, found};
        return *found;
    }
    void evict_programs(const Program* keep) {
        while (programs.size() > limits.programs) {
            auto oldest = programs.end();
            for (auto it = programs.begin(); it != programs.end(); ++it)
                if (it->get() != keep && (*it)->segment != segment && (oldest == programs.end() || (*it)->used < (*oldest)->used)) oldest = it;
            if (oldest == programs.end()) return;
            const auto range = program_index.equal_range((*oldest)->hash);
            for (auto it = range.first; it != range.second; ++it) if (it->second == oldest->get()) { program_index.erase(it); break; }
            retired_programs.push_back((*oldest)->name);
            programs.erase(oldest);
            last_program.valid = false;
        }
    }
    GLuint sampler(const TextureSampler& s) {
        const std::uint32_t key = std::uint32_t(s.wrap_s) | (std::uint32_t(s.wrap_t) << 2) |
                                  (std::uint32_t(s.min_filter) << 4) | (std::uint32_t(s.linear_magnification) << 7);
        for (const auto& entry : samplers) if (entry.first == key) return entry.second;
        GLuint name = 0; glGenSamplers(1, &name);
        glSamplerParameteri(name, GL_TEXTURE_MIN_FILTER, min_filter(s.min_filter));
        glSamplerParameteri(name, GL_TEXTURE_MAG_FILTER, s.linear_magnification ? GL_LINEAR : GL_NEAREST);
        glSamplerParameteri(name, GL_TEXTURE_WRAP_S, wrap(s.wrap_s));
        glSamplerParameteri(name, GL_TEXTURE_WRAP_T, wrap(s.wrap_t));
        samplers.emplace_back(key, name);
        return name;
    }
    void upload(Texture& entry, const TextureSnapshot& image) {
        const auto& levels = image.levels();
        if (entry.name) retired_textures.push_back(entry.name);
        stats.texture_bytes -= entry.bytes;
        entry.bytes = 0;
        glGenTextures(1, &entry.name);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, entry.name);
        glTexStorage2D(GL_TEXTURE_2D, static_cast<GLsizei>(levels.size()), GL_RGBA8, levels[0].width, levels[0].height);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, 0); glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
        for (unsigned lod = 0; lod < levels.size(); ++lod) {
            const auto& level = levels[lod];
            glTexSubImage2D(GL_TEXTURE_2D, static_cast<GLint>(lod), 0, 0, level.width, level.height, GL_RGBA, GL_UNSIGNED_BYTE, level.rgba.data());
            entry.bytes += level.rgba.size();
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(levels.size() - 1));
        stats.texture_bytes += entry.bytes;
        ++stats.texture_uploads;
        const auto& last = levels.back();
        entry.source_bytes = last.source_offset + last.source_size;
    }
    GLuint texture(const State& state, unsigned map, const TextureDescriptor& d, MemoryReader& memory, TextureCmprModel cmpr) {
        TextureKey key;
        key.address = d.address; key.image = d.bp_words[2];
        const auto filter = static_cast<unsigned>(d.sampler.min_filter);
        if (filter != 0 && filter != 4) {
            unsigned width = d.width, height = d.height, count = 0;
            const unsigned last = (d.sampler.max_lod_sixteenths + 15u) / 16u;
            for (unsigned lod = 0; lod <= last; ++lod) { ++count; if (width == 1 && height == 1) break; width = std::max(1u, width / 2); height = std::max(1u, height / 2); }
            key.levels = count;
        } else key.levels = 1;
        if (const auto bytes = palette_bytes(d.format)) {
            key.palette = d.bp_words[6];
            // Unloaded 32-byte chunks hash as a marker; decoding rejects any that are referenced.
            scratch.assign(bytes + bytes / 32, 0);
            for (std::size_t chunk = 0; chunk < bytes / 32; ++chunk)
                scratch[bytes + chunk] = state.read_palette(d.palette_offset + chunk * 32, scratch.data() + chunk * 32, 32);
            key.palette_hash = hash_bytes(scratch.data(), scratch.size());
        }
        if (d.format == TextureFormat::cmpr) key.model = cmpr;
        if (!copies.empty()) if (const auto name = resident(d, key.levels)) return name;
        const std::uint64_t fields[] = {key.address, key.image, key.levels, key.palette, key.palette_hash,
                                        static_cast<std::uint64_t>(key.model)};
        const auto key_hash = hash_bytes(reinterpret_cast<const std::uint8_t*>(fields), sizeof fields);
        Texture* entry = nullptr;
        const auto range = texture_index.equal_range(key_hash);
        for (auto it = range.first; it != range.second; ++it) if (it->second->key == key) { entry = it->second; break; }
        auto content = [&](Texture& t) {
            ByteView view = memory.view(d.address, t.source_bytes);
            if (!view.data || view.size != t.source_bytes) {
                scratch.resize(t.source_bytes);
                if (!memory.copy(d.address, scratch.data(), t.source_bytes)) throw std::runtime_error("GX texture source read failed");
                view = {scratch.data(), scratch.size()};
                t.pointer = nullptr;
            } else t.pointer = view.data;
            stats.texture_hash_bytes += view.size;
            return hash_bytes(view.data, view.size);
        };
        auto decode = [&](Texture& t) {
            const auto captured = capture_texture(state, static_cast<std::uint8_t>(map), memory, cmpr, {}, nullptr);
            if (!captured) throw std::runtime_error(captured.message);
            upload(t, *captured.snapshot);
            t.content = content(t);
        };
        if (entry) {
            if (limits.verify_textures || entry->validated != frame) {
                ++stats.texture_validations;
                if (content(*entry) != entry->content) { ++stats.texture_mutations; decode(*entry); }
                entry->validated = frame;
            }
        } else {
            auto created = std::make_unique<Texture>();
            created->key = key; created->key_hash = key_hash;
            decode(*created);
            created->validated = frame;
            entry = created.get();
            textures.push_back(std::move(created));
            texture_index.emplace(key_hash, entry);
        }
        entry->used = ++sequence; entry->segment = segment;
        evict_textures();
        return entry->name;
    }
    // Overlapping resident copies within [begin, end), in token order.
    std::vector<std::map<std::uint32_t, GlesResidentCopy>::iterator> overlapping(std::uint32_t begin, std::size_t bytes) {
        std::vector<std::map<std::uint32_t, GlesResidentCopy>::iterator> found;
        auto it = copies.upper_bound(begin);
        if (it != copies.begin()) --it;
        for (; it != copies.end() && it->first < std::uint64_t{begin} + bytes; ++it)
            if (std::uint64_t{it->first} + it->second.bytes > begin) found.push_back(it);
        return found;
    }
    void materialize(std::map<std::uint32_t, GlesResidentCopy>::iterator it) {
        target.materialize(it->second);
        ++stats.materialized;
        retired_textures.push_back(it->second.texture);
        invalidate_pointer(it->second.destination, it->second.bytes);
        copies.erase(it);
    }
    GLuint resident(const TextureDescriptor& d, unsigned levels) {
        const auto bytes = texture_source_bytes(d, levels);
        auto found = overlapping(d.address, bytes);
        if (found.empty()) return 0;
        if (found.size() == 1) {
            const auto& c = found[0]->second;
            const auto& p = c.plan;
            const unsigned tile_width = d.format == TextureFormat::i8 ? 8 : 4, tile_bytes = d.format == TextureFormat::rgba8 ? 64 : 32;
            if (found[0]->first == d.address && levels == 1 && static_cast<unsigned>(d.format) == texture_copy_sample_format(p) &&
                d.width == p.destination_width() && d.height == p.destination_height() &&
                p.stride == std::size_t{(d.width + tile_width - 1u) / tile_width} * tile_bytes) {
                ++stats.resident_hits;
                return c.texture;
            }
        }
        for (auto it : found) materialize(it);
        last_textures.valid = false;
        return 0;
    }
    void invalidate_pointer(const std::uint8_t* begin, std::size_t size) {
        for (auto& t : textures)
            if (!t->pointer || (t->pointer < begin + size && begin < t->pointer + t->source_bytes)) t->validated = 0;
        last_textures.valid = false;
    }
    GLuint resident_copy(const TextureCopy& p, std::uint32_t token, std::uint8_t* destination, std::size_t capacity) {
        const auto bytes = texture_copy_bytes(p);
        GLuint reuse = 0;
        for (auto it : overlapping(token, bytes)) {
            const auto& c = it->second;
            const bool same = it->first == token && c.plan.destination_width() == p.destination_width() &&
                              c.plan.destination_height() == p.destination_height();
            if (same) { reuse = c.texture; copies.erase(it); continue; }
            if (it->first >= token && std::uint64_t{it->first} + c.bytes <= std::uint64_t{token} + bytes) {
                retired_textures.push_back(c.texture); copies.erase(it);
            } else materialize(it);
        }
        if (!reuse) {
            glGenTextures(1, &reuse);
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, reuse);
            glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, p.destination_width(), p.destination_height());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        }
        auto& entry = copies[token];
        entry = {token, bytes, reuse, p, destination, capacity};
        invalidate_pointer(destination, bytes);
        ++stats.resident_copies;
        return reuse;
    }
    void release(std::uint32_t token, std::size_t bytes) {
        for (auto it : overlapping(token, bytes)) { retired_textures.push_back(it->second.texture); copies.erase(it); }
        last_textures.valid = false;
    }
    void evict_textures() {
        while (textures.size() > limits.textures || stats.texture_bytes > limits.texture_bytes) {
            auto oldest = textures.end();
            for (auto it = textures.begin(); it != textures.end(); ++it)
                if ((*it)->segment != segment && (oldest == textures.end() || (*it)->used < (*oldest)->used)) oldest = it;
            if (oldest == textures.end()) return; // Everything is pending; evict after submission.
            const auto range = texture_index.equal_range((*oldest)->key_hash);
            for (auto it = range.first; it != range.second; ++it) if (it->second == oldest->get()) { texture_index.erase(it); break; }
            retired_textures.push_back((*oldest)->name);
            stats.texture_bytes -= (*oldest)->bytes;
            textures.erase(oldest);
            last_textures.valid = false;
        }
    }
    static bool cacheable(const Draw& draw) {
        if (draw.vertex_count < 8) return false;
        const auto& l = draw.layout;
        auto indexed = [](const Attribute& a) { return a.mode == AttributeMode::index8 || a.mode == AttributeMode::index16; };
        if (indexed(l.position) || indexed(l.normal)) return true;
        for (const auto& a : l.colors) if (indexed(a)) return true;
        for (const auto& a : l.texcoords) if (indexed(a)) return true;
        return false;
    }
    std::uint64_t geometry_hash(const State& state, const Draw& draw, const StreamFormat& format) {
        auto& k = geometry_key; k.clear();
        k.push_back(draw.primitive | (std::uint32_t{draw.vat} << 8) | (std::uint32_t{draw.vertex_count} << 16));
        for (unsigned a : {0x50u, 0x60u, 0x70u + draw.vat, 0x80u + draw.vat, 0x90u + draw.vat}) k.push_back(state.cp(static_cast<std::uint8_t>(a)));
        for (unsigned i = 0; i < 12; ++i) {
            k.push_back(state.cp(static_cast<std::uint8_t>(0xa0 + i)));
            k.push_back(state.cp(static_cast<std::uint8_t>(0xb0 + i)) & 255);
        }
        if (format.matrices) for (auto w : stream_matrix_latches(state)) k.push_back(w);
        return hash_bytes(draw.vertices.data, draw.vertices.size) ^ (hash_words(k) * 0x9e3779b97f4a7c15ull);
    }
    bool span_valid(const Geometry::Span& span, MemoryReader& memory) {
        const auto view = memory.array_view(span.base);
        if (!view.bytes.data || view.native_unit != span.native_unit || span.end > view.bytes.size) return false;
        stats.geometry_validated_bytes += span.end - span.first;
        return hash_bytes(view.bytes.data + span.first, span.end - span.first) == span.hash;
    }
    // Appends cached geometry for draw; false on a miss.
    bool cached_geometry(const Draw& draw, MemoryReader& memory, std::uint64_t hash, std::uint32_t first, StreamResult& result) {
        const auto range = geometry_index.equal_range(hash);
        for (auto it = range.first; it != range.second; ++it) {
            const auto entry = it->second;
            if (entry->key != geometry_key || entry->fifo.size() != draw.vertices.size ||
                std::memcmp(entry->fifo.data(), draw.vertices.data, draw.vertices.size)) continue;
            bool valid = true;
            for (const auto& span : entry->spans) if (!span_valid(span, memory)) { valid = false; break; }
            if (!valid) { erase_geometry(it); return false; }
            vertices.insert(vertices.end(), entry->vertices.begin(), entry->vertices.end());
            const auto index_start = indices.size();
            indices.resize(index_start + entry->indices.size());
            for (std::size_t i = 0; i < entry->indices.size(); ++i) indices[index_start + i] = entry->indices[i] + first;
            result.vertices = entry->vertex_count;
            result.indices = static_cast<std::uint32_t>(entry->indices.size());
            geometries.splice(geometries.begin(), geometries, entry);
            ++stats.geometry_hits;
            return true;
        }
        return false;
    }
    void erase_geometry(std::unordered_multimap<std::uint64_t, std::list<Geometry>::iterator>::iterator it) {
        stats.geometry_bytes -= it->second->bytes;
        geometries.erase(it->second);
        geometry_index.erase(it);
    }
    void insert_geometry(const State& state, const Draw& draw, MemoryReader& memory, std::uint64_t hash, std::size_t vertex_start,
                         std::size_t index_start, std::uint32_t first, const StreamResult& result) {
        if (!spans.viewed || !limits.geometries) return;
        Geometry g;
        g.hash = hash; g.key = geometry_key;
        g.fifo.assign(draw.vertices.data, draw.vertices.data + draw.vertices.size);
        g.vertices.assign(vertices.begin() + static_cast<std::ptrdiff_t>(vertex_start), vertices.end());
        g.indices.assign(indices.begin() + static_cast<std::ptrdiff_t>(index_start), indices.end());
        for (auto& i : g.indices) i -= first;
        g.vertex_count = result.vertices;
        for (unsigned a = 0; a < 12; ++a) {
            const auto& s = spans.arrays[a];
            if (s.first == s.end) continue;
            const auto base = state.cp(static_cast<std::uint8_t>(0xa0 + a));
            // Source memory is stable for the whole draw callback, so this is the content just converted.
            const auto view = memory.array_view(base);
            if (!view.bytes.data || view.native_unit != s.native_unit || s.end > view.bytes.size) return;
            g.spans.push_back({a, base, s.first, s.end, s.native_unit, hash_bytes(view.bytes.data + s.first, s.end - s.first)});
        }
        g.bytes = sizeof(Geometry) + g.fifo.size() + g.vertices.size() + g.indices.size() * 4 + g.key.size() * 4 + g.spans.size() * sizeof(Geometry::Span);
        if (g.bytes > limits.geometry_bytes) return;
        geometries.push_front(std::move(g));
        geometry_index.emplace(hash, geometries.begin());
        stats.geometry_bytes += geometries.front().bytes;
        while (geometries.size() > limits.geometries || stats.geometry_bytes > limits.geometry_bytes) {
            const auto last = std::prev(geometries.end());
            const auto range = geometry_index.equal_range(last->hash);
            for (auto it = range.first; it != range.second; ++it) if (it->second == last) { erase_geometry(it); break; }
        }
    }
    void draw(const State& state, const Draw& draw, MemoryReader& memory, TextureCmprModel cmpr) {
        if (zero_area(draw)) { ++stats.zero_area; return; }
        auto& p = program(state, draw);
        if (!(last_state.valid && last_state.bp == state.bp_revision() && last_state.xf == state.xf_register_revision() &&
              last_state.program == &p && last_state.segment == segment)) {
            states.emplace_back();
            const auto status = plan_direct_state(state, *p.plan, cmpr, states.back());
            if (!status) { states.pop_back(); throw std::runtime_error(status.message); }
            last_state = {true, state.bp_revision(), state.xf_register_revision(), segment, &p, static_cast<std::uint32_t>(states.size() - 1)};
            ++stats.state_plans;
        }
        if (!(last_uniform.valid && last_uniform.memory == state.xf_memory_revision() &&
              last_uniform.registers == state.xf_register_revision() && last_uniform.segment == segment)) {
            const auto offset = (uniforms.size() + uniform_alignment - 1) / uniform_alignment * uniform_alignment;
            uniforms.resize(offset + sizeof(TransformUniforms));
            TransformUniforms block;
            direct_transform_uniforms(state, block);
            std::memcpy(uniforms.data() + offset, &block, sizeof block);
            last_uniform = {true, state.xf_memory_revision(), state.xf_register_revision(), segment, static_cast<std::uint32_t>(offset)};
            ++stats.uniform_blocks;
        }
        const auto& planned = states[last_state.index];
        if (limits.verify_textures || !(last_textures.valid && last_textures.bp == state.bp_revision() &&
              last_textures.segment == segment && last_textures.frame == frame && last_textures.program == &p)) {
            last_textures.textures.fill(0); last_textures.samplers.fill(0);
            for (unsigned map = 0; map < 8; ++map) if (p.plan->maps & (1u << map)) {
                last_textures.textures[map] = texture(state, map, planned.textures[map], memory, cmpr);
                last_textures.samplers[map] = sampler(planned.textures[map].sampler);
            }
            last_textures.valid = true; last_textures.bp = state.bp_revision(); last_textures.segment = segment;
            last_textures.frame = frame; last_textures.program = &p;
        }
        const auto format = stream_format(draw.layout);
        if (runs.empty() || runs.back().format != format) {
            const auto base = (vertices.size() + 15) & ~std::size_t{15};
            vertices.resize(base);
            runs.push_back({format, static_cast<std::uint32_t>(base), 0});
        }
        auto& run = runs.back();
        const auto low = run.vertices;
        StreamResult result;
        const bool reuse = limits.geometries && cacheable(draw);
        const auto hash = reuse ? geometry_hash(state, draw, format) : 0;
        if (!reuse || !cached_geometry(draw, memory, hash, run.vertices, result)) {
            const auto vertex_start = vertices.size(), index_start = indices.size();
            result = append_stream_vertices(state, draw, memory, format, vertices, indices, run.vertices, reuse ? &spans : nullptr);
            if (!result) throw std::runtime_error(result.message);
            if (reuse) {
                ++stats.geometry_misses;
                insert_geometry(state, draw, memory, hash, vertex_start, index_start, run.vertices, result);
            }
        }
        run.vertices += result.vertices;
        stats.vertex_bytes += std::size_t{result.vertices} * format.stride;
        ++stats.draws;
        if (result.indices) {
            const auto latches = format.matrices ? std::array<std::uint32_t, 3>{} : stream_matrix_latches(state);
            const auto first = static_cast<std::uint32_t>(indices.size() - result.indices);
            const auto run_index = static_cast<std::uint32_t>(runs.size() - 1);
            if (!records.empty()) {
                auto& last = records.back();
                if (last.program == &p && last.state == last_state.index && last.uniform == last_uniform.offset &&
                    last.run == run_index && last.textures == last_textures.textures && last.samplers == last_textures.samplers &&
                    last.latches == latches && last.first + last.count == first) {
                    last.count += result.indices;
                    last.high = low + result.vertices - 1;
                    return check_segment();
                }
            }
            records.push_back({&p, last_state.index, last_uniform.offset, run_index, first, result.indices,
                               low, low + result.vertices - 1, last_textures.textures, last_textures.samplers, latches});
        }
        check_segment();
    }
    void check_segment() {
        if (vertices.size() + indices.size() * 4 + uniforms.size() > limits.segment_bytes) flush();
    }
    void bind_run(const Run& run) {
        const auto& f = run.format;
        const auto stride = static_cast<GLsizei>(f.stride);
        auto pointer = [&](std::size_t offset) { return reinterpret_cast<const void*>(std::uintptr_t{run.base} + offset); };
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, pointer(0));
        for (unsigned i = 0; i < 3; ++i) {
            if (i < f.normal_vectors) {
                glEnableVertexAttribArray(1 + i);
                glVertexAttribPointer(1 + i, 3, GL_FLOAT, GL_FALSE, stride, pointer(f.normal_offset() + i * 12u));
            } else glDisableVertexAttribArray(1 + i);
        }
        for (unsigned c = 0; c < 2; ++c) {
            if (f.colors & (1u << c)) {
                glEnableVertexAttribArray(4 + c);
                glVertexAttribPointer(4 + c, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, pointer(f.color_offset(c)));
            } else glDisableVertexAttribArray(4 + c);
        }
        for (unsigned t = 0; t < 8; ++t) {
            if (f.texcoords & (1u << t)) {
                glEnableVertexAttribArray(6 + t);
                glVertexAttribPointer(6 + t, 2, GL_FLOAT, GL_FALSE, stride, pointer(f.texcoord_offset(t)));
            } else glDisableVertexAttribArray(6 + t);
        }
        if (f.matrices) {
            glEnableVertexAttribArray(14);
            glVertexAttribIPointer(14, 3, GL_UNSIGNED_INT, stride, pointer(f.matrix_offset()));
        } else glDisableVertexAttribArray(14);
    }
    void fixed_state() {
        glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
        glBindVertexArray(vao);
        glDisable(GL_DITHER); glDisable(GL_STENCIL_TEST); glDisable(GL_RASTERIZER_DISCARD);
        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE); glDisable(GL_SAMPLE_COVERAGE);
        glEnable(GL_SCISSOR_TEST); glFrontFace(GL_CW); glBlendEquation(GL_FUNC_ADD);
        for (unsigned i = 1; i < 14; ++i) glVertexAttrib4f(i, 0, 0, 0, 0);
    }
    void apply_raster(const DirectDrawState& s) {
        const auto& r = s.raster;
        glViewport(r.viewport.x, r.viewport.y, r.viewport.width, r.viewport.height);
        glScissor(r.scissor.x, r.scissor.y, r.scissor.width, r.scissor.height);
        glDepthRangef(r.depth_range[0], r.depth_range[1]);
        glDepthMask(r.depth_write);
        if (r.depth_test) {
            constexpr GLenum comparison[] = {GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
            glEnable(GL_DEPTH_TEST); glDepthFunc(comparison[r.depth_compare]);
        } else glDisable(GL_DEPTH_TEST);
        if (r.cull) { glEnable(GL_CULL_FACE); glCullFace(r.cull == 1 ? GL_BACK : r.cull == 2 ? GL_FRONT : GL_FRONT_AND_BACK); }
        else glDisable(GL_CULL_FACE);
        glColorMask(r.color_write, r.color_write, r.color_write, s.alpha_write);
        if (r.blend) {
            glEnable(GL_BLEND);
            glBlendFuncSeparate(factor(r.source_factor, true), factor(r.destination_factor, false), GL_ONE, GL_ZERO);
        } else glDisable(GL_BLEND);
    }
    static void apply_uniforms(Program& p, const DirectDrawState& s) {
        for (unsigned i = 0; i < 4; ++i) {
            const auto& r = s.tev.registers[i]; const auto& k = s.tev.konst[i];
            if (p.registers[i].update(r)) glUniform4i(p.registers[i].location, r[0], r[1], r[2], r[3]);
            if (p.konst[i].update(k)) glUniform4i(p.konst[i].location, k[0], k[1], k[2], k[3]);
        }
        if (p.plan->rgba6 && p.pixel.update(s.pixel_controls))
            glUniform4ui(p.pixel.location, s.pixel_controls[0], s.pixel_controls[1], s.pixel_controls[2], s.pixel_controls[3]);
        if (p.alpha.update(s.tev.alpha_reference)) glUniform2i(p.alpha.location, s.tev.alpha_reference[0], s.tev.alpha_reference[1]);
        for (unsigned i = 0; i < 16; ++i) if (p.scales[i].update(s.coordinate_scale[i]))
            glUniform2f(p.scales[i].location, s.coordinate_scale[i][0], s.coordinate_scale[i][1]);
        if (p.plan->indirect.lookup_mask) {
            for (unsigned i = 0; i < 16; ++i) if (p.image_sizes[i].update(s.image_size[i]))
                glUniform2f(p.image_sizes[i].location, s.image_size[i][0], s.image_size[i][1]);
            for (unsigned i = 0; i < 4; ++i) if (p.indirect_scales[i].update(s.indirect_scale[i]))
                glUniform4f(p.indirect_scales[i].location, s.indirect_scale[i][0], s.indirect_scale[i][1], s.indirect_scale[i][2], s.indirect_scale[i][3]);
            for (unsigned i = 0; i < 6; ++i) if (p.indirect_rows[i].update(s.indirect_rows[i]))
                glUniform4i(p.indirect_rows[i].location, s.indirect_rows[i][0], s.indirect_rows[i][1], s.indirect_rows[i][2], s.indirect_rows[i][3]);
        }
        for (unsigned map = 0; map < 8; ++map) if ((p.plan->maps & (1u << map)) && p.sampler_lod[map].update(s.sampler_lod[map]))
            glUniform4f(p.sampler_lod[map].location, s.sampler_lod[map][0], s.sampler_lod[map][1], s.sampler_lod[map][2], s.sampler_lod[map][3]);
    }
    void flush() {
        if (records.empty()) { reset_segment(); return; }
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size()), vertices.data(), GL_STREAM_DRAW);
        glBindVertexArray(vao);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * 4), indices.data(), GL_STREAM_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, ubo);
        glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(uniforms.size()), uniforms.data(), GL_STREAM_DRAW);
        fixed_state();
        const Program* program = nullptr;
        std::uint32_t run = ~0u, state = ~0u, uniform = ~0u;
        std::array<GLuint, 8> bound{}, bound_samplers{};
        std::array<std::uint32_t, 3> latches{{~0u, ~0u, ~0u}};
        bool fresh = true;
        for (auto& r : records) {
            if (target.format(r.program->plan->rgba6)) { fixed_state(); fresh = true; }
            if (fresh) {
                program = nullptr; run = state = uniform = ~0u; latches = {{~0u, ~0u, ~0u}};
                for (unsigned i = 0; i < 8; ++i) { bound[i] = ~0u; bound_samplers[i] = ~0u; }
                fresh = false;
            }
            if (program != r.program) { glUseProgram(r.program->name); program = r.program; }
            if (run != r.run) { bind_run(runs[r.run]); run = r.run; }
            if (!runs[r.run].format.matrices && latches != r.latches) {
                glVertexAttribI4ui(14, r.latches[0], r.latches[1], r.latches[2], 0); latches = r.latches;
            }
            if (uniform != r.uniform) {
                glBindBufferRange(GL_UNIFORM_BUFFER, 0, ubo, r.uniform, sizeof(TransformUniforms)); uniform = r.uniform;
            }
            const auto& s = states[r.state];
            if (state != r.state) { apply_raster(s); state = r.state; }
            apply_uniforms(*r.program, s);
            for (unsigned map = 0; map < 8; ++map) {
                if (!(r.program->plan->maps & (1u << map))) continue;
                if (bound[map] != r.textures[map]) {
                    glActiveTexture(GL_TEXTURE0 + map); glBindTexture(GL_TEXTURE_2D, r.textures[map]); bound[map] = r.textures[map];
                }
                if (bound_samplers[map] != r.samplers[map]) { glBindSampler(map, r.samplers[map]); bound_samplers[map] = r.samplers[map]; }
            }
            // Explicit bounds spare drivers an index scan to find the vertex range.
            glDrawRangeElements(GL_TRIANGLES, r.low, r.high, static_cast<GLsizei>(r.count), GL_UNSIGNED_INT,
                                reinterpret_cast<const void*>(std::uintptr_t{r.first} * 4));
            ++stats.submissions;
        }
        for (unsigned map = 0; map < 8; ++map) glBindSampler(map, 0);
        glBindVertexArray(0);
        gl_check("direct GX segment");
        ++stats.segments;
        reset_segment();
    }
    void reset_segment() {
        vertices.clear(); indices.clear(); uniforms.clear(); records.clear(); states.clear(); runs.clear();
        ++segment;
        last_state.valid = last_uniform.valid = last_textures.valid = false;
        delete_retired();
        evict_textures();
        evict_programs(nullptr);
    }
};

GlesDirect::GlesDirect(GlesDirectLimits limits, FramebufferFetch fetch, Target target)
    : impl_(std::make_unique<Impl>(limits, fetch, std::move(target))) {}
GlesDirect::~GlesDirect() = default;
void GlesDirect::draw(const State& state, const Draw& draw, MemoryReader& memory, TextureCmprModel cmpr) {
    impl_->draw(state, draw, memory, cmpr);
}
void GlesDirect::flush() { impl_->flush(); }
void GlesDirect::next_frame() { ++impl_->frame; impl_->last_textures.valid = false; }
void GlesDirect::invalidate(const void* data, std::size_t size) {
    impl_->invalidate_pointer(static_cast<const std::uint8_t*>(data), size);
}
unsigned GlesDirect::resident_copy(const TextureCopy& p, std::uint32_t token, std::uint8_t* destination, std::size_t capacity) {
    return impl_->resident_copy(p, token, destination, capacity);
}
void GlesDirect::release(std::uint32_t token, std::size_t bytes) { impl_->release(token, bytes); }
GlesDirectStats GlesDirect::stats() const {
    auto result = impl_->stats;
    result.textures = impl_->textures.size();
    result.geometries = impl_->geometries.size();
    result.programs = impl_->programs.size();
    return result;
}

} // namespace galaxy::gx
