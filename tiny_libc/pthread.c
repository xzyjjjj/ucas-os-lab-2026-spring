#include <pthread.h>
#include <syscall.h>
#include <unistd.h>

static long pthread_syscall(long sysno,
                            long arg0,
                            long arg1,
                            long arg2,
                            long arg3,
                            long arg4)
{
    register long a0 asm("a0") = arg0;
    register long a1 asm("a1") = arg1;
    register long a2 asm("a2") = arg2;
    register long a3 asm("a3") = arg3;
    register long a4 asm("a4") = arg4;
    register long a7 asm("a7") = sysno;

    asm volatile("ecall"
                 : "+r"(a0), "+r"(a1), "+r"(a2), "+r"(a3), "+r"(a4), "+r"(a7)
                 :
                 : "memory", "a5", "a6");

    return a0;
}

static void pthread_trampoline(void (*start_routine)(void *), void *arg)
{
    start_routine(arg);
    sys_exit();

    while (1) {
        sys_yield();
    }
}

int pthread_create(pthread_t *thread,
                   void (*start_routine)(void *),
                   void *arg)
{
    int tid = pthread_syscall(SYSCALL_THREAD_CREATE,
                              (long)pthread_trampoline,
                              (long)start_routine,
                              (long)arg,
                              0,
                              0);

    if (thread != 0) {
        *thread = tid;
    }

    return tid < 0 ? -1 : 0;
}

int pthread_join(pthread_t thread)
{
    return pthread_syscall(SYSCALL_THREAD_JOIN,
                           thread,
                           0,
                           0,
                           0,
                           0);
}
