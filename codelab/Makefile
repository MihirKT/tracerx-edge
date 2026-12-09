CC     = qcc -Vgcc_ntox86_64
CFLAGS = -Wall -Wextra -O2

all: counterd counter_add

counterd: counterd.c counter_msg.h
	$(CC) $(CFLAGS) -o $@ counterd.c

counter_add: counter_add.c counter_msg.h
	$(CC) $(CFLAGS) -o $@ counter_add.c

clean:
	rm -f counterd counter_add
