#include "image_compat.h"
#include "texture.h"
#include <string>
#include <vector>

namespace {
struct image_uniform_t {
    GLint location;
    GLint binding; // fixed in the compiled ESSL
    GLint unit;    // what the application asked for
};
struct image_unit_t {
    GLuint texture = 0;
    GLint level = 0;
    GLboolean layered = GL_FALSE;
    GLint layer = 0;
    GLenum access = GL_READ_ONLY;
    GLenum format = GL_R32F;
};
constexpr int kUnits = 32;
UnorderedMap<GLuint, std::vector<image_uniform_t>> g_programs;
image_unit_t g_units[kUnits];

// GLES only binds immutable textures as images. Iris allocates with glTexImage*,
// so re-allocate as immutable on first use. Contents are lost once.
void make_immutable(GLuint texture) {
    TextureObject* tex = mgGetTexObjectByID(texture);
    if (!tex || tex->width <= 0 || tex->height <= 0) return;
    GLenum target, query;
    if (tex->depth > 1) {
        target = GL_TEXTURE_3D;
        query = GL_TEXTURE_BINDING_3D;
    } else {
        target = GL_TEXTURE_2D;
        query = GL_TEXTURE_BINDING_2D;
    }
    GLint previous = 0, immutable = 0;
    GLES.glGetIntegerv(query, &previous);
    GLES.glBindTexture(target, texture);
    GLES.glGetTexParameteriv(target, GL_TEXTURE_IMMUTABLE_FORMAT, &immutable);
    if (!immutable) {
        if (target == GL_TEXTURE_3D)
            GLES.glTexStorage3D(target, 1, tex->internal_format, tex->width, tex->height, tex->depth);
        else
            GLES.glTexStorage2D(target, 1, tex->internal_format, tex->width, tex->height);
        LOG_W_FORCE("image_compat: texture %u made immutable (format 0x%x)", texture, tex->internal_format)
    }
    GLES.glBindTexture(target, previous);
}
} // namespace

void mg_image_on_link(GLuint program) {
    g_programs.erase(program);
    GLint count = 0;
    GLES.glGetProgramiv(program, GL_ACTIVE_UNIFORMS, &count);
    std::vector<image_uniform_t> images;
    for (GLint i = 0; i < count; ++i) {
        char name[256];
        GLint size = 0;
        GLenum type = 0;
        GLES.glGetActiveUniform(program, i, sizeof(name), nullptr, &size, &type, name);
        if (type < 0x904C || type > 0x906C) continue; // image types
        std::string base = name;
        const size_t bracket = base.find('[');
        if (bracket != std::string::npos) base.resize(bracket);
        for (GLint e = 0; e < size; ++e) {
            const std::string full = size > 1 ? base + "[" + std::to_string(e) + "]" : std::string(name);
            const GLint location = GLES.glGetUniformLocation(program, full.c_str());
            if (location < 0) continue;
            GLint binding = 0;
            GLES.glGetUniformiv(program, location, &binding);
            images.push_back({location, binding, binding});
        }
    }
    if (!images.empty()) g_programs[program] = std::move(images);
}

bool mg_image_on_uniform1i(GLuint program, GLint location, GLint unit) {
    auto it = g_programs.find(program);
    if (it == g_programs.end()) return false;
    for (auto& image : it->second) {
        if (image.location == location) {
            image.unit = unit;
            return true;
        }
    }
    return false;
}

void mg_image_on_bind(GLuint unit, GLuint texture, GLint level, GLboolean layered, GLint layer, GLenum access,
                      GLenum format) {
    if (texture != 0) make_immutable(texture);
    if (unit < kUnits) g_units[unit] = {texture, level, layered, layer, access, format};
}

void mg_image_apply(GLuint program) {
    if (g_programs.empty()) return;
    auto it = g_programs.find(program);
    if (it == g_programs.end()) return;
    for (const auto& image : it->second) {
        if (image.unit < 0 || image.unit >= kUnits) continue;
        const image_unit_t& u = g_units[image.unit];
        GLES.glBindImageTexture(image.binding, u.texture, u.level, u.layered, u.layer, u.access, u.format);
    }
}
