#include "dht.h"

void dht_release(Dht *d, uint32_t us)
{
    *d = (Dht){.phase = RESPONSE, .last_us = us};
}

void dht_expire(Dht *d, uint32_t us)
{
    if (d->phase >= RESPONSE && d->phase <= BIT_HIGH &&
        (uint32_t)(us - d->last_us) >= 150u) d->phase = BAD;
}

void dht_edge(Dht *d, uint32_t us, bool high)
{
    uint32_t width = us - d->last_us;
    dht_expire(d, us);
    switch (d->phase) {
    case RESPONSE:
        if (high) return; /* host release */
        d->phase = ACK_LOW;
        break;
    case ACK_LOW:
    case ACK_HIGH:
        if (high != (d->phase == ACK_LOW) || width < 55u || width > 110u)
            d->phase = BAD;
        else d->phase = high ? ACK_HIGH : BIT_LOW;
        break;
    case BIT_LOW:
        d->phase = high && width >= 30u && width <= 80u ? BIT_HIGH : BAD;
        break;
    case BIT_HIGH: {
        if (high || width < 12u || width > 100u) {
            d->phase = BAD;
            break;
        }
        uint8_t *byte = &d->bytes[d->bits / 8u];
        *byte = (uint8_t)((*byte << 1) | (width >= 50u));
        d->phase = BIT_LOW;
        if (++d->bits == 40u) {
            const uint8_t *p = d->bytes;
            uint8_t check = (uint8_t)(p[0] + p[1] + p[2] + p[3]);
            d->phase = check == p[4] && p[1] <= 9 && p[3] <= 9 &&
                       p[0]*10 + p[1] <= 1000 && p[2]*10 + p[3] <= 500
                       ? COMPLETE : BAD;
        }
        break;
    }
    default: return;
    }
    d->last_us = us;
}
