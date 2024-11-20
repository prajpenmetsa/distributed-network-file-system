#include "defs.h"


#define MAX_STORAGE_SERVERS 100
#define HASH_MAP_SIZE 256
#define MAX_CACHE_SIZE 100
#define LOG_FILE "naming_server.log"


typedef struct BackupServerInfo {
    int id;
    char ip[INET_ADDRSTRLEN];
    int client_port;
} BackupServerInfo;

typedef struct StorageServerInfo{
    int id;
    char ip[INET_ADDRSTRLEN];
    int nm_port;

    char** accessible_paths;
    int accessible_paths_count;

    int client_port;
    
    int is_active;
    time_t last_heartbeat;

    struct StorageServerInfo *next;
    char* root;
    BackupServerInfo backup_servers[2];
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

    LRUNode *cache;
    int cache_size;

    StorageServerInfo *storage_server_list_head;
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
void hashmap_remove(HashMap *map, const char *key);
void log_message(const char *filename, const char *message);
NamingServer* create_naming_server(int port);
void destroy_naming_server(NamingServer *ns);
int register_storage_server(NamingServer *ns, const char *ip, int nm_port, int client_port, const char *accessible_paths, int id);
void handle_client_request(NamingServer *ns, int client_sockfd);
void* client_handler(void *arg);
void start_naming_server(NamingServer *ns);
void update_heartbeat(NamingServer *ns, int ss_id);
void* failure_detector(void* arg);
void mark_storage_server_as_failed(NamingServer *ns, int ss_id);