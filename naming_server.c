#include "naming_server.h"

void error(const char *msg)
{
    perror(msg);
    // Optionally log the error
    exit(1);
}
char *get_ip_address()
{
    struct ifaddrs *ifaddr, *ifa;
    int family, s;
    static char ip[NI_MAXHOST];

    if (getifaddrs(&ifaddr) == -1)
    {
        error("Error in getifaddrs");
        exit(EXIT_FAILURE);
    }

    /* Walk through linked list of interfaces */
    for (ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next)
    {
        if (ifa->ifa_addr == NULL)
            continue;

        family = ifa->ifa_addr->sa_family;

        /* Check for IPv4 interface, excluding loopback */
        if (family == AF_INET && !(ifa->ifa_flags & IFF_LOOPBACK))
        {
            s = getnameinfo(ifa->ifa_addr, sizeof(struct sockaddr_in),
                            ip, NI_MAXHOST, NULL, 0, NI_NUMERICHOST);
            if (s != 0)
            {
                fprintf(stderr, "Error in getnameinfo: %s\n", gai_strerror(s));
                exit(EXIT_FAILURE);
            }
            break; // Use the first non-loopback IPv4 address found
        }
    }

    freeifaddrs(ifaddr);

    if (*ip == '\0')
    {
        fprintf(stderr, "No non-loopback interface found.\n");
        exit(EXIT_FAILURE);
    }

    return ip;
}
void log_message(const char *filename, const char *message)
{
    FILE *log_file = fopen(filename, "a");
    if (log_file == NULL)
    {
        perror("Failed to open log file");
        return;
    }
    fprintf(log_file, "%s\n", message);
    fclose(log_file);
}
char *remove_spaces(char *s)
{
    int index = 0;
    while (strcmp(&s[index], " ") == 0)
    {
        index++;
    }
    return s + index;
}

