#ifndef __PTHREAD_H__
#define __PTHREAD_H__

typedef int pthread_t;

int pthread_create(pthread_t *thread,
                   void (*start_routine)(void *),
                   void *arg);

int pthread_join(pthread_t thread);

#endif
