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

void hashmap_remove(HashMap *map, const char *key) {
    if (map == NULL || key == NULL) {
        return;
    }

    unsigned int index = hash_function(key, map->num_buckets);

    pthread_mutex_lock(&map->locks[index]);

    HashNode *node = map->buckets[index];
    HashNode *prev = NULL;

    while (node != NULL) {
        if (strcmp(node->key, key) == 0) {
            // Found the node to remove
            if (prev == NULL) {
                // Node is the first in the bucket
                map->buckets[index] = node->next;
            } else {
                prev->next = node->next;
            }

            // Free the node's memory
            free(node->key);
            // Note: Assuming 'value' and 'backup' are managed elsewhere
            // If they need to be freed here, include appropriate free() calls
            free(node);

            pthread_mutex_unlock(&map->locks[index]);
            return;
        }
        prev = node;
        node = node->next;
    }

    // Key not found; nothing to remove
    pthread_mutex_unlock(&map->locks[index]);
}

// Utility function to check if a string starts with a given prefix
int starts_with(const char *str, const char *prefix) {
    return strncmp(str, prefix, strlen(prefix)) == 0;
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

char *find_common_prefix(char **strings, int num_strings) {
    if (num_strings == 0) {
        return "";
    }

    // Start with the first string as the initial prefix
    char *prefix = strdup(strings[0]);
    if (!prefix) {
        perror("Failed to allocate memory for prefix");
        return NULL;
    }

    for (int i = 1; i < num_strings; i++) {
        char *current_string = strings[i];
        int j = 0;

        // Compare the prefix with the current string character by character
        while (prefix[j] && current_string[j] && prefix[j] == current_string[j]) {
            j++;
        }

        // Truncate the prefix at the point of mismatch
        prefix[j] = '\0';

        // If the prefix becomes empty, there is no common prefix
        if (j == 0) {
            free(prefix);
            return "";
        }
    }

    return prefix;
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

    ssi->root = strdup(find_common_prefix(ssi->accessible_paths, ssi->accessible_paths_count));
    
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
            
            snprintf(buffer, BUFFER_SIZE, "%s %s", REGISTER_SUCCESS, ns->storage_servers[id].root);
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
    else if (strcmp(command, "DELETE") == 0) {
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        StorageServerInfo *ssi = hashmap_search(ns, path);
        if (ssi && ssi->is_active) {
            // Connect to the Storage Server and send DELETE command
            int ss_sockfd = socket(AF_INET, SOCK_STREAM, 0);
            if (ss_sockfd < 0) {
                perror("Failed to create socket to Storage Server");
                close(client_sockfd);
                return;
            }

            struct sockaddr_in ss_addr;
            memset(&ss_addr, 0, sizeof(ss_addr));
            ss_addr.sin_family = AF_INET;
            ss_addr.sin_port = htons(ssi->client_port);
            inet_pton(AF_INET, ssi->ip, &ss_addr.sin_addr);

            if (connect(ss_sockfd, (struct sockaddr *)&ss_addr, sizeof(ss_addr)) < 0) {
                perror("Failed to connect to Storage Server");
                close(ss_sockfd);
                close(client_sockfd);
                return;
            }

            snprintf(buffer, BUFFER_SIZE, "DELETE %s", path);
            send(ss_sockfd, buffer, strlen(buffer), 0);

            // Receive acknowledgment from Storage Server
            int bytes_received = recv(ss_sockfd, buffer, BUFFER_SIZE - 1, 0);
            if (bytes_received < 0) {
                perror("Failed to receive acknowledgment from Storage Server");
                close(ss_sockfd);
                close(client_sockfd);
                return;
            }
            buffer[bytes_received] = '\0';

            close(ss_sockfd);

            if (strcmp(buffer, "DELETE_SUCCESS") == 0) {
                // Remove the path from the path_map
                hashmap_remove(ns->path_map, path);

                // If the path is a directory, remove all nested paths
                // Iterate over all buckets and nodes to find and remove nested paths
                for (int i = 0; i < ns->path_map->num_buckets; i++) {
                    pthread_mutex_lock(&ns->path_map->locks[i]);
                    HashNode *node = ns->path_map->buckets[i];
                    HashNode *prev = NULL;
                    while (node != NULL) {
                        if (starts_with(node->key, path)) {
                            // Remove this node
                            if (prev == NULL) {
                                ns->path_map->buckets[i] = node->next;
                            } else {
                                prev->next = node->next;
                            }
                            // Free memory
                            free(node->key);
                            // If you need to free 'value' and 'backup', do it here
                            StorageServerInfo *temp_value = node->value;
                            StorageServerInfo *temp_backup = node->backup;
                            free(node);
                            // Note: Assuming 'temp_value' and 'temp_backup' are managed elsewhere
                            node = (prev == NULL) ? ns->path_map->buckets[i] : prev->next;
                        } else {
                            prev = node;
                            node = node->next;
                        }
                    }
                    pthread_mutex_unlock(&ns->path_map->locks[i]);
                }

                // Update accessible_paths
                pthread_mutex_lock(&ns->lock);
                // Remove from accessible_paths
                for (int i = 0; i < ssi->accessible_paths_count; i++) {
                    if (strcmp(ssi->accessible_paths[i], path) == 0) {
                        free(ssi->accessible_paths[i]);
                        // Shift remaining paths
                        for (int j = i; j < ssi->accessible_paths_count - 1; j++) {
                            ssi->accessible_paths[j] = ssi->accessible_paths[j + 1];
                        }
                        ssi->accessible_paths_count--;
                        ssi->accessible_paths = realloc(ssi->accessible_paths, ssi->accessible_paths_count * sizeof(char *));
                        break;
                    }
                }
                pthread_mutex_unlock(&ns->lock);

                // Send DELETE_SUCCESS to client
                snprintf(buffer, BUFFER_SIZE, "DELETE_SUCCESS");
                send(client_sockfd, buffer, strlen(buffer), 0);

                // Log the successful deletion
                snprintf(log_entry, BUFFER_SIZE, "DELETE successful for '%s' on SS: %s:%d", path, ssi->ip, ssi->client_port);
                log_message(LOG_FILE, log_entry);
                printf("DELETE successful for '%s' on SS: %s:%d\n", path, ssi->ip, ssi->client_port);
            } else {
                // Forward the error to the client
                send(client_sockfd, buffer, strlen(buffer), 0);
                snprintf(log_entry, BUFFER_SIZE, "DELETE failed on Storage Server: %s", buffer);
                log_message(LOG_FILE, log_entry);
                printf("DELETE failed on Storage Server: %s\n", buffer);
            }
        } else {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "DELETE request for '%s' failed: File or directory not found.", path);
            log_message(LOG_FILE, log_entry);
            printf("DELETE request for '%s' failed: File or directory not found.\n", path);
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
    else if (strcmp(command, "CREATE") == 0) {
        char path[BUFFER_SIZE];
        char name[BUFFER_SIZE];
        int is_directory;
        sscanf(buffer, "%*s %s %s %d", path, name, &is_directory); // Extract path, name, and is_directory flag

        // Check if the full path already exists
        char full_path[BUFFER_SIZE];
        snprintf(full_path, BUFFER_SIZE, "%s/%s", path, name);
        StorageServerInfo *ssi = hashmap_search(ns, full_path);
        if (ssi != NULL) {
            snprintf(buffer, BUFFER_SIZE, "ERR_PATH_ALREADY_EXISTS");
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "CREATE request for '%s' failed: Path already exists.", full_path);
            log_message(LOG_FILE, log_entry);
            printf("CREATE request for '%s' failed: Path already exists.\n", full_path);
        } else {
            // Select a Storage Server (e.g., first available active server)
            pthread_mutex_lock(&ns->lock);
            StorageServerInfo *target_ssi = NULL;
            for (int i = 0; i < MAX_STORAGE_SERVERS; i++) {
                if (ns->storage_servers[i].id != -1 && ns->storage_servers[i].is_active) {
                    target_ssi = &ns->storage_servers[i];
                    break;
                }
            }
            pthread_mutex_unlock(&ns->lock);

            if (target_ssi == NULL) {
                snprintf(buffer, BUFFER_SIZE, "ERR_NO_ACTIVE_STORAGE_SERVER");
                send(client_sockfd, buffer, strlen(buffer), 0);
                snprintf(log_entry, BUFFER_SIZE, "CREATE request failed: No active Storage Server available.");
                log_message(LOG_FILE, log_entry);
                printf("CREATE request failed: No active Storage Server available.\n");
            } else {
                // Connect to the Storage Server and send CREATE command
                int ss_sockfd = socket(AF_INET, SOCK_STREAM, 0);
                if (ss_sockfd < 0) {
                    perror("Failed to create socket to Storage Server");
                    close(client_sockfd);
                    return;
                }

                struct sockaddr_in ss_addr;
                memset(&ss_addr, 0, sizeof(ss_addr));
                ss_addr.sin_family = AF_INET;
                ss_addr.sin_port = htons(target_ssi->client_port);
                inet_pton(AF_INET, target_ssi->ip, &ss_addr.sin_addr);

                if (connect(ss_sockfd, (struct sockaddr *)&ss_addr, sizeof(ss_addr)) < 0) {
                    perror("Failed to connect to Storage Server");
                    close(ss_sockfd);
                    close(client_sockfd);
                    return;
                }

                snprintf(buffer, BUFFER_SIZE, "CREATE %s %s %d", path, name, is_directory);
                send(ss_sockfd, buffer, strlen(buffer), 0);

                // Receive acknowledgment from Storage Server
                int bytes_received = recv(ss_sockfd, buffer, BUFFER_SIZE - 1, 0);
                if (bytes_received < 0) {
                    perror("Failed to receive acknowledgment from Storage Server");
                    close(ss_sockfd);
                    close(client_sockfd);
                    return;
                }
                buffer[bytes_received] = '\0';

                close(ss_sockfd);

                if (strcmp(buffer, "CREATE_SUCCESS") == 0) {
                    // Update the path_map with the new path
                    hashmap_insert(ns->path_map, full_path, target_ssi);

                    // Optionally, update the accessible_paths of the Storage Server
                    pthread_mutex_lock(&ns->lock);
                    target_ssi->accessible_paths_count++;
                    target_ssi->accessible_paths = realloc(target_ssi->accessible_paths, target_ssi->accessible_paths_count * sizeof(char *));
                    target_ssi->accessible_paths[target_ssi->accessible_paths_count - 1] = strdup(full_path);
                    pthread_mutex_unlock(&ns->lock);

                    snprintf(buffer, BUFFER_SIZE, "CREATE_SUCCESS");
                    send(client_sockfd, buffer, strlen(buffer), 0);
                    snprintf(log_entry, BUFFER_SIZE, "CREATE successful: '%s' on SS: %s:%d", full_path, target_ssi->ip, target_ssi->client_port);
                    log_message(LOG_FILE, log_entry);
                    printf("CREATE successful: '%s' on SS: %s:%d\n", full_path, target_ssi->ip, target_ssi->client_port);
                } else {
                    // Forward the error to the client
                    send(client_sockfd, buffer, strlen(buffer), 0);
                    snprintf(log_entry, BUFFER_SIZE, "CREATE failed on Storage Server: %s", buffer);
                    log_message(LOG_FILE, log_entry);
                    printf("CREATE failed on Storage Server: %s\n", buffer);
                }
            }
        }
    }
    else if (strcmp(command, "COPY") == 0) {
        char source[BUFFER_SIZE];
        char destination[BUFFER_SIZE];
        sscanf(buffer, "%*s %s %s", source, destination); // Extract source and destination paths

        // Check if source exists
        StorageServerInfo *source_ssi = hashmap_search(ns, source);
        if (source_ssi == NULL || !source_ssi->is_active) {
            snprintf(buffer, BUFFER_SIZE, "ERR_SOURCE_NOT_FOUND");
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "COPY request failed: Source not found - %s", source);
            log_message(LOG_FILE, log_entry);
            printf("COPY request failed: Source not found - %s\n", source);
        } else {
            // Check if destination already exists
            StorageServerInfo *dest_ssi = hashmap_search(ns, destination);
            if (dest_ssi != NULL) {
                snprintf(buffer, BUFFER_SIZE, "ERR_DESTINATION_ALREADY_EXISTS");
                send(client_sockfd, buffer, strlen(buffer), 0);
                snprintf(log_entry, BUFFER_SIZE, "COPY request failed: Destination already exists - %s", destination);
                log_message(LOG_FILE, log_entry);
                printf("COPY request failed: Destination already exists - %s\n", destination);
            } else {
                // Decide where to place the destination
                StorageServerInfo *target_ssi = source_ssi; // For simplicity, copy to the same SS
                // Alternatively, you can select a different SS

                // Connect to the Storage Server and send COPY command
                int ss_sockfd = socket(AF_INET, SOCK_STREAM, 0);
                if (ss_sockfd < 0) {
                    perror("Failed to create socket to Storage Server");
                    close(client_sockfd);
                    return;
                }

                struct sockaddr_in ss_addr;
                memset(&ss_addr, 0, sizeof(ss_addr));
                ss_addr.sin_family = AF_INET;
                ss_addr.sin_port = htons(target_ssi->client_port);
                inet_pton(AF_INET, target_ssi->ip, &ss_addr.sin_addr);

                if (connect(ss_sockfd, (struct sockaddr *)&ss_addr, sizeof(ss_addr)) < 0) {
                    perror("Failed to connect to Storage Server");
                    close(ss_sockfd);
                    close(client_sockfd);
                    return;
                }

                snprintf(buffer, BUFFER_SIZE, "COPY %s %s", source, destination);
                send(ss_sockfd, buffer, strlen(buffer), 0);

                // Receive acknowledgment from Storage Server
                int bytes_received = recv(ss_sockfd, buffer, BUFFER_SIZE - 1, 0);
                if (bytes_received < 0) {
                    perror("Failed to receive acknowledgment from Storage Server");
                    close(ss_sockfd);
                    close(client_sockfd);
                    return;
                }
                buffer[bytes_received] = '\0';

                close(ss_sockfd);

                if (strcmp(buffer, "COPY_SUCCESS") == 0) {
                    // Update the path_map with the new destination path
                    hashmap_insert(ns->path_map, destination, target_ssi);

                    // Update the accessible_paths of the Storage Server
                    pthread_mutex_lock(&ns->lock);
                    target_ssi->accessible_paths_count++;
                    target_ssi->accessible_paths = realloc(target_ssi->accessible_paths, target_ssi->accessible_paths_count * sizeof(char *));
                    target_ssi->accessible_paths[target_ssi->accessible_paths_count - 1] = strdup(destination);
                    pthread_mutex_unlock(&ns->lock);

                    snprintf(buffer, BUFFER_SIZE, "COPY_SUCCESS");
                    send(client_sockfd, buffer, strlen(buffer), 0);
                    snprintf(log_entry, BUFFER_SIZE, "COPY successful: '%s' to '%s' on SS: %s:%d", source, destination, target_ssi->ip, target_ssi->client_port);
                    log_message(LOG_FILE, log_entry);
                    printf("COPY successful: '%s' to '%s' on SS: %s:%d\n", source, destination, target_ssi->ip, target_ssi->client_port);
                } else {
                    // Forward the error to the client
                    send(client_sockfd, buffer, strlen(buffer), 0);
                    snprintf(log_entry, BUFFER_SIZE, "COPY failed on Storage Server: %s", buffer);
                    log_message(LOG_FILE, log_entry);
                    printf("COPY failed on Storage Server: %s\n", buffer);
                }
            }
        }
    }
    else if (strcmp(command, "INFO") == 0) {
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path
        StorageServerInfo *ssi = hashmap_search(ns, path);
        if (ssi && ssi->is_active) {
            snprintf(buffer, BUFFER_SIZE, "IP: %s Port: %d", ssi->ip, ssi->client_port);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "INFO request for '%s' directed to SS: %s:%d", path, ssi->ip, ssi->client_port);
            log_message(LOG_FILE, log_entry);
            printf("Directed INFO request for '%s' to SS: %s:%d\n", path, ssi->ip, ssi->client_port);
        }
        else {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "INFO request for '%s' failed: File not found.", path);
            log_message(LOG_FILE, log_entry);
            printf("INFO request for '%s' failed: File not found.\n", path);
        }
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

