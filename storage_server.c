#include "storage_server.h"

// Mutex for File Operations
pthread_mutex_t file_mutex = PTHREAD_MUTEX_INITIALIZER;

// Error Handling Function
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

// Logging Function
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

// Create Storage Server and Connect to Naming Server
StorageServer *create_storage_server(const char *ip, int nm_port, int client_port, const char *accessible_paths)
{
    StorageServer *ss = (StorageServer *)malloc(sizeof(StorageServer));
    if (ss == NULL)
    {
        error("Failed to allocate memory for Storage Server");
    }

    ss->sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (ss->sockfd < 0)
    {
        error("Failed to create socket for Storage Server");
    }

    memset(&ss->server_addr, 0, sizeof(ss->server_addr));
    ss->server_addr.sin_family = AF_INET;
    ss->server_addr.sin_port = htons(nm_port);

    if (inet_pton(AF_INET, ip, &ss->server_addr.sin_addr) <= 0)
    {
        error("Invalid IP address for Naming Server");
    }

    if (connect(ss->sockfd, (struct sockaddr *)&ss->server_addr, sizeof(ss->server_addr)) < 0)
    {
        error("Failed to connect to Naming Server");
    }

    strncpy(ss->accessible_paths, accessible_paths, BUFFER_SIZE - 1);
    ss->accessible_paths[BUFFER_SIZE - 1] = '\0'; // Ensure null-termination

    // Log the connection to Naming Server
    char log_entry[BUFFER_SIZE];
    snprintf(log_entry, BUFFER_SIZE, "Connected to Naming Server at %s:%d", ip, nm_port);
    log_message(LOG_FILE, log_entry);
    printf("Connected to Naming Server at %s:%d\n", ip, nm_port);

    return ss;
}

// Destroy Storage Server
void destroy_storage_server(StorageServer *ss)
{
    close(ss->sockfd);
    free(ss);
}

// Register with Naming Server
void register_with_naming_server(StorageServer *ss, const char *ip, int nm_port, int client_port, int id)
{
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, "REGISTER %s %d %d %d %s", ip, nm_port, client_port, id, ss->accessible_paths);
    if (send(ss->sockfd, buffer, strlen(buffer), 0) < 0)
    {
        error("Failed to send registration details to Naming Server");
    }

    // Log the registration
    char log_entry[BUFFER_SIZE];
    snprintf(log_entry, BUFFER_SIZE, "Sent REGISTER to Naming Server: %s", buffer);
    log_message(LOG_FILE, log_entry);
    printf("Sent REGISTER to Naming Server: %s\n", buffer);

    // Receive acknowledgment
    int bytes_received = recv(ss->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0)
    {
        error("Failed to receive acknowledgment from Naming Server");
    }
    buffer[bytes_received] = '\0';
    log_message(LOG_FILE, buffer);
    sscanf(buffer, "REGISTER_SUCCESS %s", ss->root);
    printf("Received acknowledgment from Naming Server: %s\n", buffer);
}

