#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <errno.h>
#include <assert.h>
#include <pthread.h>

#define BUFFER_SIZE 1024

typedef struct {
    int sockfd;
    struct sockaddr_in server_addr;
    char accessible_paths[BUFFER_SIZE];
} StorageServer;

void error(const char *msg) {
    perror(msg);
    exit(1);
}

StorageServer* create_storage_server(const char *ip, int nm_port, int client_port, const char *accessible_paths) {
    StorageServer *ss = (StorageServer *)malloc(sizeof(StorageServer));
    if (ss == NULL) {
        error("Failed to allocate memory for storage server");
    }

    ss->sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (ss->sockfd < 0) {
        error("Failed to create socket");
    }

    memset(&ss->server_addr, 0, sizeof(ss->server_addr));
    ss->server_addr.sin_family = AF_INET;
    ss->server_addr.sin_port = htons(nm_port);

    if (inet_pton(AF_INET, ip, &ss->server_addr.sin_addr) <= 0) {
        error("Invalid IP address");
    }

    if (connect(ss->sockfd, (struct sockaddr *)&ss->server_addr, sizeof(ss->server_addr)) < 0) {
        error("Failed to connect to naming server");
    }

    strncpy(ss->accessible_paths, accessible_paths, BUFFER_SIZE);

    return ss;
}

void destroy_storage_server(StorageServer *ss) {
    close(ss->sockfd);
    free(ss);
}

void register_with_naming_server(StorageServer *ss, const char *ip, int nm_port, int client_port) {
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, "REGISTER %s %d %d %s", ip, nm_port, client_port, ss->accessible_paths);
    if (send(ss->sockfd, buffer, strlen(buffer), 0) < 0) {
        error("Failed to send registration details");
    }
}

void handle_client_request(StorageServer *ss, int client_sockfd) {
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(client_sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive request");
    }
    buffer[bytes_received] = '\0';

    // Process the request (e.g., READ, WRITE, DELETE, STREAM)
    // For simplicity, we assume the request is in the format "COMMAND path"
    char command[BUFFER_SIZE];
    char path[BUFFER_SIZE];
    sscanf(buffer, "%s %s", command, path);

    if (strcmp(command, "READ") == 0) {
        // Handle READ command
    } else if (strcmp(command, "WRITE") == 0) {
        // Handle WRITE command
    } else if (strcmp(command, "DELETE") == 0) {
        // Handle DELETE command
    } else if (strcmp(command, "STREAM") == 0) {
        // Handle STREAM command
    } else {
        snprintf(buffer, BUFFER_SIZE, "Unknown command: %s", command);
        send(client_sockfd, buffer, strlen(buffer), 0);
    }

    close(client_sockfd);
}

void* client_handler(void *arg) {
    int client_sockfd = *(int *)arg;
    free(arg);

    StorageServer *ss = (StorageServer *)arg;
    handle_client_request(ss, client_sockfd);

    return NULL;
}

void start_storage_server(StorageServer *ss, int client_port) {
    int client_sockfd;
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);

    int server_sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_sockfd < 0) {
        error("Failed to create socket");
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(client_port);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(server_sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        error("Failed to bind socket");
    }

    if (listen(server_sockfd, 5) < 0) {
        error("Failed to listen on socket");
    }

    while (1) {
        client_sockfd = accept(server_sockfd, (struct sockaddr *)&client_addr, &client_len);
        if (client_sockfd < 0) {
            error("Failed to accept client connection");
        }

        pthread_t thread;
        int *client_sockfd_ptr = (int *)malloc(sizeof(int));
        if (client_sockfd_ptr == NULL) {
            error("Failed to allocate memory for client socket");
        }
        *client_sockfd_ptr = client_sockfd;

        if (pthread_create(&thread, NULL, client_handler, client_sockfd_ptr) != 0) {
            error("Failed to create thread");
        }

        pthread_detach(thread);
    }

    close(server_sockfd);
}

void test_create_storage_server() {
    StorageServer *ss = create_storage_server("127.0.0.1", 8080, 8081, "/path/to/files");
    assert(ss != NULL);
    destroy_storage_server(ss);
}

void test_register_with_naming_server() {
    StorageServer *ss = create_storage_server("127.0.0.1", 8080, 8081, "/path/to/files");
    register_with_naming_server(ss, "127.0.0.1", 8080, 8081);
    destroy_storage_server(ss);
}

void test_handle_client_request() {
    StorageServer *ss = create_storage_server("127.0.0.1", 8080, 8081, "/path/to/files");

    int client_sockfd[2];
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);

    client_sockfd[0] = socket(AF_INET, SOCK_STREAM, 0);
    if (client_sockfd[0] < 0) {
        error("Failed to create socket");
    }

    memset(&client_addr, 0, sizeof(client_addr));
    client_addr.sin_family = AF_INET;
    client_addr.sin_port = htons(8081);
    client_addr.sin_addr.s_addr = INADDR_ANY;

    if (connect(client_sockfd[0], (struct sockaddr *)&client_addr, client_len) < 0) {
        error("Failed to connect to storage server");
    }

    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "READ /path/to/files");
    send(client_sockfd[0], request, strlen(request), 0);

    char response[BUFFER_SIZE];
    int bytes_received = recv(client_sockfd[0], response, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive response");
    }
    response[bytes_received] = '\0';

    assert(strstr(response, "Unknown command: READ") != NULL);

    close(client_sockfd[0]);
    destroy_storage_server(ss);
}

int main() {
    test_create_storage_server();
    test_register_with_naming_server();
    test_handle_client_request();

    printf("All tests passed.\n");

    return 0;
}
