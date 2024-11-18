#include "naming_server.h"

void error(const char *msg) {
    perror(msg);
    // Optionally log the error
    exit(1);
}
char* get_ip_address() {
    struct ifaddrs *ifaddr, *ifa;
    int family, s;
    static char ip[NI_MAXHOST];

    if (getifaddrs(&ifaddr) == -1) {
        error("Error in getifaddrs");
        exit(EXIT_FAILURE);
    }

    /* Walk through linked list of interfaces */
    for (ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == NULL)
            continue;

        family = ifa->ifa_addr->sa_family;

        /* Check for IPv4 interface, excluding loopback */
        if (family == AF_INET && !(ifa->ifa_flags & IFF_LOOPBACK)) {
            s = getnameinfo(ifa->ifa_addr, sizeof(struct sockaddr_in),
                            ip, NI_MAXHOST, NULL, 0, NI_NUMERICHOST);
            if (s != 0) {
                fprintf(stderr, "Error in getnameinfo: %s\n", gai_strerror(s));
                exit(EXIT_FAILURE);
            }
            break;  // Use the first non-loopback IPv4 address found
        }
    }

    freeifaddrs(ifaddr);

    if (*ip == '\0') {
        fprintf(stderr, "No non-loopback interface found.\n");
        exit(EXIT_FAILURE);
    }

    return ip;
}
void log_message(const char *filename, const char *message) {
    FILE *log_file = fopen(filename, "a");
    if (log_file == NULL) {
        perror("Failed to open log file");
        return;
    }
    fprintf(log_file, "%s\n", message);
    fclose(log_file);
}
char* remove_spaces(char* s) {
    int index = 0;
    while(strcmp(&s[index]," ") == 0){
        index++;
    }
    return s + index;
}

HashMap* create_hashmap(int num_buckets) {
    HashMap *map = malloc(sizeof(HashMap));
    if (map == NULL) {
        error("Failed to allocate memory for HashMap");
    }
    map->num_buckets = num_buckets;
    map->buckets = calloc(num_buckets, sizeof(HashNode *));
    if (map->buckets == NULL) {
        error("Failed to allocate memory for HashMap buckets");
    }
    map->locks = malloc(num_buckets * sizeof(pthread_mutex_t));
    if (map->locks == NULL) {
        error("Failed to allocate memory for HashMap locks");
    }
    for (int i = 0; i < num_buckets; i++) {
        pthread_mutex_init(&map->locks[i], NULL);
    }
    return map;
}
unsigned int hash_function(const char *key, int num_buckets) {
    unsigned int hash = 0;
    while (*key) {
        hash = (hash * 31) + *key++;
    }
    return hash % num_buckets;
}
void hashmap_insert(HashMap *map, const char *key, StorageServerInfo *value) {
    unsigned int index = hash_function(key, map->num_buckets);
    pthread_mutex_lock(&map->locks[index]);

    HashNode *node = malloc(sizeof(HashNode));
    if (node == NULL) {
        perror("Failed to allocate memory for HashNode");
        pthread_mutex_unlock(&map->locks[index]);
        return;
    }
    node->key = strdup(key);
    node->value = value;
    node->next = map->buckets[index];
    map->buckets[index] = node;

    pthread_mutex_unlock(&map->locks[index]);
}
StorageServerInfo* hashmap_search(HashMap *map, const char *key) {
    unsigned int index = hash_function(key, map->num_buckets);
    pthread_mutex_lock(&map->locks[index]);

    HashNode *node = map->buckets[index];
    while (node) {
        if (strcmp(node->key, key) == 0) {
            pthread_mutex_unlock(&map->locks[index]);
            return node->value;
        }
        node = node->next;
    }

    pthread_mutex_unlock(&map->locks[index]);
    return NULL;
}
void destroy_hashmap(HashMap *map) {
    for (int i = 0; i < map->num_buckets; i++) {
        pthread_mutex_lock(&map->locks[i]);
        HashNode *node = map->buckets[i];
        while (node) {
            HashNode *temp = node;
            node = node->next;
            free(temp->key);
            free(temp);
        }
        pthread_mutex_unlock(&map->locks[i]);
        pthread_mutex_destroy(&map->locks[i]);
    }
    free(map->buckets);
    free(map->locks);
    free(map);
}


