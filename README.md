# Network File System Project

## Introduction

This project is an implementation of a simple network (or distributed) file system from scratch. The major components of the network file system (NFS) are:

- **Clients**: Systems or users requesting access to files within the network file system. They initiate various file-related operations such as reading, writing, deleting, streaming, and more.
- **Naming Server (NM)**: A central hub that orchestrates communication between clients and storage servers. It provides clients with information about the specific storage server where a requested file or folder resides.
- **Storage Servers (SS)**: Servers responsible for the physical storage and retrieval of files and folders. They manage data persistence and distribution across the network.

## Setup and Running the Project

### Prerequisites

- C compiler (e.g., GCC)
- Make
- Git

### Clone the Repository

```sh
git clone https://github.com/githubnext/workspace-blank.git
cd workspace-blank
```

### Build the Project

```sh
make all
```

### Run the Naming Server

```sh
./naming_server
```

### Run a Storage Server

```sh
./storage_server <NM_IP> <NM_PORT> <CLIENT_PORT> <ACCESSIBLE_PATHS>
```

### Run a Client

```sh
./client <NM_IP> <NM_PORT>
```

## Usage Examples

### Example 1: Reading a File

Client:

```sh
READ /path/to/file.txt
```

Naming Server:

```sh
IP: 10.2.141.242 Port: 5050
```

Client sends request to Storage Server:

```sh
OSN TA's are the best especially _________
```

### Example 2: Streaming an Audio File

Client:

```sh
STREAM /path/to/audio.mp3
```

Naming Server:

```sh
IP: 10.2.141.242 Port: 5050
```

Client sends request to Storage Server. Storage Server sends music packets to client. Client uses a music player to stream audio files from the input packet.

### Example 3: Creating a File

Client:

```sh
CREATE /path/to/directory newfile.txt
```

Naming Server:

```sh
Sends the path and name to be created to Storage Server
```

Storage Server sends acknowledgment to Naming Server. Naming Server sends acknowledgment to Client.

### Example 4: Copying a File

Client:

```sh
COPY /source/path /destination/path
```

Naming Server:

```sh
Looks whether the given source and destination paths are available. Handles the copy operation between different Storage Servers or among the same Storage Server.
```

Destination Storage Server sends acknowledgment to Naming Server. Naming Server sends acknowledgment to Client.


---

#### **1. Read File**

**Description:**
The **Read File** functionality allows clients to retrieve the contents of a specified file from the storage server through the naming server.

**How It Works:**
1. The client sends a `READ` request with the file path to the naming server.
2. The naming server directs the request to the appropriate storage server.
3. The storage server reads the file content and sends it back to the client.
4. The client displays the file content to the user.

**How to Run:**
1. **Start the Naming Server:**
   ```bash
   ./naming_server 5000
   ```
2. **Start the Storage Server:**
   ```bash
   ./storage_server <NM_IP> 5000 6000 "./tmp/file1.txt,./tmp/file2.txt"
   ```
   - Replace `<NM_IP>` with the IP address of the naming server.
3. **Start the Client:**
   ```bash
   ./client <NM_IP> 5000
   ```
   - Replace `<NM_IP>` with the IP address of the naming server.
4. **Execute Read Operation:**
   - In the client menu, select option `1` for **Read File**.
   - Enter the file path (e.g., `./tmp/file1.txt`).
   - The client will display the file content.

**How to Test:**
- **Successful Read:**
  - Ensure that the specified file exists in the storage server's accessible paths.
  - Verify that the client correctly displays the file content.
  
- **File Not Found:**
  - Attempt to read a non-existent file.
  - Verify that the client receives and displays the `ERR_FILE_NOT_FOUND` error.

---

#### **2. Write File (Synchronous & Asynchronous)**

**Description:**
The **Write File** functionality enables clients to write data to a specified file on the storage server. Clients can choose between synchronous and asynchronous write modes.

**How It Works:**
1. **Synchronous Write:**
   - The client sends a `WRITE` request with the file path and data length, specifying `--SYNC`.
   - The storage server processes the write operation immediately and sends a `WRITE_SUCCESS` acknowledgment upon completion.
   
