/* Offline only: no Hypervisor headers/library, VM images or firmware. */
#define _DARWIN_C_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <sys/wait.h>
#include "../tools/hvf_host.h"

struct fixture { int live, calls, invalid; };
static void kick(void *arg)
{
    struct fixture *f = arg;
    if (!__atomic_load_n(&f->live, __ATOMIC_ACQUIRE))
        __atomic_add_fetch(&f->invalid, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&f->calls, 1, __ATOMIC_RELEASE);
}

static void test_lifecycle(void)
{
    struct hvf_worker w = HVF_WORKER_INIT;
    struct fixture f = {0};
    assert(hvf_worker_stop(&w) == 0); /* partial setup: no worker started */
    assert(hvf_worker_start(&w, 0, kick, &f) == EINVAL);
    assert(hvf_worker_start(&w, 100, NULL, &f) == EINVAL);
    assert(f.calls == 0);
    for (int i = 0; i < 100; i++) {
        __atomic_store_n(&f.live, 1, __ATOMIC_RELEASE); /* publish valid vCPU */
        int before = __atomic_load_n(&f.calls, __ATOMIC_ACQUIRE);
        assert(hvf_worker_start(&w, 100, kick, &f) == 0);
        assert(hvf_worker_start(&w, 100, kick, &f) == EBUSY);
        while (__atomic_load_n(&f.calls, __ATOMIC_ACQUIRE) == before) usleep(100);
        assert(hvf_worker_stop(&w) == 0);
        __atomic_store_n(&f.live, 0, __ATOMIC_RELEASE); /* destroy only after join */
        int after = __atomic_load_n(&f.calls, __ATOMIC_ACQUIRE);
        usleep(300);
        assert(__atomic_load_n(&f.calls, __ATOMIC_ACQUIRE) == after);
        assert(hvf_worker_stop(&w) == 0);
    }
    assert(f.invalid == 0);
    pthread_cond_destroy(&w.cond);
    pthread_mutex_destroy(&w.mutex);
}

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t entered = PTHREAD_COND_INITIALIZER;
static int in_callback, released, completed;
static void held_callback(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&gate);
    in_callback = 1;
    pthread_cond_broadcast(&entered);
    while (!released) pthread_cond_wait(&entered, &gate);
    completed = 1;
    pthread_mutex_unlock(&gate);
}
static void *release_callback(void *arg)
{
    (void)arg;
    usleep(20000);
    pthread_mutex_lock(&gate);
    released = 1;
    pthread_cond_broadcast(&entered);
    pthread_mutex_unlock(&gate);
    return NULL;
}
static void test_inflight_stop(void)
{
    struct hvf_worker w = HVF_WORKER_INIT;
    assert(hvf_worker_start(&w, 100, held_callback, NULL) == 0);
    pthread_mutex_lock(&gate);
    while (!in_callback) pthread_cond_wait(&entered, &gate);
    pthread_mutex_unlock(&gate);
    pthread_t release;
    assert(pthread_create(&release, NULL, release_callback, NULL) == 0);
    assert(hvf_worker_stop(&w) == 0); /* must wait for in-flight kick */
    assert(completed);
    pthread_join(release, NULL);
    pthread_cond_destroy(&w.cond);
    pthread_mutex_destroy(&w.mutex);
}

static void test_locks(const char *dir)
{
    char path[1024], link[1024];
    assert(snprintf(path,sizeof path,"%s/lock",dir) < (int)sizeof path);
    assert(snprintf(link,sizeof link,"%s/link",dir) < (int)sizeof link);
    int fd = hvf_lock_open(path, 1, 0);
    assert(fd >= 0);
    assert(fcntl(fd,F_GETFD) & FD_CLOEXEC);
    pid_t child = fork(); assert(child >= 0);
    if (!child) {
        close(fd);
        int other = hvf_lock_open(path, 0, 0);
        _exit(other < 0 && (errno == EWOULDBLOCK || errno == EAGAIN) ? 0 : 1);
    }
    int status; assert(waitpid(child,&status,0) == child);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    close(fd);
    fd = hvf_lock_open(path, 0, 0); assert(fd >= 0); close(fd);
    assert(symlink(path,link) == 0);
    assert(hvf_lock_open(link,0,0) < 0);
    assert(hvf_lock_open(dir,0,0) < 0);
    unlink(link); unlink(path);
}
int main(int argc,char **argv)
{
    assert(argc == 2); alarm(15);
    test_lifecycle();
    test_inflight_stop();
    test_locks(argv[1]);
    puts("PASS: lifecycle 100 cycles, partial setup, invalid/double start, in-flight stop/join, locks");
    return 0;
}
