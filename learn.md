# Echo server with select, poll and epoll

**Contents**
1. [The basics](#1-the-basics)
2. [select](#2-select)
3. [poll](#3-poll)
4. [epoll](#4-epoll)
5. [All three compared](#5-all-three-compared)
6. [How to run](#6-how-to-run)
7. [Practice questions](#7-practice-questions)
8. [Answers](#8-answers)

---

## 1. The basics

### The problem
`recv()` normally blocks: it waits until **one** client sends something. While the server waits for client A, it can't serve client B.

Think of a waiter with many tables. If they stand at table A until A orders, table B gets ignored. `select`, `poll` and `epoll` all let the server say: *"Wake me when **any** table needs something, and tell me which ones."*

### Words to know
| Word | Meaning |
|---|---|
| **fd** (file descriptor) | An integer that identifies an open socket, like a table number |
| **`serverFd`** | The "front door". It only tells us that a new client has arrived |
| **client fd** | Created by `accept()`, one per client. Messages travel through this one |
| **ready** | `recv` or `accept` can be called now without waiting |

### The loop all three servers share
1. Sleep until any socket is ready.
2. If it is the server socket, a new client is waiting: accept it.
3. If it is a client socket, read the data and send it back.
4. If `recv` returns 0, the client has left: close its socket.

Only the way of waiting, and of finding the ready sockets, is different.

### Shared code: [common.h](common.h)
| Function | What it does |
|---|---|
| `createServerSocket()` | `socket` → `bind` to port 8080 → `listen` |
| `acceptClient()` | Accepts one client and returns its fd (-1 on error) |
| `echo()` | Reads once and sends the same bytes back. Returns `false` if the client is gone |
| `closeClient()` | Closes the client's socket |

---

## 2. select

Code: [select_server.cpp](select_server.cpp)

**Idea:** give the kernel a set of fds. It hands back the same set with only the ready ones left.

### Step 1: Setup
```cpp
int serverFd = createServerSocket();
std::set<int> clients;
```
`clients` is our own list of connected clients. It starts empty.

### Step 2: Build the watch list (every loop)
```cpp
fd_set readSet;
FD_ZERO(&readSet);
FD_SET(serverFd, &readSet);
```
An `fd_set` is like a row of checkboxes, one per fd. `FD_ZERO` clears them all, and `FD_SET` ticks one. A `for` loop then ticks every client and records the largest fd in `maxFd`.

With the server as fd 3 and clients 4 and 5:
```
fd:       0  1  2  3  4  5
watched:  .  .  .  ✓  ✓  ✓      maxFd = 5
```

### Step 3: Sleep
```cpp
select(maxFd + 1, &readSet, nullptr, nullptr, nullptr)
```
The arguments are: largest fd + 1, read set, write set, error set, timeout (`nullptr` = wait forever). It is `maxFd + 1` because the kernel checks fds from 0 up to **but not including** that number.

**Key point: `select` overwrites `readSet`.** If only client 5 sent something, we get back:
```
fd:       0  1  2  3  4  5
ready:    .  .  .  .  .  ✓
```
That is why the set is rebuilt on every loop, and why we keep `clients` separately.

### Step 4: Serve the ready clients
```cpp
if (FD_ISSET(fd, &readSet) && !echo(fd)) {
```
| Client | What happens |
|---|---|
| Not ready | `echo` is never called, because `&&` stops early |
| Ready, sent data | `echo` sends it back and returns `true` |
| Ready, but has left | `echo` returns `false`: close it and remove it |

A disconnect also counts as "ready", because `recv` returns 0 immediately.

We write `it = clients.erase(it)` because erasing makes the old iterator invalid, and `erase` returns the next valid one.

### Step 5: Let new clients in
If `serverFd` is still ticked, accept the client and add its fd to `clients`. An `fd_set` only has boxes 0 to 1023, so a larger fd is refused.

### Example
| Event | `select` reports | Server does | `clients` |
|---|---|---|---|
| A connects | 3 | Accepts as fd 4 | {4} |
| B connects | 3 | Accepts as fd 5 | {4, 5} |
| B sends "hi" | 5 | Echoes "hi" to B | {4, 5} |
| A quits | 4 | Closes fd 4 | {5} |

---

## 3. poll

Code: [poll_server.cpp](poll_server.cpp)

**Idea:** give the kernel an array of fds. It marks the ready ones in a separate field, so our list is not destroyed.

```cpp
struct pollfd {
    int   fd;       // which socket
    short events;   // what WE want to know     (we write this)
    short revents;  // what actually HAPPENED   (the kernel writes this)
};
```
The "r" in `revents` stands for "returned".

### Step 1: Setup
```cpp
std::vector<pollfd> fds;
fds.push_back({serverFd, POLLIN, 0});
```
`POLLIN` means "tell me when there is something to read". The server is **always at index 0**, and clients start at index 1. This one vector is both the client list and the watch list.

### Step 2: Sleep
```cpp
poll(fds.data(), fds.size(), -1)
```
The arguments are: the array, its length, timeout (`-1` = wait forever). If client 5 sends a message:

| index | fd | events | revents |
|---|---|---|---|
| 0 | 3 (server) | POLLIN | 0 |
| 1 | 4 | POLLIN | 0 |
| 2 | 5 | POLLIN | **POLLIN** |

### Step 3: Serve the ready clients
```cpp
if (fds[i].revents != 0 && !echo(fds[i].fd)) {
```
**Why `!= 0` and not just `POLLIN`?** The kernel can also report `POLLHUP` (hung up) or `POLLERR` (error), even though we didn't ask for them. We still call `echo`, and it returns `false` once `recv` reports the closed or broken connection.

**Why is `++i` only in the `else`?** Erasing shifts later entries left:
```
before:             [3] [4] [5]    i = 1, client 4 has left
after erasing 4:    [3] [5]        i = 1 is now client 5
```
Doing `++i` as well would skip client 5 in this round.

### Step 4: Let new clients in
```cpp
if (fds[0].revents & POLLIN) {
```
`revents` can hold several flags at once, and `&` checks for one of them. If it is on, accept the client and `push_back` its fd.

### What improved, and what didn't
- Better: no rebuilding, no `maxFd`, no 1023 limit.
- Still slow: with 10,000 clients and one message, we still check all 10,000.

---

## 4. epoll

Code: [epoll_server.cpp](epoll_server.cpp) (Linux only)

**Idea:** the **kernel** keeps the list. Register each fd once, and it returns only the ready ones.

| Function | Meaning |
|---|---|
| `epoll_create1` | Create the list |
| `epoll_ctl` | Change the list (add, modify, remove) |
| `epoll_wait` | Sleep, then get the ready ones |

### Step 1: Create the list
```cpp
int epollFd = epoll_create1(0);
```
`epollFd` is our handle to the list. It is an fd too, so if the server is 3, epoll is 4 and clients start at 5. The program has no client list of its own.

### Step 2: Add a socket (the `watch` function)
```cpp
epoll_event event{};
event.events = EPOLLIN;
event.data.fd = fd;
return epoll_ctl(epollFd, EPOLL_CTL_ADD, fd, &event) == 0;
```
- `events`: what to watch for (something to read).
- `data.fd`: a **note to ourselves**. The kernel just hands it back when this socket is ready.

`fd` appears twice: in `epoll_ctl` it tells the kernel which socket to watch, and in `data.fd` it tells us later which one woke up.

### Step 3: Sleep
```cpp
epoll_event ready[MAX_EVENTS];
int count = epoll_wait(epollFd, ready, MAX_EVENTS, -1);
```
The kernel fills in `ready`, and `count` is how many entries it filled. If clients 5, 6 and 7 are connected and only 6 sends a message:
```
count = 1
ready[0].data.fd = 6
```
`MAX_EVENTS` (64) is **not** a limit on clients. If 100 are ready, we get up to 64 now and the rest from later calls.

### Step 4: Handle only the ready ones
```cpp
for (int i = 0; i < count; ++i) {
    int fd = ready[i].data.fd;
```
| `fd` is | What we do |
|---|---|
| `serverFd` | Accept the new client and `watch` it |
| Anything else | `echo` it, and close it if it has left |

In this program, `close()` also takes the socket off the epoll list automatically.

### Example
| Event | `ready` contains | Server does | Kernel's list |
|---|---|---|---|
| Start | | Adds the server | {3} |
| A connects | 3 | Accepts as 5, adds it | {3, 5} |
| B connects | 3 | Accepts as 6, adds it | {3, 5, 6} |
| B sends "hi" | 6 | Echoes "hi" | {3, 5, 6} |
| A quits | 5 | Closes 5 | {3, 6} |

---

## 5. All three compared

| | `select` | `poll` | `epoll` |
|---|---|---|---|
| Who keeps the watch list? | You, rebuilt every loop | You, kept in a vector | The kernel |
| How do you find ready sockets? | `FD_ISSET` on every client | `revents` on every client | Given to you |
| 10,000 clients, 1 message | Can't: fds stop at 1023 | 10,000 checks | **1 check** |
| Works on | Almost everywhere | Linux, macOS, Unix | Linux only |
| Good for | Learning, few clients | Moderate number of clients | Thousands of clients |

**In one line each**
- `select`: "Here is my list. Cross out everyone who is not ready."
- `poll`: "Here is my list. Write next to each name what happened."
- `epoll`: "You keep the list. Just tell me who is ready."

---

## 6. How to run

On Linux (such as the Ubuntu VM):
```bash
sudo apt install g++ make    # only needed once
make
./epoll_server               # or ./select_server or ./poll_server
./client                     # in a second terminal; open several if you like
```
All three servers use port 8080, so run one at a time. Stop the server with Ctrl+C and the client with Ctrl+D.

---

## 7. Practice questions

**select**
1. If the `FD_ZERO` and `FD_SET` code ran only once, above the `while` loop, what would go wrong?
2. Clients 4, 5 and 9 are connected, and `serverFd` is 3. What is the first argument to `select`?
3. A new client connects. Which fd becomes ready: `serverFd` or the new client's fd?

**poll**

4. Why don't we need to reset `revents` to 0 ourselves before each `poll` call?
5. The vector is `[3, 4, 5, 6]`, and clients 4 and 5 both leave at the same moment. What are the values of `i` as the loop runs?
6. What would happen if we forgot the `push_back` after accepting a client?

**epoll**

7. What would go wrong if we forgot `event.data.fd = fd;`?
8. 5,000 clients are connected, and 3 send a message at the same moment. If `epoll_wait` reports them all together, how many times does the `for` loop run?
9. A client sends 3,000 bytes, but `echo` reads at most 1,024 at a time. Are the remaining bytes lost?

---

## 8. Answers

Try the questions first!

1. `select` leaves only the ready fds ticked, so the others would stop being watched. New clients would never be added either.
2. **10**, the largest fd (9) plus 1.
3. **`serverFd`**. The new client has no fd until `accept` creates one.
4. The kernel overwrites `revents` for every entry on each `poll` call.
5. **1, 1, 1, then 2.** Erase 4 (stay at 1), erase 5 (stay at 1), client 6 is fine (move to 2), and the loop ends.
6. The client would connect, but we would never watch it, so its messages would never be echoed. Its client program would wait forever.
7. `event{}` sets everything to zero, so every ready socket would be reported as fd 0. That never equals `serverFd`, so no client would ever be accepted. The waiting connection would also keep waking `epoll_wait`, so the loop would spin without stopping.
8. **3 times**, once per ready client.
9. **No.** They stay in the kernel's receive buffer. The socket is still readable, so the next `epoll_wait` reports it again right away and `echo` reads the next part. This is called **level-triggered** mode, the default. In **edge-triggered** mode (`EPOLLET`), you are only told when *new* data arrives, so you must use a non-blocking socket and keep reading until `recv` fails with `EAGAIN`.
