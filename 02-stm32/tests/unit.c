#include "telemetry.h"
#include "oled_view.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef P02_FORMAT_PROBE
/* Exercise the private row formatter with a wider string than any real page. */
#include "../core/oled_view.c"
#endif

static void format_limits(void)
{
    Terminal t;
    terminal_init(&t,UINT32_MAX,UINT32_MAX);
    t.stats.samples=t.stats.starts=t.stats.failures=t.stats.max_step_us=UINT32_MAX;
    t.stats.min_ms=t.stats.max_ms=t.stats.max_error_ms=t.stats.gap_ms=UINT32_MAX;
    t.key.latency_ms=UINT32_MAX;
    struct { unsigned char left; char text[FRAME_SIZE]; unsigned char right; } frame;
    struct { unsigned char left; Screen screen; unsigned char right; } view;
    alarm_sample(&t.alarm,true,500,1000);
    for (int faulted=0;faulted<2;++faulted) {
        if (faulted) for (int i=0;i<3;++i) alarm_sample(&t.alarm,false,0,0);
        for (int negative=0;negative<2;++negative) {
            t.stats.error_ms=negative ? INT64_MIN : INT64_MAX;
            memset(&frame,0xa5,sizeof frame);
            telemetry(&t,frame.text);
            assert(frame.left==0xa5 && frame.right==0xa5 && memchr(frame.text,0,FRAME_SIZE));
            assert(!strcmp(frame.text,faulted ?
                "STATE=FAULT temp=--.- humi=--.-\r\n" : "ERR FORMAT\r\n"));
            printf("PASS format error_ms=%lld guarded fallback=%s",
                   (long long)t.stats.error_ms,frame.text);
        }
        for (t.page=0;t.page<3;++t.page) {
            memset(&view,0xa5,sizeof view);
            oled_render(&t,&view.screen);
            assert(view.left==0xa5 && view.right==0xa5);
            for (int i=0;i<8;++i) assert(memchr(view.screen.line[i],0,22));
            if (faulted) assert(!strcmp(view.screen.line[0],"ERR / --.- C"));
            if (t.page==2) for (int i=2;i<8;++i)
                assert(strstr(view.screen.line[i],"4294967295"));
        }
    }
#ifdef P02_FORMAT_PROBE
    struct { char a, row[22], b; } bounded={'L',{0},'R'};
    render_line(bounded.row,"%030u",UINT32_MAX);
    assert(bounded.a=='L' && bounded.b=='R' && !strcmp(bounded.row,"ERR / --.- C"));
    puts("PASS OLED UINT32_MAX pages=3 guarded 30-column fallback");
#endif
}

static void timing(void)
{
    uint32_t last_ms = 0xFFFFFFF0u, now_ms = 0x00000010u, period_ms = 20u;
    assert(due(now_ms, last_ms, period_ms) && !due(3u, last_ms, period_ms));
    Terminal t;
    terminal_init(&t, last_ms, 2);
    record_step(&t.stats, last_ms, now_ms);
    assert(t.stats.max_step_us == 32 && t.stats.restarts == 2);
    assert(schedule(&t, last_ms+1999u, false, 2048) == NO_ACTION);
    assert(schedule(&t, last_ms+2000u, false, 2048) == DRIVE_LOW);
    assert(schedule(&t, last_ms+2018u, false, 2048) == NO_ACTION);
    assert(schedule(&t, last_ms+2019u, false, 2048) == RELEASE);
    dht_release(&t.dht, last_ms);
    dht_expire(&t.dht, last_ms+150u);
    assert(schedule(&t, last_ms+4007u, false, 2048) == DRIVE_LOW);
    assert(t.stats.error_ms == 7 && t.stats.max_error_ms == 7);
    /* Early releases cannot be forced through due(); exercise the same
     * gap accounting directly without changing the scheduler guard. */
    record_gap(&t.stats,1987u,2000u);
    assert(t.stats.error_ms==-13 && t.stats.max_error_ms==13u);
    printf("PASS injected gap=%u error=%d max_error_ms=%u\n",
           (unsigned)t.stats.gap_ms,(int)t.stats.error_ms,(unsigned)t.stats.max_error_ms);
    record_gap(&t.stats,2001u,2000u);
    assert(t.stats.max_error_ms==13u);
    puts("PASS wrap 0xFFFFFFF0 -> 0x00000010 delta=32 period=20; start=19 ticks; injected jitter=7 ms");
}