2. **Asynchronous Write:**
   - The client sends a `WRITE` request with the file path and data length without the `--SYNC` flag.
   - The storage server acknowledges the request with `WRITE_PENDING` and processes the write operation in the background.
   - The client is notified upon completion of the write operation.

**How to Run:**
1. **Start the Naming Server and Storage Server** as described in the **Read File** section.
2. **Start the Client:**
   ```bash
   ./client <NM_IP> 5000
   ```
3. **Execute Write Operation:**
   - In the client menu, select option `2` for **Write File**.
   - Enter the file path (e.g., `./tmp/file2.txt`).
   - Enter the data to write (e.g., `hello world`).
   - Choose write mode:
     - Enter `y` for **Synchronous Write**.
     - Enter `n` for **Asynchronous Write**.

**How to Test:**
- **Synchronous Write:**
  - Choose synchronous mode.
  - Verify that the data is immediately appended to the specified file.
  - Check the storage server logs for confirmation.
  
- **Asynchronous Write:**
  - Choose asynchronous mode.
  - Verify that the client receives a `WRITE_PENDING` acknowledgment.
  - Confirm that the data is eventually appended to the specified file after a short delay.
  - Check the storage server logs for asynchronous write confirmation.

- **Error Handling:**
  - Attempt to write to a read-only file or a non-existent path.
  - Verify that appropriate error messages (`ERR_WRITE_FAILED` or `ERR_MEMORY_ALLOCATION`) are received by the client.

---

#### **3. Get All Paths**

**Description:**
The **Get All Paths** functionality allows clients to retrieve a list of all accessible file paths from the storage server via the naming server.

**How It Works:**
1. The client sends a `GET` request to the naming server.
2. The naming server directs the request to the appropriate storage server.
3. The storage server processes the `GET` request by formatting the accessible paths (replacing commas with newlines) and sends the list back to the client.
4. The client displays the list of accessible paths to the user.

**How to Run:**
1. **Start the Naming Server and Storage Server** as described in the **Read File** section.
2. **Start the Client:**
   ```bash
   ./client <NM_IP> 5000
   ```
3. **Execute Get All Paths Operation:**
   - In the client menu, select option `5` for **Get All Paths**.
   - The client will display the list of accessible paths.


# Create

Client Request Handling:
The client sends a CREATE command with the specified path and name.
Naming Server Actions:
Checks if the full path already exists in the path_map.
Selects an appropriate storage server to handle the creation.
Sends the CREATE command to the storage server.
Updates the path_map and accessible paths upon successful creation.
Storage Server Actions:
Creates the empty file at the specified location.
Sends an acknowledgment back to the naming server.
Acknowledgments:
The naming server sends an acknowledgment back to the client upon successful creation.
Dynamic Updates:
The naming server dynamically adds the new path to the path_map and the storage server's accessible paths.
Error Handling:
Appropriate error messages are sent if the path already exists or creation fails.


# COPY
Client Request Handling:
The client sends a COPY command with the source and destination paths.
Naming Server Actions:
Checks if the source exists and the destination is valid.
Decides where to perform the copy operation.
Sends the COPY command to the appropriate storage server.
Updates the path_map and accessible paths upon successful copying.
Storage Server Actions:
Performs the file copy operation locally.
Sends an acknowledgment back to the naming server.
Acknowledgments:
The naming server sends an acknowledgment back to the client upon successful copying.
Dynamic Updates:
The naming server dynamically adds the new destination path to the path_map and the storage server's accessible paths.
Error Handling:
Appropriate error messages are sent if the source is not found or the destination already exists.

B. Naming Server Handles Copying Between Different Storage Servers
To handle copying between different SSs, the naming_server.c needs to be updated to:

Determine if the Source and Destination Are on Different SSs:
Use the path_map to find the StorageServerInfo for both source and destination paths.
Coordinate the Copy Operation Between SSs:
If the source and destination are on different SSs:
Send a COPY_FROM command to the source SS to send the file/directory to the destination SS.
Send a COPY_TO command to the destination SS to receive the file/directory from the source SS.
Update the path_map and Accessible Paths:
Add the destination path to the path_map and update the accessible paths of the destination SS.


