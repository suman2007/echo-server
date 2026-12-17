// Echo server using epoll (Linux only).
// Idea: register each fd with the kernel once; it then returns only the ready ones.
#include "common.h"

#include <sys/epoll.h>      // epoll_create1, epoll_ctl, epoll_wait

using namespace std;        // lets us write cout instead of std::cout

const int MAX_EVENTS = 64;  // most ready fds we take per epoll_wait call

// Ask epoll to watch an fd for incoming data. Returns false on error.
bool watch(int epollFd, int fd) {
    epoll_event event{};            // describes what to watch
    event.events = EPOLLIN;         // EPOLLIN = "there is something to read"
    event.data.fd = fd;             // epoll gives this back, so we know which fd is ready
    return epoll_ctl(epollFd, EPOLL_CTL_ADD, fd, &event) == 0;  // ADD = add to the watch list
}

int main() {
    int serverFd = createServerSocket();    // socket that receives new connections
    int epollFd = epoll_create1(0);         // create the watch list, kept inside the kernel
    if (epollFd < 0) fail("epoll_create1");
    if (!watch(epollFd, serverFd)) fail("epoll_ctl");   // watch for new connections
    cout << "epoll server on port " << PORT << endl;

    epoll_event ready[MAX_EVENTS];          // epoll_wait writes the ready fds here

    while (true) {                          // serve forever (stop with Ctrl+C)
        // Sleep until at least one fd is ready. Returns how many are ready.
        // Arguments: the watch list, output array, its length, timeout (-1 = no limit).
        int count = epoll_wait(epollFd, ready, MAX_EVENTS, -1);
        if (count < 0) fail("epoll_wait");

        for (int i = 0; i < count; ++i) {   // only ready fds, not every client
            int fd = ready[i].data.fd;      // the fd we stored in watch()

            if (fd == serverFd) {                       // server socket = a new client waits
                int clientFd = acceptClient(serverFd);  // accept it
                if (clientFd >= 0 && !watch(epollFd, clientFd))     // start watching it
                    closeClient(clientFd);              // could not watch it: refuse it
            } else if (!echo(fd)) {                     // a client: echo, or it has left
                closeClient(fd);                        // close() also removes it from epoll
            }
        }
    }
}
