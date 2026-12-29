/* Stackless continuations shared by the retrace API and synchronous test calls.
 * Labels are local to a function. Dispatch is explicit at its entry so waits
 * inside a nested switch resume the correct switch, including its break. */
#ifndef DAVE_SEQUENCE_H
#define DAVE_SEQUENCE_H
#define SEQ_WAIT_VALUE(id, value) do { \
    out->retraces++; \
    if (g->seq.stepping) { s->pc = id; g->seq.yielded = 1; return value; } \
    resume_##id:; \
} while (0)
#define SEQ_WAIT(id) SEQ_WAIT_VALUE(id, )
#define SEQ_CALL_VALUE(id, call, value) do { \
    resume_##id: s->pc = id; call; \
    if (g->seq.yielded) return value; \
} while (0)
#define SEQ_CALL(id, call) SEQ_CALL_VALUE(id, call, )
/* Blocking BIOS reads and WaitSound consume elapsed time but do not call WaitVBL. */
#define SEQ_IDLE(id) do { \
    out->idle_retraces++; \
    if (g->seq.stepping) { s->pc = id; g->seq.yielded = 1; return; } \
    resume_##id:; \
} while (0)
#define SEQ_DONE_VALUE(value) do { s->pc = 0; return value; } while (0)
#define SEQ_DONE() SEQ_DONE_VALUE( )
#endif
