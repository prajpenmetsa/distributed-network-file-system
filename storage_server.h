#include "defs.h"

#define BUFFER_SIZE 1024
#define LOG_FILE "storage_server.log"

typedef struct BackupServerInfo {
    int id;
    char ip[INET_ADDRSTRLEN];
    int port;
} BackupServerInfo;

// Storage Server Structure
typedef struct {
    int id;
    int sockfd;
    struct sockaddr_in server_addr;
    char accessible_paths[BUFFER_SIZE];
    BackupServerInfo backup_servers[2];
    char* root;
} StorageServer;

// Client Handler Arguments Structure
typedef struct {
    StorageServer *ss;
    int client_sockfd;
} ClientHandlerArgs;

// AsyncWriteArgs Structure (Global Definition)
typedef struct {
    char *path;
    char *data;
    int data_length;
} AsyncWriteArgs;



// Function Prototypes
void error(const char *msg);
void log_message(const char *filename, const char *message);
StorageServer* create_storage_server(const char *ip, int nm_port, int client_port, const char *accessible_paths);
void destroy_storage_server(StorageServer *ss);
void register_with_naming_server(StorageServer *ss, const char *ip, int nm_port, int client_port, int id);
void handle_client_request(StorageServer *ss, int client_sockfd);
void* client_handler(void *arg);
void start_storage_server(StorageServer *ss, int client_port);
void* asynchronous_write_handler(void *arg);
void* heartbeat_sender(void* arg);
void send_heartbeat_to_naming_server(char* ip, int nm_port, int id);
