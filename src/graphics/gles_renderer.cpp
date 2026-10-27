#include "graphics/gles_renderer.hpp"

#include <GLES3/gl31.h>
#include <algorithm>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <thread>
#include <type_traits>

namespace galaxy::gx {
namespace {
void gl_check(const char* operation) {
    const auto error = glGetError();
    if (error != GL_NO_ERROR) throw std::runtime_error(std::string(operation) + ": GLES error " + std::to_string(error));
}
GLuint compile_shader(GLenum kind, const std::string& source) {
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
GLuint link_program(const GlesDrawPipeline& pipeline) {
    GLuint vertex = 0, fragment = 0, program = 0;
    try {
        vertex = compile_shader(GL_VERTEX_SHADER, pipeline.vertex);
        fragment = compile_shader(GL_FRAGMENT_SHADER, pipeline.fragment);
        program = glCreateProgram();
        if (!program) throw std::runtime_error("GLES program allocation failed");
        glAttachShader(program, vertex); glAttachShader(program, fragment); glLinkProgram(program);
        GLint ok = 0; glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[4096]{}; glGetProgramInfoLog(program, sizeof log, nullptr, log);
            throw std::runtime_error(std::string("GLES link: ") + log);
        }
        glDeleteShader(vertex); glDeleteShader(fragment); return program;
    } catch (...) {
        if (vertex) glDeleteShader(vertex);
        if (fragment) glDeleteShader(fragment);
        if (program) glDeleteProgram(program);
        throw;
    }
}
struct GpuVertex {
    std::array<float, 3> position;
    std::array<float, 9> normal;
    std::array<std::array<std::uint8_t, 4>, 2> colors;
    std::array<std::array<float, 2>, 8> texcoords;
    std::array<std::uint32_t, 3> matrices{};
};
static_assert(std::is_standard_layout<GpuVertex>::value && sizeof(GpuVertex) == 132);
GLenum wrap(TextureWrap value) {
    switch (value) {
    case TextureWrap::clamp: return GL_CLAMP_TO_EDGE;
    case TextureWrap::repeat: return GL_REPEAT;
    case TextureWrap::mirror: return GL_MIRRORED_REPEAT;
    }
    throw std::runtime_error("invalid admitted texture wrap");
}
GLenum factor(unsigned value, bool source) {
    const GLenum factors[] = {GL_ZERO, GL_ONE, static_cast<GLenum>(source ? GL_DST_COLOR : GL_SRC_COLOR),
        static_cast<GLenum>(source ? GL_ONE_MINUS_DST_COLOR : GL_ONE_MINUS_SRC_COLOR), GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA};
    if (value >= 6) throw std::runtime_error("invalid admitted blend factor");
    return factors[value];
}
bool same_image(const TextureSnapshot& a, const TextureSnapshot& b) {
    if (&a.levels() == &b.levels()) return true;
    const auto& x = a.levels()[0]; const auto& y = b.levels()[0];
    return x.width == y.width && x.height == y.height && x.rgba == y.rgba;
}
bool same_texture(const TextureSnapshot& a, const TextureSnapshot& b) {
    const auto& x=a.descriptor().sampler;const auto& y=b.descriptor().sampler;
    return x.wrap_s==y.wrap_s && x.wrap_t==y.wrap_t && x.min_filter==y.min_filter &&
           x.linear_magnification==y.linear_magnification && same_image(a,b);
}
}

struct GlesRenderer::Impl {
    struct Program {
        GLuint name = 0;
        std::vector<std::uint8_t> key;
        std::array<GLint, 4> registers{}, konst{};
        std::array<GLint, 16> scales{};
        GLint alpha = -1, pixel = -1;
        std::uint64_t used = 0;
    };
    std::thread::id owner = std::this_thread::get_id();
    GlesLimits limits;
    GlesStats stats;
    bool context_valid = false;
    bool failed = false, rgba6 = false;
    GLuint framebuffer = 0, color = 0, depth = 0, vao = 0, vbo = 0, ibo = 0, ubo = 0;
    GLuint clear_program = 0;
    std::array<GLint,16> clear_colors{};
    struct Texture {
        GLuint name;
        std::shared_ptr<const TextureSnapshot> image;
        std::uint64_t used;
    };
    std::vector<Texture> textures;
    std::vector<Program> programs;
    std::vector<GLsync> frames;
    std::array<GLint, 2> max_viewport{};
    std::uint64_t sequence = 0;
    explicit Impl(GlesLimits budget) : limits(budget) {}
    ~Impl() {
        if (owner != std::this_thread::get_id()) std::terminate();
        if (!context_valid) return;
        if (clear_program) glDeleteProgram(clear_program);
        for (auto frame : frames) glDeleteSync(frame);
        for (const auto& p : programs) glDeleteProgram(p.name);
        for (const auto& texture : textures) if (texture.name) glDeleteTextures(1, &texture.name);
        if (vbo) glDeleteBuffers(1, &vbo);
        if (ibo) glDeleteBuffers(1, &ibo);
        if (ubo) glDeleteBuffers(1, &ubo);
        if (vao) glDeleteVertexArrays(1, &vao);
        if (depth) glDeleteRenderbuffers(1, &depth);
        if (color) glDeleteTextures(1, &color);
        if (framebuffer) glDeleteFramebuffers(1, &framebuffer);
    }
    void check_owner() const {
        if (owner != std::this_thread::get_id()) throw std::logic_error("GLES renderer called from non-owner thread");
    }
    void require_ready() const {
        check_owner();
        if (failed) throw std::runtime_error("GLES renderer failed; destroy it before further rendering");
    }
    void initialize() {
        if (!limits.programs || limits.programs > 256 || !limits.texture_bytes || !limits.textures || limits.textures > 256)
            throw std::invalid_argument("invalid GLES cache budget");
        if (!glGetString(GL_VERSION)) throw std::runtime_error("GLES context is not current");
        context_valid = true;
        GLint major = 0, minor = 0, attributes = 0, block_bytes = 0;
        glGetIntegerv(GL_MAJOR_VERSION, &major); glGetIntegerv(GL_MINOR_VERSION, &minor);
        glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &attributes); glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &block_bytes);
        if (major < 3 || (major == 3 && minor < 1) || attributes < 15 || block_bytes < sizeof(TransformUniforms))
            throw std::runtime_error("GLES context cannot support the GX draw layout");
        glGetIntegerv(GL_MAX_VIEWPORT_DIMS, max_viewport.data());
        glGenFramebuffers(1, &framebuffer); glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glGenTextures(1, &color); glBindTexture(GL_TEXTURE_2D, color);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, efb_width, efb_height);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
        glGenRenderbuffers(1, &depth); glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, efb_width, efb_height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("GX RGBA8/D24 EFB allocation failed");
        glGenVertexArrays(1, &vao); glBindVertexArray(vao);
        glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo);
        auto attribute = [](unsigned location, int count, GLenum type, bool normalized, std::size_t offset) {
            glEnableVertexAttribArray(location);
            glVertexAttribPointer(location, count, type, normalized, sizeof(GpuVertex), reinterpret_cast<const void*>(offset));
        };
        attribute(0, 3, GL_FLOAT, false, offsetof(GpuVertex, position));
        for (unsigned i = 0; i < 3; ++i) attribute(1 + i, 3, GL_FLOAT, false, offsetof(GpuVertex, normal) + i * 12);
        for (unsigned i = 0; i < 2; ++i) attribute(4 + i, 4, GL_UNSIGNED_BYTE, true, offsetof(GpuVertex, colors) + i * 4);
        for (unsigned i = 0; i < 8; ++i) attribute(6 + i, 2, GL_FLOAT, false, offsetof(GpuVertex, texcoords) + i * 8);
        glEnableVertexAttribArray(14);
        glVertexAttribIPointer(14, 3, GL_UNSIGNED_INT, sizeof(GpuVertex), reinterpret_cast<const void*>(offsetof(GpuVertex, matrices)));
        glGenBuffers(1, &ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
        glGenBuffers(1, &ubo);
        programs.reserve(limits.programs); frames.reserve(2);
        gl_check("renderer initialization");
    }
    Program& program(const GlesDrawPipeline& pipeline) {
        for (auto& p : programs) if (p.key == pipeline.key) { p.used = ++sequence; return p; }
        Program p;
        p.key = pipeline.key;
        p.name = link_program(pipeline);
        try {
            const auto block = glGetUniformBlockIndex(p.name, "GXTransform");
            if (block == GL_INVALID_INDEX) throw std::runtime_error("missing GX transform uniform block");
            GLint size = 0; glGetActiveUniformBlockiv(p.name, block, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
            if (size > sizeof(TransformUniforms)) throw std::runtime_error("GX uniform block layout mismatch");
            glUniformBlockBinding(p.name, block, 0); glUseProgram(p.name);
            auto location = [&](const std::string& name) { return glGetUniformLocation(p.name, name.c_str()); };
            for (unsigned i = 0; i < 4; ++i) {
                p.registers[i] = location("uGxTevRegisters[" + std::to_string(i) + "]");
                p.konst[i] = location("uGxTevKonst[" + std::to_string(i) + "]");
            }
            for (unsigned i = 0; i < 16; ++i) p.scales[i] = location("uGxCoordinateScale[" + std::to_string(i) + "]");
            p.alpha = location("uGxTevAlphaRef");
            p.pixel = location("uGxPixel");
            for (unsigned i = 0; i < 8; ++i) glUniform1i(location("uGxTexture" + std::to_string(i)), i);
            gl_check("GX program uniforms");
            p.used = ++sequence;
            if (programs.size() == limits.programs) {
                auto oldest = std::min_element(programs.begin(), programs.end(), [](const auto& a, const auto& b) { return a.used < b.used; });
                glDeleteProgram(oldest->name); *oldest = std::move(p); ++stats.shader_compiles; return *oldest;
            }
            programs.push_back(std::move(p)); ++stats.shader_compiles; return programs.back();
        } catch (...) { glDeleteProgram(p.name); throw; }
    }
    void bind_textures(const DrawPacket& packet) {
        std::size_t required=0, count=0;
        for (unsigned i=0; i<8; ++i) if (packet.textures[i]) {
            bool duplicate=false;
            for (unsigned j=0; j<i; ++j)
                if (packet.textures[j] && same_texture(*packet.textures[i],*packet.textures[j])) duplicate=true;
            if (duplicate) continue;
            const auto bytes=packet.textures[i]->levels()[0].rgba.size();
            if (++count>limits.textures || required>limits.texture_bytes || bytes>limits.texture_bytes-required)
                throw std::runtime_error("GLES active textures exceed cache budget");
            required+=bytes;
        }
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
        glPixelStorei(GL_UNPACK_IMAGE_HEIGHT,0);
        glPixelStorei(GL_UNPACK_SKIP_IMAGES,0);
        for (unsigned i=0; i<8; ++i) if (packet.textures[i]) {
            const auto& image=packet.textures[i];const auto& level=image->levels()[0];
            auto found=std::find_if(textures.begin(),textures.end(),[&](const auto& entry){return same_texture(*entry.image,*image);});
            glBindSampler(i,0);glActiveTexture(GL_TEXTURE0+i);
            if (found!=textures.end()) {
                found->used=++sequence;glBindTexture(GL_TEXTURE_2D,found->name);continue;
            }
            const auto bytes=level.rgba.size();
            while (textures.size()>=limits.textures || stats.texture_bytes>limits.texture_bytes-bytes) {
                auto oldest=textures.end();
                for (auto it=textures.begin();it!=textures.end();++it) {
                    bool active=false;
                    for (const auto& requested:packet.textures)
                        if (requested && same_texture(*it->image,*requested)) active=true;
                    if (!active && (oldest==textures.end() || it->used<oldest->used)) oldest=it;
                }
                if (oldest==textures.end()) throw std::runtime_error("GLES texture eviction cannot fit active draw");
                glDeleteTextures(1,&oldest->name);stats.texture_bytes-=oldest->image->levels()[0].rgba.size();textures.erase(oldest);
            }
            textures.push_back({0,image,++sequence});auto& entry=textures.back();
            glGenTextures(1,&entry.name);glBindTexture(GL_TEXTURE_2D,entry.name);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,level.width,level.height,0,GL_RGBA,GL_UNSIGNED_BYTE,level.rgba.data());
            const auto& sampler=image->descriptor().sampler;
            const auto filter=sampler.min_filter==TextureMinFilter::linear?GL_LINEAR:GL_NEAREST;
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wrap(sampler.wrap_s));
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wrap(sampler.wrap_t));
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_BASE_LEVEL,0);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,0);
            glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MIN_LOD,0);glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_MAX_LOD,0);
            gl_check("GX texture upload and sampler");++stats.texture_uploads;stats.texture_bytes+=bytes;
        }
    }
    void bound_frames() {
        if (!frames.empty()) {
            const auto wait = glClientWaitSync(frames.front(), GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000);
            if (wait != GL_ALREADY_SIGNALED && wait != GL_CONDITION_SATISFIED)
                throw std::runtime_error("GLES previous frame did not retire within one second");
            glDeleteSync(frames.front()); frames.clear();
        }
        const auto fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        if (!fence) throw std::runtime_error("GLES frame fence allocation failed");
        frames.push_back(fence);
    }
};

