#include "gx_draw_fixture.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace galaxy::gx;
using namespace galaxy::gx::test;
namespace {
void rgb8_full_replacement() {
    Fixture f; f.full_opaque_quad();
    check(pipeline(plan_gles_draw(packet(f.capture()))).full_replacement, "opaque RGB8 full overwrite");
    f.vertices[15]=7;
    check(!pipeline(plan_gles_draw(packet(f.capture()))).full_replacement, "varying colors cannot overwrite format");
    for(unsigned i=0;i<4;++i)f.vertices[i*32+15]=7;
    check(!pipeline(plan_gles_draw(packet(f.capture()))).full_replacement, "nonopaque output cannot restore RGB8 backing alpha");
    f.full_opaque_quad();f.bp(0x41,0xf4b9);
    check(!pipeline(plan_gles_draw(packet(f.capture()))).full_replacement, "blend depends on previous framebuffer");
    f.full_opaque_quad();f.bp(0x21, (980u<<12)|797u);
    check(!pipeline(plan_gles_draw(packet(f.capture()))).full_replacement, "partial scissor cannot replace EFB format");
}
void rgba6_fetch_boundary() {
    Fixture f; f.full_opaque_quad(); f.bp(0x43,1); f.bp(0x41,0xf7d9);
    auto captured = f.capture();const auto& draw = packet(captured);
    check(!plan_gles_draw(draw),"destination-alpha blend requires coherent fetch");
    const auto arm = plan_gles_draw(draw,FramebufferFetch::arm);
    const auto ext = plan_gles_draw(draw,FramebufferFetch::ext);
    check(bool(arm) && bool(ext),"coherent ARM and EXT paths admitted");
    check(!arm.pipeline.raster.blend && !arm.pipeline.full_replacement,"shader blend never enables GL blend or discards previous EFB");
    check(arm.pipeline.key!=ext.pipeline.key,"fetch dialect is part of shader identity");
    check(arm.pipeline.fragment.find("gl_LastFragColorARM")!=std::string::npos &&
        ext.pipeline.fragment.find("inout highp vec4 gxFragmentColor")!=std::string::npos,"destination is read coherently");
}
void depth_shader_order() {
    Fixture f;f.full_opaque_quad();f.bp(0x40,31);
    auto captured=f.capture();auto late=plan_gles_draw(packet(captured));
    check(bool(late) && !late.pipeline.full_replacement && late.pipeline.fragment.find("early_fragment_tests")==std::string::npos,"late Z preserves alpha-discard ordering");
    f.bp(0x43,64);captured=f.capture();auto early=plan_gles_draw(packet(captured));
    check(bool(early) && early.pipeline.fragment.find("layout(early_fragment_tests) in;")!=std::string::npos && early.pipeline.key!=late.pipeline.key,"early Z is explicit and part of shader identity");
}
void rgb8_alpha_update() {
    Fixture f;
    const auto base = plan_gles_draw(packet(f.capture()));
    f.bp(0x41, 0x00f4bd);
    const auto enabled = plan_gles_draw(packet(f.capture()));
    check(bool(base) && bool(enabled), "RGB8 alpha-update/dither on/off draws admitted");
    check(base.pipeline.key == enabled.pipeline.key && !enabled.pipeline.alpha_write,
          "RGB8 alpha update does not change shader or write backing alpha");
}
void routing_ownership_and_keys() {
    Fixture f;
    const auto captured = f.capture(); const auto& p = packet(captured);
    check(p.texture_mask == 8 && !p.textures[0] && p.textures[3] && f.memory.reads == 1, "stage/coord/map routing");
    check(p.vertices->indices().size() == 6 && p.vertices->vertices()[1].colors[0][1] == 255, "owned quad and gradient");
    const auto g = plan_gles_draw(p); const auto& s = pipeline(g);
    check(s.coordinate_scale[0] == std::array<float,2>{{1,1}}, "SU and image dimensions cancel once");
    check(s.fragment.find("texture(uGxTexture3,(gx_tex1.xy/gx_tex1.z)") != std::string::npos, "sampler uses actual routing");
    check(s.fragment.find("uGxTexture0") == std::string::npos, "unused map not declared");
    std::fill(f.memory.bytes.begin(), f.memory.bytes.end(), 0x42);
    f.bp(0x32, 15); f.bp(0xf3, 0x3f1234);
    const auto changed = f.capture(); const auto& q = packet(changed);
    check(p.textures[3]->levels()[0].rgba[0] == 0xa5 && q.textures[3]->levels()[0].rgba[0] == 0x42,
          "same address mutation cannot alter or reuse earlier texture bytes");
    const auto newer = plan_gles_draw(q); const auto& ns = pipeline(newer);
    check(ns.coordinate_scale[0][0] == 2 && ns.key == s.key, "dimensions/scales/alpha refs are uniforms");
    std::fill(f.vertices.begin(), f.vertices.end(), 0);
    check(p.vertices->vertices()[0].position[0] == 100, "source vertex mutation cannot alter packet");
    auto mixed = p; mixed.textures[3] = q.textures[3];
    check(!plan_gles_draw(mixed), "mixed snapshot revisions rejected");
    mixed = p; mixed.texture_mask = 0; check(!plan_gles_draw(mixed), "resource mask mismatch rejected");
    mixed = p; mixed.tev.reset(); check(!plan_gles_draw(mixed), "incomplete packet rejected");
}
void automatic_repeat_coordinates() {
    Fixture f;
    f.bp(0x83, 1u | (1u << 2));
    f.bp(0x32, 0x10007); f.bp(0x33, 0x10003);
    const auto repeat = f.capture();
    const auto plan = plan_gles_draw(packet(repeat));
    check(pipeline(plan).coordinate_scale[0] == std::array<float,2>{{1,1}},
          "automatic repeat bias keeps normalized coordinates");
    f.bp(0x32, 0x1000f);
    check(!plan_gles_draw(packet(f.capture())), "manually scaled biased coordinates remain rejected");
    f.bp(0x32, 0x30007);
    check(!plan_gles_draw(packet(f.capture())), "cylindrical wrap is distinct from repeat");
}
void shared_maps_and_dead_inputs() {
    Fixture f;
    f.bp(0x00, 0x412);
    f.bp(0xc2, 0x8f8af); f.bp(0xc3, 0x80000 | (7u << 13) | (4u << 10) | (5u << 7) | (7u << 4));
    f.bp(0x28, 0x4b | (0x4bu << 12));
    const auto same = f.capture(); check(packet(same).texture_mask == 8 && f.memory.reads == 1, "two stages share one owned map");
    f.bp(0xc2, 0x8fff0); f.bp(0xc3, 0x8ff80); f.bp(0x28, 0x4b | (0x3ffu << 12));
    const auto dead = f.capture(); packet(dead); pipeline(plan_gles_draw(*dead.packet));
    check(dead.packet->texture_mask == 8 && f.memory.reads == 2, "disabled dead second lookup needs no map7");
    TevStage stage;
    stage.color.inputs.fill(TevColorInput::zero); stage.alpha.inputs.fill(TevAlphaInput::zero);
    stage.alpha.operation = TevOperation::r8_gt;
    stage.alpha.inputs[0] = TevAlphaInput::texture; stage.alpha.inputs[1] = TevAlphaInput::raster;
    check(!tev_input_use(stage).texture && !tev_input_use(stage).raster_mask, "color comparison replaces alpha A/B inputs");
    stage.alpha.inputs[2] = TevAlphaInput::texture; check(tev_input_use(stage).texture, "alpha C still consumed");
}
void rejection_and_limits() {
    Fixture f;
    const auto good = f.capture(); const auto bytes = packet(good).retained_bytes;
    DrawLimits limits; limits.max_retained_bytes = bytes;
    check(bool(f.capture(limits)), "exact retained boundary accepted");
    limits.max_retained_bytes = bytes - 1;
    auto bad = f.capture(limits); check(!bad && !bad.packet && bad.status.error == DrawError::storage_limit, "one byte below retained limit fails");
    limits.max_retained_bytes = 0; bad = f.capture(limits); check(!bad && !bad.packet, "zero storage limit atomic");
    f.memory.fail = true; bad = f.capture(); check(!bad && !bad.packet && bad.status.error == DrawError::texture, "source read failure atomic");
    f.memory.fail = false; f.xf(0x103f, 1); bad = f.capture();
    check(!bad && bad.status.error == DrawError::missing_input, "missing coordinate rejected");
    f.xf(0x103f, 2); f.xf(0x1009, 0); bad = f.capture();
    check(!bad && bad.status.error == DrawError::missing_input, "missing raster channel rejected");
    f.xf(0x1009, 1);
    const std::pair<unsigned,unsigned> unsupported[] = {
        {0x83,4u<<5},{0x83,1u<<19},{0x83,1u<<21},{0x83,1u<<9},
        {0x87,1},{0x87,1u<<8},{0x32,0x10007},{0x33,0x20003}
    };
    for (auto [reg,value] : unsupported) {
        Fixture t; t.bp(reg,value); const auto c = t.capture();
        if (c) check(!plan_gles_draw(*c.packet), "unverified sampler/coordinate state rejected");
        else check(c.status.error == DrawError::texture, "unsupported sampler must fail in texture or GLES layer");
    }
    Fixture linear; linear.bp(0x83, (4u<<5)|16);
    const auto c = linear.capture(); pipeline(plan_gles_draw(packet(c)));
}
}
int main(int argc, char** argv) {
    try {
        rgb8_full_replacement(); rgb8_alpha_update(); rgba6_fetch_boundary(); depth_shader_order(); routing_ownership_and_keys(); automatic_repeat_coordinates(); shared_maps_and_dead_inputs(); rejection_and_limits();
        if (argc == 2) {
            Fixture f; const auto c = f.capture(); const auto p = plan_gles_draw(packet(c));
            std::ofstream(std::string(argv[1]) + ".vert") << pipeline(p).vertex;
            std::ofstream(std::string(argv[1]) + ".frag") << p.pipeline.fragment;
        }
        std::cout << "GX owned draw and GLES pipeline tests passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
