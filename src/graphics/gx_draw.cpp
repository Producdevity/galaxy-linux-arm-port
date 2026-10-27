#include "graphics/gx_draw.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace galaxy::gx {
namespace {
DrawCapture failure(DrawError error, const std::string& message) { return {{error, message}, {}}; }
void key_part(std::vector<std::uint8_t>& key, const std::vector<std::uint8_t>& part) {
    const auto size = static_cast<std::uint32_t>(part.size());
    for (unsigned i = 0; i < 4; ++i) key.push_back(static_cast<std::uint8_t>(size >> (i * 8)));
    key.insert(key.end(), part.begin(), part.end());
}
}

DrawCapture capture_draw(const State& state, const Draw& draw, MemoryReader& memory,
                         DrawLimits limits, TextureCmprModel cmpr, TextureCache* cache) {
    auto packet = std::make_shared<DrawPacket>();
    packet->retained_bytes = sizeof(DrawPacket) + sizeof(TransformSnapshot) + sizeof(TevMaterial) + sizeof(RasterSnapshot);
    auto add_bytes = [&](std::size_t bytes) {
        if (packet->retained_bytes > limits.max_retained_bytes || bytes > limits.max_retained_bytes - packet->retained_bytes)
            return false;
        packet->retained_bytes += bytes;
        return true;
    };
    if (!add_bytes(0)) return failure(DrawError::storage_limit, "draw fixed-state storage exceeds limit");
    const auto vertices = capture_vertices(state, draw, memory, limits.vertices);
    if (!vertices) return failure(DrawError::vertices, vertices.message);
    if (!add_bytes(vertices.snapshot->storage_bytes())) return failure(DrawError::storage_limit, "draw vertices exceed retained limit");
    packet->vertices = vertices.snapshot;
    const auto tev = capture_tev(state);
    if (!tev) return failure(DrawError::tev, tev.status.message);
    packet->tev = tev.material;
    std::uint8_t raster_colors = 0;
    for (unsigned i = 0; i < tev.material->pipeline.stage_count; ++i)
        raster_colors |= tev_input_use(tev.material->pipeline.stages[i]).raster_mask;
    const auto transform = capture_transform(state, *vertices.snapshot, raster_colors);
    if (!transform) return failure(DrawError::transform, transform.status.message);
    packet->transform = transform.snapshot;
    const auto raster = capture_raster(state);
    if (!raster) return failure(DrawError::raster, raster.status.message);
    packet->raster = raster.snapshot;
    if ((state.bp(0x43)&7)==1) {
        const auto pixel = capture_pixel(state,PixelPolicy::candidate_v1);
        if (!pixel) return failure(DrawError::raster,pixel.status.message);
        if (!add_bytes(sizeof(PixelSnapshot))) return failure(DrawError::storage_limit,"pixel state exceeds retained limit");
        packet->pixel = pixel.snapshot;
    }
    for (unsigned i = 0; i < tev.material->pipeline.stage_count; ++i) {
        const auto& stage = tev.material->pipeline.stages[i];
        const auto use = tev_input_use(stage);
        if (use.raster_mask & ~transform.snapshot->pipeline.computed_colors)
            return failure(DrawError::missing_input, "TEV consumes an unavailable raster color");
        if (!use.texture) continue;
        if (stage.texture_coord >= transform.snapshot->pipeline.texgen_count)
            return failure(DrawError::missing_input, "TEV consumes an unavailable texture coordinate");
        const auto map = stage.texture_map;
        if (packet->textures[map]) continue;
        const auto texture = capture_texture(state, map, memory, cmpr, limits.textures, cache);
        if (!texture) return failure(DrawError::texture, texture.message);
        if (!add_bytes(texture.snapshot->storage_bytes()))
            return failure(DrawError::storage_limit, "draw textures exceed retained limit");
        packet->textures[map] = texture.snapshot;
        packet->texture_mask |= 1u << map;
    }
    return {{}, std::move(packet)};
}

