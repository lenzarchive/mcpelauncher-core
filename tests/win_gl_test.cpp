#include <mcpelauncher/win32_gl.h>
#include <cstdio>
#include <cstring>
#include <cstdint>

using namespace win32gl;

static float gF[6];
static uint64_t gI[10];
static void SHIM_MS_ABI hostClear(float r, float g, float b, float a) { gF[0] = r; gF[1] = g; gF[2] = b; gF[3] = a; }
static void SHIM_MS_ABI hostUniform4f(int loc, float x, float y, float z, float w) { gI[0] = (unsigned) loc; gF[0] = x; gF[1] = y; gF[2] = z; gF[3] = w; }
static void SHIM_MS_ABI hostTexImage(int t, int l, int f, int w, int h, int b, int fmt, int ty, const void* p) {
    gI[0] = (unsigned) t; gI[1] = (unsigned) l; gI[2] = (unsigned) f; gI[3] = (unsigned) w; gI[4] = (unsigned) h; gI[5] = (unsigned) b; gI[6] = (unsigned) fmt; gI[7] = (unsigned) ty; gI[8] = (uint64_t) p;
}
static const unsigned char* SHIM_MS_ABI hostGetString(unsigned name) { static const unsigned char s[] = "gl-test"; return name == 7939 ? s : nullptr; }
static float SHIM_MS_ABI hostFloatRet(float a, int b, float c) { return a * (float) b + c; }
static void SHIM_MS_ABI hostTexParamf(unsigned t, unsigned p, float v) { gI[0] = t; gI[1] = p; gF[0] = v; }

static void setF(shim::abi::sysv_regs& r, int idx, float f) { uint64_t b = 0; std::memcpy(&b, &f, 4); r.fp[idx] = b; }

int main() {
    int fails = 0;
    auto chk = [&](bool ok, const char* n) { std::printf("%s %s\n", ok ? "TESTOK" : "TESTFAIL", n); std::fflush(stdout); if (!ok) fails++; };
    chk(signatureFor("glClearColor") && std::strcmp(signatureFor("glClearColor"), "VFFFF") == 0, "sig lookup");
    chk(signatureFor("glNope") == nullptr, "sig unknown");
    chk(signatureFor("glTexImage2D") && std::strlen(signatureFor("glTexImage2D")) == 10, "sig texImage");
    {
        GlCtx ctx{(void*)hostClear, "VFFFF"}; shim::abi::stub_ctx sc{nullptr, &ctx};
        shim::abi::sysv_regs r{}; setF(r, 0, 0.25f); setF(r, 1, 0.5f); setF(r, 2, 0.75f); setF(r, 3, 1.0f);
        glDispatch(&sc, &r);
        chk(gF[0] == 0.25f && gF[1] == 0.5f && gF[2] == 0.75f && gF[3] == 1.0f, "clearColor floats");
    }
    {
        GlCtx ctx{(void*)hostUniform4f, "VIFFFF"}; shim::abi::stub_ctx sc{nullptr, &ctx};
        shim::abi::sysv_regs r{}; r.gp[0] = 42; setF(r, 0, 1.5f); setF(r, 1, 2.5f); setF(r, 2, 3.5f); setF(r, 3, 4.5f);
        glDispatch(&sc, &r);
        chk(gI[0] == 42 && gF[0] == 1.5f && gF[1] == 2.5f && gF[2] == 3.5f && gF[3] == 4.5f, "uniform4f mixed, float on stack position 4");
    }
    {
        GlCtx ctx{(void*)hostTexImage, "VIIIIIIIII"}; shim::abi::stub_ctx sc{nullptr, &ctx};
        shim::abi::sysv_regs r{}; for (int i = 0; i < 6; i++) r.gp[i] = 100 + i; uint64_t st[3] = {106, 107, 0xdeadbeef00ull}; r.stack = st;
        glDispatch(&sc, &r);
        bool ok = true; for (int i = 0; i < 8; i++) ok = ok && gI[i] == (uint64_t)(100 + i); ok = ok && gI[8] == 0xdeadbeef00ull;
        chk(ok, "texImage2D nine int args with stack");
    }
    {
        GlCtx ctx{(void*)hostGetString, "II"}; shim::abi::stub_ctx sc{nullptr, &ctx};
        shim::abi::sysv_regs r{}; r.gp[0] = 7939; glDispatch(&sc, &r);
        chk(r.ret_gp != 0 && std::strcmp((const char*)r.ret_gp, "gl-test") == 0, "pointer return");
    }
    {
        GlCtx ctx{(void*)hostFloatRet, "FFIF"}; shim::abi::stub_ctx sc{nullptr, &ctx};
        shim::abi::sysv_regs r{}; setF(r, 0, 2.0f); setF(r, 1, 0.5f); r.gp[0] = 3; glDispatch(&sc, &r);
        float o; std::memcpy(&o, &r.ret_fp, 4); chk(o == 6.5f, "float return with mixed args");
    }
    {
        GlCtx ctx{(void*)hostTexParamf, "VIIF"}; shim::abi::stub_ctx sc{nullptr, &ctx};
        shim::abi::sysv_regs r{}; r.gp[0] = 3553; r.gp[1] = 10241; setF(r, 0, 9.0f); glDispatch(&sc, &r);
        chk(gI[0] == 3553 && gI[1] == 10241 && gF[0] == 9.0f, "texParameterf");
    }
#ifndef WIN32GL_IDENTITY
    {
        void* s = wrapFunction((void*)hostUniform4f, signatureFor("glUniform4f"));
        auto f = (void (SHIM_SYSV_ABI*)(int, float, float, float, float)) s;
        for (int i = 0; i < 4; i++) gF[i] = 0;
        f(7, 1.f, 2.f, 3.f, 4.f);
        chk(s != nullptr && gI[0] == 7 && gF[0] == 1.f && gF[1] == 2.f && gF[2] == 3.f && gF[3] == 4.f, "stub uniform4f from sysv");
        void* t = wrapFunction((void*)hostTexImage, signatureFor("glTexImage2D"));
        auto g = (void (SHIM_SYSV_ABI*)(int, int, int, int, int, int, int, int, const void*)) t;
        g(1, 2, 3, 4, 5, 6, 7, 8, (const void*)0x1000);
        chk(t != nullptr && gI[0] == 1 && gI[3] == 4 && gI[7] == 8 && gI[8] == 0x1000, "stub texImage2D from sysv");
        void* u = wrapFunction((void*)hostFloatRet, "FFIF");
        auto h = (float (SHIM_SYSV_ABI*)(float, int, float)) u;
        chk(u != nullptr && h(2.0f, 3, 0.5f) == 6.5f, "stub float return from sysv");
        void* v = wrapFunction((void*)hostGetString, signatureFor("glGetString"));
        auto k = (const unsigned char* (SHIM_SYSV_ABI*)(unsigned)) v;
        chk(v != nullptr && std::strcmp((const char*)k(7939), "gl-test") == 0, "stub getString from sysv");
    }
#endif
    std::printf("%s fails=%d\n", fails ? "TESTFAIL" : "TESTOK", fails);
    return fails;
}
