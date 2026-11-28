
#ifndef Q4_TRACE_H
#define Q4_TRACE_H

#ifndef __ASSEMBLER__

#ifdef __cplusplus
extern "C" {
#endif

/* Application-defined trace functions */
void Q4_TraceBlocked(const void *task);
void Q4_TraceReady(const void *task);
void Q4_TraceMutexWait(const void *queue);

#ifdef __cplusplus
}
#endif

/* Task enters a software delay */
#define traceTASK_DELAY() \
    Q4_TraceBlocked((const void *)pxCurrentTCB)

/* Task blocks while acquiring a synchronization object */
#define traceBLOCKING_ON_QUEUE_RECEIVE(queue) \
    Q4_TraceMutexWait((const void *)(queue))

/* Task has been returned to a Ready list */
#define tracePOST_MOVED_TASK_TO_READY_STATE(task) \
    Q4_TraceReady((const void *)(task))

#endif

#endif