HashMap *create_hashmap(int num_buckets)
{
    HashMap *map = malloc(sizeof(HashMap));
    if (map == NULL)
    {
        error("Failed to allocate memory for HashMap");
    }
    map->num_buckets = num_buckets;
    map->buckets = calloc(num_buckets, sizeof(HashNode *));
    if (map->buckets == NULL)
    {
        error("Failed to allocate memory for HashMap buckets");
    }
    map->locks = malloc(num_buckets * sizeof(pthread_mutex_t));
    if (map->locks == NULL)
    {
        error("Failed to allocate memory for HashMap locks");
    }
    for (int i = 0; i < num_buckets; i++)
    {
        pthread_mutex_init(&map->locks[i], NULL);
    }
    return map;
}
unsigned int hash_function(const char *key, int num_buckets)
{
    unsigned int hash = 0;
    while (*key)
    {
        hash = (hash * 31) + *key++;
    }
    return hash % num_buckets;
}
void hashmap_insert(HashMap *map, const char *key, StorageServerInfo *value)
{
    unsigned int index = hash_function(key, map->num_buckets);
    pthread_mutex_lock(&map->locks[index]);

    HashNode *node = malloc(sizeof(HashNode));
    if (node == NULL)
    {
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
void insert_cache(NamingServer *nm, const char *key, StorageServerInfo *value)
{
    LRUNode *node = malloc(sizeof(LRUNode));
    if (node == NULL)
    {
        perror("Failed to allocate memory for LRUNode");
        return;
    }
    node->key = strdup(key);
    node->value = value;
    node->prev = NULL;
    node->next = nm->cache;
    if (nm->cache)
    {
        nm->cache->prev = node;
    }
    nm->cache = node;
    nm->cache_size++;

    if (nm->cache_size > MAX_CACHE_SIZE)
    {
        LRUNode *temp = nm->cache;
        while (temp->next)
        {
            temp = temp->next;
        }
        temp->prev->next = NULL;
        free(temp);
        nm->cache_size--;
    }
}
void update_cache(NamingServer *nm, LRUNode *node)
{
    if (node->prev)
    {
        node->prev->next = node->next;
    }
    if (node->next)
    {
        node->next->prev = node->prev;
    }
    if (nm->cache == node)
    {
        nm->cache = node->next;
    }
    node->prev = NULL;
    node->next = nm->cache;
    if (nm->cache)
    {
        nm->cache->prev = node;
    }
    nm->cache = node;
}
StorageServerInfo *search_cache(NamingServer *nm, const char *key)
{
    LRUNode *node = nm->cache;
    while (node)
    {
        if (strcmp(node->key, key) == 0)
        {
            StorageServerInfo *ret = node->value;
            update_cache(nm, node);
            return ret;
        }
        node = node->next;
    }
    return NULL;
}
StorageServerInfo *hashmap_search(NamingServer *nm, const char *key)
{
    StorageServerInfo *cache_node = search_cache(nm, key);
    if (cache_node)
    {
        printf("Cache Hit\n");
        return cache_node;
    }
    printf("Cache Miss\n");
    HashMap *map = nm->path_map;
    unsigned int index = hash_function(key, map->num_buckets);
    pthread_mutex_lock(&map->locks[index]);

    HashNode *node = map->buckets[index];
    while (node)
    {
        if (strcmp(node->key, key) == 0)
        {
            insert_cache(nm, key, node->value);
            pthread_mutex_unlock(&map->locks[index]);
            return node->value;
        }
        node = node->next;
    }

    pthread_mutex_unlock(&map->locks[index]);
    return NULL;
}
void destroy_hashmap(HashMap *map)
{
    for (int i = 0; i < map->num_buckets; i++)
    {
        pthread_mutex_lock(&map->locks[i]);
        HashNode *node = map->buckets[i];
        while (node)
        {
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

NamingServer *create_naming_server(int port)
{
    NamingServer *ns = (NamingServer *)malloc(sizeof(NamingServer));
    if (ns == NULL)
    {
        error("Failed to allocate memory for Naming Server");
    }

    ns->sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (ns->sockfd < 0)
    {
        error("Failed to create socket for Naming Server");
    }

    memset(&ns->server_addr, 0, sizeof(ns->server_addr));
    ns->server_addr.sin_family = AF_INET;
    ns->server_addr.sin_port = htons(port);
    ns->server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(ns->sockfd, (struct sockaddr *)&ns->server_addr, sizeof(ns->server_addr)) < 0)
    {
        error("Failed to bind socket for Naming Server");
    }

    if (listen(ns->sockfd, 5) < 0)
    {
        error("Failed to listen on socket for Naming Server");
    }

    ns->storage_server_count = 0;
    ns->path_map = create_hashmap(HASH_MAP_SIZE);
    pthread_mutex_init(&ns->lock, NULL);

    for (int i = 0; i < MAX_STORAGE_SERVERS; i++)
    {
        ns->storage_servers[i].id = -1;
    }

    ns->cache = NULL;

    // Initialize log file
    log_message(LOG_FILE, "Naming Server Initialized.");
    printf("Naming Server Initialized and Listening on Port %d.\n", port);

    return ns;
}
void destroy_naming_server(NamingServer *ns)
{
    close(ns->sockfd);
    pthread_mutex_destroy(&ns->lock);
    free(ns);
}

int register_storage_server(NamingServer *ns, const char *ip, int nm_port, int client_port, const char *accessible_paths, int id)
{
    pthread_mutex_lock(&ns->lock);

    if (ns->storage_server_count >= MAX_STORAGE_SERVERS)
    {
        fprintf(stderr, "Maximum number of storage servers reached\n");
        log_message(LOG_FILE, "Registration failed: Maximum storage servers reached.");
        pthread_mutex_unlock(&ns->lock);
        return 0;
    }

    if (ns->storage_servers[id].id != -1 && ns->storage_servers[id].is_active == 0)
    {
        ns->storage_servers[id].last_heartbeat = time(NULL);
        ns->storage_servers[id].is_active = 1;
        fprintf(stderr, "Storage Server back Online\n");
        log_message(LOG_FILE, "Registration stopped: Storage Server back online.");
        pthread_mutex_unlock(&ns->lock);
        return 1;
    }
    else if (ns->storage_servers[id].id != -1 && ns->storage_servers[id].is_active == 1)
    {
        fprintf(stderr, "Storage Server already connected\n");
        log_message(LOG_FILE, "Registration stopped: Storage Server already registered.");
        pthread_mutex_unlock(&ns->lock);
        return 0;
    }

    ns->storage_server_count++;
    StorageServerInfo *ssi = &ns->storage_servers[id];
    ssi->id = id;
    strncpy(ssi->ip, ip, INET_ADDRSTRLEN);
    ssi->nm_port = nm_port;
    ssi->client_port = client_port;
    ssi->accessible_paths = NULL;
    ssi->accessible_paths_count = 0;

    // Insert each accessible path into the path_map
    char *paths_copy = strdup(accessible_paths);
    if (paths_copy == NULL)
    {
        perror("Failed to duplicate accessible_paths");
        pthread_mutex_unlock(&ns->lock);
        return 0;
    }
    char *token = strtok(paths_copy, ",");
    while (token != NULL)
    {
        token = remove_spaces(token);

        ssi->accessible_paths_count++;
        ssi->accessible_paths = realloc(ssi->accessible_paths, (ssi->accessible_paths_count) * sizeof(char *));
        ssi->accessible_paths[ssi->accessible_paths_count - 1] = strdup(token);

        hashmap_insert(ns->path_map, token, ssi);
        token = strtok(NULL, ",");
    }
    free(paths_copy);

    ssi->is_active = 1;
    ssi->last_heartbeat = time(NULL);

    pthread_mutex_unlock(&ns->lock);

    // Log the registration
    char log_entry[BUFFER_SIZE];
    snprintf(log_entry, BUFFER_SIZE, "Registered SS: %s:%d, Client Port: %d, Paths: %s", ip, nm_port, client_port, accessible_paths);
    log_message(LOG_FILE, log_entry);
    printf("Registered Storage Server: %s:%d, Client Port: %d, Paths: %s\n", ip, nm_port, client_port, accessible_paths);
    return 1;
}
void update_heartbeat(NamingServer *ns, int ss_id)
{
    pthread_mutex_lock(&ns->lock);
    ns->storage_servers[ss_id].last_heartbeat = time(NULL);
    pthread_mutex_unlock(&ns->lock);
}
void *failure_detector(void *arg)
{
    NamingServer *ns = (NamingServer *)arg;
    while (1)
    {
        sleep(CHECK_INTERVAL); // Wait for the check interval
        pthread_mutex_lock(&ns->lock);

        time_t current_time = time(NULL);

        for (int i = 0; i < MAX_STORAGE_SERVERS; i++)
        {
            if (ns->storage_servers[i].id == -1)
            {
                continue;
            }
            if (ns->storage_servers[i].is_active && (current_time - ns->storage_servers[i].last_heartbeat) > HEARTBEAT_TIMEOUT)
            {
                ns->storage_servers[i].is_active = 0;
                printf("Storage Server %d failed\n", ns->storage_servers[i].id);
                char log_entry[BUFFER_SIZE];
                snprintf(log_entry, BUFFER_SIZE, "Storage Server %d failed", ns->storage_servers[i].id);
                log_message(LOG_FILE, log_entry);
            }
        }

        pthread_mutex_unlock(&ns->lock);
    }
    return NULL;
}

void handle_client_request(NamingServer *ns, int client_sockfd)
{
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(client_sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0)
    {
        perror("Failed to receive request");
        log_message(LOG_FILE, "Failed to receive request from client.");
        close(client_sockfd);
        return;
    }
    buffer[bytes_received] = '\0';
    char command[BUFFER_SIZE];
    sscanf(buffer, "%s", command);

    if (strcmp(command, "HEARTBEAT") == 0)
    {
        int id;
        sscanf(buffer, "%*s %d", &id);
        update_heartbeat(ns, id);
        close(client_sockfd);
        return;
    }

    // Log the received request
    char log_entry[BUFFER_SIZE];
    snprintf(log_entry, BUFFER_SIZE, "Received request: %.1019s", buffer); // 1024 - 5 for "Received request: "
    log_message(LOG_FILE, log_entry);
    printf("Received request: %s\n", buffer);

    // Parse the command

    if (strcmp(command, "REGISTER") == 0)
    {
        char ip[INET_ADDRSTRLEN];
        int nm_port, client_port, id;
        char accessible_paths[BUFFER_SIZE];
        sscanf(buffer, "%s %s %d %d %d %s", command, ip, &nm_port, &client_port, &id, accessible_paths); // change to add id
        if (register_storage_server(ns, ip, nm_port, client_port, accessible_paths, id))
        {
            snprintf(buffer, BUFFER_SIZE, "%s", REGISTER_SUCCESS);
            send(client_sockfd, buffer, strlen(buffer), 0);
            printf("Sent REGISTER_SUCCESS to Storage Server.\n");
        }
        else
        {
            snprintf(buffer, BUFFER_SIZE, "DENIED");
            send(client_sockfd, buffer, strlen(buffer), 0);
            printf("Sent DENIED to Storage Server.\n");
        }
    }
    else if (strcmp(command, "READ") == 0)
    {

        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        StorageServerInfo *ssi = hashmap_search(ns, path);
        if (ssi && ssi->is_active)
        {
            snprintf(buffer, BUFFER_SIZE, "IP: %s Port: %d", ssi->ip, ssi->client_port);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "READ request for '%s' directed to SS: %s:%d", path, ssi->ip, ssi->client_port);
            log_message(LOG_FILE, log_entry);
            printf("Directed READ request for '%s' to SS: %s:%d\n", path, ssi->ip, ssi->client_port);
        }
        else
        {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "READ request for '%s' failed: File not found.", path);
            log_message(LOG_FILE, log_entry);
            printf("READ request for '%s' failed: File not found.\n", path);
        }
    }
    else if (strcmp(command, "WRITE") == 0)
    {

        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        StorageServerInfo *ssi = hashmap_search(ns, path);
        if (ssi && ssi->is_active)
        {
            snprintf(buffer, BUFFER_SIZE, "IP: %s Port: %d", ssi->ip, ssi->client_port);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "WRITE request for '%s' directed to SS: %s:%d", path, ssi->ip, ssi->client_port);
            log_message(LOG_FILE, log_entry);
            printf("Directed WRITE request for '%s' to SS: %s:%d\n", path, ssi->ip, ssi->client_port);
        }
        else
        {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "WRITE request for '%s' failed: File not found.", path);
            log_message(LOG_FILE, log_entry);
            printf("WRITE request for '%s' failed: File not found.\n", path);
        }
    }
    else if (strcmp(command, "DELETE") == 0)
    {

        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        StorageServerInfo *ssi = hashmap_search(ns, path);
        if (ssi && ssi->is_active)
        {
            snprintf(buffer, BUFFER_SIZE, "IP: %s Port: %d", ssi->ip, ssi->client_port);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "DELETE request for '%s' directed to SS: %s:%d", path, ssi->ip, ssi->client_port);
            log_message(LOG_FILE, log_entry);
            printf("Directed DELETE request for '%s' to SS: %s:%d\n", path, ssi->ip, ssi->client_port);
        }
        else
        {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "DELETE request for '%s' failed: File not found.", path);
            log_message(LOG_FILE, log_entry);
            printf("DELETE request for '%s' failed: File not found.\n", path);
        }
    }
    else if (strcmp(command, "STREAM") == 0)
    {

        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        StorageServerInfo *ssi = hashmap_search(ns, path);
        if (ssi && ssi->is_active)
        {
            snprintf(buffer, BUFFER_SIZE, "IP: %s Port: %d", ssi->ip, ssi->client_port);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "STREAM request for '%s' directed to SS: %s:%d", path, ssi->ip, ssi->client_port);
            log_message(LOG_FILE, log_entry);
            printf("Directed STREAM request for '%s' to SS: %s:%d\n", path, ssi->ip, ssi->client_port);
        }
        else
        {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "STREAM request for '%s' failed: File not found.", path);
            log_message(LOG_FILE, log_entry);
            printf("STREAM request for '%s' failed: File not found.\n", path);
        }
    }
    else if (strcmp(command, "GET") == 0)
    {
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        char paths[BUFFER_SIZE];
        for (int i = 0; i < MAX_STORAGE_SERVERS; i++)
        {
            if (ns->storage_servers[i].id == -1 || !ns->storage_servers[i].is_active)
            {
                continue;
            }
            for (int j = 0; j < ns->storage_servers[i].accessible_paths_count; j++)
            {
                if (strcmp(path, "NONE") != 0 && strncmp(ns->storage_servers[i].accessible_paths[j], path, strlen(path)) != 0)
                {
                    continue;
                }
                strcat(paths, ns->storage_servers[i].accessible_paths[j]);
                strcat(paths, "\n");
            }
        }
        strcat(paths, "Done\n");
        paths[strlen(paths) - 1] = '\0';
        send(client_sockfd, paths, strlen(paths), 0);
        snprintf(log_entry, BUFFER_SIZE, "GET request directed to Client");
        log_message(LOG_FILE, log_entry);
        printf("Directed GET request to Client\n");
    }
    else if (strcmp(command, "CREATE") == 0)
    {
    }
    else if (strcmp(command, "COPY") == 0)
    {
    }
    else
    {
        snprintf(buffer, BUFFER_SIZE, "%s", ERR_UNKNOWN_COMMAND);
        send(client_sockfd, buffer, strlen(buffer), 0);
        snprintf(log_entry, BUFFER_SIZE, "Received unknown command: %s", command);
        log_message(LOG_FILE, log_entry);
        printf("Received unknown command: %s\n", command);
    }
    close(client_sockfd);
}

