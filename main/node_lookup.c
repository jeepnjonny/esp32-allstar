// SPDX-License-Identifier: GPL-3.0-or-later
// Node address lookup. lwIP's resolver only does A/AAAA, so SRV queries
// use a minimal DNS client over UDP to the DHCP-supplied DNS server.
#include "node_lookup.h"
#include "config.h"
#include "node_state.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "esp_log.h"
#include "esp_random.h"
#include "lwip/netdb.h"
#include "lwip/dns.h"

static const char *TAG = "lookup";

#define CACHE_N      16
#define CACHE_TTL_MS (10 * 60 * 1000)
static struct {
    char node[12];
    struct sockaddr_in addr;
    uint32_t at;
} s_cache[CACHE_N];

void node_lookup_flush(void)
{
    memset(s_cache, 0, sizeof(s_cache));
}

void node_lookup_forget(const char *node)
{
    for (int i = 0; i < CACHE_N; i++)
        if (strcmp(s_cache[i].node, node) == 0)
            memset(&s_cache[i], 0, sizeof(s_cache[i]));
}

static bool resolve_host(const char *host, uint16_t port, struct sockaddr_in *out)
{
    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_DGRAM }, *res = NULL;
    if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res)
        return false;
    memcpy(out, res->ai_addr, sizeof(*out));
    out->sin_port = htons(port);
    freeaddrinfo(res);
    return true;
}

static int put_name(uint8_t *p, const char *name)
{
    int n = 0;
    while (*name) {
        const char *dot = strchr(name, '.');
        int len = dot ? dot - name : (int)strlen(name);
        p[n++] = len;
        memcpy(p + n, name, len);
        n += len;
        name += len;
        if (*name == '.')
            name++;
    }
    p[n++] = 0;
    return n;
}

// Skip a (possibly compressed) name; returns new offset or -1.
static int skip_name(const uint8_t *m, int len, int off)
{
    while (off < len) {
        uint8_t c = m[off];
        if (c == 0)
            return off + 1;
        if ((c & 0xC0) == 0xC0)
            return off + 2;
        off += c + 1;
    }
    return -1;
}

// Read a name into out (dotted); returns false on error.
static bool read_name(const uint8_t *m, int len, int off, char *out, int cap)
{
    int n = 0, jumps = 0;
    while (off < len && jumps < 10) {
        uint8_t c = m[off];
        if (c == 0) {
            out[n > 0 ? n - 1 : 0] = 0;
            return true;
        }
        if ((c & 0xC0) == 0xC0) {
            if (off + 1 >= len)
                return false;
            off = ((c & 0x3F) << 8) | m[off + 1];
            jumps++;
            continue;
        }
        if (off + 1 + c > len || n + c + 1 >= cap)
            return false;
        memcpy(out + n, m + off + 1, c);
        n += c;
        out[n++] = '.';
        off += c + 1;
    }
    return false;
}

static bool srv_query(const char *qname, char *target, int tcap, uint16_t *port, uint32_t *a_addr)
{
    const ip_addr_t *dns = dns_getserver(0);
    if (!dns || ip_addr_isany(dns))
        return false;

    uint8_t q[300];
    uint16_t id = esp_random() & 0xFFFF;
    memset(q, 0, 12);
    q[0] = id >> 8;
    q[1] = id & 0xFF;
    q[2] = 0x01;  // RD
    q[5] = 1;     // QDCOUNT
    int n = 12 + put_name(q + 12, qname);
    q[n++] = 0;
    q[n++] = 33;  // SRV
    q[n++] = 0;
    q[n++] = 1;  // IN

    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return false;
    struct timeval tv = { .tv_sec = 2 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons(53) };
    to.sin_addr.s_addr = ip_2_ip4(dns)->addr;

    uint8_t r[768];
    int len = -1;
    for (int attempt = 0; attempt < 2 && len < 0; attempt++) {
        sendto(s, q, n, 0, (struct sockaddr *)&to, sizeof(to));
        len = recv(s, r, sizeof(r), 0);
        if (len >= 12 && ((r[0] << 8) | r[1]) != id)
            len = -1;
    }
    close(s);
    if (len < 12 || (r[3] & 0x0F) != 0)
        return false;

    int qd = (r[4] << 8) | r[5], an = (r[6] << 8) | r[7];
    int ns = (r[8] << 8) | r[9], ar = (r[10] << 8) | r[11];
    int off = 12;
    for (int i = 0; i < qd; i++) {
        off = skip_name(r, len, off);
        if (off < 0)
            return false;
        off += 4;
    }
    bool found = false;
    *a_addr = 0;
    for (int i = 0; i < an + ns + ar && off + 10 <= len; i++) {
        int rr = off;
        off = skip_name(r, len, off);
        if (off < 0 || off + 10 > len)
            return false;
        uint16_t type = (r[off] << 8) | r[off + 1];
        uint16_t rdlen = (r[off + 8] << 8) | r[off + 9];
        int rd = off + 10;
        if (rd + rdlen > len)
            return false;
        if (i < an && type == 33 && rdlen >= 7 && !found) {
            *port = (r[rd + 4] << 8) | r[rd + 5];
            found = read_name(r, len, rd + 6, target, tcap);
        } else if (type == 1 && rdlen == 4 && found) {
            char nm[128];
            if (read_name(r, len, rr, nm, sizeof(nm)) && strcasecmp(nm, target) == 0)
                memcpy(a_addr, r + rd, 4);
        }
        off = rd + rdlen;
    }
    return found;
}

bool node_lookup(const char *node, struct sockaddr_in *out)
{
    // 1. static peer table (always wins; the only source in AREDN mode)
    for (int i = 0; i < CFG_MAX_PEERS; i++) {
        if (strcmp(g_cfg.peers[i].node, node) == 0)
            return resolve_host(g_cfg.peers[i].host, g_cfg.peers[i].port ? g_cfg.peers[i].port : 4569, out);
    }
    if (g_cfg.net_mode == NET_AREDN)
        return false;

    uint32_t t = now_ms();
    for (int i = 0; i < CACHE_N; i++) {
        if (strcmp(s_cache[i].node, node) == 0 && t - s_cache[i].at < CACHE_TTL_MS) {
            *out = s_cache[i].addr;
            return true;
        }
    }

    char qname[96], target[128];
    snprintf(qname, sizeof(qname), "_iax._udp.%s.nodes.allstarlink.org", node);
    uint16_t port = 4569;
    uint32_t a = 0;
    bool ok = false;
    if (srv_query(qname, target, sizeof(target), &port, &a)) {
        if (a) {
            memset(out, 0, sizeof(*out));
            out->sin_family = AF_INET;
            out->sin_port = htons(port);
            out->sin_addr.s_addr = a;
            ok = true;
        } else {
            ok = resolve_host(target, port, out);
        }
    }
    if (!ok) {
        // fallback: plain A record <node>.nodes.allstarlink.org on 4569
        snprintf(qname, sizeof(qname), "%s.nodes.allstarlink.org", node);
        ok = resolve_host(qname, 4569, out);
    }
    if (ok) {
        int slot = 0;
        for (int i = 0; i < CACHE_N; i++)
            if (s_cache[i].at < s_cache[slot].at)
                slot = i;
        strcpy(s_cache[slot].node, node);
        s_cache[slot].addr = *out;
        s_cache[slot].at = t ? t : 1;
        ESP_LOGI(TAG, "%s -> %s:%d", node, IP_STR(out->sin_addr), ntohs(out->sin_port));
    }
    return ok;
}
