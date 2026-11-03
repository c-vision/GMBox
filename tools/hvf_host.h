/* Host-only coordination. No Hypervisor calls; also used by offline tests. */
#ifndef GMBOX_HVF_HOST_H
#define GMBOX_HVF_HOST_H
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/file.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

struct hvf_worker {
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    pthread_t thread;
    int started, stopping;
    unsigned interval_us;
    void (*tick)(void *);
    void *arg;
};
#define HVF_WORKER_INIT { .mutex = PTHREAD_MUTEX_INITIALIZER, \
                          .cond = PTHREAD_COND_INITIALIZER }

static void *hvf_worker_run(void *arg)
{
    struct hvf_worker *w = arg;
    pthread_mutex_lock(&w->mutex);
    while (!w->stopping) {
        struct timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_nsec += (long)w->interval_us * 1000;
        until.tv_sec += until.tv_nsec / 1000000000L;
        until.tv_nsec %= 1000000000L;
        int r = pthread_cond_timedwait(&w->cond, &w->mutex, &until);
        /* Keep the lock across the callback: stop cannot race a final kick. */
        if (!w->stopping && r == ETIMEDOUT)
            w->tick(w->arg);
        else if (r && r != ETIMEDOUT)
            w->stopping = 1;
    }
    pthread_mutex_unlock(&w->mutex);
    return NULL;
}

/* Start/stop belong to the vCPU owner, never to the callback. */
static int hvf_worker_start(struct hvf_worker *w, unsigned us,
                            void (*tick)(void *), void *arg)
{
    if (!tick || !us || us > 1000000)
        return EINVAL;
    pthread_mutex_lock(&w->mutex);
    if (w->started) {
        pthread_mutex_unlock(&w->mutex);
        return EBUSY;
    }
    w->stopping = 0;
    w->interval_us = us;
    w->tick = tick;
    w->arg = arg;
    int r = pthread_create(&w->thread, NULL, hvf_worker_run, w);
    if (!r)
        w->started = 1;
    pthread_mutex_unlock(&w->mutex);
    return r;
}

static int hvf_worker_stop(struct hvf_worker *w)
{
    pthread_mutex_lock(&w->mutex);
    int started = w->started;
    w->stopping = 1;
    pthread_cond_broadcast(&w->cond);
    pthread_mutex_unlock(&w->mutex);
    if (!started)
        return 0;
    int r = pthread_join(w->thread, NULL);
    if (!r)
        w->started = 0;
    return r;
}

/* The caller keeps the descriptor open until all VM users have stopped.
 * Never unlink a lock file: another process may be holding its inode. */
static int hvf_lock_open(const char *path, int create, int readonly)
{
    int flags = readonly ? O_RDONLY : O_RDWR;
    int fd = open(path, flags | O_NOFOLLOW | (create ? O_CREAT : 0), 0600);
    if (fd < 0)
        return -1;
    struct stat st;
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        errno = EINVAL;
        return -1;
    }
    if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0 || flock(fd, LOCK_EX | LOCK_NB) < 0) {
        int saved = errno;
        close(fd);
        errno = saved;
        return -1;
    }
    return fd;
}
#endif
