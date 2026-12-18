/* PC accelerated simulation. All bus times are virtual. */
#include "telemetry.h"
#include "oled_view.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

typedef struct {
    uint32_t edge[83];
    unsigned count, next;
} Wire;

static LARGE_INTEGER frequency, origin;

static uint32_t host_us(void)
{
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    return (uint32_t)((counter.QuadPart-origin.QuadPart)*1000000 / frequency.QuadPart);
}

static int temperature(unsigned sample)
{
    static const int ramp[] = {299,300,299,295,281,280,374};
    if (sample<=7u) return ramp[sample-1u];
    if (sample<=14u || (sample>=1800u && sample<=1804u)) return 290;
    if (sample==1799u || sample==3594u) return 260;
    if (sample==3589u) return 374;
    /* Alternate cool/hot plateaus every 15 samples, with a varying ramp. */
    return (sample/15u)%2u ? 301+(int)(sample%15u) : 260+(int)(sample%15u);
}

static bool unplugged(unsigned n)
{
    return (n>=8 && n<=11) || (n>=3590 && n<=3593);
}

static void change_period(Terminal *t, uint32_t ms, const char *line,
                          const char *expected, uint32_t interval)
{
    const char *result=command(t,line);
    assert(!strcmp(result,expected) && t->interval_ms==interval);
    printf("CMD ms=%u %s -> %s period=%u\n",(unsigned)ms,line,result,(unsigned)t->interval_ms);
}

static void respond(Wire *w, uint32_t now, unsigned sample)
{
    *w = (Wire){0};
    if (unplugged(sample)) return; /* physically absent in model */
    int temp = temperature(sample);
    uint8_t data[] = {55,0,(uint8_t)(temp/10),(uint8_t)(temp%10),0};
    data[4] = (uint8_t)(55 + data[2] + data[3]);
    w->edge[w->count++] = now += 30;
    w->edge[w->count++] = now += 80;
    w->edge[w->count++] = now += 80;
    for (unsigned bit=0;bit<40;++bit) {
        w->edge[w->count++] = now += 50;
        bool one = data[bit/8] & (0x80u >> (bit%8));
        w->edge[w->count++] = now += one ? 70 : 27;
    }
}

static void bus_step(Wire *w, Terminal *t, uint32_t us)
{
    /* Replay captured edges before timing out, even across TIM2 wrap. */
    while (w->next < w->count && (uint32_t)(us-w->edge[w->next]) < 0x80000000u) {
        dht_edge(&t->dht,w->edge[w->next],(w->next & 1u) != 0);
        ++w->next;
    }
    dht_expire(&t->dht,us);
}

static void check_sample(const Terminal *t, const Screen *s, const char *frame)
{
    uint32_t n = t->stats.samples;
    const Alarm *a = &t->alarm;
    uint32_t expected_gap=n==1 ? 0 : n>=1801 && n<=1804 ? 3000 : n==2698 ? 2007 : 2000;
    assert(t->stats.gap_ms==expected_gap && t->stats.error_ms==(n==2698 ? 7 : 0));
    if (unplugged(n)) {
        unsigned streak=n<100 ? n-7u : n-3589u;
        assert(!a->valid && a->streak == streak && !strstr(frame,"37.4"));
        assert(!strstr(s->line[0],"37.4"));
        if (streak>=3) {
            assert(a->state == SENSOR_FAULT && strstr(frame,"STATE=FAULT"));
            assert(!strcmp(s->line[0],"ERR / --.- C"));
        } else assert(a->state == ALARM_ACTIVE);
    } else {
        assert(a->valid && a->temp_x10 == temperature(n) && !a->streak);
        bool active = n<=7 ? (n>=2 && n<=5) || n==7 : temperature(n)>=300;
        assert(a->state == (active ? ALARM_ACTIVE : ALARM_IDLE));
        if (n==3594) assert(strstr(s->line[0],"26.0") && strstr(frame,"temp=26.0"));
        if (n==12) assert(strstr(s->line[0],"29.0") && strstr(frame,"temp=29.0"));
    }
}

