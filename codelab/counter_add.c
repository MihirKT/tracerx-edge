/* counter_add N: send N to counterd with MsgSend() and print the new total. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/neutrino.h>
#include <unistd.h>
#include "counter_msg.h"

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: %s N\n", argv[0]); return 2; }

    int coid = open("/dev/counter", O_RDWR); /* on QNX this fd IS a connection id */
    if (coid == -1) { perror("open /dev/counter"); return 1; }

    counter_add_t msg = { .type = COUNTER_ADD, .amount = atoi(argv[1]) };
    counter_add_reply_t reply;
    if (MsgSend(coid, &msg, sizeof msg, &reply, sizeof reply) == -1) {
        perror("MsgSend");
        return 1;
    }
    printf("total: %lld\n", (long long)reply.total);
    close(coid);
    return 0;
}
