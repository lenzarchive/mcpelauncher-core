#include <mcpelauncher/win32_egl.h>
#include <minecraft/imported/egl_symbols.h>
#include <libc_shim_abi.h>
#include <cstdio>
#include <cstring>

int main() {
    int fails = 0;
    auto chk = [&](bool ok, const char *n) { std::printf("%s %s\n", ok ? "TESTOK" : "TESTFAIL", n); std::fflush(stdout); if (!ok) fails++; };
    int swaps = 0, interval = -1;
    win32egl::Callbacks cb;
    cb.getSize = [](int *w, int *h) { *w = 640; *h = 480; };
    cb.swapBuffers = [&] { swaps++; };
    cb.setSwapInterval = [&](int i) { interval = i; };
    win32egl::setCallbacks(cb);
    auto h = win32egl::hostSymbols();
    bool all = true;
    for (int i = 0; egl_symbols[i]; i++)
        all = all && h.count(egl_symbols[i]) == 1;
    chk(all, "all egl symbols present");
    auto display = ((void *(SHIM_MS_ABI *)(void *))h["eglGetDisplay"])(nullptr);
    int maj = 0, min = 0;
    chk(((unsigned (SHIM_MS_ABI *)(void *, int *, int *))h["eglInitialize"])(display, &maj, &min) == 1 && maj == 1 && min == 4, "initialize");
    void *cfg = nullptr;
    int n = 0;
    chk(((unsigned (SHIM_MS_ABI *)(void *, const int *, void **, int, int *))h["eglChooseConfig"])(display, nullptr, &cfg, 1, &n) == 1 && n == 1 && cfg, "choose config");
    int v = 0;
    ((unsigned (SHIM_MS_ABI *)(void *, void *, int, int *))h["eglGetConfigAttrib"])(display, cfg, 0x3025, &v);
    chk(v == 24, "config depth");
    auto surf = ((void *(SHIM_MS_ABI *)(void *, void *, void *, const int *))h["eglCreateWindowSurface"])(display, cfg, nullptr, nullptr);
    int w = 0, hh = 0;
    ((unsigned (SHIM_MS_ABI *)(void *, void *, int, int *))h["eglQuerySurface"])(display, surf, 0x3057, &w);
    ((unsigned (SHIM_MS_ABI *)(void *, void *, int, int *))h["eglQuerySurface"])(display, surf, 0x3056, &hh);
    chk(w == 640 && hh == 480, "query surface size");
    ((unsigned (SHIM_MS_ABI *)(void *, void *))h["eglSwapBuffers"])(display, surf);
    ((unsigned (SHIM_MS_ABI *)(void *, int))h["eglSwapInterval"])(display, 1);
    chk(swaps == 1 && interval == 1, "swap and interval callbacks");
    chk(((int (SHIM_MS_ABI *)())h["eglGetError"])() == 0x3000, "error success");
    chk(std::strcmp(((const char *(SHIM_MS_ABI *)(void *, int))h["eglQueryString"])(display, 0x3054), "1.4") == 0, "query string");
    std::printf("%s fails=%d\n", fails ? "TESTFAIL" : "TESTOK", fails);
    return fails != 0;
}
