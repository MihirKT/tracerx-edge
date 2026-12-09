/* syncd: store-and-forward the outbox to TraceRx (POST /edge/events/).
 * Key comes from TRACERX_DEVICE_KEY (never argv: argv is visible in `pidin`/`ps`).
 * Progress is the committed byte offset in OUTBOX.offset; it only advances
 * after the server answers 200, so a dropped network just means a retry. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <curl/curl.h>
#include "outbox.h"

#define MAX_EVENTS 200
#define BODY_CAP (MAX_EVENTS * 256)
#define PERIOD_S 5

static size_t discard(void *p, size_t s, size_t n, void *u) { (void)p; (void)u; return s * n; }

int main(int argc, char **argv)
{
    if (argc < 3 || argc > 4 || (argc == 4 && strcmp(argv[3], "--once"))) {
        fprintf(stderr, "usage: TRACERX_DEVICE_KEY=trx_... %s URL OUTBOX [--once]\n"
                        "  URL e.g. http://10.0.0.5:8000/edge/events/\n", argv[0]);
        return 2;
    }
    const char *key = getenv("TRACERX_DEVICE_KEY");
    if (!key || !*key) { fprintf(stderr, "syncd: TRACERX_DEVICE_KEY not set\n"); return 2; }
    const char *url = argv[1], *outbox = argv[2];
    int once = argc == 4;

    char state[512], auth[256];
    snprintf(state, sizeof state, "%s.offset", outbox);
    snprintf(auth, sizeof auth, "Authorization: Device %s", key);

    curl_global_init(CURL_GLOBAL_DEFAULT);
    CURL *c = curl_easy_init();
    if (!c) { fprintf(stderr, "syncd: curl init failed\n"); return 1; }
    struct curl_slist *hdr = curl_slist_append(NULL, "Content-Type: application/json");
    hdr = curl_slist_append(hdr, auth);
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, hdr);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, discard);

    static char body[BODY_CAP];
    int rc = 0;
    for (;;) {
        long off, next;
        if (offset_load(state, &off)) { fprintf(stderr, "syncd: bad %s\n", state); return 1; }
        int n = outbox_batch(outbox, off, MAX_EVENTS, body, sizeof body, &next);
        if (n < 0) { fprintf(stderr, "syncd: cannot read %s\n", outbox); rc = 1; }
        else if (n == 0 && next != off) offset_save(state, next); /* only junk lines: step past */
        else if (n > 0) {
            curl_easy_setopt(c, CURLOPT_POSTFIELDS, body);
            CURLcode res = curl_easy_perform(c);
            long code = 0;
            curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
            if (res == CURLE_OK && code == 200) {
                if (offset_save(state, next)) { perror(state); return 1; }
                printf("{\"type\":\"sync\",\"sent\":%d,\"offset\":%ld}\n", n, next);
                fflush(stdout);
                rc = 0;
                if (n == MAX_EVENTS) continue; /* backlog: send the next batch now */
            } else {
                /* 400 means a line the server rejects: it will repeat until fixed, by design
                 * (dropping regulated events silently is worse than a stuck, loud sync). */
                fprintf(stderr, "syncd: upload failed (%s, HTTP %ld), will retry\n",
                        res == CURLE_OK ? "ok" : curl_easy_strerror(res), code);
                rc = 1;
            }
        }
        if (once) break;
        sleep(PERIOD_S);
    }
    curl_slist_free_all(hdr);
    curl_easy_cleanup(c);
    curl_global_cleanup();
    return rc;
}
