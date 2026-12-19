#include "win32_libz.h"

#include <zlib.h>
#include <memory>
#include <mutex>

namespace win32libz {

namespace {

std::mutex streamsMutex;
std::unordered_map<AndroidZStream *, std::unique_ptr<z_stream>> streams;

z_stream *createStream(AndroidZStream *a) {
    std::lock_guard<std::mutex> lock(streamsMutex);
    auto &p = streams[a];
    p.reset(new z_stream());
    return p.get();
}

z_stream *findStream(AndroidZStream *a) {
    std::lock_guard<std::mutex> lock(streamsMutex);
    auto it = streams.find(a);
    return it == streams.end() ? nullptr : it->second.get();
}

void dropStream(AndroidZStream *a) {
    std::lock_guard<std::mutex> lock(streamsMutex);
    streams.erase(a);
}

void load(const AndroidZStream *a, z_stream *z) {
    z->next_in = const_cast<Bytef *>(a->next_in);
    z->avail_in = a->avail_in;
    z->next_out = a->next_out;
    z->avail_out = a->avail_out;
}

void store(const z_stream *z, AndroidZStream *a, uint32_t inBefore, uint32_t outBefore) {
    a->total_in += (uint64_t) (inBefore - z->avail_in);
    a->total_out += (uint64_t) (outBefore - z->avail_out);
    a->next_in = z->next_in;
    a->avail_in = z->avail_in;
    a->next_out = z->next_out;
    a->avail_out = z->avail_out;
    a->msg = z->msg;
    a->data_type = z->data_type;
    a->adler = z->adler;
}

bool customAllocator(const AndroidZStream *a) {
    return a->zalloc != nullptr || a->zfree != nullptr;
}

template <typename F>
int initStream(AndroidZStream *a, F init) {
    if (a == nullptr || customAllocator(a))
        return Z_STREAM_ERROR;
    z_stream *z = createStream(a);
    int r = init(z);
    a->total_in = 0;
    a->total_out = 0;
    if (r != Z_OK) {
        a->msg = z->msg;
        dropStream(a);
        return r;
    }
    a->msg = nullptr;
    a->state = nullptr;
    a->data_type = Z_UNKNOWN;
    a->adler = 0;
    return r;
}

template <typename F>
int runStream(AndroidZStream *a, F fn) {
    if (a == nullptr)
        return Z_STREAM_ERROR;
    z_stream *z = findStream(a);
    if (z == nullptr)
        return Z_STREAM_ERROR;
    uint32_t inBefore = a->avail_in;
    uint32_t outBefore = a->avail_out;
    load(a, z);
    int r = fn(z);
    store(z, a, inBefore, outBefore);
    return r;
}

template <typename F>
int endStream(AndroidZStream *a, F fn) {
    if (a == nullptr)
        return Z_STREAM_ERROR;
    z_stream *z = findStream(a);
    if (z == nullptr)
        return Z_STREAM_ERROR;
    int r = fn(z);
    dropStream(a);
    return r;
}

}

int SHIM_MS_ABI deflateInit_(AndroidZStream *s, int level, const char *, int) {
    return initStream(s, [&](z_stream *z) { return ::deflateInit_(z, level, ZLIB_VERSION, (int) sizeof(z_stream)); });
}

int SHIM_MS_ABI deflateInit2_(AndroidZStream *s, int level, int method, int windowBits, int memLevel, int strategy, const char *, int) {
    return initStream(s, [&](z_stream *z) { return ::deflateInit2_(z, level, method, windowBits, memLevel, strategy, ZLIB_VERSION, (int) sizeof(z_stream)); });
}

int SHIM_MS_ABI deflate(AndroidZStream *s, int flush) {
    return runStream(s, [&](z_stream *z) { return ::deflate(z, flush); });
}

int SHIM_MS_ABI deflateEnd(AndroidZStream *s) {
    return endStream(s, [](z_stream *z) { return ::deflateEnd(z); });
}

int SHIM_MS_ABI inflateInit_(AndroidZStream *s, const char *, int) {
    return initStream(s, [&](z_stream *z) { return ::inflateInit_(z, ZLIB_VERSION, (int) sizeof(z_stream)); });
}

int SHIM_MS_ABI inflateInit2_(AndroidZStream *s, int windowBits, const char *, int) {
    return initStream(s, [&](z_stream *z) { return ::inflateInit2_(z, windowBits, ZLIB_VERSION, (int) sizeof(z_stream)); });
}

int SHIM_MS_ABI inflate(AndroidZStream *s, int flush) {
    return runStream(s, [&](z_stream *z) { return ::inflate(z, flush); });
}

int SHIM_MS_ABI inflateEnd(AndroidZStream *s) {
    return endStream(s, [](z_stream *z) { return ::inflateEnd(z); });
}

uint64_t SHIM_MS_ABI compressBound(uint64_t n) {
    return n + (n >> 12) + (n >> 14) + (n >> 25) + 13;
}

uint64_t SHIM_MS_ABI crc32(uint64_t crc, const uint8_t *buf, uint32_t len) {
    return (uint64_t) ::crc32((uLong) crc, buf, (uInt) len);
}

#ifndef WIN32LIBZ_NO_SYMBOLS
std::unordered_map<std::string, void *> symbols() {
    namespace abi = shim::abi;
    return {
        {"deflateInit_", abi::wrap_fwd(&deflateInit_)},
        {"deflateInit2_", abi::wrap_fwd(&deflateInit2_)},
        {"deflate", abi::wrap_fwd(&deflate)},
        {"deflateEnd", abi::wrap_fwd(&deflateEnd)},
        {"inflateInit_", abi::wrap_fwd(&inflateInit_)},
        {"inflateInit2_", abi::wrap_fwd(&inflateInit2_)},
        {"inflate", abi::wrap_fwd(&inflate)},
        {"inflateEnd", abi::wrap_fwd(&inflateEnd)},
        {"compressBound", abi::wrap_fwd(&compressBound)},
        {"crc32", abi::wrap_fwd(&crc32)},
    };
}
#endif

}
