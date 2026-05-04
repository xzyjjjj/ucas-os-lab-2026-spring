#ifndef __PTHREAD_H__
#define __PTHREAD_H__

typedef int pthread_t;

static inline int pthread_create(pthread_t *thread,
                                 void (*start_routine)(void *),
                                 void *arg)
{
    (void)start_routine;
    (void)arg;
    if (thread != 0) {
        *thread = 0;
    }
    return 0;
}

static inline int pthread_join(pthread_t thread)
{
    (void)thread;
    return 0;
}

#endif
