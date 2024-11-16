#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <errno.h>
#include <assert.h>

#define BUFFER_SIZE 1024

typedef struct {
    int sockfd;
    struct sockaddr_in server_addr;
} Client;

void error(const char *msg) {
    perror(msg);
    exit(1);
}

Client* create_client(const char *ip, int port) {
    Client *client = (Client *)malloc(sizeof(Client));
    if (client == NULL) {
        error("Failed to allocate memory for client");
    }

    client->sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (client->sockfd < 0) {
        error("Failed to create socket");
    }

    memset(&client->server_addr, 0, sizeof(client->server_addr));
    client->server_addr.sin_family = AF_INET;
    client->server_addr.sin_port = htons(port);

    if (inet_pton(AF_INET, ip, &client->server_addr.sin_addr) <= 0) {
        error("Invalid IP address");
    }

    if (connect(client->sockfd, (struct sockaddr *)&client->server_addr, sizeof(client->server_addr)) < 0) {
        error("Failed to connect to server");
    }

    return client;
}

void destroy_client(Client *client) {
    close(client->sockfd);
    free(client);
}

void send_request(Client *client, const char *request) {
    if (send(client->sockfd, request, strlen(request), 0) < 0) {
        error("Failed to send request");
    }
}

void receive_response(Client *client) {
    char buffer[BUFFER_SIZE];
    int bytes_received;

    while ((bytes_received = recv(client->sockfd, buffer, BUFFER_SIZE - 1, 0)) > 0) {
        buffer[bytes_received] = '\0';
        printf("%s", buffer);
    }

    if (bytes_received < 0) {
        error("Failed to receive response");
    }
}

void read_file(Client *client, const char *path) {
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "READ %s", path);
    send_request(client, request);
    receive_response(client);
}

void write_file(Client *client, const char *path, const char *data) {
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "WRITE %s %s", path, data);
    send_request(client, request);
    receive_response(client);
}

void delete_file(Client *client, const char *path) {
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "DELETE %s", path);
    send_request(client, request);
    receive_response(client);
}

void stream_audio(Client *client, const char *path) {
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "STREAM %s", path);
    send_request(client, request);
    receive_response(client);
}

void test_create_client() {
    Client *client = create_client("127.0.0.1", 8080);
    assert(client != NULL);
    destroy_client(client);
}

void test_read_file() {
    Client *client = create_client("127.0.0.1", 8080);
    read_file(client, "/path/to/file.txt");
    destroy_client(client);
}

void test_write_file() {
    Client *client = create_client("127.0.0.1", 8080);
    write_file(client, "/path/to/file.txt", "Hello, World!");
    destroy_client(client);
}

void test_delete_file() {
    Client *client = create_client("127.0.0.1", 8080);
    delete_file(client, "/path/to/file.txt");
    destroy_client(client);
}

void test_stream_audio() {
    Client *client = create_client("127.0.0.1", 8080);
    stream_audio(client, "/path/to/audio.mp3");
    destroy_client(client);
}

int main() {
    test_create_client();
    test_read_file();
    test_write_file();
    test_delete_file();
    test_stream_audio();

    printf("All tests passed.\n");

    return 0;
}