# delete
Removing Nested Paths:

After successfully deleting the specified path, the code iterates over all buckets in the path_map to find and remove any keys that start with the deleted path. This ensures that all nested files and directories are also removed from the path_map.
The starts_with function is used to check if a key starts with the given path.
Thread Safety:

Locks each bucket's mutex before traversing and modifying it to ensure thread-safe operations.
Memory Management:

Frees the memory allocated for the keys.
Important: Similar to hashmap_remove, ensure that if value and backup pointers need to be freed, do so appropriately to avoid memory leaks.
Updating Accessible Paths:

Removes the deleted path from the accessible_paths of the respective Storage Server.


# Add Order of Requests: Flow of Operations for each specification


# Broad Overview of Threading in Each Component





# TERMINAL COMMANDS:

Terminal 1: ./naming_server 5000

Terminal 2: ./storage_server 172.20.10.3 5000 6000 "./tmp/file1.txt,./tmp/file2.txt"

Terminal 3: ./client 172.20.10.3 5000

Enter your choice (1-6): 1
Enter file path to read: ./tmp/file1.txt
Sent request: READ ./tmp/file1.txt
Sent request: READ ./tmp/file1.txt
----- File Contents -----
helloREAD_SUCCESS
----- End of File -----



# UNIMPLEMENTED STUFF:

- when sending data from SS while registering, you need to send the ss ip, for some reason the nm’s ip is coming

# INITIALIZATION

- Partially Implemented:
Dynamic IP Handling: The SS uses its own IP to register, but dynamic updates post-initialization are not yet handled.

- Unimplemented:
Dynamic Addition of Storage Servers Post-Initialization: Currently, new SS instances can register, but ensuring NM can handle dynamic additions seamlessly needs verification.

# Storage server

- Unimplemented:
Adding New Storage Servers Dynamically During Execution: While initial registrations work, ensuring seamless dynamic additions without restarting NM is pending.
Replication and Backup Mechanisms: Data replication across multiple SS instances for fault tolerance is not implemented.
Handling NM Commands (Create, Copy): Commands like creating empty files/directories, copying files/directories between SS instances are placeholders and not yet functional.

# NAMING SERVER

- partially Implemented:
Client Task Feedback: Currently, NM provides immediate feedback by directing clients to SS but does not handle post-operation acknowledgments from SS to relay to clients.

- Unimplemented:
Commands for Creating and Copying Files/Directories: CREATE and COPY commands are present as placeholders but lack functional implementations.
Replication and Backup Feedback: NM does not yet handle replication status or failure detections.


# CLIENT

- how to test streaming

- Unimplemented:
Copying Files/Directories Between SS: No client-side implementation for COPY requests.
Creating Files/Folders: No client-side implementation for CREATE requests.


# 3.2 Multiple Clients

- Test: Concurrent Client Access: Both NM and SS utilize multi-threading to handle multiple client connections simultaneously. AND Thread Safety: Mutexes are used in NM's hash map and storage server's file operations to prevent race conditions.

- Partially Implemented: Exclusive Write Access: The current implementation locks file operations but needs verification to ensure only one write occurs at a time.


# 3.4 Search in Naming Servers

- Test: Efficient Search: Utilizes a hash map to map file paths to their respective SS, enhancing search efficiency. AND Logging: Logs all search operations and their outcomes.

- UnImplemented: LRU Caching: LRU caching for recent searches is not yet implemented.


# 3.5 Backing Up Data
Unimplemented:
Failure Detection: NM does not currently detect SS failures.
Replication Strategy: Data replication across multiple SS instances is not implemented.
Asynchronous Duplication: Duplication of write commands across replicas is not implemented.


# 3.6 Redundancy [BONUS]
Unimplemented: SS Recovery: No mechanisms for SS recovery and synchronization of duplicated data upon reconnection.








1) Determine if the source and destination paths are on different SSs.
2) Coordinate between the SSs to transfer the file or directory from the source SS to the destination SS.