void backup(StorageServerInfo* source, StorageServerInfo* destination){
    // Connect to the Storage Server and send BACKUP command
    int ss_sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (ss_sockfd < 0) {
        perror("Failed to create socket to Storage Server");
        return;
    }

    struct sockaddr_in ss_addr;
    memset(&ss_addr, 0, sizeof(ss_addr));
    ss_addr.sin_family = AF_INET;
    ss_addr.sin_port = htons(source->client_port);
    inet_pton(AF_INET, source->ip, &ss_addr.sin_addr);

    if (connect(ss_sockfd, (struct sockaddr *)&ss_addr, sizeof(ss_addr)) < 0) {
        perror("Failed to connect to Storage Server");
        close(ss_sockfd);
        return;
    }

    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, "BACKUP_START %s %d", destination->ip ,destination->client_port);
    send(ss_sockfd, buffer, strlen(buffer), 0);

    // Receive acknowledgment from Storage Server
    int bytes_received = recv(ss_sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        perror("Failed to receive acknowledgment from Storage Server");
        close(ss_sockfd);
        return;
    }
    buffer[bytes_received] = '\0';

    close(ss_sockfd);

    if (strcmp(buffer, "BACKUP_SUCCESS") == 0) {
        // Update the backup field of the source
        // source->backup = destination;
        printf("BACKUP successful: '%s' to '%s' on SS: %s:%d\n", source->accessible_paths[0], destination->accessible_paths[0], destination->ip, destination->client_port);
    } else {
        printf("BACKUP failed on Storage Server: %s\n", buffer);
    }
}

