CXXFLAGS = -std=c++17 -Wall -Wextra -O2
PROGRAMS = select_server poll_server epoll_server client

all: $(PROGRAMS)

%: %.cpp common.h
	$(CXX) $(CXXFLAGS) $< -o $@

clean:
	rm -f $(PROGRAMS)

.PHONY: all clean
