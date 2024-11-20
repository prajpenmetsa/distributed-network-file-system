# Network File System Project

## Introduction

This project implements a simple Network File System (NFS) from scratch, mirroring the architecture and functionality of distributed file systems like the Hadoop Distributed File System (HDFS). The system consists of three main components:

- **Clients**: Users or systems that request access to files within the NFS. They initiate various file operations such as reading, writing, deleting, streaming, and more.
- **Naming Server (NM)**: Acts as the central hub, orchestrating communication between clients and storage servers. It maintains a directory structure and essential information about file locations.
- **Storage Servers (SS)**: Responsible for the physical storage and retrieval of files and folders. They manage data persistence and distribution across the network.

---

## Table of Contents

- [Setup and Running the Project](#setup-and-running-the-project)
  - [Prerequisites](#prerequisites)
  - [Building the Project](#building-the-project)
  - [Running the Servers and Clients](#running-the-servers-and-clients)
- [Functionality and Specifications](#functionality-and-specifications)
  - [1. Naming and Storage Servers](#1-naming-and-storage-servers)
    - [1.1 Initialization](#11-initialization)
    - [1.2 Storage Server Functionalities](#12-storage-server-functionalities)
    - [1.3 Naming Server Functionalities](#13-naming-server-functionalities)
  - [2. Client Operations](#2-client-operations)
    - [2.1 Reading, Writing, and Retrieving Information](#21-reading-writing-and-retrieving-information)
    - [2.2 Creating and Deleting Files and Folders](#22-creating-and-deleting-files-and-folders)
    - [2.3 Copying Files and Directories](#23-copying-files-and-directories)
    - [2.4 Listing All Accessible Paths](#24-listing-all-accessible-paths)
    - [2.5 Streaming Audio Files](#25-streaming-audio-files)
  - [3. Other Features](#3-other-features)
    - [3.1 Asynchronous and Synchronous Writing](#31-asynchronous-and-synchronous-writing)
    - [3.2 Multiple Clients and Concurrency](#32-multiple-clients-and-concurrency)
    - [3.3 Error Codes and Handling](#33-error-codes-and-handling)
    - [3.4 Efficient Search and LRU Caching](#34-efficient-search-and-lru-caching)
    - [3.5 Data Replication and Backup](#35-data-replication-and-backup)
    - [3.6 Logging and Bookkeeping](#36-logging-and-bookkeeping)
- [Assumptions](#assumptions)
- [Testing and Examples](#testing-and-examples)
- [Threading Overview](#threading-overview)
- [Acknowledgments](#acknowledgments)

---

## Setup and Running the Project

### Prerequisites

- **C Compiler**: GCC or Clang
- **Make**: For building the project
- **Git**: For version control
- **Network Access**: Ensure that firewalls or network policies allow communication on the specified ports
- **Music Player (Optional for Streaming)**: `mpv` or any command-line music player capable of streaming from standard input

### Building the Project

Clone the repository and navigate to the project directory:

```bash
git clone <repository_url>
cd network-file-system-project
```

Compile the project using `make`:

```bash
make
```

This will generate the executables:

- `naming_server`
- `storage_server`
- `client`

### Running the Servers and Clients

#### 1. Start the Naming Server

```bash
./naming_server <NM_PORT>
```

- `<NM_PORT>`: Port number on which the Naming Server will listen (e.g., `5000`)

Example:

```bash
./naming_server 5000
```

#### 2. Start Storage Servers

You can start multiple Storage Servers, possibly on different machines.

```bash
./storage_server <NM_IP> <NM_PORT> <CLIENT_PORT> <ID> <ACCESSIBLE_PATHS>
```

- `<NM_IP>`: IP address of the Naming Server
- `<NM_PORT>`: Port number of the Naming Server
- `<CLIENT_PORT>`: Port number on which this Storage Server will listen for client connections
- `<ID>`: Unique identifier for the Storage Server
- `<ACCESSIBLE_PATHS>`: Comma-separated list of accessible file paths (e.g., `"./data,./data/file1.txt"`)

Example:

```bash
./storage_server 192.168.1.100 5000 6000 1 "./data,./data/file1.txt"
```

**Note:** Ensure that the accessible paths exist on the Storage Server's machine.

#### 3. Start the Client

```bash
./client <NM_IP> <NM_PORT>
```

- `<NM_IP>`: IP address of the Naming Server
- `<NM_PORT>`: Port number of the Naming Server

Example:

```bash
./client 192.168.1.100 5000
```

---

## Functionality and Specifications

### 1. Naming and Storage Servers

#### 1.1 Initialization

**Naming Server Initialization:**

- The Naming Server (NM) is the central coordination point in the NFS.
- It maintains the directory structure and information about file locations.
- Starts listening on the specified port and accepts connections from Storage Servers and Clients.
- The NM's IP address and port should be known to all Storage Servers and Clients.

**Storage Server Initialization:**

- Each Storage Server (SS) registers with the NM upon startup.
- Provides the following information:
  - IP address
  - Port for NM Connection
  - Port for Client Connection
  - Unique ID
  - List of Accessible Paths
- The NM stores this information for handling client requests.

**Dynamic Addition of Storage Servers:**

- New Storage Servers can register with the NM at any time during execution.
- The NM updates its records to include the new Storage Servers.

#### 1.2 Storage Server Functionalities

**Responsibilities of Storage Servers:**

- **File Operations:**
  - **Read**: Provide file contents to clients.
  - **Write**: Accept data from clients and write to files.
  - **Delete**: Remove files or directories.
  - **Create**: Create new files or directories.
  - **Copy**: Copy files or directories locally.
  - **Get Info**: Provide file metadata (size, permissions, timestamps).
  - **Streaming**: Stream audio files to clients.

- **Interacting with NM:**
  - Register with the NM upon startup.
  - Receive commands from the NM (e.g., create, delete, copy).
  - Send heartbeats to inform the NM of active status.

**Heartbeat Mechanism:**

- Storage Servers periodically send heartbeat messages to the NM.
- Helps the NM detect failures or inactive Storage Servers.

#### 1.3 Naming Server Functionalities

**Responsibilities of the Naming Server:**

- **Managing Storage Servers:**
  - Maintain a mapping (`path_map`) of file paths to Storage Servers.
  - Update mappings when files are created, deleted, or copied.
  - Detect Storage Server failures using heartbeat messages.

- **Handling Client Requests:**
  - Receive requests from clients (e.g., READ, WRITE).
  - Determine the appropriate Storage Server for the requested operation.
  - Provide clients with the IP address and port of the Storage Server.
  - Send initial acknowledgments to clients to confirm receipt of requests.

- **Error Handling:**
  - Provide meaningful error messages when operations fail (e.g., file not found).

- **Efficient Searching:**
  - Use hash maps and LRU caching to efficiently locate files.

---

### 2. Client Operations

#### 2.1 Reading, Writing, and Retrieving Information

**Reading a File:**

- Clients can request to read a file by providing the file path.
- **Process:**
  1. Client sends `READ <path>` to the NM.
  2. NM checks the `path_map` for the file.
  3. NM provides the client with the SS's IP and port.
  4. Client connects to the SS and requests the file content.
  5. SS sends the file content to the client.

**Writing to a File:**

- Clients can write data to a file, choosing between synchronous and asynchronous modes.
- **Process:**
  1. Client sends `WRITE <path> <data_length> [--SYNC]` to the NM.
  2. NM provides the client with the SS's IP and port.
  3. Client connects to the SS and sends the data.
  4. SS processes the write operation.

**Retrieving File Information:**

- Clients can request metadata about a file.
- **Process:**
  1. Client sends `INFO <path>` to the NM.
  2. NM provides the client with the SS's IP and port.
  3. Client requests file info from the SS.
  4. SS sends the metadata to the client.

#### 2.2 Creating and Deleting Files and Folders

**Creating a File or Directory:**

- Clients can create new files or directories.
- **Process:**
  1. Client sends `CREATE <path> <name> <is_directory>` to the NM.
     - `<is_directory>`: `1` for directory, `0` for file.
  2. NM checks if the full path already exists.
  3. NM selects an appropriate SS for creation.
  4. NM sends the `CREATE` command to the SS.
  5. SS creates the file or directory and sends acknowledgment to the NM.
  6. NM updates the `path_map` and sends acknowledgment to the client.

**Deleting a File or Directory:**

- Clients can delete existing files or directories.
- **Process:**
  1. Client sends `DELETE <path>` to the NM.
  2. NM checks if the path exists.
  3. NM provides the client with the SS's IP and port.
  4. Client sends the `DELETE` request to the SS.
  5. SS deletes the file or directory and sends acknowledgment to the client.
  6. NM updates the `path_map` by removing the path and any nested paths.

#### 2.3 Copying Files and Directories

**Copying Within and Between Storage Servers:**

- Clients can copy files or directories to new locations.
- **Process:**
  1. Client sends `COPY <source> <destination>` to the NM.
  2. NM checks if the source exists and destination does not.
  3. NM determines if the operation is within the same SS or between different SSs.
  4. NM sends the `COPY` command to the appropriate SS(s).
     - For same SS: Sends command to that SS.
     - For different SSs:
       - Coordinates the transfer between source and destination SSs.
  5. SS performs the copy operation and sends acknowledgment to the NM.
  6. NM updates the `path_map` and sends acknowledgment to the client.

#### 2.4 Listing All Accessible Paths

**Getting All Paths:**

- Clients can request a list of all accessible file paths.
- **Process:**
  1. Client sends `GET [<root_path>]` to the NM.
     - `<root_path>`: Optional parameter to specify a root directory.
  2. NM collects paths from all registered SSs.
     - Filters paths starting with `<root_path>` if provided.
  3. NM sends the list of paths to the client.

#### 2.5 Streaming Audio Files

**Streaming Audio Files:**

- Clients can stream audio files directly from the SS.
- **Process:**
  1. Client sends `STREAM <path>` to the NM.
  2. NM provides the client with the SS's IP and port.
  3. Client connects to the SS and requests streaming.
  4. SS sends the audio file data in binary format.
  5. Client feeds the data into a music player (e.g., `mpv`) for playback.

---

### 3. Other Features

#### 3.1 Asynchronous and Synchronous Writing

**Asynchronous Writing:**

- Allows clients to send large amounts of data without waiting for the write operation to complete.
- SS writes data in the background and sends a `WRITE_PENDING` acknowledgment immediately.
- Upon completion, SS logs the success; clients can check logs or receive notifications.

**Synchronous Writing:**

- Clients can force a synchronous write using the `--SYNC` flag.
- SS writes the data immediately and sends a `WRITE_SUCCESS` acknowledgment upon completion.

**Handling Partial Writes:**

- If the SS fails during an asynchronous write, the NM informs the client about the failure upon next interaction.

#### 3.2 Multiple Clients and Concurrency

**Concurrent Client Access:**

- NM supports multiple clients accessing it simultaneously.
- NM sends an initial `ACK_REQUEST_RECEIVED` acknowledgment to clients upon receiving a request.
- NM uses multithreading to handle requests without blocking.

**File Access Synchronization:**

- Multiple clients can read the same file simultaneously.
- Only one client can write to a file at a time.
- If a file is being written to (synchronously or asynchronously), other clients are blocked from reading or writing until the operation is complete.

**Implementation:**

- SS uses file locking mechanisms (e.g., `fcntl` locks) to enforce exclusive write access.

#### 3.3 Error Codes and Handling

**Error Handling:**

- The system provides descriptive error codes for various failure scenarios.

**Common Error Codes:**

- `ERR_FILE_NOT_FOUND`: The requested file does not exist.
- `ERR_PATH_ALREADY_EXISTS`: The path already exists (e.g., during creation).
- `ERR_WRITE_FAILED`: The write operation failed.
- `ERR_DELETE_FAILED`: The delete operation failed.
- `ERR_UNKNOWN_COMMAND`: The command is not recognized.
- `ERR_SOURCE_NOT_FOUND`: The source file for copy does not exist.
- `ERR_DESTINATION_ALREADY_EXISTS`: The destination path for copy already exists.

**Client Handling:**

- Clients display error messages received from the NM or SS.
- Clients can handle timeouts if acknowledgments are not received promptly.

#### 3.4 Efficient Search and LRU Caching

**Efficient Search:**

- NM uses a hash map (`path_map`) to store mappings of file paths to SSs.
- This allows for quick lookup of files without linear searching.

**LRU Caching:**

- NM implements an LRU (Least Recently Used) cache for recent searches.
- Frequently accessed paths are cached to improve performance.

**Implementation:**

- The cache is updated upon each search.
- When the cache exceeds its maximum size, the least recently used entries are evicted.

#### 3.5 Data Replication and Backup

**Failure Detection:**

- NM detects SS failures using heartbeat messages.
- If an SS fails, NM marks it as inactive and stops directing client requests to it.

**Replication Strategy:**

- Data is replicated across multiple SSs for fault tolerance.
- Every file is stored on at least two SSs (once the number of SSs exceeds two).
- NM updates the `path_map` to include backup SSs.

**Asynchronous Duplication:**

- Write operations are asynchronously duplicated across replicated SSs.
- NM does not wait for acknowledgments from backup SSs during writes.

**Read Operations During Failures:**

- If an SS fails, NM directs read requests to the backup SS.

**Note:** Full implementation of data replication and backup is a complex feature and may require additional coordination between NM and SSs.

#### 3.6 Logging and Bookkeeping

**Logging:**

- NM logs every request and acknowledgment from clients and SSs.
- Logs include timestamps, IP addresses, ports, and operation details.

**Display Messages:**

- NM and SSs display relevant messages indicating the status and outcome of operations.
- Helps in monitoring and debugging the system.

**Example Log Entry:**

```
[2023-11-12 15:30:45] Received READ request for './data/file1.txt' from Client 192.168.1.101:12345
[2023-11-12 15:30:45] Directed READ request to SS 1 at 192.168.1.102:6000
```

---

## Assumptions

- **Network Environment:**
  - All machines (NM, SSs, and Clients) are connected via a network that allows TCP connections on the specified ports.
  - Firewalls are configured to allow communication between the machines.

- **Backup**
  - Stores in .

- **Unique Storage Server IDs:**
  - Each SS has a unique integer ID provided at startup.
  - IDs are used for identification and heartbeat messages.

- **Accessible Paths:**
  - The paths provided to the SS at startup are valid directories or files on the SS's machine.
  - Clients are only allowed to access these paths.

- **Client-Server Timeouts:**
  - Clients may implement timeouts if acknowledgments are not received within a reasonable timeframe.

- **Consistency During Writes:**
  - When a file is being written to, it is locked to prevent other clients from reading or writing.
  - After the write operation completes, the file is unlocked.

- **File Write Operations:**
  - The `WRITE` function overwrites the existing content of the file.
  - Asynchronous writes may not notify the client upon completion unless explicitly requested.

- **Copy Operation:**
  - When copying, the source file or directory cannot be copied into an existing file or directory.
  - The destination path must not already exist; it must be a non-existent file or directory.

- **Asynchronous Write Completion:**
  - Clients are not notified upon completion of asynchronous writes unless they check the status explicitly.

- **Cross-Platform Compatibility:**
  - The system is designed to work across different operating systems (e.g., Linux and macOS).
  - Line endings and file system differences are handled appropriately.

- **Replication Limitations:**
  - Full data replication and backup mechanisms may not handle all edge cases.
  - The initial focus is on basic replication for fault tolerance.

- **Security Considerations:**
  - Authentication and encryption are not implemented.
  - The system assumes a trusted network environment.

---

## Testing and Examples

### Example 1: Reading a File

**Client Operation:**

```bash
Enter your choice (1-9): 1
Enter file path to read: ./data/file1.txt
```

**Expected Output:**

```
Received file content:

Hello, this is a sample file.
```

**Server Logs:**

- NM logs the `READ` request and directs it to the appropriate SS.
- SS logs the successful read operation.

### Example 2: Writing to a File (Synchronous)

**Client Operation:**

```bash
Enter your choice (1-9): 2
Enter file path to write: ./data/file2.txt
Enter data to write: This is a synchronous write test.
Do you want synchronous write? (y/n): y
```

**Expected Output:**

```
Synchronous write completed successfully.
```

**Server Logs:**

- NM logs the `WRITE` request and directs it to the SS.
- SS logs the write operation and confirms completion.

### Example 3: Deleting a File

**Client Operation:**

```bash
Enter your choice (1-9): 3
Enter file path to delete: ./data/oldfile.txt
```

**Expected Output:**

```
File/Directory deleted successfully.
```

**Server Logs:**

- NM logs the `DELETE` request and updates the `path_map`.
- SS logs the deletion operation.

### Example 4: Creating a Directory

**Client Operation:**

```bash
Enter your choice (1-9): 6
Do you want to create a file or a directory? (f/d): d
Enter path where to create: ./data
Enter name of file/directory to create: new_folder
```

**Expected Output:**

```
File/Directory created successfully.
```

**Server Logs:**

- NM logs the `CREATE` request and updates the `path_map`.
- SS creates the directory and sends acknowledgment.

### Example 5: Copying a File

**Client Operation:**

```bash
Enter your choice (1-9): 7
Enter source path to copy from: ./data/file1.txt
Enter destination path to copy to: ./data/copy_of_file1.txt
```

**Expected Output:**

```
File/Directory copied successfully.
```

**Server Logs:**

- NM logs the `COPY` request and coordinates the operation.
- SS performs the copy operation.

### Example 6: Listing All Accessible Paths

**Client Operation:**

```bash
Enter your choice (1-9): 5
Enter file tree root to send (Enter if done):
```

**Expected Output:**

```
Available Paths:
./data
./data/file1.txt
./data/file2.txt
Done
```

---

## Threading Overview

- **Naming Server:**
  - Uses multithreading to handle multiple client and SS connections simultaneously.
  - Each client or SS connection is handled in a separate thread.

- **Storage Server:**
  - Uses threads to handle client connections.
  - For asynchronous writes, uses separate threads to process write operations in the background.

- **Client:**
  - Typically single-threaded, but can be extended to handle asynchronous notifications.