void *client_handler(void *arg)
{
    ClientHandlerArgs *args = (ClientHandlerArgs *)arg;
    handle_client_request(args->ns, args->client_sockfd);
    free(args);
    return NULL;
}

void start_naming_server(NamingServer *ns)
{
    while (1)
    {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_sockfd = accept(ns->sockfd, (struct sockaddr *)&client_addr, &client_len);
        if (client_sockfd < 0)
        {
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
        // printf("Accepted connection from %s:%d\n", client_ip, ntohs(client_addr.sin_port));

        // Create handler arguments
        ClientHandlerArgs *args = (ClientHandlerArgs *)malloc(sizeof(ClientHandlerArgs));
        if (args == NULL)
        {
            perror("Failed to allocate memory for client handler args");
            close(client_sockfd);
            continue;
        }
        args->ns = ns;
        args->client_sockfd = client_sockfd;

        // Create a new thread to handle the client
        pthread_t thread;
        if (pthread_create(&thread, NULL, client_handler, args) != 0)
        {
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

int main(int argc, char *argv[])
{
    if (argc != 2)
    {
        fprintf(stderr, "Usage: %s <PORT>\n", argv[0]);
        exit(1);
    }

    int port = atoi(argv[1]);
    NamingServer *ns = create_naming_server(port);

    log_message(LOG_FILE, "Naming Server is now accepting connections.");
    printf("Naming Server is now accepting connections.\n");
    printf("IP Address: %s Port: %d\n ", get_ip_address(), port);

    pthread_t failure_detector_thread;
    if (pthread_create(&failure_detector_thread, NULL, failure_detector, (void *)ns) != 0)
    {
        perror("Failed to create failure detector thread");
        log_message(LOG_FILE, "Failed to create failure detector thread.");
        return 1;
    }
    pthread_detach(failure_detector_thread);

    start_naming_server(ns);

    destroy_naming_server(ns);

    return 0;
}
