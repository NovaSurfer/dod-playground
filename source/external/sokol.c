#define SOKOL_IMPL
#ifdef __linux__
#define SOKOL_GLCORE33
#elif _WIN32
#define SOKOL_D3D11_SHADER_COMPILER
#endif
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_time.h"
