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
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include <stdbool.h>

#define ERR_FILE_NOT_FOUND "ERR_FILE_NOT_FOUND"
#define ERR_WRITE_FAILED "ERR_WRITE_FAILED"
#define ERR_DELETE_FAILED "ERR_DELETE_FAILED"
#define ERR_UNKNOWN_COMMAND "ERR_UNKNOWN_COMMAND"
#define ERR_MEMORY_ALLOCATION "ERR_MEMORY_ALLOCATION"
#define WRITE_SUCCESS "WRITE_SUCCESS"
#define DELETE_SUCCESS "DELETE_SUCCESS"
#define READ_SUCCESS "READ_SUCCESS"
#define STREAM_SUCCESS "STREAM_SUCCESS"
#define WRITE_PENDING "WRITE_PENDING"
#define ACK_WRITE_REQUEST_RECEIVED "ACK_WRITE_REQUEST_RECEIVED"
#define ERR_FILE_NOT_FOUND "ERR_FILE_NOT_FOUND"
#define REGISTER_SUCCESS "REGISTER_SUCCESS"
#define ERR_CREATE_FAILED "ERR_CREATE_FAILED"
#define ERR_COPY_FAILED "ERR_COPY_FAILED"
#define ERR_UNSUPPORTED_FILE_TYPE "ERR_UNSUPPORTED_FILE_TYPE"

#define BUFFER_SIZE 1024
#define HEARTBEAT_INTERVAL 5
#define HEARTBEAT_TIMEOUT 15  // Timeout threshold in seconds
#define CHECK_INTERVAL 5      // Interval to check for failed servers


// Naming_server Functions