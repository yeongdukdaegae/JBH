/* PortBreaker 코어 (upnp.c) — jdh port · 서버 자동 열기 · Locmitt */
#ifndef JB_UPNP_H
#define JB_UPNP_H

/* 찾은 공유기 · gw = 공유기 주소 · lan = 이 PC 의 같은 네트워크 주소 */
typedef struct {
    char loc[600], ctl[600], svc[160], gw[64], lan[64];
} PbGw;

typedef struct {
    int ext, in, enabled, lease;
    char proto[8], client[64], desc[128];
} PbEntry;

#define PB_STUN "stun.l.google.com:19302,stun.cloudflare.com:3478,stun1.l.google.com:19302"
int pb_ip_kind(const char *ip);
int pb_find(PbGw *g, char *why, int wn);
int pb_add(PbGw *g, const char *proto, int port, const char *lan, const char *desc, int lease, int *used, char *why,
           int wn);
int pb_del(PbGw *g, const char *proto, int port);
int pb_get(PbGw *g, const char *proto, int port, PbEntry *e);
int pb_gateway(char *out, int n);
int pb_extip(PbGw *g, char *out, int n);
int pb_entry(PbGw *g, int i, PbEntry *e);
int pb_stun(const char *list, char *out, int n);
unsigned upnp_map(int port, const char *lan, char *why, int wn);
void upnp_unmap(void);
#endif
