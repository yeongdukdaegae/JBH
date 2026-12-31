#ifndef JBC_IFADDRS_H
#define JBC_IFADDRS_H
/* 콘솔: 네트워크 카드 목록 없음 (주소는 접속한 소켓에서 알아냄) */
struct sockaddr;

struct ifaddrs {
    struct ifaddrs *ifa_next;
    char *ifa_name;
    unsigned ifa_flags;
    struct sockaddr *ifa_addr, *ifa_netmask;
};

static inline int jbc_ifaddrs(struct ifaddrs **p) {
    *p = (struct ifaddrs *)0;
    return -1;
}

#define getifaddrs(p) jbc_ifaddrs(p)
#define freeifaddrs(p) ((void)(p))
#endif
