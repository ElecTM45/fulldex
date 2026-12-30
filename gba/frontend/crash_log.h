// The log on disk as it's written, and a last line on it when the program dies: what faulted, where, and who called it.
// What's in memory is gone by then. The one before is kept (fulldex-log-anterior.txt) and goes into SAVE LOG's.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#if defined(__ANDROID__) || defined(__linux__)
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <unwind.h>
#endif

namespace gbaw
{

namespace CrashLog
{

inline int& Fd() { static int fd = -1; return fd; }
inline size_t& Written() { static size_t n = 0; return n; }

#if defined(__ANDROID__) || defined(__linux__)

inline void Put(const char* s) { if (write(Fd(), s, strlen(s)) < 0) return; }
inline void PutNumber(uint64_t v, unsigned base)
{
    char t[24];
    int n = sizeof t - 1;
    t[n] = 0;
    do { t[--n] = "0123456789abcdef"[v % base]; v /= base; } while (v && n > 0);
    Put(t + n);
}

// "libmain.so+1234ab": the address in its own file, for addr2line on the build kept with the symbols.
inline void PutPlace(uintptr_t pc)
{
    Dl_info d{};
    if (dladdr((void*)pc, &d) && d.dli_fname)
    {
        const char* name = strrchr(d.dli_fname, '/');
        Put(name ? name + 1 : d.dli_fname);
        Put("+");
        PutNumber(pc - (uintptr_t)d.dli_fbase, 16);
    }
    else PutNumber(pc, 16);
}

inline struct sigaction* Old() { static struct sigaction old[5]; return old; }
inline const int* Signals() { static const int s[5] = { SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL }; return s; }

inline _Unwind_Reason_Code Frame(struct _Unwind_Context* c, void* n)
{
    const uintptr_t pc = _Unwind_GetIP(c);
    if (!pc) return _URC_NO_REASON;
    Put("  ");
    PutPlace(pc);
    Put("\n");
    return ++*(int*)n < 40 ? _URC_NO_REASON : _URC_END_OF_STACK;
}

inline void OnFault(int sig, siginfo_t* info, void*)
{
    static volatile sig_atomic_t once = 0;
    if (!once)
    {
        once = 1;
        Put("CIERRE senal ");
        PutNumber((unsigned)sig, 10);
        Put(" codigo ");
        PutNumber((unsigned)info->si_code & 0xFF, 10);
        if (sig == SIGSEGV || sig == SIGBUS)
        {
            Put(" direccion ");
            PutNumber((uint64_t)(uintptr_t)info->si_addr, 16);
        }
        Put("\n");
        int n = 0;
        _Unwind_Backtrace(Frame, &n);
        fsync(Fd());
    }
    // On to the system's own report: the fault happens again with the handler that was there before.
    for (int i = 0; i < 5; i++)
        if (Signals()[i] == sig) sigaction(sig, &Old()[i], nullptr);
    if (info->si_code <= 0) raise(sig);   // (sent, not run into: it wouldn't come again by itself)
}

inline void Open(const std::string& folder)
{
    if (Fd() >= 0) return;
    const std::string now = folder + "/fulldex-log-actual.txt", before = folder + "/fulldex-log-anterior.txt";
    rename(now.c_str(), before.c_str());
    Fd() = open(now.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (Fd() < 0) return;
    int n = 40;   // (the unwinder loaded now, not in a handler)
    _Unwind_Backtrace(Frame, &n);
    if (ftruncate(Fd(), 0) || lseek(Fd(), 0, SEEK_SET)) {}
    struct sigaction sa{};
    sa.sa_sigaction = OnFault;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (int i = 0; i < 5; i++) sigaction(Signals()[i], &sa, &Old()[i]);
}

inline void Line(const char* text)
{
    if (Fd() < 0 || Written() > 4000000) return;   // (some five hours)
    const std::string t = std::string(text) + "\n";
    Written() += t.size();
    if (write(Fd(), t.data(), t.size()) < 0) return;
}

#else
inline void Open(const std::string&) {}
inline void Line(const char*) {}
#endif

// The program's memory, in MB (0: not known).
inline long Memory()
{
    long all = 0, here = 0;
    if (FILE* f = fopen("/proc/self/statm", "r"))
    {
        if (fscanf(f, "%ld %ld", &all, &here) != 2) here = 0;
        fclose(f);
    }
    return here * 4 / 1024;
}

// The end of the session before this one, "" if none.
inline std::string Before(const std::string& folder)
{
    FILE* f = fopen((folder + "/fulldex-log-anterior.txt").c_str(), "rb");
    if (!f) return "";
    fseek(f, 0, SEEK_END);
    const long size = ftell(f), from = size > 24000 ? size - 24000 : 0;
    fseek(f, from, SEEK_SET);
    std::string t((size_t)(size - from), 0);
    t.resize(fread(&t[0], 1, t.size(), f));
    fclose(f);
    if (from) t.erase(0, t.find('\n') + 1);
    return t;
}

} // namespace CrashLog

} // namespace gbaw
