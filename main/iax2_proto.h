// SPDX-License-Identifier: GPL-3.0-or-later
// IAX2 wire format (RFC 5456): frame headers, information elements.
// Pure C, no ESP-IDF dependencies, so it is unit-tested on the host.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define IAX_PORT 4569

// Frame types
enum {
    IAX_FT_DTMF_END = 0x01,
    IAX_FT_VOICE = 0x02,
    IAX_FT_VIDEO = 0x03,
    IAX_FT_CONTROL = 0x04,
    IAX_FT_NULL = 0x05,
    IAX_FT_IAX = 0x06,
    IAX_FT_TEXT = 0x07,
    IAX_FT_IMAGE = 0x08,
    IAX_FT_HTML = 0x09,
    IAX_FT_CNG = 0x0A,
    IAX_FT_DTMF_BEGIN = 0x0C,
};

// IAX subclasses
enum {
    IAX_NEW = 0x01,
    IAX_PING = 0x02,
    IAX_PONG = 0x03,
    IAX_ACK = 0x04,
    IAX_HANGUP = 0x05,
    IAX_REJECT = 0x06,
    IAX_ACCEPT = 0x07,
    IAX_AUTHREQ = 0x08,
    IAX_AUTHREP = 0x09,
    IAX_INVAL = 0x0A,
    IAX_LAGRQ = 0x0B,
    IAX_LAGRP = 0x0C,
    IAX_REGREQ = 0x0D,
    IAX_REGAUTH = 0x0E,
    IAX_REGACK = 0x0F,
    IAX_REGREJ = 0x10,
    IAX_REGREL = 0x11,
    IAX_VNAK = 0x12,
    IAX_DPREQ = 0x13,
    IAX_DPREP = 0x14,
    IAX_DIAL = 0x15,
    IAX_TXREQ = 0x16,
    IAX_TXCNT = 0x17,
    IAX_TXACC = 0x18,
    IAX_TXREADY = 0x19,
    IAX_TXREL = 0x1A,
    IAX_TXREJ = 0x1B,
    IAX_QUELCH = 0x1C,
    IAX_UNQUELCH = 0x1D,
    IAX_POKE = 0x1E,
    IAX_MWI = 0x20,
    IAX_UNSUPPORT = 0x21,
    IAX_TRANSFER = 0x22,
    IAX_CALLTOKEN = 0x28,
};

// Control subclasses (Asterisk AST_CONTROL_*)
enum {
    IAX_CTL_HANGUP = 1,
    IAX_CTL_RINGING = 3,
    IAX_CTL_ANSWER = 4,
    IAX_CTL_BUSY = 5,
    IAX_CTL_CONGESTION = 8,
    IAX_CTL_OPTION = 11,
    IAX_CTL_RADIO_KEY = 12,
    IAX_CTL_RADIO_UNKEY = 13,
    IAX_CTL_PROGRESS = 14,
    IAX_CTL_PROCEEDING = 15,
    IAX_CTL_HOLD = 16,
    IAX_CTL_UNHOLD = 17,
    IAX_CTL_SRCUPDATE = 20,
    IAX_CTL_SRCCHANGE = 22,
};

