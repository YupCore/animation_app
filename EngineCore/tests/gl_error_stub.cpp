#include "core/gl_includes.h"

void checkGLError(const char* operation) {
    (void)operation;
    while (glGetError() != GL_NO_ERROR) {
    }
}