NamingServer* create_naming_server(int port) {
    NamingServer *ns = (NamingServer *)malloc(sizeof(NamingServer));
    if (ns == NULL) {
        error("Failed to allocate memory for Naming Server");
    }

    ns->sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (ns->sockfd < 0) {
        error("Failed to create socket for Naming Server");
    }
    
    memset(&ns->server_addr, 0, sizeof(ns->server_addr));
    ns->server_addr.sin_family = AF_INET;
    ns->server_addr.sin_port = htons(port);
    ns->server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(ns->sockfd, (struct sockaddr *)&ns->server_addr, sizeof(ns->server_addr)) < 0) {
        error("Failed to bind socket for Naming Server");
    }

    if (listen(ns->sockfd, 5) < 0) {
        error("Failed to listen on socket for Naming Server");
    }

    ns->storage_server_count = 0;
    ns->path_map = create_hashmap(HASH_MAP_SIZE);
    pthread_mutex_init(&ns->lock, NULL);

    for(int i = 0; i < MAX_STORAGE_SERVERS; i++) {
        ns->storage_servers[i].id = -1;
    }

    ns->accessible_paths = NULL;
    ns->accessible_paths_count = 0;

    // Initialize log file
    log_message(LOG_FILE, "Naming Server Initialized.");
    printf("Naming Server Initialized and Listening on Port %d.\n", port);

    return ns;
}
void destroy_naming_server(NamingServer *ns) {
    close(ns->sockfd);
    pthread_mutex_destroy(&ns->lock);
    free(ns);
}


