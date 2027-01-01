#include "FifoMutex.h"

#ifndef CONFIG_AW_VIDEO_KERNEL_ENC

int FifoMutexInit(FifoMutex *m)
{
    int ret;

    memset(m, 0, sizeof(*m));
    ret = pthread_mutex_init(&m->mutex, NULL);
    if (ret)
        return ret;

    ret = pthread_cond_init(&m->cond, NULL);
    if (ret) {
        pthread_mutex_destroy(&m->mutex);
        return ret;
    }

    return 0;
}

int FifoMutexDestroy(FifoMutex *m)
{
    int ret_mutex = pthread_mutex_destroy(&m->mutex);
    int ret_cond  = pthread_cond_destroy(&m->cond);

    return ret_mutex ? ret_mutex : ret_cond;
}

int FifoMutexLock(FifoMutex *m)
{
    pthread_mutex_lock(&m->mutex);
    uint64_t my_ticket = m->next_ticket++;
    while (my_ticket != m->now_serving)
        pthread_cond_wait(&m->cond, &m->mutex);
    pthread_mutex_unlock(&m->mutex);
    return 0;
}

int FifoMutexUnlock(FifoMutex *m)
{
    pthread_mutex_lock(&m->mutex);
    m->now_serving++;
    pthread_cond_broadcast(&m->cond);
    pthread_mutex_unlock(&m->mutex);
    return 0;
}

#endif/* !CONFIG_AW_VIDEO_KERNEL_ENC */

