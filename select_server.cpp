// Echo server using select().
// Idea: give the kernel a set of fds; it hands back the set with only the ready ones left.
#include "common.h"

#include <sys/select.h>     // select, fd_set, FD_ZERO, FD_SET, FD_ISSET

#include <algorithm>        // max
#include <set>              // set

using namespace std;        // lets us write cout instead of std::cout

int main() {
    int serverFd = createServerSocket();    // socket that receives new connections
    set<int> clients;                       // fds of all connected clients
    cout << "select server on port " << PORT << endl;

    while (true) {                          // serve forever (stop with Ctrl+C)
        fd_set readSet;                     // the set of fds we want to watch
        FD_ZERO(&readSet);                  // start with an empty set
        FD_SET(serverFd, &readSet);         // watch the server socket (new connections)
        int maxFd = serverFd;               // select needs to know the largest fd
        for (int fd : clients) {            // go through every client
            FD_SET(fd, &readSet);           // watch it for incoming data
            maxFd = max(maxFd, fd);         // remember the largest fd
        }

        // Sleep until at least one fd is ready.
        // Arguments: largest fd + 1, read set, write set, error set, timeout (nullptr = no limit).
        // select() CHANGES readSet, which is why we rebuild it on every loop.
        if (select(maxFd + 1, &readSet, nullptr, nullptr, nullptr) < 0) fail("select");

        for (auto it = clients.begin(); it != clients.end();) {     // check every client
            int fd = *it;                                           // this client's fd
            if (FD_ISSET(fd, &readSet) && !echo(fd)) {              // ready, but it has left?
                closeClient(fd);                                    // close its socket
                it = clients.erase(it);                             // remove it, get the next one
            } else {                                                // not ready, or echoed fine
                ++it;                                               // move to the next client
            }
        }

        if (FD_ISSET(serverFd, &readSet)) {         // server socket ready = a new client waits
            int clientFd = acceptClient(serverFd);  // accept it
            if (clientFd >= FD_SETSIZE) {           // fd_set only holds fds 0..1023
                closeClient(clientFd);              // too many clients: refuse this one
            } else if (clientFd >= 0) {             // accepted fine
                clients.insert(clientFd);           // watch it from the next loop on
            }
        }
    }
}
