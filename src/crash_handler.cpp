#include <mcpelauncher/crash_handler.h>

#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <csignal>
#include <cxxabi.h>
#include <chrono>
#ifdef _WIN32
#include <windows.h>
#include <atomic>
#else
#include <execinfo.h>
#endif
#include <mcpelauncher/linker.h>
#include <thread>
#include <mcpelauncher/patch_utils.h>


bool CrashHandler::hasCrashed = false;

#ifdef _WIN32
static void printLinkerFrame(int i, void* addr) {
    Dl_info symInfo;
    if (addr && linker::dladdr(addr, &symInfo)) {
        char* demangled = nullptr;
        if (symInfo.dli_sname) {
            int status = 0;
            demangled = abi::__cxa_demangle(symInfo.dli_sname, nullptr, nullptr, &status);
        }
        printf("# %i LINKER %s+0x%llx in %s+0x%llx [%p]\n", i, demangled ? demangled : (symInfo.dli_sname ? symInfo.dli_sname : "?"),
               (unsigned long long) ((size_t) addr - (size_t) symInfo.dli_saddr), symInfo.dli_fname ? symInfo.dli_fname : "?",
               (unsigned long long) ((size_t) addr - (size_t) symInfo.dli_fbase), addr);
        free(demangled);
    }
}

void CrashHandler::dumpAndExit(int code, void** sp, void* rip) {
    if (hasCrashed)
        return;
    hasCrashed = true;

    std::thread([code]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        printf("Backtrace or dumping stack hung up, aborting\n");
        printf("Exit code %d\n", code);
        fflush(stdout);
        _Exit(code);
    }).detach();

    printf("Crash at %p\n", rip);
    printLinkerFrame(0, rip);
    printf("Dumping stack...\n");
    void** top = (void**) ((NT_TIB*) NtCurrentTeb())->StackBase;
    for (int i = 0; i < 1000 && sp != nullptr && sp < top; i++, sp++)
        printLinkerFrame(i, *sp);
    printf("program failed with exception or signal: %d\n", code);
    fflush(stdout);
    _Exit(code);
}

void CrashHandler::crtSignal(int sig) {
    printf("Signal %i received\n", sig);
    void* marker = nullptr;
    dumpAndExit(sig, &marker, nullptr);
}