void handle_backup_start(StorageServer *ss, const char *ip, int port) {
    // Function to send backup data to the specified storage server

    // Create a tar.gz archive of the storage directory
    char tar_file[BUFFER_SIZE];
    snprintf(tar_file, BUFFER_SIZE, "./backup_%d.tar.gz", ss->id);
    char command[BUFFER_SIZE];
    snprintf(command, BUFFER_SIZE, "tar -czf %s -C %s .", tar_file, ss->root);
    system(command);

    // Read the tar file into memory
    FILE *file = fopen(tar_file, "rb");
    if (!file) {
        perror("Failed to open tar file for backup");
        return;
    }
    fseek(file, 0, SEEK_END);
    long data_size = ftell(file);
    rewind(file);

    char *data = malloc(data_size);
    if (!data) {
        perror("Failed to allocate memory for backup data");
        fclose(file);
        return;
    }
    fread(data, 1, data_size, file);
    fclose(file);

    // Send backup data to the specified storage server
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) {
        perror("Failed to create socket to backup server");
        free(data);
        return;
    }

    struct sockaddr_in backup_addr;
    memset(&backup_addr, 0, sizeof(backup_addr));
    backup_addr.sin_family = AF_INET;
    backup_addr.sin_port = htons(port);
    inet_pton(AF_INET, ip, &backup_addr.sin_addr);

    if (connect(sockfd, (struct sockaddr *)&backup_addr, sizeof(backup_addr)) < 0) {
        perror("Failed to connect to backup server");
        close(sockfd);
        free(data);
        return;
    }

    // Send BACKUP command to the backup storage server
    char buffer[BUFFER_SIZE];
    snprintf(buffer, BUFFER_SIZE, "BACKUP_RECIVEVE %d %ld", ss->id, data_size);
    if (send(sockfd, buffer, strlen(buffer), 0) < 0) {
        perror("Failed to send BACKUP command");
        close(sockfd);
        free(data);
        return;
    }

    // Wait for acknowledgment
    int bytes_received = recv(sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received <= 0) {
        perror("Failed to receive acknowledgment from backup server");
        close(sockfd);
        free(data);
        return;
    }
    buffer[bytes_received] = '\0';

    if (strcmp(buffer, "ACK_BACKUP") != 0) {
        fprintf(stderr, "Unexpected response from backup server: %s\n", buffer);
        close(sockfd);
        free(data);
        return;
    }

    // Send backup data
    long total_sent = 0;
    while (total_sent < data_size) {
        int bytes = send(sockfd, data + total_sent, data_size - total_sent, 0);
        if (bytes <= 0) {
            perror("Failed to send backup data");
            close(sockfd);
            free(data);
            return;
        }
        total_sent += bytes;
    }

    // Receive final acknowledgment
    bytes_received = recv(sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received <= 0) {
        perror("Failed to receive final acknowledgment from backup server");
        close(sockfd);
        free(data);
        return;
    }
    buffer[bytes_received] = '\0';

    if (strcmp(buffer, "BACKUP_SUCCESS") == 0) {
        printf("Backup sent to server %s:%d successfully.\n", ip, port);
    } else {
        fprintf(stderr, "Backup failed on server %s:%d. Response: %s\n", ip, port, buffer);
    }

    close(sockfd);
    free(data);

    // Remove temporary tar file
    remove(tar_file);
}

void store_backup_data(int source_id, const char *data, long data_size) {
    // Create backup directory if it doesn't exist
    char backup_dir[BUFFER_SIZE];
    snprintf(backup_dir, BUFFER_SIZE, "./backup_%d", source_id);

    struct stat st = {0};
    if (stat(backup_dir, &st) == -1) {
        mkdir(backup_dir, 0700);
    }

    // Save the data as a tar.gz file
    char backup_file[BUFFER_SIZE];
    snprintf(backup_file, BUFFER_SIZE, "%s/backup.tar.gz", backup_dir);

    FILE *file = fopen(backup_file, "wb");
    if (!file) {
        perror("Failed to open backup file for writing");
        return;
    }
    fwrite(data, 1, data_size, file);
    fclose(file);

    // Extract the tar.gz file to restore the directory structure
    char command[BUFFER_SIZE];
    snprintf(command, BUFFER_SIZE, "tar -xzf %s -C %s", backup_file, backup_dir);
    system(command);

    printf("Backup data stored in %s\n", backup_dir);
}
// Function to copy files
int copy_file(const char *source, const char *destination) {
    FILE *src_file = fopen(source, "rb");
    FILE *dest_file = fopen(destination, "wb");

    if (src_file == NULL || dest_file == NULL) {
        return -1;
    } else {
        size_t bytes;
        char copy_buffer[BUFFER_SIZE];
        while ((bytes = fread(copy_buffer, 1, BUFFER_SIZE, src_file)) > 0) {
            fwrite(copy_buffer, 1, bytes, dest_file);
        }
        fclose(src_file);
        fclose(dest_file);
        return 0;
    }
}

