/*
 * main.c - NS2 Pro Controller USB Test Tool
 * Dashboard with visual indicators + numeric values at fixed positions.
 * Keyboard: R=rumble S=sensors Q=quit
 */
#include "ns2input.h"
#include "display.h"
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <conio.h>
#include <io.h>
static uint64_t tick(void) { return GetTickCount64(); }
#else
#error "Windows only"
#endif

static const uint16_t RV[] = { 0, 5000, 15000, 29000, 65535 };

/* Draw a horizontal bar: "NAME [|||||||    ] +N.NNNN" */
static void bar(char *p, const char *name, float val, float rng, int w) {
    int n = (int)((val / rng) * w);
    if (n > w) n = w; if (n < -w) n = -w;
    int pos = w + n; /* center=w */
    p += sprintf(p, "%-6s [", name);
    for (int i = 0; i < w*2+1; i++) {
        if (i == w) *p++ = '|';
        else if (n > 0 && i > w && i <= pos) *p++ = '#';
        else if (n < 0 && i < w && i >= pos) *p++ = '#';
        else *p++ = ' ';
    }
    p += sprintf(p, "] %+9.4f", val);
}

/* Build the full dashboard into buf, return length */
static int dashboard(char *buf, size_t sz,
                     const ns2pro_t *dev, bool sensors_on,
                     int rv, float ri, float ra)
{
    ns2pro_buttons_t b;
    ns2pro_get_buttons(dev, &b);
    int16_t lx,ly,rx,ry;
    ns2pro_get_sticks(dev, &lx,&ly,&rx,&ry);
    float g[3],a[3]; uint64_t ts;
    bool imu = ns2pro_get_imu(dev, g, a, &ts);
    uint64_t n = ns2pro_get_packet_count(dev);
    const char *sn = ns2pro_get_serial(dev);

    const char *R = rv==0?"OFF":rv==1?"LOW":rv==2?"MED":rv==4?"MAX":"HIGH";
    const char *S = !sensors_on?"OFF":imu?"ON":"CAL";

    char *p = buf;
    p += sprintf(p, "\033[H"); /* home cursor */

    /* Line 1: header */
    p += sprintf(p, "NS2 Pro  SN:%-18s  Rate:%4.0f/s avg:%4.0f/s  Pkts:%-6llu  "
                 "[R]umble [S]ensors [Q]uit\n",
                 sn, ri, ra, (unsigned long long)n);

    /* Line 2-5: sticks */
    float lxf = (float)lx / 32767.0f, lyf = (float)ly / 32767.0f;
    float rxf = (float)rx / 32767.0f, ryf = (float)ry / 32767.0f;
    p += sprintf(p, "\033[2;1H\033[K"); bar(p, "L-X", lxf, 1.0f, 10); p += strlen(p);
    p += sprintf(p, "\033[3;1H\033[K"); bar(p, "L-Y", lyf, 1.0f, 10); p += strlen(p);
    p += sprintf(p, "\033[4;1H\033[K"); bar(p, "R-X", rxf, 1.0f, 10); p += strlen(p);
    p += sprintf(p, "\033[5;1H\033[K"); bar(p, "R-Y", ryf, 1.0f, 10); p += strlen(p);

    /* Line 7-9: gyro */
    p += sprintf(p, "\033[7;1H\033[K"); bar(p, "G-X", g[0], 3.0f, 10); p += strlen(p);
    p += sprintf(p, "\033[8;1H\033[K"); bar(p, "G-Y", g[1], 3.0f, 10); p += strlen(p);
    p += sprintf(p, "\033[9;1H\033[K"); bar(p, "G-Z", g[2], 3.0f, 10); p += strlen(p);

    /* Line 11-13: accel */
    p += sprintf(p, "\033[11;1H\033[K"); bar(p, "A-X", a[0], 16.0f, 10); p += strlen(p);
    p += sprintf(p, "\033[12;1H\033[K"); bar(p, "A-Y", a[1], 16.0f, 10); p += strlen(p);
    p += sprintf(p, "\033[13;1H\033[K"); bar(p, "A-Z", a[2], 16.0f, 10); p += strlen(p);

    /* Line 15: buttons (compact) */
    p += sprintf(p, "\033[15;1H\033[K");
    p += sprintf(p, "BTN: %c%c%c%c %c%c %s%s %c%c%c%c%c  DP:%c%c%c%c  Tr:%c%c  G:%c%c",
                 b.y?'Y':'.',b.x?'X':'.',b.b?'B':'.',b.a?'A':'.',
                 b.l_shoulder?'L':'.',b.r_shoulder?'R':'.',
                 b.l_stick?"LS":"..",b.r_stick?"RS":"..",
                 b.minus?'-':'.',b.plus?'+':'.',b.home?'H':'.',
                 b.share?'S':'.',b.c?'C':'.',
                 b.d_up?'U':'.',b.d_down?'D':'.',
                 b.d_left?'L':'.',b.d_right?'R':'.',
                 b.l_trigger_digital?'L':'.',b.r_trigger_digital?'R':'.',
                 b.l_paddle?'L':'.',b.r_paddle?'R':'.');

    /* Line 17: status */
    p += sprintf(p, "\033[17;1H\033[K");
    p += sprintf(p, "Rumble: %-4s  Sensors: %-3s", R, S);

    p += sprintf(p, "\033[19;1H\033[K"); /* clear trailing */
    return (int)(p - buf);
}