long CrashHandler::unhandledFilter(void* p) {
    auto ep = (EXCEPTION_POINTERS*) p;
    printf("Exception 0x%08lx at %p\n", (unsigned long) ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
    dumpAndExit((int) ep->ExceptionRecord->ExceptionCode, (void**) ep->ContextRecord->Rsp, (void*) ep->ContextRecord->Rip);
    return EXCEPTION_CONTINUE_SEARCH;
}

static void* patchedFsPrefix[256];
static std::atomic<int> patchedFsPrefixCount{0};

long CrashHandler::vectoredFilter(void* p) {
    auto ep = (EXCEPTION_POINTERS*) p;
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    unsigned char* ip = (unsigned char*) ep->ContextRecord->Rip;
    if (code == EXCEPTION_BREAKPOINT) {
        if (ip != nullptr && *ip == 0xCC) {
            ep->ContextRecord->Rip += 1;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (code == EXCEPTION_ACCESS_VIOLATION && ip != nullptr) {
        if (*ip == 0x64) {
            DWORD old;
            if (!VirtualProtect(ip, 1, PAGE_EXECUTE_READWRITE, &old))
                return EXCEPTION_CONTINUE_SEARCH;
            *ip = 0x65;
            VirtualProtect(ip, 1, old, &old);
            FlushInstructionCache(GetCurrentProcess(), ip, 1);
            int n = patchedFsPrefixCount.fetch_add(1);
            if (n < 256)
                patchedFsPrefix[n] = ip;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        if (*ip == 0x65) {
            int n = patchedFsPrefixCount.load();
            for (int i = 0; i < n && i < 256; i++)
                if (patchedFsPrefix[i] == ip)
                    return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void CrashHandler::registerCrashHandler() {
    AddVectoredExceptionHandler(1, (PVECTORED_EXCEPTION_HANDLER) vectoredFilter);
    SetUnhandledExceptionFilter((LPTOP_LEVEL_EXCEPTION_FILTER) unhandledFilter);
    signal(SIGSEGV, crtSignal);
    signal(SIGABRT, crtSignal);
    signal(SIGFPE, crtSignal);
    signal(SIGILL, crtSignal);
}
#else
void CrashHandler::handleSignal(int signal, void *aptr) {
    printf("Signal %i received\n", signal);

    struct sigaction act;
    act.sa_handler = nullptr;
    sigemptyset(&act.sa_mask);
    act.sa_flags = 0;
    sigaction(SIGSEGV, &act, 0);
    sigaction(SIGABRT, &act, 0);
    sigaction(SIGFPE, &act, 0);
    sigaction(SIGBUS, &act, 0);
    sigaction(SIGILL, &act, 0);

    if (hasCrashed)
        return;
    hasCrashed = true;

    // Workaround against application freeze while dumping stacktrace
    // stop app from bouncing more than one sec. on crash macOS x86_64
    std::thread([signal](){
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        printf("Backtrace or dumping stack hung up, aborting\n");
        printf("Signal Number %d\n", signal);
        fflush(stdout);
        _Exit(signal);
    }).detach();

#if defined(__x86_64__) && defined(__APPLE__)
    // called by more detailed signalhandler with correct stack address
    void** ptr = (void**)aptr;
#else
    void** ptr = &aptr;
#endif
    void *array[25];
    int count = backtrace(array, 25);
    char **symbols = backtrace_symbols(array, count);
    char *nameBuf = (char*) malloc(256);
    size_t nameBufLen = 256;
    printf("Backtrace elements: %i\n", count);
    for (int i = 0; i < count; i++) {
        if (symbols[i] == nullptr) {
            printf("# %i unk [%4p]\n", i, array[i]);
            continue;
        }
        if (symbols[i][0] == '[') { // unknown symbol
            Dl_info symInfo;
            if (linker::dladdr(array[i], &symInfo)) {
                int status = 0;
                nameBuf = abi::__cxa_demangle(symInfo.dli_sname, nameBuf, &nameBufLen, &status);
                printf("# %i LINKER %s+%p in %s+0x%4p [0x%4p]\n", i, nameBuf, (void *) ((size_t) array[i] - (size_t) symInfo.dli_saddr), symInfo.dli_fname, (void *) ((size_t) array[i] - (size_t) symInfo.dli_fbase), array[i]);
                continue;
            }
        }
        printf("# %i %s\n", i, symbols[i]);
    }
    printf("Dumping stack...\n");
    for (int i = 0; i < 1000; i++) {
        void* pptr = *ptr;
        Dl_info symInfo;
        if (pptr && linker::dladdr(pptr, &symInfo)) {
            int status = 0;
            nameBuf = abi::__cxa_demangle(symInfo.dli_sname, nameBuf, &nameBufLen, &status);
            printf("# %i LINKER %s+%p in %s+%4p [%4p]\n", i, nameBuf, (void *) ((size_t) pptr - (size_t) symInfo.dli_saddr), symInfo.dli_fname, (void *) ((size_t) pptr - (size_t) symInfo.dli_fbase), pptr);
        }
        ptr++;
    }
    printf("program failed with unix signal number: %d\n", signal);
    fflush(stdout);
    _Exit(signal);
}

void CrashHandler::handle_fault(int sig, void *si, void *ucp) {
#ifdef __APPLE__
    ucontext_t *uc = (ucontext_t*)ucp;
#ifdef __aarch64__
    unsigned char *p = (unsigned char *)uc->uc_mcontext->__ss.__pc;

    // Known crash pattern on arm64 26.70 just before loading screen
    // This is caused by encrypted random bytes in static data segment
    // CAUSE B8 0A 40 F9                   ldr    x24, [x21, #0x10]
    // ....
    // PC    16 23 42 A9                   ldp    x22, x8, [x24, #0x20]
    auto result = PatchUtils::patternSearch("?? 0A 40 F9", (size_t)p - 40, 40);
    if(result && PatchUtils::patternSearch("?? ?? 42 A9", (size_t)p, 4)) {
        auto instr = *(uint32_t*)result;
        // Extract Rn (bits [9:5]) -> e.g., 21 for x21
        uint8_t base_reg_num = (instr >> 5) & 0x1F;
        if (base_reg_num <= 30) {
            auto val = (void*)uc->uc_mcontext->__ss.__x[base_reg_num];
            memset(val, 0, 64);
            uc->uc_mcontext->__ss.__pc = (uintptr_t)result;
            return;
        }
    }

    handleSignal(sig, (void**)uc->uc_stack.ss_sp);
#elif defined(__x86_64__)
    unsigned char *p = (unsigned char *)uc->uc_mcontext->__ss.__rip;
    if (p && *p == 0x64) {
        *p = 0x65;
    } else if (p && *p == 0x65) {
    } else {
        handleSignal(sig, (void**)uc->uc_stack.ss_sp);
    }
#endif
#endif
}

void CrashHandler::registerCrashHandler() {
    struct sigaction act;
    sigemptyset(&act.sa_mask);
#if (defined(__x86_64__) || defined(__aarch64__)) && defined(__APPLE__)
    act.sa_sigaction = (void (*)(int, __siginfo *, void *)) handle_fault;
    act.sa_flags = SA_SIGINFO;
#else
    act.sa_handler = (void (*)(int)) handleSignal;
    act.sa_flags = 0;
#endif
    sigaction(SIGSEGV, &act, 0);
    sigaction(SIGABRT, &act, 0);
    sigaction(SIGFPE, &act, 0);
    sigaction(SIGBUS, &act, 0);
    sigaction(SIGILL, &act, 0);
    
    // Ignore SIGTRAP of 1.16.100.51++
    // ToDo find all debugbreaks
    {
        struct sigaction act;
        sigemptyset(&act.sa_mask);
        act.sa_handler = SIG_IGN;
        act.sa_flags = 0;
        sigaction(SIGTRAP, &act, 0);
        // Android app processes ignore SIGPIPE; the game sends without MSG_NOSIGNAL
        // and macOS can return EPIPE even for unconnected UDP sockets
        sigaction(SIGPIPE, &act, 0);
#if defined(__APPLE__)
        // Try to ignore this for macOS 10.12 and older and Minecraft 1.16.230+
        // macOS 12.3 bug reports, crash with sigsys
        sigaction(SIGSYS, &act, 0);
#endif
    }
}
#endif
