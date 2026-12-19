#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <libc_shim_abi.h>

namespace win32libz {

struct AndroidZStream {
    const uint8_t *next_in;
    uint32_t avail_in;
    uint64_t total_in;
    uint8_t *next_out;
    uint32_t avail_out;
    uint64_t total_out;
    const char *msg;
    void *state;
    void *zalloc;
    void *zfree;
    void *opaque;
    int32_t data_type;
    uint64_t adler;
    uint64_t reserved;
};

static_assert(sizeof(AndroidZStream) == 112, "Android x86_64 z_stream layout");
static_assert(offsetof(AndroidZStream, total_in) == 16, "Android x86_64 z_stream layout");
static_assert(offsetof(AndroidZStream, msg) == 48, "Android x86_64 z_stream layout");
static_assert(offsetof(AndroidZStream, data_type) == 88, "Android x86_64 z_stream layout");

int SHIM_MS_ABI deflateInit_(AndroidZStream *s, int level, const char *version, int size);
int SHIM_MS_ABI deflateInit2_(AndroidZStream *s, int level, int method, int windowBits, int memLevel, int strategy, const char *version, int size);
int SHIM_MS_ABI deflate(AndroidZStream *s, int flush);
int SHIM_MS_ABI deflateEnd(AndroidZStream *s);
int SHIM_MS_ABI inflateInit_(AndroidZStream *s, const char *version, int size);
int SHIM_MS_ABI inflateInit2_(AndroidZStream *s, int windowBits, const char *version, int size);
int SHIM_MS_ABI inflate(AndroidZStream *s, int flush);
int SHIM_MS_ABI inflateEnd(AndroidZStream *s);
uint64_t SHIM_MS_ABI compressBound(uint64_t sourceLen);
uint64_t SHIM_MS_ABI crc32(uint64_t crc, const uint8_t *buf, uint32_t len);

std::unordered_map<std::string, void *> symbols();

}
