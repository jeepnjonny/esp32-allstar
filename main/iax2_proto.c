// SPDX-License-Identifier: GPL-3.0-or-later
#include "iax2_proto.h"
#include <string.h>

static uint32_t decode_subclass(uint8_t c)
{
    if (c & 0x80) {
        uint8_t sh = c & 0x7F;
        return sh < 32 ? (1u << sh) : 0;
    }
    return c;
}

static uint8_t encode_subclass(uint32_t s)
{
    if (s < 0x80)
        return (uint8_t)s;
    for (int i = 0; i < 32; i++)
        if (s == (1u << i))
            return 0x80 | i;
    return 0;
}

bool iax_parse(const uint8_t *b, size_t len, iax_frame_t *f)
{
    memset(f, 0, sizeof(*f));
    if (len < 4)
        return false;
    f->full = (b[0] & 0x80) != 0;
    f->scall = ((b[0] & 0x7F) << 8) | b[1];
    if (f->full) {
        if (len < 12)
            return false;
        f->retrans = (b[2] & 0x80) != 0;
        f->dcall = ((b[2] & 0x7F) << 8) | b[3];
        f->ts = ((uint32_t)b[4] << 24) | ((uint32_t)b[5] << 16) | ((uint32_t)b[6] << 8) | b[7];
        f->oseq = b[8];
        f->iseq = b[9];
        f->type = b[10];
        f->subclass = decode_subclass(b[11]);
        f->payload = b + 12;
        f->plen = len - 12;
    } else {
        if (f->scall == 0)
            return false;  // meta frames (video/trunk) unsupported
        f->ts = (b[2] << 8) | b[3];
        f->type = IAX_FT_VOICE;
        f->payload = b + 4;
        f->plen = len - 4;
    }
    return true;
}

size_t iax_build_full(uint8_t *b,
                      uint16_t scall,
                      uint16_t dcall,
                      uint32_t ts,
                      uint8_t oseq,
                      uint8_t iseq,
                      uint8_t type,
                      uint32_t subclass,
                      const uint8_t *payload,
                      size_t plen)
{
    b[0] = 0x80 | ((scall >> 8) & 0x7F);
    b[1] = scall & 0xFF;
    b[2] = (dcall >> 8) & 0x7F;
    b[3] = dcall & 0xFF;
    b[4] = ts >> 24;
    b[5] = ts >> 16;
    b[6] = ts >> 8;
    b[7] = ts;
    b[8] = oseq;
    b[9] = iseq;
    b[10] = type;
    b[11] = encode_subclass(subclass);
    if (plen)
        memcpy(b + 12, payload, plen);
    return 12 + plen;
}

size_t iax_build_mini(uint8_t *b, uint16_t scall, uint16_t ts16, const uint8_t *payload, size_t plen)
{
    b[0] = (scall >> 8) & 0x7F;
    b[1] = scall & 0xFF;
    b[2] = ts16 >> 8;
    b[3] = ts16 & 0xFF;
    memcpy(b + 4, payload, plen);
    return 4 + plen;
}

void iax_set_retrans(uint8_t *b)
{
    b[2] |= 0x80;
}

void iax_ies_init(iax_ies_t *w, uint8_t *buf, size_t cap)
{
    w->buf = buf;
    w->len = 0;
    w->cap = cap;
    w->overflow = false;
}

void iax_ie_raw(iax_ies_t *w, uint8_t ie, const void *data, size_t len)
{
    if (len > 255 || w->len + 2 + len > w->cap) {
        w->overflow = true;
        return;
    }
    w->buf[w->len++] = ie;
    w->buf[w->len++] = (uint8_t)len;
    if (len)
        memcpy(w->buf + w->len, data, len);
    w->len += len;
}

void iax_ie_str(iax_ies_t *w, uint8_t ie, const char *s)
{
    iax_ie_raw(w, ie, s, strlen(s));
}
void iax_ie_u8(iax_ies_t *w, uint8_t ie, uint8_t v)
{
    iax_ie_raw(w, ie, &v, 1);
}
void iax_ie_u16(iax_ies_t *w, uint8_t ie, uint16_t v)
{
    uint8_t b[2] = { v >> 8, v & 0xFF };
    iax_ie_raw(w, ie, b, 2);
}
void iax_ie_u32(iax_ies_t *w, uint8_t ie, uint32_t v)
{
    uint8_t b[4] = { v >> 24, v >> 16, v >> 8, v };
    iax_ie_raw(w, ie, b, 4);
}

