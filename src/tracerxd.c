/* tracerxd: QNX resource manager for /dev/tracerx.
 * - scand/tempd open /dev/tracerx and MsgSend() events (message_attach handler)
 * - `cat /dev/tracerx` returns a live status snapshot (io_read handler)
 * QNX only; needs root (path-space attach). */
#define _QNX_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#include "trx_msg.h"
#include "verify.h"

#define NSTATUS (V_BADCODE + 1)

static struct {
    unsigned counts[NSTATUS];
    unsigned total, excursions;
    int have_temp, alarm;
    double temp_c;
    char last[64];
} st;

static resmgr_connect_funcs_t connect_funcs;
static resmgr_io_funcs_t io_funcs;
static iofunc_attr_t attr;
static char snap[512]; /* static: reply iov points here after io_read returns */

static int render(void)
{
    char temp[32];
    if (st.have_temp) snprintf(temp, sizeof temp, "%.2f C", st.temp_c);
    else snprintf(temp, sizeof temp, "n/a");
    return snprintf(snap, sizeof snap,
        "TraceRx Edge\n"
        "temp:       %s  alarm %s  excursions %u\n"
        "scans:      total %u  valid %u  duplicate %u  expired %u  recalled %u  unknown %u  badcode %u\n"
        "last scan:  %s\n",
        temp, st.alarm ? "ON" : "OFF", st.excursions,
        st.total, st.counts[V_VALID], st.counts[V_DUPLICATE], st.counts[V_EXPIRED],
        st.counts[V_RECALLED], st.counts[V_UNKNOWN], st.counts[V_BADCODE],
        st.last[0] ? st.last : "none");
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *vocb)
{
    iofunc_ocb_t *ocb = vocb;
    int rc = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (rc != EOK) return rc;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;

    if (ocb->offset == 0) render(); /* fresh snapshot per open/read-from-start */
    size_t len = strlen(snap);
    if ((size_t)ocb->offset >= len) {
        _IO_SET_READ_NBYTES(ctp, 0);
        return _RESMGR_NPARTS(0);
    }
    size_t n = len - (size_t)ocb->offset;
    if (n > msg->i.nbytes) n = msg->i.nbytes;
    _IO_SET_READ_NBYTES(ctp, n);
    SETIOV(ctp->iov, snap + ocb->offset, n);
    ocb->offset += n;
    return _RESMGR_NPARTS(1);
}

static int on_msg(message_context_t *ctp, int code, unsigned flags, void *handle)
{
    (void)flags; (void)handle;
    size_t len = ctp->info.msglen;

    if (code == TRX_MSG_SCAN && len >= sizeof(trx_scan_msg_t)) {
        trx_scan_msg_t *m = (trx_scan_msg_t *)ctp->msg;
        if (m->status >= NSTATUS) { MsgError(ctp->rcvid, EINVAL); return 0; }
        m->gtin[sizeof m->gtin - 1] = '\0';     /* client data: force termination */
        m->serial[sizeof m->serial - 1] = '\0';
        st.counts[m->status]++;
        st.total++;
        snprintf(st.last, sizeof st.last, "%s %s %s",
                 vstatus_name((vstatus_t)m->status), m->gtin, m->serial);
    } else if (code == TRX_MSG_TEMP && len >= sizeof(trx_temp_msg_t)) {
        trx_temp_msg_t *m = (trx_temp_msg_t *)ctp->msg;
        if (m->alarm && !st.alarm) st.excursions++;
        st.alarm = m->alarm != 0;
        st.temp_c = m->c;
        st.have_temp = 1;
    } else {
        MsgError(ctp->rcvid, EINVAL);
        return 0;
    }
    MsgReply(ctp->rcvid, EOK, NULL, 0);
    return 0;
}

int main(void)
{
    dispatch_t *dpp = dispatch_create();
    if (!dpp) { perror("dispatch_create"); return 1; }

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = io_read;
    iofunc_attr_init(&attr, S_IFNAM | 0666, NULL, NULL);

    if (resmgr_attach(dpp, &rattr, "/dev/tracerx", _FTYPE_ANY, 0,
                      &connect_funcs, &io_funcs, &attr) == -1) {
        perror("resmgr_attach /dev/tracerx (run as root)");
        return 1;
    }
    if (message_attach(dpp, NULL, TRX_MSG_SCAN, TRX_MSG_TEMP, on_msg, NULL) == -1) {
        perror("message_attach");
        return 1;
    }

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (!ctp) { perror("dispatch_context_alloc"); return 1; }
    fprintf(stderr, "tracerxd: serving /dev/tracerx\n");
    for (;;) {
        if (!(ctp = dispatch_block(ctp))) { perror("dispatch_block"); return 1; }
        dispatch_handler(ctp);
    }
}
