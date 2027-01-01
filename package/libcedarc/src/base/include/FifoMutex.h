#ifndef FIFO_MUTEX_H
#define FIFO_MUTEX_H

#ifdef CONFIG_AW_VIDEO_KERNEL_ENC
#include <linux/mutex.h>
#include <linux/wait.h>
#include <linux/sched.h>
#include <linux/types.h>

typedef struct {
	struct mutex	mutex;
	wait_queue_head_t waitq;
	uint64_t	next_ticket;
	uint64_t	now_serving;
} FifoMutex;

#define FIFO_MUTEX_INITIALIZER(name) { \
	.mutex = __MUTEX_INITIALIZER(name.mutex), \
	.waitq = __WAIT_QUEUE_HEAD_INITIALIZER(name.waitq), \
	.next_ticket = 0, \
	.now_serving = 0 \
}

#define DEF_STATIC_FIFO_MUTEX(name) static FifoMutex name = FIFO_MUTEX_INITIALIZER(name)

static inline int FifoMutexInit(FifoMutex *m)
{
	mutex_init(&m->mutex);
	init_waitqueue_head(&m->waitq);
	m->next_ticket = 0;
	m->now_serving = 0;
	return 0;
}

static inline int FifoMutexDestroy(FifoMutex *m)
{
	mutex_destroy(&m->mutex);
	return 0;
}

static inline int FifoMutexLock(FifoMutex *m)
{
	mutex_lock(&m->mutex);
	uint64_t my_ticket = m->next_ticket++;
	while (my_ticket != m->now_serving) {
		DEFINE_WAIT(wait);
		prepare_to_wait(&m->waitq, &wait, TASK_UNINTERRUPTIBLE);
		mutex_unlock(&m->mutex);
		schedule();
		mutex_lock(&m->mutex);
		finish_wait(&m->waitq, &wait);
	}
	mutex_unlock(&m->mutex);
	return 0;
}

static inline int FifoMutexUnlock(FifoMutex *m)
{
	mutex_lock(&m->mutex);
	m->now_serving++;
	wake_up_all(&m->waitq);
	mutex_unlock(&m->mutex);
	return 0;
}

#else/* !CONFIG_VIDEO_RT_MEDIA */

#include <pthread.h>
#include <stdint.h>
#include <string.h>

typedef struct {
	pthread_mutex_t	 mutex;
	pthread_cond_t	 cond;
	uint64_t	 next_ticket;
	uint64_t	 now_serving;
} FifoMutex;

#define FIFO_MUTEX_INITIALIZER { \
	PTHREAD_MUTEX_INITIALIZER, \
	PTHREAD_COND_INITIALIZER, \
	0, 0 \
}

#define DEF_STATIC_FIFO_MUTEX(name) static FifoMutex name = FIFO_MUTEX_INITIALIZER

int FifoMutexInit(FifoMutex *m);
int FifoMutexDestroy(FifoMutex *m);
int FifoMutexLock(FifoMutex *m);
int FifoMutexUnlock(FifoMutex *m);

#endif/* CONFIG_AW_VIDEO_KERNEL_ENC */

#endif/* FIFO_MUTEX_H */