static void cpy(char *dst, size_t cap, const uint8_t *src, size_t n)
{
    if (n >= cap)
        n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = 0;
}

static uint32_t be(const uint8_t *p, size_t n)
{
    uint32_t v = 0;
    for (size_t i = 0; i < n; i++)
        v = (v << 8) | p[i];
    return v;
}

bool iax_parse_ies(const uint8_t *p, size_t len, iax_ies_parsed_t *o)
{
    memset(o, 0, sizeof(*o));
    size_t i = 0;
    while (i + 2 <= len) {
        uint8_t ie = p[i], n = p[i + 1];
        const uint8_t *d = p + i + 2;
        if (i + 2 + n > len)
            return false;
        switch (ie) {
        case IAX_IE_CALLED_NUMBER:
            cpy(o->called_number, sizeof(o->called_number), d, n);
            break;
        case IAX_IE_CALLING_NUMBER:
            cpy(o->calling_number, sizeof(o->calling_number), d, n);
            break;
        case IAX_IE_CALLING_NAME:
            cpy(o->calling_name, sizeof(o->calling_name), d, n);
            break;
        case IAX_IE_CALLED_CONTEXT:
            cpy(o->called_context, sizeof(o->called_context), d, n);
            break;
        case IAX_IE_USERNAME:
            cpy(o->username, sizeof(o->username), d, n);
            break;
        case IAX_IE_PASSWORD:
            cpy(o->password, sizeof(o->password), d, n);
            break;
        case IAX_IE_CHALLENGE:
            cpy(o->challenge, sizeof(o->challenge), d, n);
            break;
        case IAX_IE_MD5_RESULT:
            cpy(o->md5_result, sizeof(o->md5_result), d, n);
            break;
        case IAX_IE_CAUSE:
            cpy(o->cause, sizeof(o->cause), d, n);
            break;
        case IAX_IE_CAPABILITY:
            if (n == 4) {
                o->capability = be(d, 4);
                o->has_capability = true;
            }
            break;
        case IAX_IE_FORMAT:
            if (n == 4) {
                o->format = be(d, 4);
                o->has_format = true;
            }
            break;
        case IAX_IE_CAPABILITY2:
            if (n == 9) {
                o->capability = be(d + 5, 4);
                o->has_capability = true;
            }
            break;
        case IAX_IE_FORMAT2:
            if (n == 9) {
                o->format = be(d + 5, 4);
                o->has_format = true;
            }
            break;
        case IAX_IE_VERSION:
            if (n == 2)
                o->version = be(d, 2);
            break;
        case IAX_IE_AUTHMETHODS:
            if (n == 2)
                o->authmethods = be(d, 2);
            break;
        case IAX_IE_REFRESH:
            if (n == 2)
                o->refresh = be(d, 2);
            break;
        case IAX_IE_CAUSECODE:
            if (n == 1)
                o->cause_code = d[0];
            break;
        case IAX_IE_DATETIME:
            if (n == 4)
                o->datetime = be(d, 4);
            break;
        case IAX_IE_CALLTOKEN:
            o->has_calltoken = true;
            o->calltoken_len = n < sizeof(o->calltoken) ? n : sizeof(o->calltoken);
            memcpy(o->calltoken, d, o->calltoken_len);
            break;
        default:
            break;
        }
        i += 2 + n;
    }
    return true;
}

bool iax_frame_counts_seq(uint8_t type, uint32_t sub)
{
    if (type != IAX_FT_IAX)
        return true;
    switch (sub) {
    case IAX_ACK:
    case IAX_INVAL:
    case IAX_TXCNT:
    case IAX_TXACC:
    case IAX_VNAK:
    case IAX_CALLTOKEN:
        return false;
    default:
        return true;
    }
}
