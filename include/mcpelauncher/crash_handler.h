#pragma once

class CrashHandler {

private:
    static bool hasCrashed;

    static void handleSignal(int signal, void* aptr);
    static void handle_fault(int sig, void *si, void *ucp);
#ifdef _WIN32
    static void dumpAndExit(int code, void** sp, void* rip);
    static void crtSignal(int sig);
    static long __stdcall unhandledFilter(void* exceptionPointers);
    static long __stdcall vectoredFilter(void* exceptionPointers);
#endif
public:
    static void registerCrashHandler();

};