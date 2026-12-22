// Use libstdc++ here to match Ubuntu's glslang and SPIRV-Cross. Only C strings cross into Jet2.
#define ENABLE_HLSL
#include <glslang/Public/ShaderLang.h>
#include <glslang/SPIRV/GlslangToSpv.h>
#include <spirv_cross/spirv_glsl.hpp>
#include <cstring>
#include <cstdio>
namespace glslang { extern const TBuiltInResource DefaultTBuiltInResource; }

extern "C" char *translate_shader(bool vertex, const char *input) try {
    static const bool ready = glslang::InitializeProcess();
    if (!ready) return nullptr;
    auto stage = vertex ? EShLangVertex : EShLangFragment;
    glslang::TShader shader(stage);
    shader.setStrings(&input, 1);
    shader.setEntryPoint("main");
    shader.setSourceEntryPoint("main");
    shader.setAutoMapLocations(true);
    shader.setAutoMapBindings(true);
    shader.setEnvInput(glslang::EShSourceHlsl, stage, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_1);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_3);
    auto messages = EShMessages(EShMsgReadHlsl | EShMsgSpvRules | EShMsgVulkanRules | EShMsgHlslOffsets);
    glslang::TProgram program;
    program.addShader(&shader);
    if (!shader.parse(&glslang::DefaultTBuiltInResource, 100, false, messages) ||
        !program.link(messages) || !program.mapIO()) {
        fprintf(stderr, "HLSL error %s %s\n", shader.getInfoLog(), program.getInfoLog());
        return nullptr;
    }
    std::vector<unsigned> words;
    glslang::SpvOptions spvOptions;
    spvOptions.disableOptimizer = false;
    glslang::GlslangToSpv(*program.getIntermediate(stage), words, &spvOptions);
    spirv_cross::CompilerGLSL compiler(std::move(words));
    auto res = compiler.get_shader_resources();
    for (auto &v : vertex ? res.stage_outputs : res.stage_inputs)
        compiler.set_name(v.id, "varying_" + std::to_string(compiler.get_decoration(v.id, spv::DecorationLocation)));
    for (auto &b : res.uniform_buffers)
        compiler.set_name(b.base_type_id, vertex ? "VertexConstants" : "PixelConstants");
    compiler.build_dummy_sampler_for_combined_images();
    compiler.build_combined_image_samplers();
    for (auto &s : compiler.get_combined_image_samplers())
        compiler.set_name(s.combined_id, "tex_" + std::to_string(compiler.get_decoration(s.image_id, spv::DecorationBinding)));
    auto options = compiler.get_common_options();
    options.es = true;
    options.version = 300;
    options.enable_420pack_extension = false;
    options.vertex.fixup_clipspace = true;
    // Keep row zero at GL's bottom for both uploaded textures and render targets.
    options.vertex.flip_vert_y = true;
    options.fragment.default_float_precision = spirv_cross::CompilerGLSL::Options::Highp;
    compiler.set_common_options(options);
    std::string glsl = compiler.compile();
    // Mali-G31 can run pairs of half-precision colour operations. Preserve
    // vertex interface precision and full precision for texture addressing.
    if (!vertex && glsl.find("uniform PixelConstants") != std::string::npos) {
        auto replace = [&](const std::string &from, const std::string &to) {
            for (size_t pos = 0; (pos = glsl.find(from, pos)) != std::string::npos; pos += to.size())
                glsl.replace(pos, from.size(), to);
        };
        replace("precision highp float;", "precision mediump float;");
        replace("uniform highp sampler", "uniform mediump sampler");
        replace("\nin vec", "\nin highp vec");
        replace("    vec2 ", "    highp vec2 ");
        replace("    vec4 textureScale", "    highp vec4 textureScale");
    }
    return strdup(glsl.c_str());
} catch (const std::exception &e) {
    fprintf(stderr, "Shader translation failed %s\n", e.what());
    return nullptr;
}
