CC = gcc
CFLAGS = -Wall -pthread

all: client naming_server storage_server

client: client.c
	$(CC) $(CFLAGS) -o client client.c

naming_server: naming_server.c
	$(CC) $(CFLAGS) -o naming_server naming_server.c

storage_server: storage_server.c
	$(CC) $(CFLAGS) -o storage_server storage_server.c

clean:
	rm -f client naming_server storage_server ns ss storage_server.log naming_server.log
