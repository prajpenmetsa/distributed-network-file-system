#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <errno.h>

#define BUFFER_SIZE 1024

// Error Codes
#define ERR_FILE_NOT_FOUND "ERR_FILE_NOT_FOUND"
#define ERR_WRITE_FAILED "ERR_WRITE_FAILED"
#define ERR_DELETE_FAILED "ERR_DELETE_FAILED"
#define ERR_UNKNOWN_COMMAND "ERR_UNKNOWN_COMMAND"
#define ERR_MEMORY_ALLOCATION "ERR_MEMORY_ALLOCATION"
#define REGISTER_SUCCESS "REGISTER_SUCCESS"
#define READ_SUCCESS "READ_SUCCESS"
#define WRITE_SUCCESS "WRITE_SUCCESS"
#define DELETE_SUCCESS "DELETE_SUCCESS"
#define STREAM_SUCCESS "STREAM_SUCCESS"
#define WRITE_PENDING "WRITE_PENDING"
#define ACK_WRITE_REQUEST_RECEIVED "ACK_WRITE_REQUEST_RECEIVED"

// Client Structure
typedef struct {
    int sockfd;
    struct sockaddr_in server_addr;
} Client;

// Function Prototypes
void error(const char *msg);
Client* create_client(const char *ip, int port);
void destroy_client(Client *client);
void send_request(Client *client, const char *request);
void receive_response(Client *client);
void read_file(const char *nm_ip, int nm_port, const char *path);
void write_file(const char *nm_ip, int nm_port, const char *path, const char *data, int is_sync);
void delete_file(const char *nm_ip, int nm_port, const char *path);
void stream_audio(const char *nm_ip, int nm_port, const char *path);
void get_all_paths(const char *nm_ip, int nm_port, char* path);

// Error Handling Function
void error(const char *msg) {
    perror(msg);
    exit(1);
}

// Create a Client and Connect to Server
Client* create_client(const char *ip, int port) {
    Client *client = (Client *)malloc(sizeof(Client));
    if (client == NULL) {
        error("Failed to allocate memory for client");
    }

    client->sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (client->sockfd < 0) {
        error("Failed to create socket for client");
    }

    memset(&client->server_addr, 0, sizeof(client->server_addr));
    client->server_addr.sin_family = AF_INET;
    client->server_addr.sin_port = htons(port);

    if (inet_pton(AF_INET, ip, &client->server_addr.sin_addr) <= 0) {
        error("Invalid IP address for server");
    }

    if (connect(client->sockfd, (struct sockaddr *)&client->server_addr, sizeof(client->server_addr)) < 0) {
        error("Failed to connect to server");
    }

    return client;
}

// Destroy Client
void destroy_client(Client *client) {
    close(client->sockfd);
    free(client);
}

// Send Request to Server
void send_request(Client *client, const char *request) {
    if (send(client->sockfd, request, strlen(request), 0) < 0) {
        error("Failed to send request to server");
    }
    printf("Sent request: %s\n", request);
}

// Receive Response from Server
void receive_response(Client *client) {
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive response from server");
    }
    buffer[bytes_received] = '\0';
    printf("Server Response: %s to %d\n", buffer,client->sockfd);
}

// Read File via Naming Server and Storage Server
void read_file(const char *nm_ip, int nm_port, const char *path) {
    // Connect to Naming Server
    Client *nm_client = create_client(nm_ip, nm_port);
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "READ %s", path);
    send_request(nm_client, request);

    // Receive SS details
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(nm_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive SS details from Naming Server");
    }
    buffer[bytes_received] = '\0';

    // Check for error
    if (strncmp(buffer, "ERR_", 4) == 0) {
        printf("Naming Server Error: %s\n", buffer);
        destroy_client(nm_client);
        return;
    }

    // Parse SS IP and Port
    char ss_ip[INET_ADDRSTRLEN];
    int ss_port;
    sscanf(buffer, "IP: %s Port: %d", ss_ip, &ss_port);

    destroy_client(nm_client);

    // Connect to Storage Server
    Client *ss_client = create_client(ss_ip, ss_port);
    snprintf(request, BUFFER_SIZE, "READ %s", path);
    send_request(ss_client, request);

    // Receive file contents
    printf("----- File Contents -----\n");
    while ((bytes_received = recv(ss_client->sockfd, buffer, BUFFER_SIZE - 1, 0)) > 0) {
        buffer[bytes_received] = '\0';
        if (strcmp(buffer, READ_SUCCESS) == 0 || strcmp(buffer, STREAM_SUCCESS) == 0) {
            break;
        }
        printf("%s", buffer);
    }
    printf("\n----- End of File -----\n");

    destroy_client(ss_client);
}