// Recursive function to copy directories
int copy_directory(const char *source, const char *destination) {
    DIR *dir = opendir(source);
    if (dir == NULL) {
        return -1;
    }

    // Create destination directory
    mkdir(destination, 0755);

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        // Skip "." and ".."
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        char src_path[BUFFER_SIZE];
        char dest_path[BUFFER_SIZE];

        snprintf(src_path, BUFFER_SIZE, "%s/%s", source, entry->d_name);
        snprintf(dest_path, BUFFER_SIZE, "%s/%s", destination, entry->d_name);

        struct stat entry_stat;
        if (stat(src_path, &entry_stat) == -1) {
            continue;
        }

        if (S_ISDIR(entry_stat.st_mode)) {
            // Recursively copy subdirectory
            copy_directory(src_path, dest_path);
        } else {
            // Copy file
            copy_file(src_path, dest_path);
        }
    }

    closedir(dir);
    return 0;
}

// Function to recursively delete a directory
int remove_directory_recursive(const char *path) {
    DIR *dir = opendir(path);
    if (!dir) {
        return -1;
    }

    struct dirent *entry;
    char full_path[BUFFER_SIZE];
    while ((entry = readdir(dir)) != NULL) {
        // Skip "." and ".."
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        snprintf(full_path, BUFFER_SIZE, "%s/%s", path, entry->d_name);

        struct stat statbuf;
        if (stat(full_path, &statbuf) == 0) {
            if (S_ISDIR(statbuf.st_mode)) {
                // Recursively delete directory
                remove_directory_recursive(full_path);
            } else {
                // Delete file
                remove(full_path);
            }
        }
    }
    closedir(dir);
    // Remove the directory itself
    return rmdir(path);
}