static void limits(void)
{
    Alarm a = {.threshold_x10=300};
    int16_t temps[] = {299,300,299,295,281,280,281};
    AlarmState want[] = {ALARM_IDLE,ALARM_ACTIVE,ALARM_ACTIVE,ALARM_ACTIVE,
                         ALARM_ACTIVE,ALARM_IDLE,ALARM_IDLE};
    for (unsigned i=0; i<7; ++i) {
        alarm_sample(&a,true,temps[i],500);
        assert(a.state == want[i]);
        printf("th=300 temp=%d alarm=%d\n", temps[i], a.state);
    }
    AdcFilter f = {0};
    for (int i=0; i<8; ++i) assert(adc_push(&f,0)==150);
    for (int i=1; i<=8; ++i) {
        int16_t th = adc_push(&f,4095);
        assert(th == 150+(300*i+4)/8);
        alarm_threshold(&a,th);
        assert(a.state == (i<=4 ? ALARM_ACTIVE : ALARM_IDLE));
    }
    for (int i=1; i<=8; ++i) {
        alarm_threshold(&a,adc_push(&f,0));
        assert(a.state == (i>=5 ? ALARM_ACTIVE : ALARM_IDLE));
    }
    assert(alarm_pwm(SENSOR_FAULT,0) && !alarm_pwm(SENSOR_FAULT,100) &&
           alarm_pwm(SENSOR_FAULT,200) && !alarm_pwm(SENSOR_FAULT,300));
    assert(alarm_pwm(ALARM_IDLE,0)<alarm_pwm(ALARM_IDLE,1000));
    assert(alarm_pwm(ALARM_ACTIVE,0)>800 && !alarm_pwm(ALARM_ACTIVE,200));
    puts("PASS hysteresis; moving average 8 x 0..4095 -> 150..450 both ways; PWM");
}

static void fault(void)
{
    Terminal t;
    terminal_init(&t,0,0);
    Alarm *a = &t.alarm;
    alarm_sample(a,true,374,600);
    for (int i=1;i<=2;++i) {
        alarm_sample(a,false,0,0);
        assert(a->streak==i && a->state==ALARM_ACTIVE && !a->valid);
    }
    alarm_sample(a,true,374,600);
    assert(!a->streak && a->valid);
    puts("PASS miss 1/2 hold, valid clears streak");
    for (int i=1;i<=4;++i) {
        alarm_sample(a,false,374,600);
        assert(a->streak==i && (a->state==SENSOR_FAULT)==(i>=3));
        if (i<3) continue;
        alarm_threshold(a,150);
        assert(!a->valid && !a->temp_x10 && a->state==SENSOR_FAULT);
        char frame[FRAME_SIZE];
        telemetry(&t,frame);
        assert(strstr(frame,"STATE=FAULT") && strstr(frame,"temp=--.-") &&
               strstr(frame,"alarm=0") && !strstr(frame,"37.4"));
        fputs(frame,stdout);
        for (t.page=0;t.page<3;++t.page) {
            Screen s;
            oled_render(&t,&s);
            assert(!strcmp(s.line[0],"ERR / --.- C"));
            for (unsigned j=0;j<8;++j) assert(!strstr(s.line[j],"37.4"));
        }
    }
    alarm_threshold(a,300);
    alarm_sample(a,true,290,550);
    assert(a->valid && !a->streak && a->state==ALARM_IDLE && a->temp_x10==290);
    puts("PASS fault on 3, hold on 4, no stale data on 3 pages/UART/latch, recover 29.0 C");
}

static void key_and_command(void)
{
    Button b = {0};
    button_observe(&b,true,2);
    assert(!button_scan(&b,10));
    button_observe(&b,false,13);
    assert(!button_scan(&b,20));
    button_observe(&b,true,23);
    for (unsigned ms=30;ms<=100;ms+=10) assert(button_scan(&b,ms)==(ms==60));
    assert(b.pressed_ms==23 && b.latency_ms==37 && b.changes==1);
    puts("PASS bounce, press=23 switch=60 latency=37 ms, hold no repeats");
    Terminal t;
    terminal_init(&t,0,0);
    assert(!strcmp(command(&t,"SET INTERVAL 3500"),"OK"));
    const char *r = command(&t,"SET INTERVAL 1999");
    printf("1999 -> %s interval=%u\n",r,(unsigned)t.interval_ms);
    assert(!strcmp(r,"ERR RANGE") && t.interval_ms==3500u);
    assert(!strcmp(command(&t,"SET INTERVAL 4294967296"),"ERR RANGE"));
    assert(!strcmp(command(&t,"SET INTERVAL 2000x"),"ERR FORMAT"));
    assert(!strcmp(command(&t,"SET INTERVAL 2000"),"OK") && t.interval_ms==2000u);
    puts("PASS 2000 -> OK");
    static const struct { const char *line, *reply; uint32_t after; } cases[] = {
        {"SET INTERVAL 9999999999999abc","ERR FORMAT",2000u},
        {"SET INTERVAL 4294967295","OK",UINT32_MAX},
        {"SET INTERVAL 4294967296","ERR RANGE",UINT32_MAX},
        {"SET INTERVAL 000000000002000","OK",2000u},
        {"SET INTERVAL +2000","ERR FORMAT",2000u},
        {"SET INTERVAL -1","ERR FORMAT",2000u}
    };
    for (unsigned i=0;i<sizeof cases/sizeof cases[0];++i) {
        r=command(&t,cases[i].line);
        assert(!strcmp(r,cases[i].reply) && t.interval_ms==cases[i].after);
        printf("PASS %s -> %s interval=%u\n",cases[i].line,r,(unsigned)t.interval_ms);
    }
}

int main(void)
{
    format_limits();
    timing();
    limits();
    fault();
    key_and_command();
    return 0;
}
