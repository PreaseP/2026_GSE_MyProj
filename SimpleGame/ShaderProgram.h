#pragma once

#include "Dependencies/glew.h"

namespace ShaderPrograms
{
    // Loads a standalone .vs/.fs pair. The caller owns the returned GL program.
    GLuint Load(const char* vertexFile, const char* fragmentFile);
} // namespace ShaderPrograms
