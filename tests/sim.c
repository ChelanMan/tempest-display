// Runs the real screens on a pretend panel, with pretend touches, and saves pictures of what the panel would look like.
#include "samples.h"
#include "ui.h"
#include "lvgl.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
static uint16_t fb[2][1024*600],*cur;static uint32_t T;static int px,py,dn,br,setup=-1,oks;static ui_prefs_t sv;
static uint32_t tk(void){return T;}
static void fl(lv_display_t*d,const lv_area_t*a,uint8_t*p){if(lv_display_flush_is_last(d))cur=(uint16_t*)p;lv_display_flush_ready(d);}
static void rd(lv_indev_t*i,lv_indev_data_t*d){d->point.x=px;d->point.y=py;d->state=dn;}
void hal_brightness(int p){br=p;}void hal_save(const ui_prefs_t*p){sv=*p;}void hal_setup(bool on){setup=on;}void hal_alert_ok(void){oks++;}
static void run(int ms){for(int i=0;i<ms;i+=5){T+=5;lv_timer_handler();}}
static void tap(int x,int y){px=x;py=y;dn=1;run(80);dn=0;run(80);}
static int e(float v){v=v<=.0031308f?v*12.92f:1.055f*powf(v>1?1:v,1/2.4f)-.055f;return v*255+.5f;}
static void shot(const char*f){char n[96];run(60);snprintf(n,96,"tests/out/%s.ppm",f);FILE*o=fopen(n,"wb");fprintf(o,"P6 1024 600 255\n");
 for(int i=0;i<1024*600;i++){int c=cur[i];fputc(e((c>>11)/31.f),o);fputc(e((c>>5&63)/63.f/.68f),o);fputc(e((c&31)/31.f/.74f),o);}fclose(o);} // the panel: direct response, white short of red
static ui_net_t n={.mode=NET_ONLINE,.fc=FC_OK,.configured=1,.rssi=-61,.hub_age=2,.fc_age=700,.ssid="Home IoT"};
static int bad;
#define OK(x) do{if(!(x)){bad++;printf("FAIL line %d: %s\n",__LINE__,#x);}}while(0)
int main(void){lv_init();lv_tick_set_cb(tk);lv_display_t*d=lv_display_create(1024,600);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);
lv_display_set_buffers(d,fb[0],fb[1],sizeof fb[0],LV_DISPLAY_RENDER_MODE_DIRECT);lv_display_set_flush_cb(d,fl);lv_indev_t*in=lv_indev_create();lv_indev_set_type(in,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(in,rd);
ui_prefs_t p=UI_PREFS_DEFAULT;ui_init(&p,"v0.2.0 · abc1234");wx_t w={.strike_min=-1};
run(100);shot("01_start");
ui_net_t s={.mode=NET_SETUP,.ap_name="Tempest-Setup",.ap_pass="k7mq-2x9d",.hub_age=-1,.fc_age=-1};ui_net(&s);shot("02_setup");strcpy(s.ap_pass,"");ui_net(&s);shot("02b_ready");strcpy(s.ap_pass,"k7mq-2x9d");ui_net(&s);
tap(920,57);OK(setup==-1); // nothing to cancel on a new display
strcpy(s.problem,"That Wi-Fi password didn't work");s.configured=1;strcpy(s.ssid,"Home IoT");ui_net(&s);shot("03_setup_retry");tap(920,57);OK(setup==0);
ui_net_t c=n;c.mode=NET_CONNECTING;c.fc=FC_WAIT;c.hub_age=c.fc_age=-1;ui_net(&c);shot("04_connecting");
ui_net(&n);w=SAMPLES[0];ui_update(&w);shot("05_main");tap(730,57);shot("06_forecast");tap(930,57);tap(915,57);shot("07_tonight");tap(930,57);
tap(120,60);shot("08_settings");px=690;py=175;dn=1;run(80);px=500;run(80);dn=0;run(80);OK(br>40&&br<50&&sv.bright==br);tap(700,300);OK(setup==1);
tap(250,300);shot("09_match");tap(930,330);OK(sv.white==4);tap(930,170);OK(sv.amber==4&&sv.white==4);tap(320,480);OK(sv.tile==0);shot("10_match2");
for(int k=0;k<40;k++)tap(320+151*(k%5),180+157*(k%3));tap(620,180);tap(620,330);tap(620,480);OK(sv.amber==2&&sv.white==2&&sv.tile==2);tap(930,57);tap(930,57);shot("11_back");
ui_lightning(19,0,1);shot("12_lightning");ui_lightning(17,1,1);tap(890,512);OK(oks==1);shot("13_after_ok");ui_lightning(5,3,1);run(50);ui_lightning(5,30,0);shot("14_cleared");
w=SAMPLES[1];ui_update(&w);shot("15_hot");w=SAMPLES[2];ui_update(&w);shot("16_cold");
w=SAMPLES[0];w.stale_min=14;w.has_night=0;w.fc_stale_h=7;ui_update(&w);n.hub_age=850;n.fc=FC_NO_INTERNET;ui_net(&n);shot("17_stale");tap(730,57);shot("18_fc_stale");tap(930,57);tap(915,57);shot("19_night_none");tap(930,57);
n.mode=NET_OFFLINE;w.stale_min=200;ui_update(&w);ui_net(&n);shot("20_nowifi");tap(150,130);shot("21_settings_bad");tap(930,57);
memset(&w,0,sizeof w);w.strike_min=-1;w.has_time=1;w.wday=3;w.mon=12;w.mday=30;w.hour=9;ui_update(&w);tap(730,57);shot("22_fc_none");
printf("%s\n",bad?"screens: FAILED":"screens ok");return bad!=0;}
