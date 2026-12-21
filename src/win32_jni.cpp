#include <mcpelauncher/win32_jni.h>

#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <jnivm.h>
#include "../../libc-shim/src/win32/va_convert.h"

namespace win32jni {

using shim::abi::stub_ctx;
using shim::abi::sysv_va;

#ifdef WIN32JNI_IDENTITY
#define FWD_STUB(...) (reinterpret_cast<void *>(__VA_ARGS__))
#define VA_STUB(...) (reinterpret_cast<void *>(__VA_ARGS__))
static void *makeNativeStub(NativeCtx *) { return nullptr; }
#else
#define FWD_STUB(...) shim::abi::wrap_fwd(__VA_ARGS__)
#define VA_STUB(...) shim::abi::va_wrap(__VA_ARGS__)
static void *makeNativeStub(NativeCtx *ctx) { return shim::abi::get_reverse_stub(reinterpret_cast<void *>(&nativeDispatch), ctx); }
#endif

void SysvArgs::pushGp(uint64_t v) {
    if (ngp < 6)
        gp[ngp++] = v;
    else if (nst < 8)
        st[nst++] = v;
    else
        overflow = true;
}

void SysvArgs::pushFp(uint64_t v) {
    if (nfp < 8)
        fp[nfp++] = v;
    else if (nst < 8)
        st[nst++] = v;
    else
        overflow = true;
}

static double bitsToDouble(uint64_t u) {
    double d;
    std::memcpy(&d, &u, sizeof(d));
    return d;
}

using GenericInt = uint64_t(SHIM_SYSV_ABI *)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, double, double, double, double, double, double, double, double,
                                             uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
using GenericFp = double(SHIM_SYSV_ABI *)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, double, double, double, double, double, double, double, double,
                                          uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

uint64_t callSysvInt(void *fn, const SysvArgs &a) {
    auto f = reinterpret_cast<GenericInt>(fn);
    return f(a.gp[0], a.gp[1], a.gp[2], a.gp[3], a.gp[4], a.gp[5], bitsToDouble(a.fp[0]), bitsToDouble(a.fp[1]), bitsToDouble(a.fp[2]), bitsToDouble(a.fp[3]),
             bitsToDouble(a.fp[4]), bitsToDouble(a.fp[5]), bitsToDouble(a.fp[6]), bitsToDouble(a.fp[7]), a.st[0], a.st[1], a.st[2], a.st[3], a.st[4], a.st[5], a.st[6], a.st[7]);
}

double callSysvFp(void *fn, const SysvArgs &a) {
    auto f = reinterpret_cast<GenericFp>(fn);
    return f(a.gp[0], a.gp[1], a.gp[2], a.gp[3], a.gp[4], a.gp[5], bitsToDouble(a.fp[0]), bitsToDouble(a.fp[1]), bitsToDouble(a.fp[2]), bitsToDouble(a.fp[3]),
             bitsToDouble(a.fp[4]), bitsToDouble(a.fp[5]), bitsToDouble(a.fp[6]), bitsToDouble(a.fp[7]), a.st[0], a.st[1], a.st[2], a.st[3], a.st[4], a.st[5], a.st[6], a.st[7]);
}

static const char *skipType(const char *p) {
    while (*p == '[')
        p++;
    if (*p == 'L') {
        while (*p && *p != ';')
            p++;
    }
    if (*p)
        p++;
    return p;
}

bool parseNativeSignature(const char *signature, std::string &kinds, char &ret) {
    kinds.clear();
    if (signature == nullptr || signature[0] != '(')
        return false;
    const char *p = signature + 1;
    while (*p && *p != ')') {
        char k = *p;
        if (k == '[' || k == 'L')
            k = 'L';
        kinds += k;
        p = skipType(p);
    }
    if (*p != ')')
        return false;
    p++;
    ret = (*p == '[') ? 'L' : *p;
    return ret != 0;
}

std::vector<jvalue> jvaluesFromSysv(sysv_va *ap, const char *signature) {
    std::vector<jvalue> values;
    std::string kinds;
    char ret;
    if (!parseNativeSignature(signature, kinds, ret))
        return values;
    for (char k : kinds) {
        jvalue v;
        std::memset(&v, 0, sizeof(v));
        switch (k) {
        case 'Z':
            v.z = (jboolean) shim::win32::va_gp(ap);
            break;
        case 'B':
            v.b = (jbyte) shim::win32::va_gp(ap);
            break;
        case 'C':
            v.c = (jchar) shim::win32::va_gp(ap);
            break;
        case 'S':
            v.s = (jshort) shim::win32::va_gp(ap);
            break;
        case 'I':
            v.i = (jint) shim::win32::va_gp(ap);
            break;
        case 'J':
            v.j = (jlong) shim::win32::va_gp(ap);
            break;
        case 'F':
            v.f = (jfloat) bitsToDouble(shim::win32::va_fp(ap));
            break;
        case 'D':
            v.d = (jdouble) bitsToDouble(shim::win32::va_fp(ap));
            break;
        default:
            v.l = (jobject) shim::win32::va_gp(ap);
            break;
        }
        values.push_back(v);
    }
    return values;
}

void SHIM_MS_ABI nativeDispatch(stub_ctx *c, void *rp) {
    auto *ctx = static_cast<NativeCtx *>(c->target);
    auto *r = static_cast<shim::abi::ms_regs *>(rp);
    shim::abi::ms_cursor cur{r};
    SysvArgs a;
    JNIEnv *real = shim::abi::ms_next<JNIEnv *>(cur);
    a.pushGp(reinterpret_cast<uint64_t>(wrapEnv(real)));
    a.pushGp(shim::abi::ms_next<uint64_t>(cur));
    for (char k : ctx->kinds) {
        if (k == 'F') {
            float f = shim::abi::ms_next<float>(cur);
            uint64_t b = 0;
            std::memcpy(&b, &f, sizeof(f));
            a.pushFp(b);
        } else if (k == 'D') {
            double d = shim::abi::ms_next<double>(cur);
            uint64_t b;
            std::memcpy(&b, &d, sizeof(d));
            a.pushFp(b);
        } else {
            a.pushGp(shim::abi::ms_next<uint64_t>(cur));
        }
    }
    if (a.overflow) {
        r->ret_gp = 0;
        r->ret_fp = 0;
        return;
    }
    if (ctx->ret == 'F' || ctx->ret == 'D') {
        double d = callSysvFp(ctx->fn, a);
        uint64_t b;
        std::memcpy(&b, &d, sizeof(d));
        if (ctx->ret == 'F')
            b &= 0xffffffffull;
        r->ret_fp = b;
    } else if (ctx->ret == 'V') {
        callSysvInt(ctx->fn, a);
    } else {
        r->ret_gp = callSysvInt(ctx->fn, a);
    }
}

namespace {

std::mutex wrapMutex;
std::unordered_map<JNIEnv *, std::unique_ptr<WinEnv>> envs;
std::unordered_map<JNIEnv *, JNIEnv *> envReverse;
std::unordered_map<JavaVM *, std::unique_ptr<WinVm>> vms;
std::vector<std::unique_ptr<NativeCtx>> nativeContexts;

template <typename R, typename... A> auto wrapSlot(R (*f)(A...)) -> R (*)(A...) {
    if (f == nullptr)
        return nullptr;
    return reinterpret_cast<R (*)(A...)>(FWD_STUB(f));
}

std::vector<jvalue> argsFor(jmethodID mid, sysv_va *ap) {
    auto *m = reinterpret_cast<jnivm::Method *>(mid);
    return jvaluesFromSysv(ap, m->signature.c_str());
}

template <typename R, typename J, R (*JNINativeInterface::*F)(JNIEnv *, jobject, jmethodID, J)>
R SHIM_MS_ABI callInstance(JNIEnv *env, jobject obj, jmethodID mid, sysv_va *ap) {
    auto *we = reinterpret_cast<WinEnv *>(env);
    auto v = argsFor(mid, ap);
    return (we->real->functions->*F)(we->real, obj, mid, v.data());
}

template <typename R, typename J, R (*JNINativeInterface::*F)(JNIEnv *, jobject, jclass, jmethodID, J)>
R SHIM_MS_ABI callNonvirtual(JNIEnv *env, jobject obj, jclass cl, jmethodID mid, sysv_va *ap) {
    auto *we = reinterpret_cast<WinEnv *>(env);
    auto v = argsFor(mid, ap);
    return (we->real->functions->*F)(we->real, obj, cl, mid, v.data());
}

template <typename R, typename J, R (*JNINativeInterface::*F)(JNIEnv *, jclass, jmethodID, J)>
R SHIM_MS_ABI callStatic(JNIEnv *env, jclass cl, jmethodID mid, sysv_va *ap) {
    auto *we = reinterpret_cast<WinEnv *>(env);
    auto *m = reinterpret_cast<jnivm::Method *>(mid);
    auto v = argsFor(mid, ap);
    bool trace = m && m->name == "ReadConfigFile";
    if (trace) {
        std::fprintf(stderr, "JNITRACE mid=%p handle=%d\n", static_cast<void *>(m), m->nativehandle ? 1 : 0);
        auto c = jnivm::JNITypes<std::shared_ptr<jnivm::Class>>::JNICast(jnivm::ENV::FromJNIEnv(we->real), cl);
        if (c) {
            std::fprintf(stderr, "JNITRACE class=%p %s\n", static_cast<void *>(c.get()), c->nativeprefix.c_str());
            std::lock_guard<std::mutex> lock(c->mtx);
            for (auto &&x : c->methods)
                if (x->name == m->name)
                    std::fprintf(stderr, "JNITRACE method=%p static=%d native=%d handle=%d %s\n", static_cast<void *>(x.get()), x->_static ? 1 : 0,
                                 x->native ? 1 : 0, x->nativehandle ? 1 : 0, x->signature.c_str());
        }
    }
    return (we->real->functions->*F)(we->real, cl, mid, v.data());
}

jint SHIM_MS_ABI envRegisterNatives(JNIEnv *env, jclass c, const JNINativeMethod *methods, jint n) {
    auto *we = reinterpret_cast<WinEnv *>(env);
    std::vector<JNINativeMethod> copy;
    for (jint i = 0; i < n; i++) {
        JNINativeMethod m = methods[i];
        auto ctx = std::unique_ptr<NativeCtx>(new NativeCtx{m.fnPtr, std::string(), 'V'});
        if (!parseNativeSignature(m.signature, ctx->kinds, ctx->ret))
            return -1;
        void *stub = makeNativeStub(ctx.get());
        {
            std::lock_guard<std::mutex> lock(wrapMutex);
            nativeContexts.push_back(std::move(ctx));
        }
        m.fnPtr = stub;
        copy.push_back(m);
    }
    return we->real->functions->RegisterNatives(we->real, c, copy.data(), n);
}

jint SHIM_MS_ABI envGetJavaVM(JNIEnv *env, JavaVM **vm) {
    auto *we = reinterpret_cast<WinEnv *>(env);
    JavaVM *real = nullptr;
    jint rc = we->real->functions->GetJavaVM(we->real, &real);
    if (vm)
        *vm = real ? wrapVm(real) : nullptr;
    return rc;
}

jint SHIM_MS_ABI vmDestroy(JavaVM *vm) {
    auto *w = reinterpret_cast<WinVm *>(vm);
    return w->real->functions->DestroyJavaVM(w->real);
}

jint SHIM_MS_ABI vmAttach(JavaVM *vm, JNIEnv **penv, void *args) {
    auto *w = reinterpret_cast<WinVm *>(vm);
    JNIEnv *real = nullptr;
    jint rc = w->real->functions->AttachCurrentThread(w->real, &real, args);
    if (penv)
        *penv = (rc == JNI_OK && real) ? wrapEnv(real) : real;
    return rc;
}

jint SHIM_MS_ABI vmAttachDaemon(JavaVM *vm, JNIEnv **penv, void *args) {
    auto *w = reinterpret_cast<WinVm *>(vm);
    JNIEnv *real = nullptr;
    jint rc = w->real->functions->AttachCurrentThreadAsDaemon(w->real, &real, args);
    if (penv)
        *penv = (rc == JNI_OK && real) ? wrapEnv(real) : real;
    return rc;
}

jint SHIM_MS_ABI vmDetach(JavaVM *vm) {
    auto *w = reinterpret_cast<WinVm *>(vm);
    return w->real->functions->DetachCurrentThread(w->real);
}

jint SHIM_MS_ABI vmGetEnv(JavaVM *vm, void **penv, jint version) {
    auto *w = reinterpret_cast<WinVm *>(vm);
    void *real = nullptr;
    jint rc = w->real->functions->GetEnv(w->real, &real, version);
    if (penv)
        *penv = (rc == JNI_OK && real) ? static_cast<void *>(wrapEnv(static_cast<JNIEnv *>(real))) : real;
    return rc;
}

#define JNI_SLOT(n) t.n = wrapSlot(t.n);

#define CALL_FAMILY(T, R)                                                                                                                            \
    t.Call##T##Method = reinterpret_cast<decltype(t.Call##T##Method)>(VA_STUB(&callInstance<R, jvalue *, &JNINativeInterface::Call##T##MethodA>));    \
    t.Call##T##MethodV = reinterpret_cast<decltype(t.Call##T##MethodV)>(FWD_STUB(&callInstance<R, jvalue *, &JNINativeInterface::Call##T##MethodA>)); \
    t.CallNonvirtual##T##Method = reinterpret_cast<decltype(t.CallNonvirtual##T##Method)>(VA_STUB(&callNonvirtual<R, jvalue *, &JNINativeInterface::CallNonvirtual##T##MethodA>)); \
    t.CallNonvirtual##T##MethodV = reinterpret_cast<decltype(t.CallNonvirtual##T##MethodV)>(FWD_STUB(&callNonvirtual<R, jvalue *, &JNINativeInterface::CallNonvirtual##T##MethodA>)); \
    t.CallStatic##T##Method = reinterpret_cast<decltype(t.CallStatic##T##Method)>(VA_STUB(&callStatic<R, jvalue *, &JNINativeInterface::CallStatic##T##MethodA>)); \
    t.CallStatic##T##MethodV = reinterpret_cast<decltype(t.CallStatic##T##MethodV)>(FWD_STUB(&callStatic<R, jvalue *, &JNINativeInterface::CallStatic##T##MethodA>));

void wrapTable(JNINativeInterface &t) {
#include "win32_jni_slots.inc"
    t.RegisterNatives = reinterpret_cast<decltype(t.RegisterNatives)>(FWD_STUB(&envRegisterNatives));
    t.GetJavaVM = reinterpret_cast<decltype(t.GetJavaVM)>(FWD_STUB(&envGetJavaVM));
    t.NewObject = reinterpret_cast<decltype(t.NewObject)>(VA_STUB(&callStatic<jobject, jvalue *, &JNINativeInterface::NewObjectA>));
    t.NewObjectV = reinterpret_cast<decltype(t.NewObjectV)>(FWD_STUB(&callStatic<jobject, jvalue *, &JNINativeInterface::NewObjectA>));
    CALL_FAMILY(Object, jobject)
    CALL_FAMILY(Boolean, jboolean)
    CALL_FAMILY(Byte, jbyte)
    CALL_FAMILY(Char, jchar)
    CALL_FAMILY(Short, jshort)
    CALL_FAMILY(Int, jint)
    CALL_FAMILY(Long, jlong)
    CALL_FAMILY(Float, jfloat)
    CALL_FAMILY(Double, jdouble)
    CALL_FAMILY(Void, void)
}

}

JNIEnv *wrapEnv(JNIEnv *real) {
    if (real == nullptr)
        return nullptr;
    std::lock_guard<std::mutex> lock(wrapMutex);
    auto it = envs.find(real);
    if (it != envs.end())
        return &it->second->env;
    auto w = std::unique_ptr<WinEnv>(new WinEnv());
    w->table = *real->functions;
    wrapTable(w->table);
    w->env.functions = &w->table;
    w->real = real;
    JNIEnv *ret = &w->env;
    envReverse[ret] = real;
    envs[real] = std::move(w);
    return ret;
}

JNIEnv *unwrapEnv(JNIEnv *wrapped) {
    std::lock_guard<std::mutex> lock(wrapMutex);
    auto it = envReverse.find(wrapped);
    return it == envReverse.end() ? wrapped : it->second;
}

JavaVM *wrapVm(JavaVM *real) {
    if (real == nullptr)
        return nullptr;
    std::lock_guard<std::mutex> lock(wrapMutex);
    auto it = vms.find(real);
    if (it != vms.end())
        return &it->second->vm;
    auto w = std::unique_ptr<WinVm>(new WinVm());
    w->table = *real->functions;
    w->table.DestroyJavaVM = reinterpret_cast<decltype(w->table.DestroyJavaVM)>(FWD_STUB(&vmDestroy));
    w->table.AttachCurrentThread = reinterpret_cast<decltype(w->table.AttachCurrentThread)>(FWD_STUB(&vmAttach));
    w->table.DetachCurrentThread = reinterpret_cast<decltype(w->table.DetachCurrentThread)>(FWD_STUB(&vmDetach));
    w->table.GetEnv = reinterpret_cast<decltype(w->table.GetEnv)>(FWD_STUB(&vmGetEnv));
    w->table.AttachCurrentThreadAsDaemon = reinterpret_cast<decltype(w->table.AttachCurrentThreadAsDaemon)>(FWD_STUB(&vmAttachDaemon));
    w->vm.functions = &w->table;
    w->real = real;
    JavaVM *ret = &w->vm;
    vms[real] = std::move(w);
    return ret;
}

jint callJniOnLoad(void *fn, JavaVM *realVm) {
    SysvArgs a;
    a.pushGp(reinterpret_cast<uint64_t>(wrapVm(realVm)));
    a.pushGp(0);
    return static_cast<jint>(callSysvInt(fn, a));
}

namespace {

void *pendingOnLoad = nullptr;
void *pendingOnUnload = nullptr;

jint onLoadTrampoline(JavaVM *vm, void *) {
    return callJniOnLoad(pendingOnLoad, vm);
}

void onUnloadTrampoline(JavaVM *vm, void *) {
    SysvArgs a;
    a.pushGp(reinterpret_cast<uint64_t>(wrapVm(vm)));
    a.pushGp(0);
    callSysvInt(pendingOnUnload, a);
}

}

void *wrapNativeMethod(void *fn, const char *signature) {
    if (fn == nullptr || signature == nullptr)
        return fn;
    auto ctx = std::unique_ptr<NativeCtx>(new NativeCtx{fn, std::string(), 'V'});
    if (!parseNativeSignature(signature, ctx->kinds, ctx->ret))
        return fn;
    void *stub = makeNativeStub(ctx.get());
    if (stub == nullptr)
        return fn;
    std::lock_guard<std::mutex> lock(wrapMutex);
    nativeContexts.push_back(std::move(ctx));
    return stub;
}

void *wrapJniSymbol(const char *name, void *sym) {
    if (name == nullptr || sym == nullptr)
        return sym;
    if (std::strncmp(name, "JNI_OnLoad", 10) == 0) {
        pendingOnLoad = sym;
        return reinterpret_cast<void *>(&onLoadTrampoline);
    }
    if (std::strncmp(name, "JNI_OnUnload", 12) == 0) {
        pendingOnUnload = sym;
        return reinterpret_cast<void *>(&onUnloadTrampoline);
    }
    return sym;
}

}
