#include <assert.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include "../src/coldchain.h"
#include "../src/gs1.h"
#include "../src/outbox.h"
#include "../src/verify.h"

#define GTIN "09506000134352" /* GS1 example GTIN, valid check digit */

static void test_gs1(void)
{
    gs1_t g;
    /* raw scanner form; literals split so \x1d doesn't swallow the next digits */
    assert(gs1_parse("]d2" "01" GTIN "17271231" "10LOT42" "\x1d" "21SN0001", &g) == GS1_OK);
    assert(!strcmp(g.gtin, GTIN) && !strcmp(g.expiry, "271231"));
    assert(!strcmp(g.lot, "LOT42") && !strcmp(g.serial, "SN0001"));

    assert(gs1_parse("(01)" GTIN "(21)SN9(10)L1", &g) == GS1_OK);
    assert(!strcmp(g.serial, "SN9") && !strcmp(g.lot, "L1"));

    assert(gs1_parse("(01)09506000134353(21)X", &g) == GS1_ECHECK); /* bad check digit */
    assert(gs1_parse("(01)" GTIN, &g) == GS1_EPARSE);                 /* no serial */
    assert(gs1_parse("(01)" GTIN "(21)X(99)Y", &g) == GS1_EPARSE);    /* unknown AI */
    assert(gs1_parse("(01)" GTIN "(17)2712(21)X", &g) == GS1_EPARSE); /* short expiry */
    assert(gs1_parse("01095060", &g) == GS1_EPARSE);                  /* truncated */
    assert(gs1_parse("", &g) == GS1_EPARSE);
}

static void test_verify(void)
{
    gs1_t g;
    verify_reset();
    assert(!verify_add_serial(GTIN, "SN1"));
    assert(!verify_add_serial(GTIN, "SN2"));
    assert(!verify_add_serial(GTIN, "SN3"));
    assert(!verify_add_recall(GTIN, "BAD"));

    gs1_parse("(01)" GTIN "(17)271231(10)OK(21)SN1", &g);
    assert(verify_check(&g, "261209") == V_VALID);
    assert(verify_check(&g, "261209") == V_DUPLICATE);

    gs1_parse("(01)" GTIN "(17)261130(10)OK(21)SN2", &g);
    assert(verify_check(&g, "261209") == V_EXPIRED);

    gs1_parse("(01)" GTIN "(17)261200(10)OK(21)SN2", &g); /* day 00 = end of Dec */
    assert(verify_check(&g, "261209") == V_VALID);

    gs1_parse("(01)" GTIN "(10)BAD(21)SN3", &g);
    assert(verify_check(&g, "261209") == V_RECALLED);

    gs1_parse("(01)" GTIN "(21)FAKE", &g);
    assert(verify_check(&g, "261209") == V_UNKNOWN);
}

static void test_coldchain(void)
{
    coldchain_t c;
    coldchain_init(&c, 2.0, 8.0, 3);
    assert(coldchain_step(&c, 5.0) == 0);
    assert(coldchain_step(&c, 9.0) == 0);
    assert(coldchain_step(&c, 9.0) == 0);
    assert(coldchain_step(&c, 9.0) == 1 && c.alarm);
    assert(coldchain_step(&c, 9.5) == 0 && c.alarm);
    assert(coldchain_step(&c, 5.0) == 1 && !c.alarm);
    assert(coldchain_step(&c, 1.0) == 0); /* one cold spike, debounced */
    assert(coldchain_step(&c, 5.0) == 0 && !c.alarm);
}

static void test_outbox(void)
{
    char path[] = "/tmp/trx_outbox_XXXXXX";
    int fd = mkstemp(path);
    assert(fd != -1);
    FILE *f = fdopen(fd, "w");
    fputs("{\"type\":\"scan\",\"ts\":1}\n", f); /* 23 bytes, seq 0 */
    fputs("junk\n", f);                        /* skipped, not stalled on */
    fputs("{\"type\":\"temp\",\"ts\":2}\n", f); /* seq 28 */
    fputs("{\"type\":\"par", f);                /* partial: writer mid-line */
    fclose(f);

    char body[512];
    long next;
    assert(outbox_batch(path, 0, 10, body, sizeof body, &next) == 2);
    assert(!strcmp(body, "{\"events\":[{\"seq\":0,\"type\":\"scan\",\"ts\":1},"
                         "{\"seq\":28,\"type\":\"temp\",\"ts\":2}]}"));
    assert(next == 51); /* stops before the partial line */

    assert(outbox_batch(path, 0, 1, body, sizeof body, &next) == 1 && next == 23);
    assert(outbox_batch(path, 51, 10, body, sizeof body, &next) == 0 && next == 51);
    assert(outbox_batch(path, 0, 10, body, 50, &next) == 1 && next == 28); /* cap splits batch; junk stepped past */
    assert(outbox_batch("/nonexistent/x", 0, 10, body, sizeof body, &next) == 0);

    char state[600];
    snprintf(state, sizeof state, "%s.offset", path);
    long off = -1;
    assert(offset_load(state, &off) == 0 && off == 0);
    assert(offset_save(state, 51) == 0 && offset_load(state, &off) == 0 && off == 51);
    unlink(state);
    unlink(path);
}

int main(void)
{
    test_gs1();
    test_verify();
    test_coldchain();
    test_outbox();
    puts("all tests passed");
    return 0;
}
