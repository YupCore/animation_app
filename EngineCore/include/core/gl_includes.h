#pragma once

#include "platform/log.h"

// Trim Windows headers and block min/max macros before any platform GL headers
// or downstream native headers can pull them in.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
#endif

// Platform-specific OpenGL headers
#if defined(__INTELLISENSE__)
// When IntelliSense is active, it may not find NDK headers.
// Use GLAD as a fallback to provide GL symbols and avoid "undefined" errors.
#include <glad/glad.h>
#if defined(PLATFORM_ANDROID) || defined(PLATFORM_IOS)
#define USING_GLES 1
#else
#define USING_DESKTOP_GL 1
#endif
#else
// Real platform-specific headers for the compiler
#if defined(PLATFORM_ANDROID)
#include <GLES3/gl3.h>
#include <GLES3/gl3ext.h>
#define USING_GLES 1
#elif defined(PLATFORM_IOS)
#include <OpenGLES/ES3/gl.h>
#include <OpenGLES/ES3/glext.h>
#define USING_GLES 1
#else // Desktop
// Use GLAD to load OpenGL functions
#include <glad/glad.h>
#define USING_DESKTOP_GL 1
#endif
#endif

// Undefine version macros to avoid conflicts
#undef GL_MAJOR_VERSION
#undef GL_MINOR_VERSION

// GL version constants (no SDL dependency)
#if defined(USING_GLES)
#define ENGINE_GL_MAJOR_VERSION 3
#define ENGINE_GL_MINOR_VERSION 0
#else
#define ENGINE_GL_MAJOR_VERSION 3
#define ENGINE_GL_MINOR_VERSION 3
#endif
