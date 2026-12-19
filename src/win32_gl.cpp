#include <mcpelauncher/win32_gl.h>

#include <cstring>
#include <memory>
#include <mutex>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace win32gl {

namespace {

struct SigEntry {
    const char *name;
    const char *sig;
};

const SigEntry kSigs[] = {
#include "win32_gl_sigs.inc"
};

std::mutex ctxMutex;
std::vector<std::unique_ptr<GlCtx>> contexts;

template <typename T> T conv(uint64_t bits) {
    if constexpr (std::is_same_v<T, double>) {
        double d;
        std::memcpy(&d, &bits, sizeof(d));
        return d;
    } else {
        return bits;
    }
}

template <unsigned M, typename R> R invokeMs(void *fn, const uint64_t *a, const uint64_t *st) {
    using T0 = std::conditional_t<(M & 1) != 0, double, uint64_t>;
    using T1 = std::conditional_t<(M & 2) != 0, double, uint64_t>;
    using T2 = std::conditional_t<(M & 4) != 0, double, uint64_t>;
    using T3 = std::conditional_t<(M & 8) != 0, double, uint64_t>;
    using F = R(SHIM_MS_ABI *)(T0, T1, T2, T3, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
    return reinterpret_cast<F>(fn)(conv<T0>(a[0]), conv<T1>(a[1]), conv<T2>(a[2]), conv<T3>(a[3]), st[0], st[1], st[2], st[3], st[4], st[5], st[6], st[7]);
}

template <typename R, unsigned... Ms> R selectMs(unsigned mask, void *fn, const uint64_t *a, const uint64_t *st, std::integer_sequence<unsigned, Ms...>) {
    R result{};
    bool done = ((mask == Ms ? (result = invokeMs<Ms, R>(fn, a, st), true) : false) || ...);
    (void) done;
    return result;
}

}

const char *signatureFor(const char *name) {
    static const std::unordered_map<std::string, const char *> table = [] {
        std::unordered_map<std::string, const char *> t;
        for (auto &e : kSigs)
            t[e.name] = e.sig;
        return t;
    }();
    auto it = table.find(name);
    return it == table.end() ? nullptr : it->second;
}

void SHIM_MS_ABI glDispatch(shim::abi::stub_ctx *c, void *rp) {
    auto *ctx = static_cast<GlCtx *>(c->target);
    auto *r = static_cast<shim::abi::sysv_regs *>(rp);
    uint64_t a[4] = {};
    uint64_t st[8] = {};
    unsigned mask = 0;
    int gp = 0, fp = 0, sst = 0;
    size_t n = ctx->sig.size() - 1;
    for (size_t i = 0; i < n; i++) {
        bool isFp = ctx->sig[i + 1] == 'F' || ctx->sig[i + 1] == 'D';
        uint64_t bits;
        if (isFp)
            bits = fp < 8 ? r->fp[fp++] : r->stack[sst++];
        else
            bits = gp < 6 ? r->gp[gp++] : r->stack[sst++];
        if (i < 4) {
            a[i] = bits;
            if (isFp)
                mask |= 1u << i;
        } else if (i - 4 < 8) {
            st[i - 4] = bits;
        }
    }
    using Masks = std::make_integer_sequence<unsigned, 16>;
    char ret = ctx->sig[0];
    if (ret == 'F' || ret == 'D') {
        double d = selectMs<double>(mask, ctx->fn, a, st, Masks{});
        uint64_t bits;
        std::memcpy(&bits, &d, sizeof(bits));
        r->ret_fp = ret == 'F' ? (bits & 0xffffffffull) : bits;
    } else if (ret == 'V') {
        selectMs<uint64_t>(mask, ctx->fn, a, st, Masks{});
    } else {
        r->ret_gp = selectMs<uint64_t>(mask, ctx->fn, a, st, Masks{});
    }
}

void *wrapFunction(void *hostFn, const char *signature) {
    if (hostFn == nullptr || signature == nullptr || signature[0] == '\0' || std::strlen(signature) > 13)
        return nullptr;
    auto ctx = std::unique_ptr<GlCtx>(new GlCtx{hostFn, signature});
    GlCtx *raw = ctx.get();
    {
        std::lock_guard<std::mutex> lock(ctxMutex);
        contexts.push_back(std::move(ctx));
    }
#ifdef WIN32GL_IDENTITY
    return raw;
#else
    auto *sc = new shim::abi::stub_ctx{&glDispatch, raw};
    return shim::abi::make_stub(false, sc);
#endif
}

}
