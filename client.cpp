// Echo client. Works with all three servers.
// Usage: ./client [server-ip] [connections]
//   ./client                    one connection to this machine
//   ./client 127.0.0.1 1000     1000 connections; every line you type is sent by all of them
#include "common.h"

#include <chrono>           // measuring time
#include <string>           // string, getline
#include <vector>           // vector

using namespace std;        // lets us write cout instead of std::cout

const size_t MAX_LINE = 4000;   // longest line we send; small enough to fit in socket buffers

// Open one connection to the server and return its fd.
int connectToServer(const char* ip) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);           // create an IPv4 TCP socket
    if (fd < 0) fail("socket");                         // "Too many open files" = see ulimit -n

    sockaddr_in server{};                               // the server's address
    server.sin_family = AF_INET;                        // IPv4
    server.sin_port = htons(PORT);                      // same port as the server
    if (inet_pton(AF_INET, ip, &server.sin_addr) != 1) {    // convert text IP to binary
        cerr << "Invalid IP address: " << ip << endl;
        exit(1);
    }

    if (connect(fd, (sockaddr*)&server, sizeof(server)) < 0)    // connect to the server
        fail("connect");
    return fd;
}

// Send the whole message, even if send() takes only a part at a time.
void sendAll(int fd, const string& message) {
    size_t sent = 0;                                    // bytes sent so far
    while (sent < message.size()) {                     // until everything is sent
        ssize_t n = send(fd, message.data() + sent, message.size() - sent, MSG_NOSIGNAL);
        if (n < 0) fail("send");
        sent += n;                                      // count what was sent
    }
}

// Receive exactly "size" bytes, because TCP may deliver a message in several parts.
string receiveAll(int fd, size_t size) {
    string reply;                                       // what we have received so far
    char buffer[BUFFER_SIZE];                           // place to store each part
    while (reply.size() < size) {                       // until the whole message is back
        ssize_t n = recv(fd, buffer, sizeof(buffer), 0);    // wait for the next part
        if (n < 0) fail("recv");
        if (n == 0) {                                   // 0 = the server closed the connection
            cerr << "Server closed the connection" << endl;
            exit(1);
        }
        reply.append(buffer, n);                        // add this part
    }
    return reply;
}

int main(int argc, char** argv) {
    const char* ip = argc > 1 ? argv[1] : "127.0.0.1";  // first argument, or this machine
    int count = argc > 2 ? atoi(argv[2]) : 1;           // second argument, or 1 connection
    if (count < 1) {                                    // atoi gives 0 for text like "abc"
        cerr << "Usage: " << argv[0] << " [server-ip] [connections]" << endl;
        return 1;
    }

    vector<int> fds;                                    // one fd per simulated client
    for (int i = 0; i < count; ++i)                     // open all connections...
        fds.push_back(connectToServer(ip));             // ...and keep every one of them open
    cout << count << " connected. Type a message (Ctrl+D to quit)." << endl;

    string line;                                        // one line typed by the user
    while (getline(cin, line)) {                        // read lines until Ctrl+D
        if (line.size() > MAX_LINE) {                   // too long for the socket buffers
            cerr << "Line too long (max " << MAX_LINE << ")" << endl;
            continue;                                   // skip it and read the next line
        }

        vector<string> messages;                        // a different message for each client,
        for (int i = 0; i < count; ++i)                 // so we notice if replies get mixed up
            messages.push_back("Client " + to_string(i + 1) + ": " + line + "\n");

        auto start = chrono::steady_clock::now();       // start the stopwatch

        for (int i = 0; i < count; ++i)                 // FIRST everyone sends,
            sendAll(fds[i], messages[i]);               // so the server has many clients at once

        int correct = 0;                                // how many got their own message back
        for (int i = 0; i < count; ++i) {               // THEN everyone reads their reply
            string reply = receiveAll(fds[i], messages[i].size());
            if (reply == messages[i]) ++correct;        // is it exactly what this client sent?
            if (i < 3) cout << "Echo: " << reply;       // show only the first 3 replies
        }

        auto time = chrono::steady_clock::now() - start;   // stop the stopwatch
        cout << correct << "/" << count << " correct replies in "
             << chrono::duration<double, milli>(time).count() << " ms" << endl;
    }

    for (int fd : fds) close(fd);                       // disconnect everyone
}
