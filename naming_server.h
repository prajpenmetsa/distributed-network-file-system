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
#include <ifaddrs.h>
#include <netdb.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <ctype.h>

#define BUFFER_SIZE 1024
#define MAX_STORAGE_SERVERS 100
#define HASH_MAP_SIZE 256
#define MAX_CACHE_SIZE 100
#define LOG_FILE "naming_server.log"

// Error Codes
#define ERR_FILE_NOT_FOUND "ERR_FILE_NOT_FOUND"
#define ERR_WRITE_FAILED "ERR_WRITE_FAILED"
#define ERR_DELETE_FAILED "ERR_DELETE_FAILED"
#define ERR_UNKNOWN_COMMAND "ERR_UNKNOWN_COMMAND"
#define REGISTER_SUCCESS "REGISTER_SUCCESS"
#define READ_SUCCESS "READ_SUCCESS"
#define WRITE_SUCCESS "WRITE_SUCCESS"
#define DELETE_SUCCESS "DELETE_SUCCESS"
#define STREAM_SUCCESS "STREAM_SUCCESS"

typedef struct {
    int id;
    char ip[INET_ADDRSTRLEN];
    int nm_port;
    char accessible_paths[BUFFER_SIZE];
    int client_port;
} StorageServerInfo;

// Hash Node for Path Management
typedef struct HashNode {
    char *key; // file path
    StorageServerInfo *value;
    StorageServerInfo *backup;
    struct HashNode *next;
} HashNode;

// HashMap Structure
typedef struct {
    HashNode **buckets;
    int num_buckets;
    pthread_mutex_t *locks; // One mutex per bucket for thread safety
} HashMap;

// LRU Node for Cache Management
typedef struct LRUNode {
    char *key;
    StorageServerInfo *value;
    struct LRUNode *prev;
    struct LRUNode *next;
} LRUNode; 

// Naming Server Structure
typedef struct {
    int sockfd;
    struct sockaddr_in server_addr;
    StorageServerInfo storage_servers[MAX_STORAGE_SERVERS];
    int storage_server_count;
    pthread_mutex_t lock; // Protects storage_servers array

    HashMap *path_map;
    char** accessible_paths;
    int accessible_paths_count;

    LRUNode *cache;
    int cache_size;
} NamingServer;

// Client Handler Arguments Structure
typedef struct {
    NamingServer *ns;
    int client_sockfd;
} ClientHandlerArgs;

void error(const char *msg);
HashMap* create_hashmap(int num_buckets);
unsigned int hash_function(const char *key, int num_buckets);
void hashmap_insert(HashMap *map, const char *key, StorageServerInfo *value);
StorageServerInfo* hashmap_search(NamingServer* nm, const char *key);
void destroy_hashmap(HashMap *map);
void log_message(const char *filename, const char *message);
NamingServer* create_naming_server(int port);
void destroy_naming_server(NamingServer *ns);
void register_storage_server(NamingServer *ns, const char *ip, int nm_port, int client_port, const char *accessible_paths, int id);
void handle_client_request(NamingServer *ns, int client_sockfd);
void* client_handler(void *arg);
void start_naming_server(NamingServer *ns);