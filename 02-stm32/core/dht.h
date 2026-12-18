#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum { DHT_OFF, START_LOW, RESPONSE, ACK_LOW, ACK_HIGH,
               BIT_LOW, BIT_HIGH, COMPLETE, BAD } DhtPhase;
typedef struct {
    DhtPhase phase;
    uint32_t last_us;
    uint8_t bytes[5];
    unsigned bits;
} Dht;

void dht_release(Dht *d, uint32_t us);
void dht_edge(Dht *d, uint32_t us, bool high);
void dht_expire(Dht *d, uint32_t us);
