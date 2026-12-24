// Source rewrites that let desktop shader packs run on GLES drivers.
// Standard library only, so they can be tested on a PC.
#pragma once
#include <string>

// Before glslang: emulate subgroup inclusive add, drop const on transpose().
std::string mg_compat_desktop_glsl(const std::string& src, bool compute);
// After SPIRV-Cross: image formats and qualifiers that GLSL ES accepts.
std::string mg_compat_essl_images(const std::string& essl);
