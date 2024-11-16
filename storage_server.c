#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <errno.h>
#include <pthread.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>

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

int main(int argc, char *argv[]) {
    if (argc != 5) {
        fprintf(stderr, "Usage: %s <NM_IP> <NM_PORT> <CLIENT_PORT> <ACCESSIBLE_PATHS>\n", argv[0]);
        exit(1);
    }

    const char *ip = argv[1];
    int nm_port = atoi(argv[2]);
    int client_port = atoi(argv[3]);
    const char *accessible_paths = argv[4];

    StorageServer *ss = create_storage_server(ip, nm_port, client_port, accessible_paths);
    register_with_naming_server(ss, ip, nm_port, client_port);
    start_storage_server(ss, client_port);

    destroy_storage_server(ss);

    return 0;
}
