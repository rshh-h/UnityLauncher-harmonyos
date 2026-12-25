// Host-only transport. The real client, generated method table and codecs are used.
#pragma once
#include <sys/mman.h>
#include <cstdint>

struct Channel {
    enum { Idle, Request, Response, Closed };
    int state;
    uint32_t app, length;
    unsigned char data[1 << 20];

    int current() const { return state; }
    void publish(int value) { state = value; }
    int wait(int value, int ms);
    static Channel *map(int fd) {
        auto p = mmap(nullptr, sizeof(Channel), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        return p == MAP_FAILED ? nullptr : static_cast<Channel *>(p);
    }
    void release() { publish(Closed); munmap(this, sizeof(Channel)); }
};