// Information elements
enum {
    IAX_IE_CALLED_NUMBER = 1,
    IAX_IE_CALLING_NUMBER = 2,
    IAX_IE_CALLING_ANI = 3,
    IAX_IE_CALLING_NAME = 4,
    IAX_IE_CALLED_CONTEXT = 5,
    IAX_IE_USERNAME = 6,
    IAX_IE_PASSWORD = 7,
    IAX_IE_CAPABILITY = 8,
    IAX_IE_FORMAT = 9,
    IAX_IE_LANGUAGE = 10,
    IAX_IE_VERSION = 11,
    IAX_IE_DNID = 13,
    IAX_IE_AUTHMETHODS = 14,
    IAX_IE_CHALLENGE = 15,
    IAX_IE_MD5_RESULT = 16,
    IAX_IE_RSA_RESULT = 17,
    IAX_IE_APPARENT_ADDR = 18,
    IAX_IE_REFRESH = 19,
    IAX_IE_CAUSE = 22,
    IAX_IE_DATETIME = 31,
    IAX_IE_CALLINGPRES = 38,
    IAX_IE_CALLINGTON = 39,
    IAX_IE_SAMPLINGRATE = 41,
    IAX_IE_CAUSECODE = 42,
    IAX_IE_CODEC_PREFS = 45,
    IAX_IE_RR_JITTER = 46,
    IAX_IE_RR_LOSS = 47,
    IAX_IE_RR_PKTS = 48,
    IAX_IE_RR_DELAY = 49,
    IAX_IE_RR_DROPPED = 50,
    IAX_IE_RR_OOO = 51,
    IAX_IE_CALLTOKEN = 54,
    IAX_IE_CAPABILITY2 = 55,
    IAX_IE_FORMAT2 = 56,
};

// Media formats (bitmask)
#define IAX_FMT_GSM       0x00000002
#define IAX_FMT_ULAW      0x00000004
#define IAX_FMT_ALAW      0x00000008
#define IAX_FMT_ADPCM     0x00000020
#define IAX_FMT_SLINEAR   0x00000040
#define IAX_FMT_SLINEAR16 0x00008000

#define IAX_AUTH_PLAINTEXT 1
#define IAX_AUTH_MD5       2
#define IAX_AUTH_RSA       4

#define IAX_PROTO_VERSION 2

// Parsed frame header
typedef struct {
    bool full;
    uint16_t scall, dcall;  // 15-bit call numbers
    bool retrans;
    uint32_t ts;  // full: 32-bit; mini: low 16 bits
    uint8_t oseq, iseq;
    uint8_t type;
    uint32_t subclass;  // decoded (C bit handled)
    const uint8_t *payload;
    size_t plen;
} iax_frame_t;

// Parse a datagram. Returns false if malformed.
bool iax_parse(const uint8_t *buf, size_t len, iax_frame_t *f);

// Builders write into buf and return the total length.
size_t iax_build_full(uint8_t *buf,
                      uint16_t scall,
                      uint16_t dcall,
                      uint32_t ts,
                      uint8_t oseq,
                      uint8_t iseq,
                      uint8_t type,
                      uint32_t subclass,
                      const uint8_t *payload,
                      size_t plen);
size_t iax_build_mini(uint8_t *buf, uint16_t scall, uint16_t ts16, const uint8_t *payload, size_t plen);
void iax_set_retrans(uint8_t *buf);

// IE writer
typedef struct {
    uint8_t *buf;
    size_t len, cap;
    bool overflow;
} iax_ies_t;
void iax_ies_init(iax_ies_t *w, uint8_t *buf, size_t cap);
void iax_ie_raw(iax_ies_t *w, uint8_t ie, const void *data, size_t len);
void iax_ie_str(iax_ies_t *w, uint8_t ie, const char *s);
void iax_ie_u8(iax_ies_t *w, uint8_t ie, uint8_t v);
void iax_ie_u16(iax_ies_t *w, uint8_t ie, uint16_t v);
void iax_ie_u32(iax_ies_t *w, uint8_t ie, uint32_t v);

// IE reader: parsed view of the common IEs.
typedef struct {
    char called_number[32], calling_number[32], calling_name[48];
    char called_context[32], username[48], challenge[64], md5_result[40];
    char password[48];
    uint32_t capability, format;
    uint16_t version, authmethods, refresh;
    uint8_t cause_code;
    char cause[64];
    bool has_calltoken;
    uint8_t calltoken[128];
    size_t calltoken_len;
    uint32_t datetime;
    bool has_format, has_capability;
} iax_ies_parsed_t;

bool iax_parse_ies(const uint8_t *p, size_t len, iax_ies_parsed_t *out);

// Whether a full frame of this type/subclass consumes a sequence number.
bool iax_frame_counts_seq(uint8_t type, uint32_t subclass);
