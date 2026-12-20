#pragma once

#include <jni.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <libc_shim_abi.h>

namespace win32jni {

struct WinEnv {
    JNIEnv env;
    JNIEnv *real;
    JNINativeInterface table;
};

struct WinVm {
    JavaVM vm;
    JavaVM *real;
    JNIInvokeInterface table;
};

struct SysvArgs {
    uint64_t gp[6] = {};
    uint64_t fp[8] = {};
    uint64_t st[8] = {};
    int ngp = 0;
    int nfp = 0;
    int nst = 0;
    bool overflow = false;
    void pushGp(uint64_t v);
    void pushFp(uint64_t v);
};

struct NativeCtx {
    void *fn;
    std::string kinds;
    char ret;
};

JNIEnv *wrapEnv(JNIEnv *real);
JavaVM *wrapVm(JavaVM *real);
JNIEnv *unwrapEnv(JNIEnv *wrapped);

std::vector<jvalue> jvaluesFromSysv(shim::abi::sysv_va *ap, const char *signature);
bool parseNativeSignature(const char *signature, std::string &kinds, char &ret);
uint64_t callSysvInt(void *fn, const SysvArgs &a);
double callSysvFp(void *fn, const SysvArgs &a);
void SHIM_MS_ABI nativeDispatch(shim::abi::stub_ctx *c, void *rp);
jint callJniOnLoad(void *fn, JavaVM *realVm);
void *wrapJniSymbol(const char *name, void *sym);
void *wrapNativeMethod(void *fn, const char *signature);

template <typename T> inline uint64_t guestArg(T *p) { return reinterpret_cast<uint64_t>(p); }
template <typename T> inline uint64_t guestArg(T v) { return static_cast<uint64_t>(v); }

template <typename... A> inline uint64_t callGuest(void *fn, A... args) {
    SysvArgs s;
    int unused[] = {0, (s.pushGp(guestArg(args)), 0)...};
    (void)unused;
    return callSysvInt(fn, s);
}

}
