#include "graphics/gx_draw.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace galaxy::gx;
namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void append(std::vector<std::uint8_t>& bytes, std::uint32_t word) {
    for (int shift = 24; shift >= 0; shift -= 8) bytes.push_back(static_cast<std::uint8_t>(word >> shift));
}
void append_float(std::vector<std::uint8_t>& bytes, float value) {
    std::uint32_t word; std::memcpy(&word, &value, 4); append(bytes, word);
}
struct Memory : MemoryReader {
    std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(32, 0xa5);
    unsigned reads = 0;
    bool fail = false;
    bool copy(std::uint32_t address, std::uint8_t* output, std::size_t size) override {
        ++reads;
        if (fail || address != 0x8000 || size > bytes.size()) return false;
        std::copy_n(bytes.data(), size, output); return true;
    }
};
struct Sink : CommandSink {
    bool draw(const State&, const Draw&, MemoryReader&) override { return true; }
    bool bp_write(const State&, std::uint8_t, std::uint32_t) override { return true; }
    bool invalidate_vertices() override { return true; }
};
struct Fixture {
    Memory memory;
    Sink sink;
    Decoder decoder{memory, sink};
    std::vector<std::uint8_t> vertices;
    void bp(unsigned reg, std::uint32_t value) {
        check(bool(decoder.write_u8(0x61)), "BP opcode");
        check(bool(decoder.write_u32((reg << 24) | value)), "BP payload");
    }
    void cp(unsigned reg, std::uint32_t value) {
        check(bool(decoder.write_u8(8)), "CP opcode");
        check(bool(decoder.write_u8(reg)), "CP address");
        check(bool(decoder.write_u32(value)), "CP payload");
    }
    void xf(unsigned reg, std::uint32_t value) {
        check(bool(decoder.write_u8(0x10)), "XF opcode");
        check(bool(decoder.write_u32(reg)), "XF address");
        check(bool(decoder.write_u32(value)), "XF payload");
    }
    void f(unsigned reg, float value) { std::uint32_t w; std::memcpy(&w, &value, 4); xf(reg, w); }
    Fixture() {
        cp(0x50, (1u << 9) | (1u << 13)); cp(0x60, 5);
        cp(0x70, 1u | (4u << 1) | (1u << 13) | (5u << 14) | (1u << 21) | (4u << 22));
        cp(0x80, 1u | (4u << 1));
        for (unsigned row : {0u, 60u}) for (unsigned y = 0; y < 3; ++y)
            for (unsigned x = 0; x < 4; ++x) f((row + y) * 4 + x, x == y ? 1 : 0);
        xf(0x1018, (60u << 6) | (60u << 12));
        xf(0x1009, 1); xf(0x100e, 1); xf(0x1010, 1);
        xf(0x103f, 2); xf(0x1040, 5u << 7); xf(0x1041, 6u << 7);
        const float projection[] = {2.0f / 640, -1, -2.0f / 456, 1, 1, 0};
        for (unsigned i = 0; i < 6; ++i) f(0x1020 + i, projection[i]);
        xf(0x1026, 1);
        const float viewport[] = {320, -228, 16777216, 662, 570, 16777216};
        for (unsigned i = 0; i < 6; ++i) f(0x101a + i, viewport[i]);
        bp(0x20, 0x156156); bp(0x21, 0x3d531d); bp(0x59, 0x02acab);
        bp(0x00, 0x12); bp(0x40, 0x06); bp(0x41, 0xf4a9); bp(0x44, 3); bp(0xf3, 0x3f0000);
        bp(0xc0, 0x8f8af);
        bp(0xc1, 0x80000 | (7u << 13) | (4u << 10) | (5u << 7) | (7u << 4));
        bp(0x28, 0x4b); // Stage0 consumes coordinate1, map3, color0.
        bp(0xf6, 4); bp(0xf7, 14);
        bp(0x32, 7); bp(0x33, 3);
        bp(0x83, 0); bp(0x87, 0); bp(0x8b, 0x100c07); bp(0x97, 0x8000 >> 5);
        const float positions[4][2] = {{100,100},{300,100},{300,200},{100,200}};
        const std::uint8_t colors[4][4] = {{255,32,64,255},{32,255,64,192},{32,64,255,128},{255,192,32,64}};
        for (unsigned i = 0; i < 4; ++i) {
            append_float(vertices, positions[i][0]); append_float(vertices, positions[i][1]); append_float(vertices, -.5f);
            vertices.insert(vertices.end(), colors[i], colors[i] + 4);
            append_float(vertices, .25f); append_float(vertices, .75f);
            append_float(vertices, i == 1 || i == 2 ? 1 : 0); append_float(vertices, i >= 2 ? 1 : 0);
        }
    }
    DrawCapture capture(DrawLimits limits = {}) {
        Draw draw; draw.primitive = 0x80; draw.vertex_count = 4;
        std::string error; check(decoder.state().vertex_layout(0, draw.layout, error), error.c_str());
        draw.vertices = {vertices.data(), vertices.size()};
        return capture_draw(decoder.state(), draw, memory, limits);
    }
};
const DrawPacket& packet(const DrawCapture& c) { check(bool(c), c.status.message.c_str()); return *c.packet; }
const GlesDrawPipeline& pipeline(const GlesDrawResult& r) { check(bool(r), r.status.message.c_str()); return r.pipeline; }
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
        routing_ownership_and_keys(); shared_maps_and_dead_inputs(); rejection_and_limits();
        if (argc == 2) {
            Fixture f; const auto c = f.capture(); const auto p = plan_gles_draw(packet(c));
            std::ofstream(std::string(argv[1]) + ".vert") << pipeline(p).vertex;
            std::ofstream(std::string(argv[1]) + ".frag") << p.pipeline.fragment;
        }
        std::cout << "GX owned draw and GLES pipeline tests passed\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