int main(void)
{
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&origin);
    puts("PC 加速仿真 | PC accelerated simulation | 2000 ms warmup + 7200000 ms observation");
    Terminal t;
    unsigned boots = 0;
    terminal_init(&t,0,boots++);
    Screen screen = {0};
    Wire wire = {0};
    unsigned presses=0, responses=0, min_lat=UINT32_MAX, max_lat=0, transitions=0;
    uint32_t pressed=0;
    unsigned regions[3]={0}, pot[2]={0}, commands=0;
    char frame[FRAME_SIZE];
    for (uint32_t ms=1; ms<7202000u; ++ms) {
        if (ms==3600100) {
            change_period(&t,ms,"SET INTERVAL 3000","OK",3000);
            ++commands;
        } else if (ms==3600200) {
            change_period(&t,ms,"SET INTERVAL 1999","ERR RANGE",3000);
            ++commands;
        } else if (ms==3612100) {
            change_period(&t,ms,"SET INTERVAL 2000","OK",2000);
            ++commands;
        }
        if (ms>=5400000 && ms<5400007) continue; /* one delayed dispatch */
        unsigned cycle=t.stats.starts;
        unsigned offset=1u+(cycle*7u)%19u;
        if ((cycle%150u==1u || cycle==1800u || cycle==3591u) && ms-t.start_ms==offset) {
            assert(t.dht.phase==START_LOW);
            ++presses;
            ++regions[ms/2400000u];
            pressed=ms;
        }
        bool down=pressed && ms-pressed<80u;
        unsigned window=ms>=3600000u;
        unsigned age=ms-(window ? 3600000u : 26000u);
        uint16_t adc = age>=500 && age<1000 ? 0 : age>=1000 && age<1200 ? 4095 : 2048;
        uint32_t begin = host_us();
        uint32_t us = ms*1000u;
        AlarmState before = t.alarm.state;
        bus_step(&wire,&t,us);
        BusAction action = schedule(&t,ms,down,adc);
        if (action==RELEASE) {
            dht_release(&t.dht,us);
            respond(&wire,us,t.stats.starts);
        }
        if (t.redraw) {
            oled_render(&t,&screen);
            t.redraw = false;
        }
        if (t.report) telemetry(&t,frame);
        unsigned pwm = alarm_pwm(t.alarm.state,ms);
        record_step(&t.stats,begin,host_us());
        assert(pwm<=1000);
        if (down && ms==pressed) assert(t.dht.phase != DHT_OFF);
        if (age>=500 && age<1500 && before!=t.alarm.state) {
            assert(t.alarm.state==(pot[window]==0 ? ALARM_ACTIVE : ALARM_IDLE));
            ++pot[window];
            printf("POT ms=%u th=%d state=%d\n",(unsigned)ms,t.alarm.threshold_x10,t.alarm.state);
            ++transitions;
        }
        if (t.key.changes != responses) {
            ++responses;
            unsigned lat = ms-pressed;
            assert(responses==presses && t.key.pressed_ms==pressed && t.key.latency_ms==lat);
            assert(t.page==responses%3u && screen.line[1][0]=='1'+(int)t.page);
            assert(lat>=30 && lat<40);
            if (lat<min_lat) min_lat=lat;
            if (lat>max_lat) max_lat=lat;
            printf("KEY %u pressed=%u switch=%u latency_ms=%u page=%u\n",
                   responses,(unsigned)pressed,(unsigned)ms,lat,t.page+1);
        }
        if (t.report) {
            check_sample(&t,&screen,frame);
            fputs(frame,stdout);
            t.report=false;
        }
    }
    const Stats *s = &t.stats;
    printf("regions early=%u middle=%u late=%u commands=%u\n",regions[0],regions[1],regions[2],commands);
    printf("keys=%u responses=%u missed=%u min_ms=%u max_ms=%u pot_transitions=%u\n",
           presses,responses,presses-responses,min_lat,max_lat,transitions);
    printf("samples=%" PRIu32 " gaps=%" PRIu32 " min_ms=%" PRIu32 " max_ms=%" PRIu32
           " max_error_ms=%" PRIu32 " max_step_us=%" PRIu32 " failures=%" PRIu32
           " restarts=%" PRIu32 "\n",s->samples,s->starts-1u,s->min_ms,s->max_ms,
           s->max_error_ms,s->max_step_us,s->failures,s->restarts);
    assert(presses==26 && responses==26 && transitions==4 && pot[0]==2 && pot[1]==2);
    assert(regions[0] && regions[1] && regions[2] && commands==3);
    assert(s->samples==3598 && s->starts==3598 && s->min_ms==2000 && s->max_ms==3000);
    assert(s->max_error_ms==7 && s->failures==8 && s->restarts==boots-1 && !s->restarts);
    puts("PASS PC simulation");
    return 0;
}