void register_storage_server(NamingServer *ns, const char *ip, int nm_port, int client_port, const char *accessible_paths, int id) {
    pthread_mutex_lock(&ns->lock);

    if (ns->storage_server_count >= MAX_STORAGE_SERVERS) {
        fprintf(stderr, "Maximum number of storage servers reached\n");
        log_message(LOG_FILE, "Registration failed: Maximum storage servers reached.");
        pthread_mutex_unlock(&ns->lock);
        return;
    }

    if(ns->storage_servers[id].id != -1){
        fprintf(stderr, "Storage Server already registered\n");
        log_message(LOG_FILE, "Registration stopped: Storage Server already registered.");
        pthread_mutex_unlock(&ns->lock);
        return;
    }

    ns->storage_server_count++;
    StorageServerInfo *ssi = &ns->storage_servers[id];
    ssi->id = id;
    strncpy(ssi->ip, ip, INET_ADDRSTRLEN);
    ssi->nm_port = nm_port;
    ssi->client_port = client_port;
    strncpy(ssi->accessible_paths, accessible_paths, BUFFER_SIZE);

    // Insert each accessible path into the path_map
    char *paths_copy = strdup(accessible_paths);
    if (paths_copy == NULL) {
        perror("Failed to duplicate accessible_paths");
        pthread_mutex_unlock(&ns->lock);
        return;
    }
    char *token = strtok(paths_copy, ",");
    while (token != NULL) {
        token = remove_spaces(token);
        
        ns->accessible_paths_count++;
        ns->accessible_paths = realloc(ns->accessible_paths, (ns->accessible_paths_count) * sizeof(char*));
        ns->accessible_paths[ns->accessible_paths_count - 1] = strdup(token);

        hashmap_insert(ns->path_map, token, ssi);
        token = strtok(NULL, ",");
    }
    free(paths_copy);

    pthread_mutex_unlock(&ns->lock);

    // Log the registration
    char log_entry[BUFFER_SIZE];
    snprintf(log_entry, BUFFER_SIZE, "Registered SS: %s:%d, Client Port: %d, Paths: %s", ip, nm_port, client_port, accessible_paths);
    log_message(LOG_FILE, log_entry);
    printf("Registered Storage Server: %s:%d, Client Port: %d, Paths: %s\n", ip, nm_port, client_port, accessible_paths);
}
void handle_client_request(NamingServer *ns, int client_sockfd) {
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(client_sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        perror("Failed to receive request");
        log_message(LOG_FILE, "Failed to receive request from client.");
        close(client_sockfd);
        return;
    }
    buffer[bytes_received] = '\0';

    // Log the received request
    char log_entry[BUFFER_SIZE];
    snprintf(log_entry, BUFFER_SIZE, "Received request: %.1019s", buffer); // 1024 - 5 for "Received request: "
    log_message(LOG_FILE, log_entry);
    printf("Received request: %s\n", buffer);

    // Parse the command
    char command[BUFFER_SIZE];
    sscanf(buffer, "%s", command);

    if (strcmp(command, "REGISTER") == 0) {
        char ip[INET_ADDRSTRLEN];
        int nm_port, client_port, id;
        char accessible_paths[BUFFER_SIZE];
        sscanf(buffer, "%s %s %d %d %s", command, ip, &nm_port, &client_port, accessible_paths); // change to add id
        register_storage_server(ns, ip, nm_port, client_port, accessible_paths,id);
        snprintf(buffer, BUFFER_SIZE, "%s", REGISTER_SUCCESS);
        send(client_sockfd, buffer, strlen(buffer), 0);
        printf("Sent REGISTER_SUCCESS to Storage Server.\n");
    }
    else if (strcmp(command, "READ") == 0) {
        // const char *initial_ack = "ACK_CONN_ESTABLISHED";
        // if (send(client_sockfd, initial_ack, strlen(initial_ack), 0) < 0) {
        //     perror("Failed to send initial ACK");
        //     close(client_sockfd);
        //     return;
        // }
        // printf("Sent initial ACK to client.\n");
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        StorageServerInfo *ssi = hashmap_search(ns->path_map, path);
        if (ssi) {
            snprintf(buffer, BUFFER_SIZE, "IP: %s Port: %d", ssi->ip, ssi->client_port);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "READ request for '%s' directed to SS: %s:%d", path, ssi->ip, ssi->client_port);
            log_message(LOG_FILE, log_entry);
            printf("Directed READ request for '%s' to SS: %s:%d\n", path, ssi->ip, ssi->client_port);
        } else {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "READ request for '%s' failed: File not found.", path);
            log_message(LOG_FILE, log_entry);
            printf("READ request for '%s' failed: File not found.\n", path);
        }
    }
    else if (strcmp(command, "WRITE") == 0) {
        // const char *initial_ack = "ACK_CONN_ESTABLISHED";
        // if (send(client_sockfd, initial_ack, strlen(initial_ack), 0) < 0) {
        //     perror("Failed to send initial ACK");
        //     close(client_sockfd);
        //     return;
        // }
        // printf("Sent initial ACK to client.\n");
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        StorageServerInfo *ssi = hashmap_search(ns->path_map, path);
        if (ssi) {
            snprintf(buffer, BUFFER_SIZE, "IP: %s Port: %d", ssi->ip, ssi->client_port);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "WRITE request for '%s' directed to SS: %s:%d", path, ssi->ip, ssi->client_port);
            log_message(LOG_FILE, log_entry);
            printf("Directed WRITE request for '%s' to SS: %s:%d\n", path, ssi->ip, ssi->client_port);
        } else {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "WRITE request for '%s' failed: File not found.", path);
            log_message(LOG_FILE, log_entry);
            printf("WRITE request for '%s' failed: File not found.\n", path);
        }
    }
    else if (strcmp(command, "DELETE") == 0) {
        // const char *initial_ack = "ACK_CONN_ESTABLISHED";
        // if (send(client_sockfd, initial_ack, strlen(initial_ack), 0) < 0) {
        //     perror("Failed to send initial ACK");
        //     close(client_sockfd);
        //     return;
        // }
        // printf("Sent initial ACK to client.\n");
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        StorageServerInfo *ssi = hashmap_search(ns->path_map, path);
        if (ssi) {
            snprintf(buffer, BUFFER_SIZE, "IP: %s Port: %d", ssi->ip, ssi->client_port);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "DELETE request for '%s' directed to SS: %s:%d", path, ssi->ip, ssi->client_port);
            log_message(LOG_FILE, log_entry);
            printf("Directed DELETE request for '%s' to SS: %s:%d\n", path, ssi->ip, ssi->client_port);
        } else {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "DELETE request for '%s' failed: File not found.", path);
            log_message(LOG_FILE, log_entry);
            printf("DELETE request for '%s' failed: File not found.\n", path);
        }
    }
    else if (strcmp(command, "STREAM") == 0) {
        // const char *initial_ack = "ACK_CONN_ESTABLISHED";
        // if (send(client_sockfd, initial_ack, strlen(initial_ack), 0) < 0) {
        //     perror("Failed to send initial ACK");
        //     close(client_sockfd);
        //     return;
        // }
        // printf("Sent initial ACK to client.\n");
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        StorageServerInfo *ssi = hashmap_search(ns->path_map, path);
        if (ssi) {
            snprintf(buffer, BUFFER_SIZE, "IP: %s Port: %d", ssi->ip, ssi->client_port);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "STREAM request for '%s' directed to SS: %s:%d", path, ssi->ip, ssi->client_port);
            log_message(LOG_FILE, log_entry);
            printf("Directed STREAM request for '%s' to SS: %s:%d\n", path, ssi->ip, ssi->client_port);
        } else {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "STREAM request for '%s' failed: File not found.", path);
            log_message(LOG_FILE, log_entry);
            printf("STREAM request for '%s' failed: File not found.\n", path);
        }
    }
    else if (strcmp(command, "GET") == 0){
        // const char *initial_ack = "ACK_CONN_ESTABLISHED";
        // if (send(client_sockfd, initial_ack, strlen(initial_ack), 0) < 0) {
        //     perror("Failed to send initial ACK");
        //     close(client_sockfd);
        //     return;
        // }
        // printf("Sent initial ACK to client.\n");
        char paths[BUFFER_SIZE];
        for(int i = 0; i < ns->accessible_paths_count; i++){
            strcat(paths, ns->accessible_paths[i]);
            strcat(paths, "\n");
        }
        paths[strlen(paths)-1] = '\0';
        send(client_sockfd, paths, strlen(paths), 0);
        snprintf(log_entry, BUFFER_SIZE, "GET request directed to Client");
        log_message(LOG_FILE, log_entry);
        printf("Directed GET request to Client\n");
    }
    else if (strcmp(command, "CREATE") == 0){
        // const char *initial_ack = "ACK_CONN_ESTABLISHED";
        // if (send(client_sockfd, initial_ack, strlen(initial_ack), 0) < 0) {
        //     perror("Failed to send initial ACK");
        //     close(client_sockfd);
        //     return;
        // }
        // printf("Sent initial ACK to client.\n");

    }
    else if (strcmp(command, "COPY") == 0){
        // const char *initial_ack = "ACK_CONN_ESTABLISHED";
        // if (send(client_sockfd, initial_ack, strlen(initial_ack), 0) < 0) {
        //     perror("Failed to send initial ACK");
        //     close(client_sockfd);
        //     return;
        // }
        // printf("Sent initial ACK to client.\n");

    }
    else {
        snprintf(buffer, BUFFER_SIZE, "%s", ERR_UNKNOWN_COMMAND);
        send(client_sockfd, buffer, strlen(buffer), 0);
        snprintf(log_entry, BUFFER_SIZE, "Received unknown command: %s", command);
        log_message(LOG_FILE, log_entry);
        printf("Received unknown command: %s\n", command);
    }
    // const char *final_ack = "ACK_DATA_SENT";
    // if (send(client_sockfd, final_ack, strlen(final_ack), 0) < 0) {
    //     perror("Failed to send final ACK");
    //     log_message(LOG_FILE, "Failed to send final ACK to client.");
    //     // Handle the error if necessary
    // } else {
    //     printf("Sent final ACK to client.\n");
    // }
    close(client_sockfd);
}


