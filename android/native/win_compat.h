#ifndef BOF_WIN_COMPAT_H
#define BOF_WIN_COMPAT_H

/* O pouco da API do Windows que src/bof_ap.c usa mesmo sem o cliente Archipelago (avisos na tela). */
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

typedef pthread_mutex_t CRITICAL_SECTION;
#define InitializeCriticalSection(m) pthread_mutex_init((m), NULL)
#define EnterCriticalSection(m) pthread_mutex_lock(m)
#define LeaveCriticalSection(m) pthread_mutex_unlock(m)
#define GetCurrentProcessId() getpid()

static inline uint64_t GetTickCount64(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

/* volatile: o compilador não pode descartar a limpeza da senha */
static inline void SecureZeroMemory(void *p, size_t n)
{
    volatile unsigned char *b = p;
    while (n--) *b++ = 0;
}

#endif