// Write File via Naming Server and Storage Server
void write_file(const char *nm_ip, int nm_port, const char *path, const char *data, int is_sync) {
    // Connect to Naming Server
    Client *nm_client = create_client(nm_ip, nm_port);
    char request[BUFFER_SIZE];
    if (is_sync) {
        snprintf(request, BUFFER_SIZE, "WRITE %s %lu --SYNC", path, strlen(data));
    } else {
        snprintf(request, BUFFER_SIZE, "WRITE %s %lu", path, strlen(data));
    }
    send_request(nm_client, request);

    // Receive SS details
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(nm_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive SS details from Naming Server");
    }
    buffer[bytes_received] = '\0';

    // Check for error
    if (strncmp(buffer, "ERR_", 4) == 0) {
        printf("Naming Server Error: %s\n", buffer);
        destroy_client(nm_client);
        return;
    }

    // Parse SS IP and Port
    char ss_ip[INET_ADDRSTRLEN];
    int ss_port;
    sscanf(buffer, "IP: %s Port: %d", ss_ip, &ss_port);

    destroy_client(nm_client);

    // Connect to Storage Server
    Client *ss_client = create_client(ss_ip, ss_port);
    send_request(ss_client, request);

    // **Receive acknowledgment from the Storage Server**
    bytes_received = recv(ss_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive acknowledgment from Storage Server");
    }
    buffer[bytes_received] = '\0';
    printf("Received acknowledgment from Storage Server: %s\n", buffer);

    // **Handle responses**
    if (strcmp(buffer, "ACK_WRITE_REQUEST_RECEIVED") == 0) {
        // Send data separately
        if (send(ss_client->sockfd, data, strlen(data), 0) < 0) {
            error("Failed to send data to Storage Server");
        }
        printf("Sent data to Storage Server.\n");

        // Receive final acknowledgment
        bytes_received = recv(ss_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
        if (bytes_received < 0) {
            error("Failed to receive final acknowledgment from Storage Server");
        }
        buffer[bytes_received] = '\0';

        // **Handle responses**
        if (strcmp(buffer, WRITE_SUCCESS) == 0) {
            printf("Synchronous write completed successfully.\n");
        } else if (strcmp(buffer, WRITE_PENDING) == 0) {
            printf("Asynchronous write accepted. You will be notified upon completion.\n");
        } else {
            printf("Storage Server Response: %s\n", buffer);
        }
    }
    else {
        printf("Unexpected response from Storage Server: %s\n", buffer);
    }

    destroy_client(ss_client);
}

// Delete File via Naming Server and Storage Server
void delete_file(const char *nm_ip, int nm_port, const char *path) {
    // Connect to Naming Server
    Client *nm_client = create_client(nm_ip, nm_port);
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "DELETE %s", path);
    send_request(nm_client, request);

    // Receive SS details
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(nm_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive SS details from Naming Server");
    }
    buffer[bytes_received] = '\0';

    // Check for error
    if (strncmp(buffer, "ERR_", 4) == 0) {
        printf("Naming Server Error: %s\n", buffer);
        destroy_client(nm_client);
        return;
    }

    // Parse SS IP and Port
    char ss_ip[INET_ADDRSTRLEN];
    int ss_port;
    sscanf(buffer, "IP: %s Port: %d", ss_ip, &ss_port);

    destroy_client(nm_client);

    // Connect to Storage Server
    Client *ss_client = create_client(ss_ip, ss_port);
    snprintf(request, BUFFER_SIZE, "DELETE %s", path);
    send_request(ss_client, request);

    // Receive acknowledgment
    bytes_received = recv(ss_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive acknowledgment from Storage Server");
    }
    buffer[bytes_received] = '\0';
    printf("Storage Server Response: %s\n", buffer);

    destroy_client(ss_client);
}

// Stream Audio File via Naming Server and Storage Server
void stream_audio(const char *nm_ip, int nm_port, const char *path) {
    // Connect to Naming Server
    Client *nm_client = create_client(nm_ip, nm_port);
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "STREAM %s", path);
    send_request(nm_client, request);

    // Receive SS details
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(nm_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive SS details from Naming Server");
    }
    buffer[bytes_received] = '\0';

    // Check for error
    if (strncmp(buffer, "ERR_", 4) == 0) {
        printf("Naming Server Error: %s\n", buffer);
        destroy_client(nm_client);
        return;
    }

    // Parse SS IP and Port
    char ss_ip[INET_ADDRSTRLEN];
    int ss_port;
    sscanf(buffer, "IP: %s Port: %d", ss_ip, &ss_port);

    destroy_client(nm_client);

    // Connect to Storage Server
    Client *ss_client = create_client(ss_ip, ss_port);
    snprintf(request, BUFFER_SIZE, "STREAM %s", path);
    send_request(ss_client, request);

    // Open a pipe to mpv for streaming
    FILE *mpv_pipe = popen("mpv --no-terminal --quiet -", "w");
    if (mpv_pipe == NULL) {
        perror("Failed to open mpv pipe");
        destroy_client(ss_client);
        return;
    }

    // Receive and stream audio data
    printf("Streaming audio file: %s\n", path);
    while ((bytes_received = recv(ss_client->sockfd, buffer, BUFFER_SIZE, 0)) > 0) {
        // Check for STREAM_SUCCESS
        if (bytes_received == strlen(STREAM_SUCCESS) && strncmp(buffer, STREAM_SUCCESS, strlen(STREAM_SUCCESS)) == 0) {
            break;
        }
        fwrite(buffer, 1, bytes_received, mpv_pipe);
    }

    pclose(mpv_pipe);
    printf("Audio streaming completed.\n");

    destroy_client(ss_client);
}

