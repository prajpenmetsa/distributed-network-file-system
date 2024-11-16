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
