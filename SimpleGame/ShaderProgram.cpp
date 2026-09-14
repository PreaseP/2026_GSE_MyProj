#include "stdafx.h"
#include "ShaderProgram.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <string>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace ShaderPrograms
{
    std::string LoadShader(const char* name)
    {
        wchar_t path[32768];
        DWORD length = GetModuleFileNameW(nullptr, path, 32768);

        if (!length || length >= 32768)
        {
            return {};
        }

        std::wstring base(path, length);
        base = base.substr(0, base.find_last_of(L"\\/") + 1);
        std::wstring fileName;

        for (const char* p = name; *p; ++p)
        {
            fileName += static_cast<wchar_t>(*p);
        }

        // Prefer deployed shaders; also support launching pre-existing output layouts.
        for (int level = 0; level < 4; ++level)
        {
            for (const auto& suffix : {std::wstring(L"Shaders/"), std::wstring(L"SimpleGame/Shaders/")})
            {
                std::ifstream file((base + suffix + fileName).c_str(), std::ios::binary);

                if (file)
                {
                    std::ostringstream content;
                    content << file.rdbuf();
                    return content.str();
                }
            }

            base += L"../";
        }

        std::cerr << u8"셰이더 파일을 찾을 수 없습니다: " << name << "\n";
        return {};
    }

    GLuint Compile(GLenum type, const std::string& source)
    {
        if (source.empty())
        {
            return 0;
        }

        GLuint shader = glCreateShader(type);

        if (!shader)
        {
            return 0;
        }

        const char* text = source.c_str();
        glShaderSource(shader, 1, &text, nullptr);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);

        if (!ok)
        {
            char log[4096] = {};
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << log << "\n";
            glDeleteShader(shader);
            return 0;
        }

        return shader;
    }

    GLuint Load(const char* vertexFile, const char* fragmentFile)
    {
        GLuint vs = Compile(GL_VERTEX_SHADER, LoadShader(vertexFile));
        GLuint fs = Compile(GL_FRAGMENT_SHADER, LoadShader(fragmentFile));

        if (!vs || !fs)
        {
            if (vs)
            {
                glDeleteShader(vs);
            }

            if (fs)
            {
                glDeleteShader(fs);
            }

            return 0;
        }

        GLuint result = glCreateProgram();

        if (result)
        {
            glAttachShader(result, vs);
            glAttachShader(result, fs);
            glLinkProgram(result);
        }

        glDeleteShader(vs);
        glDeleteShader(fs);

        if (!result)
        {
            return 0;
        }

        GLint ok = 0;
        glGetProgramiv(result, GL_LINK_STATUS, &ok);

        if (!ok)
        {
            char log[4096] = {};
            glGetProgramInfoLog(result, sizeof(log), nullptr, log);
            std::cerr << fragmentFile << ": " << log << "\n";
            glDeleteProgram(result);
            return 0;
        }

        return result;
    }
} // namespace ShaderPrograms