// Get All Paths from Naming Server
void get_all_paths(const char *nm_ip, int nm_port, char* path){
    Client *nm_client = create_client(nm_ip, nm_port);
    if(path[0] == '\0'){
        path = "NONE";
    }
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "GET %s",path);
    send_request(nm_client, request);

    char buffer[BUFFER_SIZE];
    int bytes_received;
    printf("Available Paths:\n");
    while ((bytes_received = recv(nm_client->sockfd, buffer, BUFFER_SIZE - 1, 0)) > 0) {
        buffer[bytes_received] = '\0';
        printf("%s", buffer);
        if (bytes_received < BUFFER_SIZE - 1) {
            break; // Assume end of message
        }
    }

    destroy_client(nm_client);
}

void create_file_or_directory(const char *nm_ip, int nm_port, const char *path, const char *name, int is_directory) {
    // Connect to Naming Server
    Client *nm_client = create_client(nm_ip, nm_port);
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "CREATE %s %s %d", path, name, is_directory);
    send_request(nm_client, request);

    // Receive acknowledgment
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(nm_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive response from Naming Server");
    }
    buffer[bytes_received] = '\0';

    // Check for error
    if (strcmp(buffer, "CREATE_SUCCESS") == 0) {
        printf("File/Directory created successfully.\n");
    } else if (strncmp(buffer, "ERR_", 4) == 0) {
        printf("Naming Server Error: %s\n", buffer);
    } else {
        printf("Unexpected response from Naming Server: %s\n", buffer);
    }

    destroy_client(nm_client);
}

void copy_file_or_directory(const char *nm_ip, int nm_port, const char *source, const char *destination) {
    // Connect to Naming Server
    Client *nm_client = create_client(nm_ip, nm_port);
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "COPY %s %s", source, destination);
    send_request(nm_client, request);

    // Receive acknowledgment
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(nm_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive response from Naming Server");
    }
    buffer[bytes_received] = '\0';

    // Check for error
    if (strcmp(buffer, "COPY_SUCCESS") == 0) {
        printf("File/Directory copied successfully.\n");
    } else if (strncmp(buffer, "ERR_", 4) == 0) {
        printf("Naming Server Error: %s\n", buffer);
    } else {
        printf("Unexpected response from Naming Server: %s\n", buffer);
    }

    destroy_client(nm_client);
}

void get_file_info(const char *nm_ip, int nm_port, const char *path) {
    // Connect to Naming Server
    Client *nm_client = create_client(nm_ip, nm_port);
    char request[BUFFER_SIZE];
    snprintf(request, BUFFER_SIZE, "INFO %s", path);
    send_request(nm_client, request);

    // Receive SS details
    char buffer[BUFFER_SIZE];
    int bytes_received = recv(nm_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive SS details from Naming Server");
    }
    buffer[bytes_received] = '\0';

    // Check for error
    if (strncmp(buffer, "ERR_", 4) == 0) {
        printf("Naming Server Error: %s\n", buffer);
        destroy_client(nm_client);
        return;
    }

    // Parse SS IP and Port
    char ss_ip[INET_ADDRSTRLEN];
    int ss_port;
    sscanf(buffer, "IP: %s Port: %d", ss_ip, &ss_port);

    destroy_client(nm_client);

    // Connect to Storage Server
    Client *ss_client = create_client(ss_ip, ss_port);
    snprintf(request, BUFFER_SIZE, "INFO %s", path);
    send_request(ss_client, request);

    // Receive file info
    bytes_received = recv(ss_client->sockfd, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received < 0) {
        error("Failed to receive file info from Storage Server");
    }
    buffer[bytes_received] = '\0';
    printf("File/Directory Info:\n%s\n", buffer);

    destroy_client(ss_client);
}


