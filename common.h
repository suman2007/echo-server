// common.h - code that is the same for all three servers.
// Keeping it here means each server file shows only select / poll / epoll.
#pragma once                // include this file only once per program

#include <arpa/inet.h>      // sockaddr_in, htons, htonl, inet_pton
#include <sys/socket.h>     // socket, bind, listen, accept, send, recv
#include <unistd.h>         // close

#include <cstdio>           // perror (prints the reason a system call failed)
#include <cstdlib>          // exit
#include <iostream>         // std::cout

const int PORT = 8080;          // port the server listens on
const int BUFFER_SIZE = 1024;   // most bytes we read in one go

// Print the error and stop the program.
inline void fail(const char* what) {
    perror(what);           // e.g. "bind: Address already in use"
    exit(1);                // a non-zero exit code means failure
}

// Create a socket that is ready to accept clients, and return its fd.
// (fd = file descriptor: the integer Linux uses to identify an open socket.)
inline int createServerSocket() {
    int serverFd = socket(AF_INET, SOCK_STREAM, 0);     // AF_INET = IPv4, SOCK_STREAM = TCP
    if (serverFd < 0) fail("socket");                   // system calls return -1 on error

    int yes = 1;                                        // value that turns the option on
    setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR,      // allow restarting the server at once,
               &yes, sizeof(yes));                      // without "Address already in use"

    sockaddr_in address{};                              // the address to listen on ({} = all zeros)
    address.sin_family = AF_INET;                       // IPv4
    address.sin_addr.s_addr = htonl(INADDR_ANY);        // accept on every network interface
    address.sin_port = htons(PORT);                     // htons = convert to network byte order

    if (bind(serverFd, (sockaddr*)&address, sizeof(address)) < 0)   // attach socket to the port
        fail("bind");
    if (listen(serverFd, SOMAXCONN) < 0)                // start listening; SOMAXCONN = longest queue
        fail("listen");

    return serverFd;                                    // the caller waits on this fd
}

// Accept one waiting client. Returns its fd, or -1 on error.
inline int acceptClient(int serverFd) {
    int clientFd = accept(serverFd, nullptr, nullptr);  // new fd just for this client
    if (clientFd < 0) {                                 // e.g. the client already left
        perror("accept");                               // report it, but keep the server running
        return -1;
    }
    std::cout << "Client " << clientFd << " connected" << std::endl;
    return clientFd;
}

// Read once from a client and send the same bytes back.
// Returns false when the client is gone and its fd should be closed.
inline bool echo(int clientFd) {
    char buffer[BUFFER_SIZE];                                   // place to store the received bytes
    ssize_t received = recv(clientFd, buffer, sizeof(buffer), 0);   // number of bytes read
    if (received <= 0) return false;                            // 0 = client closed, -1 = error

    ssize_t sent = 0;                                           // how many bytes are sent so far
    while (sent < received) {                                   // send() may send only a part
        ssize_t n = send(clientFd, buffer + sent,               // continue after the sent part
                         received - sent, MSG_NOSIGNAL);        // NOSIGNAL: return -1 instead of
                                                                // killing us if the client is gone
        if (n < 0) return false;                                // sending failed
        sent += n;                                              // count what was sent
    }
    return true;                                                // client is still connected
}

// Close a client's socket.
inline void closeClient(int clientFd) {
    close(clientFd);                                            // give the fd back to the system
    std::cout << "Client " << clientFd << " disconnected" << std::endl;
}