int main(int argc, char *argv[])
{
    (void)argc; (void)argv;

    
	/* Suppress libusb debug output */
	FILE *nul = fopen("nul", "w");
	int so = _dup(_fileno(stdout)), se = _dup(_fileno(stderr));
    fflush(stdout); fflush(stderr);
    _dup2(_fileno(nul), _fileno(stdout));
    _dup2(_fileno(nul), _fileno(stderr));
    ns2pro_t dev;
    int ret = ns2pro_find_and_open(&dev);
    fflush(stdout); fflush(stderr);
    _dup2(so, _fileno(stdout)); _dup2(se, _fileno(stderr));
    _close(so); _close(se); fclose(nul);
    if (ret) { printf("FAIL. Is NS2 Pro connected via USB?\n"); _getch(); return 1; }

    system("cls");
    char buf[2048];
    bool quit = false, sensors_on = true; /* auto-calibrates on startup */
    int  rv = 0;
    uint64_t last_rumble = 0, t0 = 0, tw = 0, pk = 0, pw = 0;
    float ra = 0, ri = 0;

    while (!quit) {
        int len = ns2pro_poll(&dev);
        if (len < 0) { printf("\nDisconnected\n"); break; }
        if ((dev.rumble_lo_amp||dev.rumble_hi_amp) && tick()-last_rumble >= 12) {
            ns2pro_send_rumble_packet(&dev); last_rumble = tick();
        }
        if (len > 0) {
            uint64_t now = tick();
            if (!t0) { t0 = tw = now; }
            pk++; pw++;
            if (now - tw >= 1000) { ri = (float)pw*1000.0f/(float)(now-tw); pw=0; tw=now; }
            ra = (float)pk*1000.0f/(float)(now-t0+1);
            int n = dashboard(buf, sizeof(buf), &dev, sensors_on, rv, ri, ra);
            fwrite(buf, 1, n, stdout);
            fflush(stdout);
        } else { Sleep(0); }
        while (_kbhit()) {
            switch (_getch()) {
            case 'r': case 'R': rv=(rv+1)%5; ns2pro_set_rumble(&dev,RV[rv],RV[rv]); break;
            case 's': case 'S': sensors_on=!sensors_on; ns2pro_set_sensors(&dev,sensors_on); break;
            case 'q': case 'Q': case 27: quit=true; break;
            }
        }
    }
    ns2pro_close(&dev);
    printf("\nGoodbye! Avg: %.0f Hz\n", ra);
    return 0;
}
