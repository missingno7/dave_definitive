/* Labels are local to a function. Dispatch is explicit at its entry so waits
 * inside a nested switch resume the correct switch, including its break. */
#ifndef DAVE_SEQUENCE_H
#define DAVE_SEQUENCE_H
#define SEQ_WAIT(id) do { \
    out->retraces++; \
    s->pc = id; g->seq.yielded = 1; return; \
    resume_##id:; \
} while (0)
#define SEQ_CALL(id, call) do { \
    resume_##id: s->pc = id; call; \
    if (g->seq.yielded) return; \
} while (0)
/* Blocking BIOS reads and WaitSound consume elapsed time but do not call WaitVBL. */
#define SEQ_IDLE(id) do { \
    out->idle_retraces++; \
    s->pc = id; g->seq.yielded = 1; return; \
    resume_##id:; \
} while (0)
#define SEQ_DONE() do { s->pc = 0; return; } while (0)
#endif