void* client_handler(void *arg) {
    ClientHandlerArgs *args = (ClientHandlerArgs *)arg;
    handle_client_request(args->ns, args->client_sockfd);
    free(args);
    return NULL;
}


void start_naming_server(NamingServer *ns) {
    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_sockfd = accept(ns->sockfd, (struct sockaddr *)&client_addr, &client_len);
        if (client_sockfd < 0) {
            perror("Failed to accept client connection");
            log_message(LOG_FILE, "Failed to accept client connection.");
            continue; // Continue accepting other connections
        }

        // Log the new connection
        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
        char log_entry[BUFFER_SIZE];
        snprintf(log_entry, BUFFER_SIZE, "Accepted connection from %s:%d", client_ip, ntohs(client_addr.sin_port));
        log_message(LOG_FILE, log_entry);
        printf("Accepted connection from %s:%d\n", client_ip, ntohs(client_addr.sin_port));

        // Create handler arguments
        ClientHandlerArgs *args = (ClientHandlerArgs *)malloc(sizeof(ClientHandlerArgs));
        if (args == NULL) {
            perror("Failed to allocate memory for client handler args");
            close(client_sockfd);
            continue;
        }
        args->ns = ns;
        args->client_sockfd = client_sockfd;

        // Create a new thread to handle the client
        pthread_t thread;
        if (pthread_create(&thread, NULL, client_handler, args) != 0) {
            perror("Failed to create thread for client");
            log_message(LOG_FILE, "Failed to create thread for client.");
            close(client_sockfd);
            free(args);
            continue;
        }

        // Detach the thread to handle its own resources
        pthread_detach(thread);
    }
}


int main(int argc, char *argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <PORT>\n", argv[0]);
        exit(1);
    }

    int port = atoi(argv[1]);
    NamingServer *ns = create_naming_server(port);

    log_message(LOG_FILE, "Naming Server is now accepting connections.");
    printf("Naming Server is now accepting connections.\n");
    printf("IP Address: %s Port: %d\n ", get_ip_address(),port);

    start_naming_server(ns);

    destroy_naming_server(ns);

    return 0;
}