GlesRenderer::GlesRenderer(GlesLimits limits) : impl_(std::make_unique<Impl>(limits)) { impl_->initialize(); clear({{0,0,0}}); }
GlesRenderer::~GlesRenderer() = default;
void GlesRenderer::clear(std::array<std::uint8_t, 3> color) {
    auto& g = *impl_; g.require_ready();
    try {
        glBindFramebuffer(GL_FRAMEBUFFER, g.framebuffer);
        glDisable(GL_SCISSOR_TEST); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDepthMask(GL_TRUE);
        glClearColor(color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f, 1); glClearDepthf(1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); gl_check("EFB clear"); g.rgba6 = false;
    } catch (...) { g.failed = true; throw; }
}
void GlesRenderer::clear_efb(const EfbClear& operation) {
    auto& g = *impl_; g.require_ready();
    const auto& r = operation.rectangle;
    if (r.x<0 || r.y<0 || r.width<0 || r.height<0 || r.x>efb_width || r.y>efb_height ||
        r.width>efb_width-r.x || r.height>efb_height-r.y)
        throw std::invalid_argument("invalid native GLES EFB clear rectangle");
    if (!r.width || !r.height) return;
    const bool format_change = operation.rgba6 != g.rgba6;
    if (format_change && (r.x || r.y || r.width!=efb_width || r.height!=efb_height ||
        !operation.color_write || (operation.rgba6 && !operation.alpha_write)))
        throw std::runtime_error("EFB format change requires a full replacement clear");
    try {
        glBindFramebuffer(GL_FRAMEBUFFER,g.framebuffer);
        glViewport(0,0,efb_width,efb_height); glEnable(GL_SCISSOR_TEST); glScissor(r.x,r.y,r.width,r.height);
        glDisable(GL_DITHER); glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDepthMask(GL_TRUE);
        glDisable(GL_STENCIL_TEST); glDisable(GL_CULL_FACE); glDisable(GL_RASTERIZER_DISCARD);
        glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE); glDisable(GL_SAMPLE_COVERAGE);
        glClearDepthf(1.0f);
        glColorMask(operation.color_write,operation.color_write,operation.color_write,operation.alpha_write || (format_change && !operation.rgba6));
        const bool constant = std::all_of(operation.tile.begin(),operation.tile.end(),
            [&](const auto& c){return c==operation.tile[0];});
        if (constant) {
            const auto& c=operation.tile[0];glClearColor(c[0]/255.0f,c[1]/255.0f,c[2]/255.0f,c[3]/255.0f);
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);gl_check("MainLoop constant EFB clear");g.rgba6=operation.rgba6;return;
        }
        if (!g.clear_program) {
            GlesDrawPipeline p;
            p.vertex = "#version 310 es\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.0-1.0,0.0,1.0);}";
            p.fragment = "#version 310 es\nprecision highp float;precision highp int;\nuniform ivec4 uClear[16];layout(location=0) out vec4 color;\nvoid main(){ivec2 p=ivec2(gl_FragCoord.xy);int i=((455-p.y)&3)*4+(p.x&3);color=vec4(uClear[i])/255.0;}";
            g.clear_program = link_program(p);
            for (unsigned i=0;i<16;++i)
                g.clear_colors[i] = glGetUniformLocation(g.clear_program,("uClear["+std::to_string(i)+"]").c_str());
        }
        glClear(GL_DEPTH_BUFFER_BIT);
        glBindVertexArray(g.vao); glUseProgram(g.clear_program);
        for (unsigned i=0;i<16;++i) {
            const auto& c = operation.tile[i]; glUniform4i(g.clear_colors[i],c[0],c[1],c[2],c[3]);
        }
        glDrawArrays(GL_TRIANGLES,0,3); gl_check("MainLoop EFB clear"); g.rgba6=operation.rgba6;
    } catch (...) { g.failed = true; throw; }
}
void GlesRenderer::draw(const DrawPacket& packet) {
    auto& g = *impl_; g.require_ready();
    const auto planned = plan_gles_draw(packet);
    if (!planned) throw std::runtime_error(planned.status.message);
    const auto& p = planned.pipeline;
    if (g.rgba6 != p.rgba6_copy && !p.full_replacement)
        throw std::runtime_error("draw cannot reinterpret the current EFB format");
    if (p.raster.viewport.width > g.max_viewport[0] || p.raster.viewport.height > g.max_viewport[1])
        throw std::runtime_error("GX viewport exceeds driver limit");
    if (packet.vertices->indices().empty()) return;
    try {
        auto& program = g.program(p);
        glUseProgram(program.name); glBindFramebuffer(GL_FRAMEBUFFER, g.framebuffer);
        glBindVertexArray(g.vao);
        std::vector<GpuVertex> vertices; vertices.reserve(packet.vertices->vertices().size());
        for (const auto& v : packet.vertices->vertices()) {
            GpuVertex gpu{v.position, v.normal, v.colors, v.texcoords, {}};
            for (unsigned i = 0; i < 9; ++i) gpu.matrices[i / 3] |= std::uint32_t(v.matrix_indices[i]) << ((i % 3) * 8);
            vertices.push_back(gpu);
        }
        glBindBuffer(GL_ARRAY_BUFFER, g.vbo); glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(GpuVertex), vertices.data(), GL_STREAM_DRAW);
        const auto& indices = packet.vertices->indices();
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(std::uint16_t), indices.data(), GL_STREAM_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, g.ubo); glBufferData(GL_UNIFORM_BUFFER, sizeof(TransformUniforms), &packet.transform->uniforms, GL_STREAM_DRAW);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, g.ubo);
        for (unsigned i = 0; i < 4; ++i) {
            const auto& r = packet.tev->uniforms.registers[i]; const auto& k = packet.tev->uniforms.konst[i];
            glUniform4i(program.registers[i], r[0], r[1], r[2], r[3]);
            glUniform4i(program.konst[i], k[0], k[1], k[2], k[3]);
        }
        if (p.rgba6_copy) glUniform4ui(program.pixel,p.pixel_controls[0],p.pixel_controls[1],p.pixel_controls[2],p.pixel_controls[3]);
        glUniform2i(program.alpha, packet.tev->uniforms.alpha_reference[0], packet.tev->uniforms.alpha_reference[1]);
        for (unsigned i = 0; i < 16; ++i) glUniform2f(program.scales[i], p.coordinate_scale[i][0], p.coordinate_scale[i][1]);
        g.bind_textures(packet);
        const auto& vp = p.raster.viewport; const auto& sc = p.raster.scissor;
        glViewport(vp.x, vp.y, vp.width, vp.height); glEnable(GL_SCISSOR_TEST); glScissor(sc.x, sc.y, sc.width, sc.height);
        glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE); glDisable(GL_DITHER);
        glDisable(GL_STENCIL_TEST); glDisable(GL_RASTERIZER_DISCARD); glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE); glDisable(GL_SAMPLE_COVERAGE);
        glColorMask(p.raster.color_write, p.raster.color_write, p.raster.color_write, p.alpha_write);
        if (p.raster.blend) {
            glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD);
            glBlendFuncSeparate(factor(p.raster.source_factor, true), factor(p.raster.destination_factor, false), GL_ONE, GL_ZERO);
        } else glDisable(GL_BLEND);
        glDrawElements(GL_TRIANGLES, indices.size(), GL_UNSIGNED_SHORT, nullptr);
        gl_check("GX draw"); g.rgba6=p.rgba6_copy; ++g.stats.draws;
    } catch (...) { g.failed = true; throw; }
}
void GlesRenderer::present(int width, int height) {
    auto& g = *impl_; g.require_ready();
    if (width <= 0 || height <= 0) throw std::invalid_argument("invalid drawable extent");
    try {
        glDisable(GL_SCISSOR_TEST); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g.framebuffer); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glBlitFramebuffer(0, 0, efb_width, efb_height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        g.bound_frames(); gl_check("EFB presentation");
    } catch (...) { g.failed = true; throw; }
}
void GlesRenderer::wait_until_idle() {
    auto& g = *impl_; g.require_ready();
    GLsync fence = nullptr;
    try {
        fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        if (!fence) throw std::runtime_error("GLES completion fence allocation failed");
        const auto result = glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000);
        glDeleteSync(fence); fence = nullptr;
        if (result != GL_ALREADY_SIGNALED && result != GL_CONDITION_SATISFIED)
            throw std::runtime_error("GLES GPU work did not retire within one second");
        gl_check("GX GPU completion");
    } catch (...) {
        if (fence) glDeleteSync(fence);
        g.failed = true; throw;
    }
}
std::vector<std::uint8_t> GlesRenderer::readback() {
    auto& g = *impl_; g.require_ready();
    std::vector<std::uint8_t> pixels(std::size_t(efb_width) * efb_height * 4);
    try {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g.framebuffer);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        glPixelStorei(GL_PACK_SKIP_ROWS, 0);
        glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
        glReadPixels(0, 0, efb_width, efb_height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        gl_check("EFB readback"); return pixels;
    } catch (...) { g.failed = true; throw; }
}
GlesStats GlesRenderer::stats() const { impl_->check_owner(); return impl_->stats; }

} // namespace galaxy::gx
