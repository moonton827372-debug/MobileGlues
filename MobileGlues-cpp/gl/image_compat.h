// Desktop GL lets the app pick an image unit with glUniform1i. GLES does not:
// the unit is fixed by layout(binding=N). This remaps units at draw time.
#pragma once
#include "mg.h"

void mg_image_on_link(GLuint program);
bool mg_image_on_uniform1i(GLuint program, GLint location, GLint unit);
void mg_image_on_bind(GLuint unit, GLuint texture, GLint level, GLboolean layered, GLint layer, GLenum access,
                      GLenum format);
void mg_image_apply(GLuint program);
