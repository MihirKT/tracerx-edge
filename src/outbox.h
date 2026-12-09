#ifndef OUTBOX_H
#define OUTBOX_H

#include <stddef.h>

/* Build an upload batch from the outbox (JSON lines written by scand/tempd).
 * Reads complete lines from byte `offset`, at most `max_events`, into
 * body = {"events":[{"seq":<line offset>, ...line fields}, ...]}.
 * seq = the line's byte offset, so the server can de-duplicate resends.
 * Returns events in body (0 = nothing new), -1 on I/O error.
 * *next = offset just past the last line consumed (commit it after a 200). */
int outbox_batch(const char *path, long offset, int max_events,
                 char *body, size_t cap, long *next);

int offset_load(const char *path, long *off); /* missing file = 0 */
int offset_save(const char *path, long off);  /* atomic: tmp + rename */

#endif
