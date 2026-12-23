/* Redirect every vehicle socket in the installer collector to loopback.
 * Each fake reply's source address is supplied by the fixture. */
#include <assert.h>
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

FILE *__real_fopen(const char *, const char *);
FILE *__wrap_fopen(const char *path, const char *mode) {
    if (!strcmp(path, "tuning-suite")) return __real_fopen(path, mode);
    if (strstr(path, "gateway-ip.txt")) {
        const char *file = getenv(strstr(path, "Plugins/") ? "LOCAL_FILE" : "SHARED_FILE");
        return file ? __real_fopen(file, mode) : NULL;
    }
    return NULL;
}
int __real_connect(int, const struct sockaddr *, socklen_t);
int __wrap_connect(int fd, const struct sockaddr *address, socklen_t len) {
    struct sockaddr_in peer = *(const struct sockaddr_in *)address;
    assert(peer.sin_port == htons(6801));
    fprintf(stderr, "TCP %s\n", inet_ntoa(peer.sin_addr));
    const char *stale = getenv("STALE_IP");
    if (strcmp(inet_ntoa(peer.sin_addr), getenv("LIVE_IP")) &&
        (!stale || strcmp(inet_ntoa(peer.sin_addr), stale))) {
        errno = ECONNREFUSED;
        return -1;
    }
    peer.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    peer.sin_port = htons(46801);
    return __real_connect(fd, (struct sockaddr *)&peer, len);
}
ssize_t __real_sendto(int, const void *, size_t, int, const struct sockaddr *, socklen_t);
ssize_t __wrap_sendto(int fd, const void *data, size_t n, int flags, const struct sockaddr *addr, socklen_t len) {
    struct sockaddr_in peer = *(const struct sockaddr_in *)addr;
    if (peer.sin_port == htons(6811)) {
        assert(n == 6 && !memcmp(data, "\0\0\0\0\0\x11", 6));
        assert(peer.sin_addr.s_addr == htonl(0xa9feffff));
        peer.sin_port = htons(atoi(getenv("TEST_PORT")));
        peer.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    }
    assert(peer.sin_addr.s_addr == htonl(INADDR_LOOPBACK));
    return __real_sendto(fd, data, n, flags, (struct sockaddr *)&peer, len);
}
ssize_t __real_recvfrom(int, void *, size_t, int, struct sockaddr *, socklen_t *);
ssize_t __wrap_recvfrom(int fd, void *buf, size_t n, int flags, struct sockaddr *addr, socklen_t *len) {
    ssize_t got = __real_recvfrom(fd, buf, n, flags, addr, len);
    if (got < 4) return -1;
    struct sockaddr_in *peer = (struct sockaddr_in *)addr;
    memcpy(&peer->sin_addr, buf, 4);
    peer->sin_port = htons(6811);
    memmove(buf, (char *)buf+4, got-4);
    return got-4;
}