// Handle Client Request
void handle_client_request(StorageServer *ss, int client_sockfd)
{
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(client_sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0)
    {
        perror("Failed to receive request from client");
        log_message(LOG_FILE, "Failed to receive request from client.");
        close(client_sockfd);
        return;
    }
    buffer[bytes_received] = '\0';

    // Log the received request
    char log_entry[BUFFER_SIZE];
    snprintf(log_entry, BUFFER_SIZE, "Received request: %.1019s", buffer); // 1024 - 5
    log_message(LOG_FILE, log_entry);
    printf("Received request: %s\n", buffer);

    // Parse the command
    char command[BUFFER_SIZE];
    sscanf(buffer, "%s", command);

    pthread_mutex_lock(&file_mutex);
    if (strcmp(command, "BACKUP_START") == 0)
    {
        char dest_ip[INET_ADDRSTRLEN];
        int dest_port;
        sscanf(buffer, "%*s %s %d", dest_ip, &dest_port);

        // Handle the backup start request
        handle_backup_start(ss, dest_ip, dest_port);

        // Optionally, send acknowledgment back to the sender
        snprintf(buffer, BUFFER_SIZE, "BACKUP_STARTED");
        send(client_sockfd, buffer, strlen(buffer), 0);

    }
    else if (strcmp(command, "BACKUP_RECIVEVE") == 0) {
        int source_id;
        long data_size;
        sscanf(buffer, "%*s %d %ld", &source_id, &data_size);

        // Send acknowledgment
        snprintf(buffer, BUFFER_SIZE, "ACK_BACKUP");
        send(client_sockfd, buffer, strlen(buffer), 0);

        // Receive backup data
        char *data = malloc(data_size);
        if (!data) {
            perror("Failed to allocate memory for backup data");
            close(client_sockfd);
            return;
        }

        long total_received = 0;
        while (total_received < data_size) {
            int bytes = recv(client_sockfd, data + total_received, data_size - total_received, 0);
            if (bytes <= 0) {
                perror("Failed to receive backup data");
                free(data);
                close(client_sockfd);
                return;
            }
            total_received += bytes;
        }

        // Store backup data
        store_backup_data(source_id, data, data_size);

        free(data);

        // Send final acknowledgment
        snprintf(buffer, BUFFER_SIZE, "BACKUP_SUCCESS");
        send(client_sockfd, buffer, strlen(buffer), 0);
    }
    else if (strcmp(command, "READ") == 0)
    {
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path

        FILE *file = fopen(path, "r");
        if (file == NULL)
        {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "READ failed: File not found - %s", path);
            log_message(LOG_FILE, log_entry);
            printf("READ failed: File not found - %s\n", path);
        }
        else
        {
            // Send file contents
            while (fgets(buffer, BUFFER_SIZE, file) != NULL)
            {
                send(client_sockfd, buffer, strlen(buffer), 0);
            }
            fclose(file);
            snprintf(buffer, BUFFER_SIZE, "%s", READ_SUCCESS);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "READ successful: %s", path);
            log_message(LOG_FILE, log_entry);
            printf("READ successful: %s\n", path);
        }
    }
    else if (strcmp(command, "WRITE") == 0)
    {
        // Extract path, data_length, and sync flag
        char path[BUFFER_SIZE];
        char data_length_str[BUFFER_SIZE];
        char sync_flag[BUFFER_SIZE] = "";
        sscanf(buffer, "%s %s %s %s", command, path, data_length_str, sync_flag);
        int data_length = atoi(data_length_str);
        int is_sync = (strcmp(sync_flag, "--SYNC") == 0) ? 1 : 0;

        // **Send acknowledgment to the client**
        snprintf(buffer, BUFFER_SIZE, "ACK_WRITE_REQUEST_RECEIVED");
        send(client_sockfd, buffer, strlen(buffer), 0);

        // Receive data separately
        char *data = malloc(data_length + 1);
        if (data == NULL)
        {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_MEMORY_ALLOCATION);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "WRITE failed: Memory allocation error.");
            log_message(LOG_FILE, log_entry);
            printf("WRITE failed: Memory allocation error.\n");
        }
        else
        {
            int total_received = 0;
            while (total_received < data_length)
            {
                int bytes = recv(client_sockfd, data + total_received, data_length - total_received, 0);
                if (bytes <= 0)
                {
                    break;
                }
                total_received += bytes;
            }
            data[data_length] = '\0'; // Null-terminate if necessary

            if (is_sync)
            {
                // Synchronous write
                FILE *file = fopen(path, "w");
                if (file == NULL)
                {
                    snprintf(buffer, BUFFER_SIZE, "%s", ERR_WRITE_FAILED);
                    send(client_sockfd, buffer, strlen(buffer), 0);
                    snprintf(log_entry, BUFFER_SIZE, "WRITE failed: Unable to open file - %.1019s", path);
                    log_message(LOG_FILE, log_entry);
                    printf("WRITE failed: Unable to open file - %s\n", path);
                }
                else
                {
                    fwrite(data, 1, data_length, file);
                    fclose(file);
                    snprintf(buffer, BUFFER_SIZE, "WRITE_SUCCESS");
                    send(client_sockfd, buffer, strlen(buffer), 0);
                    snprintf(log_entry, BUFFER_SIZE, "WRITE successful: %.1019s, Data Length: %d", path, data_length);
                    log_message(LOG_FILE, log_entry);
                    printf("WRITE successful: %s, Data Length: %d\n", path, data_length);
                }
                free(data);
            }
            else
            {
                // Asynchronous write
                // Send immediate acknowledgment
                snprintf(buffer, BUFFER_SIZE, "WRITE_PENDING");
                send(client_sockfd, buffer, strlen(buffer), 0);
                snprintf(log_entry, BUFFER_SIZE, "WRITE request accepted asynchronously for path: %s", path);
                log_message(LOG_FILE, log_entry);
                printf("WRITE request accepted asynchronously for path: %s\n", path);

                // Create a background thread to write data
                AsyncWriteArgs *args = malloc(sizeof(AsyncWriteArgs));
                if (args == NULL)
                {
                    perror("Failed to allocate memory for AsyncWriteArgs");
                    snprintf(buffer, BUFFER_SIZE, "ERR_MEMORY_ALLOCATION");
                    send(client_sockfd, buffer, strlen(buffer), 0);
                    snprintf(log_entry, BUFFER_SIZE, "Asynchronous WRITE failed: Memory allocation error.");
                    log_message(LOG_FILE, log_entry);
                    printf("Asynchronous WRITE failed: Memory allocation error.\n");
                    free(data);
                }
                else
                {
                    args->path = strdup(path);
                    args->data = data; // Do not free data here
                    args->data_length = data_length;

                    pthread_t write_thread;
                    if (pthread_create(&write_thread, NULL, asynchronous_write_handler, args) != 0)
                    {
                        perror("Failed to create asynchronous write thread");
                        log_message(LOG_FILE, "Failed to create asynchronous write thread.");
                        snprintf(buffer, BUFFER_SIZE, "ERR_WRITE_FAILED");
                        send(client_sockfd, buffer, strlen(buffer), 0);
                        printf("Asynchronous WRITE failed: Unable to create thread.\n");
                        free(args->path);
                        free(args->data);
                        free(args);
                    }
                    else
                    {
                        pthread_detach(write_thread);
                    }
                }
            }
        }
    }
    else if (strcmp(command, "DELETE") == 0) {
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path

        struct stat path_stat;
        if (stat(path, &path_stat) != 0) {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "DELETE failed: Path not found - %s", path);
            log_message(LOG_FILE, log_entry);
            printf("DELETE failed: Path not found - %s\n", path);
        } else {
            int delete_result = -1;
            if (S_ISDIR(path_stat.st_mode)) {
                // Path is a directory
                delete_result = remove_directory_recursive(path);
            } else if (S_ISREG(path_stat.st_mode)) {
                // Path is a regular file
                delete_result = remove(path);
            } else {
                // Unsupported file type
                snprintf(buffer, BUFFER_SIZE, "ERR_UNSUPPORTED_FILE_TYPE");
                send(client_sockfd, buffer, strlen(buffer), 0);
                snprintf(log_entry, BUFFER_SIZE, "DELETE failed: Unsupported file type - %s", path);
                log_message(LOG_FILE, log_entry);
                printf("DELETE failed: Unsupported file type - %s\n", path);
            }

            if (delete_result == 0) {
                snprintf(buffer, BUFFER_SIZE, "DELETE_SUCCESS");
                send(client_sockfd, buffer, strlen(buffer), 0);
                snprintf(log_entry, BUFFER_SIZE, "DELETE successful: %s", path);
                log_message(LOG_FILE, log_entry);
                printf("DELETE successful: %s\n", path);
            } else {
                snprintf(buffer, BUFFER_SIZE, "%s", ERR_DELETE_FAILED);
                send(client_sockfd, buffer, strlen(buffer), 0);
                snprintf(log_entry, BUFFER_SIZE, "DELETE failed: Unable to delete - %s", path);
                log_message(LOG_FILE, log_entry);
                printf("DELETE failed: Unable to delete - %s\n", path);
            }
        }
    }
    else if (strcmp(command, "STREAM") == 0)
    {
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path

        FILE *file = fopen(path, "rb");
        if (file == NULL)
        {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "STREAM failed: File not found - %s", path);
            log_message(LOG_FILE, log_entry);
            printf("STREAM failed: File not found - %s\n", path);
        }
        else
        {
            while (1)
            {
                int bytes_read = fread(buffer, 1, BUFFER_SIZE, file);
                if (bytes_read > 0)
                {
                    send(client_sockfd, buffer, bytes_read, 0);
                }
                if (bytes_read < BUFFER_SIZE)
                {
                    break;
                }
            }
            fclose(file);
            snprintf(buffer, BUFFER_SIZE, "%s", STREAM_SUCCESS);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "STREAM successful: %s", path);
            log_message(LOG_FILE, log_entry);
            printf("STREAM successful: %s\n", path);
        }
    }
    else if (strcmp(command, "GET") == 0)
        {
            // Replace commas with newlines in accessible_paths
            char paths[BUFFER_SIZE] = "";
            strncpy(paths, ss->accessible_paths, BUFFER_SIZE - 1);
            paths[BUFFER_SIZE - 1] = '\0'; // Ensure null-termination

            // Replace commas with newlines
            for (int i = 0; i < strlen(paths); i++)
            {
                if (paths[i] == ',')
                {
                    paths[i] = '\n';
                }
            }

            // Send the formatted paths to the client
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

        // Construct full path
        char full_path[BUFFER_SIZE];
        snprintf(full_path, BUFFER_SIZE, "%s/%s", path, name);

        // Check if the path exists
        if (access(full_path, F_OK) == 0) {
            snprintf(buffer, BUFFER_SIZE, "ERR_PATH_ALREADY_EXISTS");
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "CREATE failed: Path already exists - %s", full_path);
            log_message(LOG_FILE, log_entry);
            printf("CREATE failed: Path already exists - %s\n", full_path);
        } else {
            int create_result = -1;
            if (is_directory) {
                // Create a directory
                create_result = mkdir(full_path, 0755);
            } else {
                // Create an empty file
                FILE *file = fopen(full_path, "w");
                if (file != NULL) {
                    fclose(file);
                    create_result = 0;
                }
            }

            if (create_result == 0) {
                snprintf(buffer, BUFFER_SIZE, "CREATE_SUCCESS");
                send(client_sockfd, buffer, strlen(buffer), 0);
                snprintf(log_entry, BUFFER_SIZE, "CREATE successful: %s", full_path);
                log_message(LOG_FILE, log_entry);
                printf("CREATE successful: %s\n", full_path);
            } else {
                snprintf(buffer, BUFFER_SIZE, "%s", ERR_CREATE_FAILED);
                send(client_sockfd, buffer, strlen(buffer), 0);
                snprintf(log_entry, BUFFER_SIZE, "CREATE failed: Unable to create %s - %s", is_directory ? "directory" : "file", full_path);
                log_message(LOG_FILE, log_entry);
                printf("CREATE failed: Unable to create %s - %s\n", is_directory ? "directory" : "file", full_path);
            }
        }
    }
    else if (strcmp(command, "COPY") == 0) {
        char source[BUFFER_SIZE];
        char destination[BUFFER_SIZE];
        sscanf(buffer, "%*s %s %s", source, destination); // Extract source and destination paths

        struct stat source_stat;
        if (stat(source, &source_stat) != 0) {
            snprintf(buffer, BUFFER_SIZE, "ERR_SOURCE_NOT_FOUND");
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "COPY failed: Source not found - %s", source);
            log_message(LOG_FILE, log_entry);
            printf("COPY failed: Source not found - %s\n", source);
        } else {
            // Check if destination already exists
            if (access(destination, F_OK) == 0) {
                snprintf(buffer, BUFFER_SIZE, "ERR_DESTINATION_ALREADY_EXISTS");
                send(client_sockfd, buffer, strlen(buffer), 0);
                snprintf(log_entry, BUFFER_SIZE, "COPY failed: Destination already exists - %s", destination);
                log_message(LOG_FILE, log_entry);
                printf("COPY failed: Destination already exists - %s\n", destination);
            } else {
                int copy_result = -1;
                if (S_ISDIR(source_stat.st_mode)) {
                    // Source is a directory
                    copy_result = copy_directory(source, destination);
                } else if (S_ISREG(source_stat.st_mode)) {
                    // Source is a regular file
                    copy_result = copy_file(source, destination);
                } else {
                    // Unsupported file type
                    snprintf(buffer, BUFFER_SIZE, "ERR_UNSUPPORTED_FILE_TYPE");
                    send(client_sockfd, buffer, strlen(buffer), 0);
                    snprintf(log_entry, BUFFER_SIZE, "COPY failed: Unsupported file type - %s", source);
                    log_message(LOG_FILE, log_entry);
                    printf("COPY failed: Unsupported file type - %s\n", source);
                }

                if (copy_result == 0) {
                    snprintf(buffer, BUFFER_SIZE, "COPY_SUCCESS");
                    send(client_sockfd, buffer, strlen(buffer), 0);
                    snprintf(log_entry, BUFFER_SIZE, "COPY successful: %s to %s", source, destination);
                    log_message(LOG_FILE, log_entry);
                    printf("COPY successful: %s to %s\n", source, destination);
                } else {
                    snprintf(buffer, BUFFER_SIZE, "%s", ERR_COPY_FAILED);
                    send(client_sockfd, buffer, strlen(buffer), 0);
                    snprintf(log_entry, BUFFER_SIZE, "COPY failed: Error during copy operation.");
                    log_message(LOG_FILE, log_entry);
                    printf("COPY failed: Error during copy operation.\n");
                }
            }
        }
    }
    else if (strcmp(command, "INFO") == 0) {
        char path[BUFFER_SIZE];
        sscanf(buffer, "%*s %s", path); // Extract path

        struct stat file_stat;
        if (stat(path, &file_stat) != 0) {
            snprintf(buffer, BUFFER_SIZE, "%s", ERR_FILE_NOT_FOUND);
            send(client_sockfd, buffer, strlen(buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "INFO failed: File not found - %s", path);
            log_message(LOG_FILE, log_entry);
            printf("INFO failed: File not found - %s\n", path);
        } else {
            char info_buffer[BUFFER_SIZE];
            snprintf(info_buffer, BUFFER_SIZE,
                    "Path: %s\nSize: %lld bytes\nPermissions: %o\nLast Modified: %s",
                    path,
                    file_stat.st_size,
                    file_stat.st_mode & 0777,
                    ctime(&file_stat.st_mtime));

            send(client_sockfd, info_buffer, strlen(info_buffer), 0);
            snprintf(log_entry, BUFFER_SIZE, "INFO successful: %s", path);
            log_message(LOG_FILE, log_entry);
            printf("INFO successful: %s\n", path);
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

    pthread_mutex_unlock(&file_mutex);
    close(client_sockfd);
}

// Asynchronous write handler function
void *asynchronous_write_handler(void *arg)
{
    AsyncWriteArgs *args = (AsyncWriteArgs *)arg;

    // Simulate delay for asynchronous processing
    sleep(2); // Adjust as needed for testing

    pthread_mutex_lock(&file_mutex);

    FILE *file = fopen(args->path, "a");
    if (file == NULL)
    {
        // Log error
        char log_entry[BUFFER_SIZE];
        snprintf(log_entry, BUFFER_SIZE, "Asynchronous WRITE failed: Unable to open file - %.1019s", args->path);
        log_message(LOG_FILE, log_entry);
        printf("Asynchronous WRITE failed: Unable to open file - %s\n", args->path);
    }
    else
    {
        fwrite(args->data, 1, args->data_length, file);
        fclose(file);
        // Log success
        char log_entry[BUFFER_SIZE];
        snprintf(log_entry, BUFFER_SIZE, "Asynchronous WRITE successful: %.1019s, Data Length: %d", args->path, args->data_length);
        log_message(LOG_FILE, log_entry);
        printf("Asynchronous WRITE successful: %s, Data Length: %d\n", args->path, args->data_length);
    }

    pthread_mutex_unlock(&file_mutex);

    // Free allocated memory
    free(args->path);
    free(args->data);
    free(args);

    return NULL;
}

// Client Handler Thread Function
void *client_handler(void *arg)
{
    ClientHandlerArgs *args = (ClientHandlerArgs *)arg;
    handle_client_request(args->ss, args->client_sockfd);
    free(args);
    return NULL;
}

// Start Storage Server to Listen for Clients
void start_storage_server(StorageServer *ss, int client_port)
{
    int client_sockfd;
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);

    int server_sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_sockfd < 0)
    {
        error("Failed to create client listening socket");
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(client_port);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(server_sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0)
    {
        error("Failed to bind client listening socket");
    }

    if (listen(server_sockfd, 5) < 0)
    {
        error("Failed to listen on client socket");
    }

    // Log the client listening start
    char log_entry[BUFFER_SIZE];
    snprintf(log_entry, BUFFER_SIZE, "Storage Server is listening for clients on port %d", client_port);
    log_message(LOG_FILE, log_entry);
    printf("Storage Server is listening for clients on port %d\n", client_port);

    while (1)
    {
        client_sockfd = accept(server_sockfd, (struct sockaddr *)&client_addr, &client_len);
        if (client_sockfd < 0)
        {
            perror("Failed to accept client connection");
            log_message(LOG_FILE, "Failed to accept client connection.");
            continue; // Continue accepting other connections
        }

        // Log the new client connection
        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
        snprintf(log_entry, BUFFER_SIZE, "Accepted client connection from %s:%d", client_ip, ntohs(client_addr.sin_port));
        log_message(LOG_FILE, log_entry);
        printf("Accepted client connection from %s:%d\n", client_ip, ntohs(client_addr.sin_port));

        // Create handler arguments
        ClientHandlerArgs *args = (ClientHandlerArgs *)malloc(sizeof(ClientHandlerArgs));
        if (args == NULL)
        {
            perror("Failed to allocate memory for client handler args");
            close(client_sockfd);
            continue;
        }
        args->ss = ss;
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

    close(server_sockfd);
}

void send_heartbeat_to_naming_server(char *ip, int nm_port, int id)
{

    int sockfd;
    struct sockaddr_in server_addr;

    // Create socket
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0)
    {
        perror("Failed to create socket for heartbeat");
        return;
    }

    // Set up server address
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(nm_port);
    inet_pton(AF_INET, ip, &server_addr.sin_addr);

    // Connect to naming server
    if (connect(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0)
    {
        perror("Failed to connect to Naming Server for heartbeat");
        close(sockfd);
        return;
    }

    // Send heartbeat message
    char heartbeat_msg[BUFFER_SIZE];
    snprintf(heartbeat_msg, BUFFER_SIZE, "HEARTBEAT %d", id);
    if (send(sockfd, heartbeat_msg, strlen(heartbeat_msg), 0) < 0)
    {
        perror("Failed to send heartbeat");
    }

    close(sockfd);
}

void *heartbeat_sender(void *arg)
{
    char **args = (char **)arg;
    char *ip = args[0];
    int nm_port = atoi(args[1]);
    int id = atoi(args[2]);

    while (1)
    {
        sleep(HEARTBEAT_INTERVAL); // Wait for the specified interval
        send_heartbeat_to_naming_server(ip, nm_port, id);
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    if (argc != 6)
    {
        fprintf(stderr, "Usage: %s <NM_IP> <NM_PORT> <CLIENT_PORT> <ID> <ACCESSIBLE_PATHS>\n", argv[0]);
        exit(1);
    }

    char *ip = argv[1];
    int nm_port = atoi(argv[2]);
    int client_port = atoi(argv[3]);
    int id = atoi(argv[4]);
    const char *accessible_paths = argv[5];

    StorageServer *ss = create_storage_server(ip, nm_port, client_port, accessible_paths);
    char *ip_address = get_ip_address();
    register_with_naming_server(ss, ip_address, nm_port, client_port, id);

    char *ssi[3] = {ip, argv[2], argv[4]};

    pthread_t heartbeat_thread;
    if (pthread_create(&heartbeat_thread, NULL, heartbeat_sender, (void *)&ssi) != 0)
    {
        perror("Failed to create heartbeat sender thread");
        log_message(LOG_FILE, "Failed to create heartbeat sender thread.");
        return 1;
    }
    pthread_detach(heartbeat_thread);

    start_storage_server(ss, client_port);

    destroy_storage_server(ss);

    return 0;
}
