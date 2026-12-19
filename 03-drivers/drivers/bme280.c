#include "bme280.h"

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[1] << 8) | p[0]);
}

static int16_t signed_le(const uint8_t *p)
{
    int32_t n = le16(p);
    return (int16_t)(n >= 32768 ? n - 65536 : n);
}

static int access_reg(bme280_t *d, uint8_t reg, bool read, uint8_t *data, size_t n)
{
    return d->bus.transfer(d->bus.ctx, d->addr, reg, read, data, n, BUS_MS);
}

static int configure(bme280_t *d, bme_mode_t mode)
{
    uint8_t ctrl = (uint8_t)(0x20u | mode);
    return access_reg(d, 0xf4, false, &ctrl, 1);
}

int bme280_init(bme280_t *d, hal_i2c_bus_t bus, uint8_t addr, bme_mode_t mode)
{
    *d = (bme280_t){.bus = bus, .addr = addr, .mode = mode};
    uint8_t id, cal[6];
    int rc = hal_i2c_clear(&bus);
    if (rc != BUS_OK) return rc;
    rc = access_reg(d, 0xd0, true, &id, 1);
    if (rc != BUS_OK) return rc;
    if (id != 0x60) return BME_ERR_ID;
    for (unsigned i = 0; i < 20; ++i) {
        uint8_t status;
        rc = access_reg(d, 0xf3, true, &status, 1);
        if (rc != BUS_OK) return rc;
        if (!(status & 1u)) break;
        if (i == 19) return BUS_TIMEOUT;
        bus.delay_ms(bus.ctx, 1);
    }
    rc = access_reg(d, 0x88, true, cal, sizeof cal);
    if (rc != BUS_OK) return rc;
    d->dig_T1 = le16(cal);
    d->dig_T2 = signed_le(cal + 2);
    d->dig_T3 = signed_le(cal + 4);
    rc = configure(d, mode);
    if (rc == BUS_OK) bus.delay_ms(bus.ctx, 10);
    return rc;
}

/* floor(x*y / scale), including negative products, without signed shifts. */
static int32_t scaled(int32_t x, int32_t y, int32_t scale)
{
    int32_t tail = (x % scale) * y;
    return (x / scale) * y + tail / scale - (tail % scale < 0);
}

int32_t bme280_compensate_temp_int32(bme280_t *d, uint32_t adc_T)
{
    adc_T &= 0xFFFFFu;
    int32_t x = (int32_t)(adc_T >> 3) - 2 * (int32_t)d->dig_T1;
    int32_t delta = (int32_t)(adc_T >> 4) - d->dig_T1;
    uint32_t magnitude = (uint32_t)(delta < 0 ? -delta : delta);
    int32_t var1 = scaled(x, d->dig_T2, 2048);
    int32_t var2 = scaled((int32_t)((magnitude * magnitude) >> 12), d->dig_T3, 16384);
    d->t_fine = var1 + var2;
    return scaled(d->t_fine * 5 + 128, 1, 256);
}

int bme280_sample(bme280_t *d, int32_t *temp)
{
    if (d->mode == BME_FORCED) {
        int rc = configure(d, BME_FORCED);
        if (rc != BUS_OK) return rc;
        d->bus.delay_ms(d->bus.ctx, 10);
    }
    for (unsigned i = 0; i < 20; ++i) {
        uint8_t status, raw[3];
        int rc = access_reg(d, 0xf3, true, &status, 1);
        if (rc != BUS_OK) return rc;
        if (!(status & 8u)) {
            rc = access_reg(d, 0xfa, true, raw, sizeof raw);
            if (rc != BUS_OK) return rc;
            uint32_t adc = ((uint32_t)raw[0] << 12) | ((uint32_t)raw[1] << 4)
                           | (raw[2] >> 4);
            if (adc == 0x80000u) return BME_ERR_SAMPLE;
            *temp = bme280_compensate_temp_int32(d, adc);
            return BUS_OK;
        }
        d->bus.delay_ms(d->bus.ctx, 1);
    }
    return BUS_TIMEOUT;
}