void *periodic_backup(void *arg) {
    NamingServer *ns = (NamingServer *)arg;

    while (1) {
        sleep(30); // Sleep for 5 minutes (adjust the interval as needed)

        pthread_mutex_lock(&ns->lock);
        printf("backup\n");

        // Iterate over all active storage servers
        for (int i = 0; i < MAX_STORAGE_SERVERS; i++) {
            if (ns->storage_servers[i].id != -1 && ns->storage_servers[i].is_active) {
                StorageServerInfo *source_ssi = &ns->storage_servers[i];

                // Find the next two active storage servers
                StorageServerInfo *backup1 = NULL;
                StorageServerInfo *backup2 = NULL;

                int found = 0;
                for (int j = (i + 1) % MAX_STORAGE_SERVERS; found < 2 && j != i; j = (j + 1) % MAX_STORAGE_SERVERS) {
                    if (ns->storage_servers[j].id != -1 && ns->storage_servers[j].is_active) {
                        if (ns->storage_servers[j].id != source_ssi->id) {
                            if (backup1 == NULL) {
                                backup1 = &ns->storage_servers[j];
                                found++;
                            } else if (backup2 == NULL && backup1->id != ns->storage_servers[j].id) {
                                backup2 = &ns->storage_servers[j];
                                found++;
                            }
                        }
                    }

                    // Break if we've looped back to the starting point
                    if (j == MAX_STORAGE_SERVERS - 1) {
                        j = -1; // Will become 0 on next iteration
                    }
                    if (j == i) {
                        break;
                    }
                }

                // Send backup instructions to the source storage server
                if (backup1 != NULL) {
                    backup(source_ssi, backup1);
                }
                if (backup2 != NULL) {
                    backup(source_ssi, backup2);
                }
            }
        }

        pthread_mutex_unlock(&ns->lock);
    }

    return NULL;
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

    pthread_t backup_thread;
    if (pthread_create(&backup_thread, NULL, periodic_backup, (void *)ns) != 0) {
        perror("Failed to create periodic backup thread");
        return 1;
    }
    pthread_detach(backup_thread);
    
    start_naming_server(ns);

    destroy_naming_server(ns);

    return 0;
}
