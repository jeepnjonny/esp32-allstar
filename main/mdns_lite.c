// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal mDNS responder (RFC 6762), A records only. The full ESP-IDF mDNS
// component is a managed component; this does the one thing we need in
// about 150 lines and a 3 KB task. It joins 224.0.0.251 on the active
// interface, answers questions for <hostname>.local (type A or ANY), and
// announces the name twice whenever the address changes.
#include "mdns_lite.h"
#include "config.h"
#include "node_state.h"
#include <string.h>
#include <strings.h>
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "mdns";
#define MDNS_PORT  5353
#define MDNS_GROUP "224.0.0.251"
#define TTL_S      120

static const char *host(void)
{
    return g_cfg.hostname[0] ? g_cfg.hostname : "allstar-node";
}

// Read a (possibly compressed) DNS name at off into out as "a.b.c".
// Returns the offset just past the name in the message, or -1.
static int read_name(const uint8_t *m, int len, int off, char *out, int cap)
{
    int end = -1, o = 0, hops = 0;
    while (off < len && hops < 8) {
        uint8_t l = m[off];
        if (l == 0) {
            if (end < 0)
                end = off + 1;
            out[o] = 0;
            return end;
        }
        if ((l & 0xC0) == 0xC0) {  // compression pointer
            if (off + 1 >= len)
                return -1;
            if (end < 0)
                end = off + 2;
            off = ((l & 0x3F) << 8) | m[off + 1];
            hops++;
            continue;
        }
        if (off + 1 + l > len || o + l + 2 > cap)
            return -1;
        if (o)
            out[o++] = '.';
        memcpy(out + o, m + off + 1, l);
        o += l;
        off += 1 + l;
    }
    return -1;
}

// Build a response with one A record for our name. Returns its length.
static int build_answer(uint8_t *b, uint16_t id, struct in_addr ip)
{
    int o = 0;
    b[o++] = id >> 8;
    b[o++] = id;
    b[o++] = 0x84;
    b[o++] = 0x00;  // response, authoritative
    b[o++] = 0;
    b[o++] = 0;  // no questions
    b[o++] = 0;
    b[o++] = 1;  // one answer
    b[o++] = 0;
    b[o++] = 0;
    b[o++] = 0;
    b[o++] = 0;
    const char *h = host();
    size_t hl = strnlen(h, 63);
    b[o++] = hl;
    memcpy(b + o, h, hl);
    o += hl;
    b[o++] = 5;
    memcpy(b + o, "local", 5);
    o += 5;
    b[o++] = 0;
    b[o++] = 0;
    b[o++] = 1;  // type A
    b[o++] = 0x80;
    b[o++] = 1;  // class IN, cache-flush (we own this name)
    b[o++] = 0;
    b[o++] = 0;
    b[o++] = TTL_S >> 8;
    b[o++] = TTL_S & 0xFF;
    b[o++] = 0;
    b[o++] = 4;
    memcpy(b + o, &ip.s_addr, 4);
    o += 4;
    return o;
}

static void mdns_task(void *arg)
{
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in a = { .sin_family = AF_INET,
                             .sin_port = htons(MDNS_PORT),
                             .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) < 0) {
        ESP_LOGE(TAG, "cannot bind 5353");
        vTaskDelete(NULL);
        return;
    }
    uint8_t ttl = 255;
    setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl));
    struct sockaddr_in grp = { .sin_family = AF_INET, .sin_port = htons(MDNS_PORT) };
    inet_aton(MDNS_GROUP, &grp.sin_addr);

    static uint8_t buf[512];
    struct in_addr joined = { 0 };
    int announce = 0;
    for (;;) {
        // follow the node's current address (WiFi or Ethernet)
        char ipstr[16];
        strlcpy(ipstr, g_state.ip, sizeof(ipstr));
        struct in_addr me = { 0 };
        if (!g_state.net_up || !inet_aton(ipstr, &me))
            me.s_addr = 0;
        if (me.s_addr != joined.s_addr) {
            struct ip_mreq mr = { .imr_multiaddr = grp.sin_addr };
            if (joined.s_addr) {
                mr.imr_interface = joined;
                setsockopt(s, IPPROTO_IP, IP_DROP_MEMBERSHIP, &mr, sizeof(mr));
            }
            joined = me;
            if (me.s_addr) {
                mr.imr_interface = me;
                setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mr, sizeof(mr));
                setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, &me, sizeof(me));
                announce = 2;
                ESP_LOGI(TAG, "http://%s.local/ -> %s", host(), ipstr);
            }
        }
        if (announce && me.s_addr) {
            int n = build_answer(buf, 0, me);
            sendto(s, buf, n, 0, (struct sockaddr *)&grp, sizeof(grp));
            announce--;
        }

        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(s, &rf);
        struct timeval tv = { .tv_sec = 1 };
        if (select(s + 1, &rf, NULL, NULL, &tv) <= 0)
            continue;
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int len = recvfrom(s, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fl);
        if (len < 12 || !me.s_addr)
            continue;
        if (buf[2] & 0x80)
            continue;  // a response from someone else
        uint16_t id = buf[0] << 8 | buf[1];
        int qd = buf[4] << 8 | buf[5], off = 12;
        bool asked = false, unicast = false;
        for (int q = 0; q < qd && off < len; q++) {
            char name[96];
            off = read_name(buf, len, off, name, sizeof(name));
            if (off < 0 || off + 4 > len)
                break;
            uint16_t type = buf[off] << 8 | buf[off + 1];
            uint16_t cls = buf[off + 2] << 8 | buf[off + 3];
            off += 4;
            size_t hl = strlen(host());
            if ((type == 1 || type == 255) && strncasecmp(name, host(), hl) == 0 &&
                strcasecmp(name + hl, ".local") == 0) {
                asked = true;
                if (cls & 0x8000)
                    unicast = true;  // "QU" bit: the asker wants a direct reply
            }
        }
        if (!asked)
            continue;
        int n = build_answer(buf, ntohs(from.sin_port) == MDNS_PORT ? 0 : id, me);
        // one-shot queriers (not from port 5353) and QU questions get a direct reply
        if (unicast || ntohs(from.sin_port) != MDNS_PORT)
            sendto(s, buf, n, 0, (struct sockaddr *)&from, fl);
        else
            sendto(s, buf, n, 0, (struct sockaddr *)&grp, sizeof(grp));
    }
}

void mdns_lite_start(void)
{
    xTaskCreatePinnedToCore(mdns_task, "mdns", 4096, NULL, 2, NULL, 0);
}
