#pragma once

#include <string>
#include <libc_shim_abi.h>

namespace win32gl {

struct GlCtx {
    void *fn;
    std::string sig;
};

const char *signatureFor(const char *name);
void *wrapFunction(void *hostFn, const char *signature);
void SHIM_MS_ABI glDispatch(shim::abi::stub_ctx *c, void *rp);

}
