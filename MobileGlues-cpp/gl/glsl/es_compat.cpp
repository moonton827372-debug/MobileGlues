#include "es_compat.h"
#include <regex>

std::string mg_compat_desktop_glsl(const std::string& src, bool compute) {
    static const std::regex constTranspose(R"(\bconst\s+(?=(mat[234](x[234])?)\s+\w+\s*=\s*transpose\s*\())");
    std::string s = std::regex_replace(src, constTranspose, "");
    // SPIRV-Cross refuses these formats for ES, so replace them before translating.
    // Packs commonly declare rgba16 over an RGBA16F render target (colorimgN).
    static const std::regex renderTarget(
        R"(\brgba16\b(?=\s*\)[^;{}]*\buniform\b[^;{}]*\bimage2D\s+colorimg\d))");
    s = std::regex_replace(s, renderTarget, "rgba16f");
    // Must match mg_image_storage_format() in gl/image_compat.cpp.
    static const std::regex format(
        R"(\b(rgba16|rgb10_a2|r11f_g11f_b10f|rg32f|rg16f|rg16|rg8|r16f|r16|r8|rgba16_snorm|rg16_snorm|rg8_snorm|r16_snorm|r8_snorm)\b(?=[^;{}]*\)[^;{}]*\buniform\b[^;{}]*\bimage))");
    s = std::regex_replace(s, format, "rgba32f");
    if (!compute || s.find("subgroupInclusiveAdd") == std::string::npos) return s;
    // Only inclusive add is emulated. Leave other subgroup users to the driver.
    static const std::regex other(R"(\bsubgroup(?!InclusiveAdd\b)[A-Za-z]+\s*\()");
    static const std::regex nvidiaBlock(R"(\bsubgroupPartition)");
    if (std::regex_search(s, other) && !std::regex_search(s, nvidiaBlock)) return s;

    const size_t mainPos = s.find("void main");
    if (mainPos == std::string::npos) return s;
    static const std::regex ext(R"(#extension\s+GL_KHR_shader_subgroup\w*\s*:\s*\w+)");
    s = std::regex_replace(s, ext, "");
    static const std::regex builtins(R"(\bgl_(SubgroupSize|SubgroupInvocationID|SubgroupID|NumSubgroups)\b)");
    s = std::regex_replace(s, builtins, "mg_$1");
    static const std::regex add(R"(\bsubgroupInclusiveAdd\b)");
    s = std::regex_replace(s, add, "mg_InclusiveAdd");

    // Virtual subgroups of 32 invocations, summed through shared memory.
    std::string helpers = "#define mg_SubgroupSize 32u\n"
                          "#define mg_SubgroupInvocationID (gl_LocalInvocationIndex % 32u)\n"
                          "#define mg_SubgroupID (gl_LocalInvocationIndex / 32u)\n"
                          "#define mg_NumSubgroups "
                          "((gl_WorkGroupSize.x * gl_WorkGroupSize.y * gl_WorkGroupSize.z + 31u) / 32u)\n"
                          "shared vec4 mg_sg[gl_WorkGroupSize.x * gl_WorkGroupSize.y * gl_WorkGroupSize.z];\n"
                          "vec4 mg_InclusiveAdd(vec4 v) {\n"
                          "    mg_sg[gl_LocalInvocationIndex] = v;\n"
                          "    memoryBarrierShared(); barrier();\n"
                          "    vec4 sum = vec4(0.0);\n"
                          "    for (uint i = gl_LocalInvocationIndex - mg_SubgroupInvocationID; "
                          "i <= gl_LocalInvocationIndex; i++) sum += mg_sg[i];\n"
                          "    barrier();\n"
                          "    return sum;\n"
                          "}\n"
                          "float mg_InclusiveAdd(float v) { return mg_InclusiveAdd(vec4(v)).x; }\n"
                          "vec2 mg_InclusiveAdd(vec2 v) { return mg_InclusiveAdd(vec4(v, 0.0, 0.0)).xy; }\n"
                          "vec3 mg_InclusiveAdd(vec3 v) { return mg_InclusiveAdd(vec4(v, 0.0)).xyz; }\n\n";
    // Macros must precede every use, so they go right before main or the first helper using them.
    size_t at = s.find("void main");
    const size_t use = std::min(s.find("mg_Subgroup"), std::min(s.find("mg_NumSubgroups"), s.find("mg_InclusiveAdd")));
    if (use < at) at = s.rfind("\n}", use) + 3;
    s.insert(at, helpers);
    return s;
}

std::string mg_compat_essl_images(const std::string& essl) {
    std::string s = essl;
    static const std::regex extension(R"(#extension\s+GL_NV_image_formats\s*:\s*\w+\n)");
    s = std::regex_replace(s, extension, "");

    // GLSL ES: only r32 images may be both read and written.
    static const std::regex decl(
        R"(layout\s*\(([^)]*)\)\s*uniform\s+((?:(?:coherent|volatile|restrict|highp|mediump|lowp)\s+)*)([iu]?image\w+)\s+(\w+))");
    std::string out;
    size_t last = 0;
    for (std::sregex_iterator it(s.begin(), s.end(), decl), end; it != end; ++it) {
        const std::string layout = (*it)[1].str();
        const std::string name = (*it)[4].str();
        if (layout.find("r32") != std::string::npos) continue;
        const bool loads = std::regex_search(s, std::regex("\\bimageLoad\\s*\\(\\s*" + name + "\\b"));
        const bool stores = std::regex_search(s, std::regex("\\bimageStore\\s*\\(\\s*" + name + "\\b"));
        if (loads && stores) continue; // cannot be expressed in GLSL ES
        const size_t at = it->position(2);
        out += s.substr(last, at - last) + (loads ? "readonly " : "writeonly ");
        last = at;
    }
    return out + s.substr(last);
}
