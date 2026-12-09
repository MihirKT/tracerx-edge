/* counterd: a tiny QNX 8.0 resource manager.
 *   cat /dev/counter        -> "count: N"
 *   counter_add 5           -> MsgSend() a COUNTER_ADD message, get the new total back */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#include "counter_msg.h"

static resmgr_connect_funcs_t connect_funcs;
static resmgr_io_funcs_t io_funcs;
static iofunc_attr_t attr;
static int64_t count;
static char text[64]; /* static: the reply points here after io_read returns */

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *vocb)
{
    iofunc_ocb_t *ocb = vocb;
    int rc = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (rc != EOK) return rc;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;

    if (ocb->offset == 0)
        snprintf(text, sizeof text, "count: %lld\n", (long long)count);
    size_t len = strlen(text);
    size_t n = (size_t)ocb->offset >= len ? 0 : len - (size_t)ocb->offset;
    if (n > msg->i.nbytes) n = msg->i.nbytes;

    _IO_SET_READ_NBYTES(ctp, n);
    SETIOV(ctp->iov, text + ocb->offset, n);
    ocb->offset += n;
    return _RESMGR_NPARTS(n ? 1 : 0);
}

static int on_add(message_context_t *ctp, int code, unsigned flags, void *handle)
{
    (void)code; (void)flags; (void)handle;
    if ((size_t)ctp->info.msglen < sizeof(counter_add_t)) {
        MsgError(ctp->rcvid, EBADMSG); /* never trust the size a client sent */
        return 0;
    }
    counter_add_t *m = (counter_add_t *)ctp->msg;
    count += m->amount;
    counter_add_reply_t r = { .total = count };
    MsgReply(ctp->rcvid, EOK, &r, sizeof r);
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

    if (resmgr_attach(dpp, &rattr, "/dev/counter", _FTYPE_ANY, 0,
                      &connect_funcs, &io_funcs, &attr) == -1) {
        perror("resmgr_attach (run as root)");
        return 1;
    }
    if (message_attach(dpp, NULL, COUNTER_ADD, COUNTER_ADD, on_add, NULL) == -1) {
        perror("message_attach");
        return 1;
    }

    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (!ctp) { perror("dispatch_context_alloc"); return 1; }
    fprintf(stderr, "counterd: serving /dev/counter\n");
    for (;;) {
        if (!(ctp = dispatch_block(ctp))) { perror("dispatch_block"); return 1; }
        dispatch_handler(ctp);
    }
}
