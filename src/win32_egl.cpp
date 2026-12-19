#include <mcpelauncher/win32_egl.h>
#include <libc_shim_abi.h>
#include <mutex>

namespace win32egl {

namespace {

std::mutex mtx;
Callbacks cbs;
int dummyDisplay, dummyConfig, dummySurface, dummyContext;

Callbacks current() {
    std::lock_guard<std::mutex> l(mtx);
    return cbs;
}

void *SHIM_MS_ABI eglGetCurrentDisplay() { return &dummyDisplay; }

void *SHIM_MS_ABI eglGetDisplay(void *) { return &dummyDisplay; }

unsigned SHIM_MS_ABI eglInitialize(void *, int *major, int *minor) {
    if (major)
        *major = 1;
    if (minor)
        *minor = 4;
    return 1;
}

unsigned SHIM_MS_ABI eglTerminate(void *) { return 1; }

unsigned SHIM_MS_ABI eglChooseConfig(void *, const int *, void **configs, int size, int *num) {
    if (!num)
        return 0;
    if (configs && size > 0) {
        configs[0] = &dummyConfig;
        *num = 1;
    } else {
        *num = 1;
    }
    return 1;
}

unsigned SHIM_MS_ABI eglGetConfigAttrib(void *, void *, int attr, int *value) {
    if (!value)
        return 0;
    switch (attr) {
    case 0x3020: *value = 32; break;
    case 0x3021: *value = 8; break;
    case 0x3022: *value = 8; break;
    case 0x3023: *value = 8; break;
    case 0x3024: *value = 8; break;
    case 0x3025: *value = 24; break;
    case 0x3026: *value = 8; break;
    case 0x3031: *value = 0; break;
    case 0x3032: *value = 0; break;
    case 0x3033: *value = 4; break;
    case 0x3040: *value = 0x48; break;
    case 0x302E: *value = 1; break;
    default: *value = 0; break;
    }
    return 1;
}

void *SHIM_MS_ABI eglCreateWindowSurface(void *, void *, void *, const int *) { return &dummySurface; }

void *SHIM_MS_ABI eglCreateContext(void *, void *, void *, const int *) { return &dummyContext; }

unsigned SHIM_MS_ABI eglDestroySurface(void *, void *) { return 1; }

unsigned SHIM_MS_ABI eglDestroyContext(void *, void *) { return 1; }

unsigned SHIM_MS_ABI eglMakeCurrent(void *, void *, void *, void *) { return 1; }

int SHIM_MS_ABI eglGetError() { return 0x3000; }

unsigned SHIM_MS_ABI eglSwapBuffers(void *, void *) {
    auto c = current();
    if (c.swapBuffers)
        c.swapBuffers();
    return 1;
}

unsigned SHIM_MS_ABI eglSwapInterval(void *, int interval) {
    auto c = current();
    if (c.setSwapInterval)
        c.setSwapInterval(interval);
    return 1;
}

unsigned SHIM_MS_ABI eglQuerySurface(void *, void *, int attr, int *value) {
    if (!value)
        return 0;
    int w = 0, h = 0;
    auto c = current();
    if (c.getSize)
        c.getSize(&w, &h);
    if (attr == 0x3057)
        *value = w;
    else if (attr == 0x3056)
        *value = h;
    else
        *value = 0;
    return 1;
}

const char *SHIM_MS_ABI eglQueryString(void *, int name) {
    switch (name) {
    case 0x3053: return "mcpelauncher";
    case 0x3054: return "1.4";
    case 0x308D: return "OpenGL_ES";
    default: return "";
    }
}

}

void setCallbacks(Callbacks cb) {
    std::lock_guard<std::mutex> l(mtx);
    cbs = std::move(cb);
}

std::unordered_map<std::string, void *> hostSymbols() {
    return {
        {"eglGetCurrentDisplay", (void *) eglGetCurrentDisplay},
        {"eglChooseConfig", (void *) eglChooseConfig},
        {"eglGetError", (void *) eglGetError},
        {"eglCreateWindowSurface", (void *) eglCreateWindowSurface},
        {"eglGetConfigAttrib", (void *) eglGetConfigAttrib},
        {"eglCreateContext", (void *) eglCreateContext},
        {"eglDestroySurface", (void *) eglDestroySurface},
        {"eglSwapBuffers", (void *) eglSwapBuffers},
        {"eglMakeCurrent", (void *) eglMakeCurrent},
        {"eglDestroyContext", (void *) eglDestroyContext},
        {"eglTerminate", (void *) eglTerminate},
        {"eglGetDisplay", (void *) eglGetDisplay},
        {"eglInitialize", (void *) eglInitialize},
        {"eglQuerySurface", (void *) eglQuerySurface},
        {"eglSwapInterval", (void *) eglSwapInterval},
        {"eglQueryString", (void *) eglQueryString},
    };
}

std::unordered_map<std::string, void *> symbols(Callbacks cb) {
    setCallbacks(std::move(cb));
    return {
        {"eglGetCurrentDisplay", shim::abi::wrap_fwd(&eglGetCurrentDisplay)},
        {"eglChooseConfig", shim::abi::wrap_fwd(&eglChooseConfig)},
        {"eglGetError", shim::abi::wrap_fwd(&eglGetError)},
        {"eglCreateWindowSurface", shim::abi::wrap_fwd(&eglCreateWindowSurface)},
        {"eglGetConfigAttrib", shim::abi::wrap_fwd(&eglGetConfigAttrib)},
        {"eglCreateContext", shim::abi::wrap_fwd(&eglCreateContext)},
        {"eglDestroySurface", shim::abi::wrap_fwd(&eglDestroySurface)},
        {"eglSwapBuffers", shim::abi::wrap_fwd(&eglSwapBuffers)},
        {"eglMakeCurrent", shim::abi::wrap_fwd(&eglMakeCurrent)},
        {"eglDestroyContext", shim::abi::wrap_fwd(&eglDestroyContext)},
        {"eglTerminate", shim::abi::wrap_fwd(&eglTerminate)},
        {"eglGetDisplay", shim::abi::wrap_fwd(&eglGetDisplay)},
        {"eglInitialize", shim::abi::wrap_fwd(&eglInitialize)},
        {"eglQuerySurface", shim::abi::wrap_fwd(&eglQuerySurface)},
        {"eglSwapInterval", shim::abi::wrap_fwd(&eglSwapInterval)},
        {"eglQueryString", shim::abi::wrap_fwd(&eglQueryString)},
    };
}

}
