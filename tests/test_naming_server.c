#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <errno.h>
#include <assert.h>
#include <pthread.h>

#define BUFFER_SIZE 1024
#define MAX_STORAGE_SERVERS 100

typedef struct {
    char ip[INET_ADDRSTRLEN];
    int nm_port;
    int client_port;
    char accessible_paths[BUFFER_SIZE];
} StorageServerInfo;

typedef struct {
    int sockfd;
    struct sockaddr_in server_addr;
    StorageServerInfo storage_servers[MAX_STORAGE_SERVERS];
    int storage_server_count;
    pthread_mutex_t lock;
} NamingServer;

void error(const char *msg) {
    perror(msg);
    exit(1);
}

NamingServer* create_naming_server(int port) {
    NamingServer *ns = (NamingServer *)malloc(sizeof(NamingServer));
    if (ns == NULL) {
        error("Failed to allocate memory for naming server");
    }

    ns->sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (ns->sockfd < 0) {
        error("Failed to create socket");
    }

    memset(&ns->server_addr, 0, sizeof(ns->server_addr));
    ns->server_addr.sin_family = AF_INET;
    ns->server_addr.sin_port = htons(port);
    ns->server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(ns->sockfd, (struct sockaddr *)&ns->server_addr, sizeof(ns->server_addr)) < 0) {
        error("Failed to bind socket");
    }

    if (listen(ns->sockfd, 5) < 0) {
        error("Failed to listen on socket");
    }

    ns->storage_server_count = 0;
    pthread_mutex_init(&ns->lock, NULL);

    return ns;
}

void destroy_naming_server(NamingServer *ns) {
    close(ns->sockfd);
    pthread_mutex_destroy(&ns->lock);
    free(ns);
}

void register_storage_server(NamingServer *ns, const char *ip, int nm_port, int client_port, const char *accessible_paths) {
    pthread_mutex_lock(&ns->lock);

    if (ns->storage_server_count >= MAX_STORAGE_SERVERS) {
        fprintf(stderr, "Maximum number of storage servers reached\n");
        pthread_mutex_unlock(&ns->lock);
        return;
    }

    StorageServerInfo *ssi = &ns->storage_servers[ns->storage_server_count++];
    strncpy(ssi->ip, ip, INET_ADDRSTRLEN);
    ssi->nm_port = nm_port;
    ssi->client_port = client_port;
    strncpy(ssi->accessible_paths, accessible_paths, BUFFER_SIZE);

    pthread_mutex_unlock(&ns->lock);
}

void handle_client_request(NamingServer *ns, int client_sockfd) {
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
        // Find the storage server that has the file
        pthread_mutex_lock(&ns->lock);
        for (int i = 0; i < ns->storage_server_count; i++) {
            if (strstr(ns->storage_servers[i].accessible_paths, path) != NULL) {
                snprintf(buffer, BUFFER_SIZE, "IP: %s Port: %d", ns->storage_servers[i].ip, ns->storage_servers[i].client_port);
                send(client_sockfd, buffer, strlen(buffer), 0);
                break;
            }
        }
        pthread_mutex_unlock(&ns->lock);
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

    NamingServer *ns = (NamingServer *)arg;
    handle_client_request(ns, client_sockfd);

    return NULL;
}

void start_naming_server(NamingServer *ns) {
    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int *client_sockfd = (int *)malloc(sizeof(int));
        if (client_sockfd == NULL) {
            error("Failed to allocate memory for client socket");
        }

        *client_sockfd = accept(ns->sockfd, (struct sockaddr *)&client_addr, &client_len);
        if (*client_sockfd < 0) {
            error("Failed to accept client connection");
        }

        pthread_t thread;
        if (pthread_create(&thread, NULL, client_handler, client_sockfd) != 0) {
            error("Failed to create thread");
        }

        pthread_detach(thread);
    }
}

void test_create_naming_server() {
    NamingServer *ns = create_naming_server(8080);
    assert(ns != NULL);
    destroy_naming_server(ns);
}

void test_register_storage_server() {
    NamingServer *ns = create_naming_server(8080);
    register_storage_server(ns, "127.0.0.1", 8081, 8082, "/path/to/files");
    assert(ns->storage_server_count == 1);
    destroy_naming_server(ns);
}

void test_handle_client_request() {
    NamingServer *ns = create_naming_server(8080);
    register_storage_server(ns, "127.0.0.1", 8081, 8082, "/path/to/files");

    int client_sockfd[2];
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);

    client_sockfd[0] = socket(AF_INET, SOCK_STREAM, 0);
    if (client_sockfd[0] < 0) {
        error("Failed to create socket");
    }

    memset(&client_addr, 0, sizeof(client_addr));
    client_addr.sin_family = AF_INET;
    client_addr.sin_port = htons(8080);
    client_addr.sin_addr.s_addr = INADDR_ANY;

    if (connect(client_sockfd[0], (struct sockaddr *)&client_addr, client_len) < 0) {
        error("Failed to connect to naming server");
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

    assert(strstr(response, "IP: 127.0.0.1 Port: 8082") != NULL);

    close(client_sockfd[0]);
    destroy_naming_server(ns);
}

int main() {
    test_create_naming_server();
    test_register_storage_server();
    test_handle_client_request();

    printf("All tests passed.\n");

    return 0;
}