GlesDrawResult plan_gles_draw(const DrawPacket& packet, FramebufferFetch fetch) {
    auto reject = [](const std::string& reason) { return GlesDrawResult{{DrawError::unsupported_state, reason}, {}}; };
    if (!packet.vertices || !packet.transform || !packet.tev || !packet.raster)
        return reject("incomplete draw packet");
    const auto revision = packet.vertices->state_revision();
    if (packet.transform->state_revision != revision || packet.tev->state_revision != revision ||
        packet.raster->state_revision != revision)
        return reject("mixed draw-state revisions");
    if (packet.vertices->topology() != Topology::triangles || !packet.transform->pipeline.orthographic)
        return reject("GLES checkpoint admits orthographic triangles only");
    const bool rgba6 = (packet.raster->pixel_control&7)==1;
    if (rgba6 && (!packet.pixel || packet.pixel->state_revision()!=revision ||
        packet.pixel->plan().format!=PixelFormat::rgba6 || packet.pixel->plan().operation==PixelOperation::logic))
        return reject("RGBA6 renderer requires owned copy/blend/subtract pixel state");
    const bool needs_fetch = rgba6 && packet.pixel->plan().operation!=PixelOperation::copy;
    if (needs_fetch && fetch!=FramebufferFetch::arm && fetch!=FramebufferFetch::ext)
        return reject("RGBA6 blending requires coherent framebuffer fetch");
    const auto raster = plan_gles_raster(*packet.raster,rgba6);
    if (!raster) return reject(raster.status.message);
    const auto vertex = generate_transform_glsl(packet.transform->pipeline, TransformArithmetic::float32_candidate_v1);
    if (!vertex) return reject(vertex.status.message);
    const auto tev = generate_tev_shader(packet.tev->pipeline, TevArithmeticModel::fixed8_candidate_v1);
    if (!tev) return reject(tev.status.message);
    GlesDrawPipeline p;
    p.raster = raster.plan;
    p.vertex = vertex.source;
    p.rgba6_copy = rgba6;
    if (rgba6) { p.pixel_controls=packet.pixel->uniforms();p.alpha_write=packet.pixel->plan().alpha_write; }
    p.key = {'G','D','R','W',4,static_cast<std::uint8_t>(rgba6),
        static_cast<std::uint8_t>(needs_fetch ? fetch : FramebufferFetch::none),static_cast<std::uint8_t>(p.raster.early_depth)};
    key_part(p.key, vertex.key); key_part(p.key, tev.key);
    std::ostringstream fragment;
    fragment << "#version 310 es\n";
    if (needs_fetch) fragment << (fetch==FramebufferFetch::arm ?
        "#extension GL_ARM_shader_framebuffer_fetch : require\n" :
        "#extension GL_EXT_shader_framebuffer_fetch : require\n");
    if (p.raster.early_depth) fragment << "layout(early_fragment_tests) in;\n";
    fragment << "precision highp float;\nprecision highp int;\n"
             << "in vec4 gx_color0;\nin vec4 gx_color1;\n";
    for (unsigned i = 0; i < 8; ++i) fragment << "in vec3 gx_tex" << i << ";\n";
    std::uint8_t maps = 0;
    for (unsigned i = 0; i < packet.tev->pipeline.stage_count; ++i) {
        const auto& stage = packet.tev->pipeline.stages[i];
        const auto use = tev_input_use(stage);
        if (use.raster_mask & ~packet.transform->pipeline.computed_colors)
            return reject("TEV raster input is absent from the transform");
        if (!use.texture) continue;
        if (stage.texture_coord >= packet.transform->pipeline.texgen_count || !packet.textures[stage.texture_map])
            return reject("TEV sampling input is absent from packet");
        const auto& texture = *packet.textures[stage.texture_map];
        if (texture.state_revision() != revision) return reject("mixed texture-state revisions");
        const auto& desc = texture.descriptor();
        const auto& sampler = desc.sampler;
        const bool linear = sampler.min_filter == TextureMinFilter::linear;
        if ((!linear && sampler.min_filter != TextureMinFilter::nearest) ||
            sampler.linear_magnification != linear || sampler.min_lod_sixteenths || sampler.max_lod_sixteenths ||
            sampler.lod_bias_thirtyseconds || sampler.bias_clamp || sampler.anisotropy != 1 || texture.levels().size() != 1)
            return reject("GLES sampler LOD metric is verified only for matching min/mag at LOD0");
        const auto& scale = packet.raster->coordinates[stage.texture_coord];
        if ((scale.words[0] | scale.words[1]) & 0x20000)
            return reject("GX cylindrical coordinate wrapping is not implemented");
        const auto automatic_repeat = [](std::uint32_t word, TextureWrap wrap, unsigned scale, unsigned size) {
            return !(word & 0x10000) ||
                (wrap == TextureWrap::repeat && scale == size && (size & (size - 1)) == 0);
        };
        if (!automatic_repeat(scale.words[0], sampler.wrap_s, scale.s, desc.width) ||
            !automatic_repeat(scale.words[1], sampler.wrap_t, scale.t, desc.height))
            return reject("GX range bias requires the SDK automatic power-of-two repeat mapping");
        p.coordinate_scale[i] = {{float(scale.s) / desc.width, float(scale.t) / desc.height}};
        maps |= 1u << stage.texture_map;
    }
    // The initial GPU checkpoint validates the arithmetic domain on the CPU.
    // Later batching can replace this only with an equivalent input guarantee.
    for (const auto& v : packet.vertices->vertices()) {
        if (v.disabled) continue;
        const auto evaluated = evaluate_transform(packet.transform->pipeline, packet.transform->uniforms,
                                                   v, TransformArithmetic::float32_candidate_v1);
        if (!evaluated) return reject(evaluated.status.message);
        for (unsigned i = 0; i < packet.tev->pipeline.stage_count; ++i) {
            const auto& stage = packet.tev->pipeline.stages[i];
            if (!tev_input_use(stage).texture) continue;
            const auto& stq = evaluated.output.texcoords[stage.texture_coord];
            if (stq[2] <= 1e-20f || !std::isfinite(stq[0] / stq[2] * p.coordinate_scale[i][0]) ||
                !std::isfinite(stq[1] / stq[2] * p.coordinate_scale[i][1]))
                return reject("texture projection crosses or approaches zero Q or overflows");
        }
    }
    if (maps != packet.texture_mask) return reject("packet texture mask does not match consumed maps");
    for (unsigned map = 0; map < 8; ++map) if (maps & (1u << map))
        fragment << "uniform highp sampler2D uGxTexture" << map << ";\n";
    fragment << "uniform vec2 uGxCoordinateScale[16];\n";
    fragment << (needs_fetch && fetch==FramebufferFetch::ext ?
        "layout(location=0) inout highp vec4 gxFragmentColor;\n" :
        "layout(location=0) out vec4 gxFragmentColor;\n");
    if (needs_fetch && fetch==FramebufferFetch::arm) fragment << "highp vec4 gl_LastFragColorARM;\n";
    fragment
             << "ivec4 gxQuantize(vec4 v) { return ivec4(floor(clamp(v,0.0,1.0)*255.0+0.5)); }\n"
             << (rgba6 ? std::string(pixel_glsl()) + "\nuniform uvec4 uGxPixel;\n" : "")
             << tev.functions
             << "void main() {\n    ivec4 samples[16];\n    ivec4 raster[2];\n"
             << "    for (int i=0;i<16;++i) samples[i]=ivec4(0);\n"
             << "    raster[0]=gxQuantize(gx_color0); raster[1]=gxQuantize(gx_color1);\n";
    for (unsigned i = 0; i < packet.tev->pipeline.stage_count; ++i) {
        const auto& stage = packet.tev->pipeline.stages[i];
        if (!tev_input_use(stage).texture) continue;
        fragment << "    samples[" << i << "]=gxQuantize(texture(uGxTexture" << unsigned(stage.texture_map)
                 << ",(gx_tex" << unsigned(stage.texture_coord) << ".xy/gx_tex" << unsigned(stage.texture_coord)
                 << ".z)*uGxCoordinateScale[" << i << "]));\n";
    }
    fragment << "    ivec4 color=gxTevEvaluate(samples,raster);\n"
             << "    if (!gxTevAlphaPass(color.a)) discard;\n";
    if (rgba6) {
        fragment << "    uvec4 destination=";
        if (needs_fetch) fragment << "uvec4(floor(" << (fetch==FramebufferFetch::arm ? "gl_LastFragColorARM" : "gxFragmentColor") << "*255.0+0.5))>>2u;\n";
        else fragment << "uvec4(0);\n";
        fragment << "    uvec4 q=gx_pixel(uvec4(clamp(color,0,255)),destination,ivec2(int(gl_FragCoord.x),455-int(gl_FragCoord.y)),true,uGxPixel);\n"
                 << "    gxFragmentColor=vec4((q<<2)|(q>>4))/255.0;\n}\n";
    } else fragment << "    gxFragmentColor=vec4(color)/255.0;\n}\n";
    p.fragment = fragment.str();
    // Replacing every color component avoids reinterpreting the prior EFB format.
    if (!needs_fetch && !p.raster.cull && !p.raster.depth_test && p.raster.color_write && (rgba6 ? p.alpha_write : !p.raster.blend) && !packet.texture_mask &&
        p.raster.viewport.x==0 && p.raster.viewport.y==0 && p.raster.viewport.width==640 && p.raster.viewport.height==456 &&
        p.raster.scissor.x==0 && p.raster.scissor.y==0 && p.raster.scissor.width==640 && p.raster.scissor.height==456 &&
        packet.vertices->vertices().size()==4 && packet.vertices->indices()==std::vector<std::uint16_t>{0,1,2,0,2,3}) {
        constexpr float corners[4][2]={{-1,1},{1,1},{1,-1},{-1,-1}};
        TevInputs inputs;inputs.raster_valid=packet.transform->pipeline.computed_colors;
        bool full=true;
        std::array<TransformVector,2> colors{};
        for (unsigned i=0;i<4;++i) {
            const auto v=evaluate_transform(packet.transform->pipeline,packet.transform->uniforms,
                packet.vertices->vertices()[i],TransformArithmetic::float32_candidate_v1);
            if (!v || packet.vertices->vertices()[i].disabled || v.output.gles_clip[3]!=1 ||
                std::abs(v.output.gles_clip[0]-corners[i][0])>1e-6f ||
                std::abs(v.output.gles_clip[1]-corners[i][1])>1e-6f ||
                v.output.gles_clip[2]<-1 || v.output.gles_clip[2]>1) { full=false;break; }
            if (!i) colors=v.output.colors;
            else if (colors!=v.output.colors) { full=false;break; }
        }
        if (full) {
            for(unsigned c=0;c<2;++c) for(unsigned k=0;k<4;++k)
                inputs.raster[c][k]=static_cast<std::uint8_t>(std::floor(std::clamp(colors[c][k],0.0f,1.0f)*255+0.5f));
            const auto output=evaluate_tev(packet.tev->pipeline,packet.tev->uniforms,inputs,TevArithmeticModel::fixed8_candidate_v1);
            p.full_replacement=output && output.alpha_pass && (rgba6 || output.color[3]==255);
        }
    }
    return {{}, std::move(p)};
}

} // namespace galaxy::gx
