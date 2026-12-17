// Echo server using poll().
// Idea: give the kernel an array of fds; it marks the ready ones in their "revents" field.
#include "common.h"

#include <poll.h>           // poll, pollfd, POLLIN

#include <vector>           // vector

using namespace std;        // lets us write cout instead of std::cout

int main() {
    int serverFd = createServerSocket();    // socket that receives new connections
    vector<pollfd> fds;                     // everything we watch
    fds.push_back({serverFd, POLLIN, 0});   // {fd, events we want, events that happened}
                                            // POLLIN = "there is something to read"
    cout << "poll server on port " << PORT << endl;

    while (true) {                          // serve forever (stop with Ctrl+C)
        // Sleep until at least one fd is ready.
        // Arguments: the array, its length, timeout in ms (-1 = no limit).
        if (poll(fds.data(), fds.size(), -1) < 0) fail("poll");

        for (size_t i = 1; i < fds.size();) {               // check clients (index 0 is the server)
            if (fds[i].revents != 0 && !echo(fds[i].fd)) {  // something happened, and it has left?
                closeClient(fds[i].fd);                     // close its socket
                fds.erase(fds.begin() + i);                 // remove it; the next one moves to i
            } else {                                        // not ready, or echoed fine
                ++i;                                        // move to the next client
            }
        }

        if (fds[0].revents & POLLIN) {              // server socket ready = a new client waits
            int clientFd = acceptClient(serverFd);  // accept it
            if (clientFd >= 0)                      // accepted fine
                fds.push_back({clientFd, POLLIN, 0});   // watch it from the next loop on
        }
    }
}