int main(int argc, char *argv[]) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <NM_IP> <NM_PORT>\n", argv[0]);
        exit(1);
    }

    const char *nm_ip = argv[1];
    int nm_port = atoi(argv[2]);

    // Example Usage:
    // You can modify this part to accept user input or command-line arguments for different operations

    printf("Client Operations:\n");
    printf("1. Read File\n");
    printf("2. Write File\n");
    printf("3. Delete File/Directory\n");
    printf("4. Stream Audio File\n");
    printf("5. Get All Paths\n");
    printf("6. Create File/Directory\n");
    printf("7. Copy File/Directory\n");
    printf("8. Get File/Directory Info\n");
    printf("9. Exit\n");

    int choice;
    while (1) {
        printf("\nEnter your choice (1-9): ");
        if (scanf("%d", &choice) != 1) {
            printf("Invalid input. Please enter a number between 1 and 5.\n");
            // Clear the input buffer
            int c;
            while ((c = getchar()) != '\n' && c != EOF);
            continue;
        }
        getchar(); // Consume newline

        if (choice == 1) {
            char path[BUFFER_SIZE];
            printf("Enter file path to read: ");
            fgets(path, BUFFER_SIZE, stdin);
            path[strcspn(path, "\n")] = '\0'; // Remove newline
            read_file(nm_ip, nm_port, path);
        }
        else if (choice == 2) {
            char path[BUFFER_SIZE];
            char data[BUFFER_SIZE];
            char sync_option[BUFFER_SIZE];
            printf("Enter file path to write: ");
            fgets(path, BUFFER_SIZE, stdin);
            path[strcspn(path, "\n")] = '\0'; // Remove newline

            printf("Enter data to write: ");
            fgets(data, BUFFER_SIZE, stdin);
            data[strcspn(data, "\n")] = '\0'; // Remove newline

            printf("Do you want synchronous write? (y/n): ");
            fgets(sync_option, BUFFER_SIZE, stdin);
            int is_sync = (sync_option[0] == 'y' || sync_option[0] == 'Y') ? 1 : 0;

            write_file(nm_ip, nm_port, path, data, is_sync);
        }
        else if (choice == 3) {
            char path[BUFFER_SIZE];
            printf("Enter file path to delete: ");
            fgets(path, BUFFER_SIZE, stdin);
            path[strcspn(path, "\n")] = '\0'; // Remove newline
            delete_file(nm_ip, nm_port, path);
        }
        else if (choice == 4) {
            char path[BUFFER_SIZE];
            printf("Enter audio file path to stream: ");
            fgets(path, BUFFER_SIZE, stdin);
            path[strcspn(path, "\n")] = '\0'; // Remove newline
            stream_audio(nm_ip, nm_port, path);
        }
        else if (choice == 5){
            char path[BUFFER_SIZE];
            printf("Enter file tree root to send (Enter if done): ");
            fgets(path, BUFFER_SIZE, stdin);
            path[strcspn(path, "\n")] = '\0'; // Remove newline
            get_all_paths(nm_ip,nm_port, path);
        }
        else if (choice == 6) {
            char path[BUFFER_SIZE];
            char name[BUFFER_SIZE];
            char type_choice[BUFFER_SIZE];
            printf("Do you want to create a file or a directory? (f/d): ");
            fgets(type_choice, BUFFER_SIZE, stdin);
            type_choice[strcspn(type_choice, "\n")] = '\0'; // Remove newline
            int is_directory = (type_choice[0] == 'd' || type_choice[0] == 'D') ? 1 : 0;

            printf("Enter path where to create: ");
            fgets(path, BUFFER_SIZE, stdin);
            path[strcspn(path, "\n")] = '\0'; // Remove newline

            printf("Enter name of file/directory to create: ");
            fgets(name, BUFFER_SIZE, stdin);
            name[strcspn(name, "\n")] = '\0'; // Remove newline

            create_file_or_directory(nm_ip, nm_port, path, name, is_directory);
        }
        else if (choice == 7) {
            char source[BUFFER_SIZE];
            char destination[BUFFER_SIZE];
            printf("Enter source path to copy from: ");
            fgets(source, BUFFER_SIZE, stdin);
            source[strcspn(source, "\n")] = '\0'; // Remove newline

            printf("Enter destination path to copy to: ");
            fgets(destination, BUFFER_SIZE, stdin);
            destination[strcspn(destination, "\n")] = '\0'; // Remove newline

            copy_file_or_directory(nm_ip, nm_port, source, destination);
        }
        else if (choice == 8) {
            char path[BUFFER_SIZE];
            printf("Enter file/directory path to get info: ");
            fgets(path, BUFFER_SIZE, stdin);
            path[strcspn(path, "\n")] = '\0'; // Remove newline

            get_file_info(nm_ip, nm_port, path);
        }
        else if (choice == 9) {
            printf("Exiting client.\n");
            break;
        }
        else {
            printf("Invalid choice. Please select between 1-9.\n");
        } 
    }  
    return 0;
}
