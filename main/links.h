// SPDX-License-Identifier: GPL-3.0-or-later
// Link table: one entry per IAX2 call (AllStar node or phone app).
// Control fields are guarded by links_lock(); the audio path only touches
// the jitter buffer (spinlock) and the tx queue.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "jitter.h"
#include "dtmf_cmd.h"

#define MAX_LINKS_HARD 10

typedef enum {
    LS_FREE = 0,
    LS_LOOKUP,          // outbound: resolving node address
    LS_CALLING,         // NEW sent
    LS_AUTH_PENDING,    // inbound: waiting for IP check / MD5 reply
    LS_UP,
    LS_CLOSING,
} link_state_t;

typedef enum { LK_NODE, LK_PHONE } link_kind_t;
// LOCAL_MONITOR (app_rpt MODE_LOCAL_MONITOR): heard here only, not passed
// on to other links, and left out of the link list other nodes see.
typedef enum { LM_TRANSCEIVE, LM_MONITOR, LM_LOCAL_MONITOR } link_mode_t;

#define RETX_SLOTS 12
typedef struct {
    bool     used;
    uint8_t  oseq;
    uint8_t  tries;
    uint16_t len;
    uint32_t next_ms;
    uint8_t  buf[320];          // = the largest full frame send_full_ts() builds
} retx_t;

typedef struct {
    uint8_t kind;           // 0 = voice, 1 = unkey
    uint8_t data[JB_FRAME];
} link_txf_t;

typedef struct {
    link_state_t state;
    link_kind_t  kind;
    link_mode_t  mode;
    bool         outbound;
    bool         permanent;      // reconnect if dropped
    bool         silent_drop;    // closed by "disconnect all": no announcement
    char         node[12];       // remote node number (or phone user)
    char         name[24];       // callsign for phones
    struct sockaddr_in addr;
    uint16_t     lcall, rcall;
    uint8_t      oseq, iseq;
    uint32_t     t0_ms;          // call timestamp origin
    uint32_t     last_rx_ms, last_ping_ms, last_ll_ms, last_tx_full_ts;
    uint32_t     created_ms, up_ms;
    uint32_t     rx_ts_full;     // last full voice ts from peer (for mini frames)
    uint32_t     voice_ts;       // next outgoing voice timestamp
    bool         voice_started;  // sent the first full voice frame
    bool         tx_keyed, rx_key_ctl, newkey, sent_newkey;
    uint32_t     rx_voice_ms;    // last voice frame received
    uint32_t     last_keyed_ms;  // last time the remote talked
    // heard only while keyed (key/unkey signalling), or for phones without it while there is sound
    bool         uses_key_ctl;   // the remote announced NEWKEY or sent RADIO_KEY
    bool         rx_heard;       // the last frame pulled passed the gate
    uint32_t     vox_until_ms;   // phones without key signalling: VOX hang
    dtmf_cmd_t   dcmd;           // phones: collects DTMF digits into commands
    char         challenge[24];
    uint8_t      token[64];
    size_t       token_len;
    int          rtt_ms;
    uint32_t     rx_frames, tx_frames;
    char         linklist[256];  // last "L" list from the peer
    retx_t       retx[RETX_SLOTS];
    // audio
    jbuf_t      *jb;
    QueueHandle_t txq;
} link_t;

extern link_t g_links[MAX_LINKS_HARD];
// spinlocks for each link's jitter buffer (internal RAM; g_links is in PSRAM)
extern portMUX_TYPE g_link_mux[MAX_LINKS_HARD];
#define LINK_MUX(l) (&g_link_mux[(l) - g_links])

void  links_init(void);
void  links_lock(void);
void  links_unlock(void);
int   links_count_up(void);
int   links_find_node(const char *node);     // index or -1 (caller holds lock)
int   links_alloc(void);                     // caller holds lock
void  links_free(int i);                     // caller holds lock

// Link manager requests (any task)
void  linkmgr_start(void);
void  linkmgr_connect(const char *node, link_mode_t mode, bool permanent);
void  linkmgr_disconnect(const char *node);   // permanent links too (web page)
// DTMF ilink,1 (perm_ok false: a permanent link is left alone) and ilink,11
void  linkmgr_disconnect_cmd(const char *node, bool perm_ok);
void  linkmgr_disconnect_all(void);          // remembered for linkmgr_reconnect()
void  linkmgr_reconnect(void);               // ilink,16
void  linkmgr_stop_retry(const char *node);  // the peer sent !!DISCONNECT!!
void  linkmgr_inbound_check(int idx);        // ask for IP verification
void  linkmgr_link_dropped(const char *node, bool was_permanent);

// Audio side (audio task only)
bool  link_audio_pull(int i, float *out8k);   // false if no audio this frame
void  link_audio_push(int i, const float *in8k);
void  link_audio_unkey(int i);

// Recent link events (connected, closed and why, lookup failed...) for the
// web UI, so a connect request can report how it ended. Any task.
typedef struct { uint32_t id, ms; bool ok; char node[12]; char msg[56]; } link_event_t;
void  link_event(const char *node, bool ok, const char *fmt, ...);
int   link_events_get(link_event_t *out, int max);   // oldest first

// "L" link list text for peer i (caller holds lock)
void  links_build_linklist(int except, char *out, size_t cap);
// The list without "L ": "T2000,R2001,..." (T transceive, R monitor, C
// connecting). nested adds the nodes each link reports behind it, demoted to
// that link's mode, as app_rpt __mklinklist does. Local monitor links are
// left out. Caller holds the lock.
void  links_build_list(int except, bool nested, char *out, size_t cap);
const char *link_mode_name(link_mode_t m);   // "transceive", "monitor", "local monitor"
