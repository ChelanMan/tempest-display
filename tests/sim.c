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
static int scans,joins,stat=-1;static char js[40],jp[70];void hal_scan(void){scans++;}void hal_join(const char*a,const char*b){joins++;strcpy(js,a);strcpy(jp,b?b:"(saved)");}void hal_station(int32_t i){stat=i;}
void hal_preview(int p){br=p;}void hal_save(const ui_prefs_t*p){sv=*p;}void hal_setup(bool on){setup=on;}void hal_alert_ok(void){oks++;}
static void run(int ms){for(int i=0;i<ms;i+=5){T+=5;lv_timer_handler();}}
static void tap(int x,int y){px=x;py=y;dn=1;run(80);dn=0;run(80);}
static int e(float v){v=v<=.0031308f?v*12.92f:1.055f*powf(v>1?1:v,1/2.4f)-.055f;return v*255+.5f;}
static void shot(const char*f){char n[96];run(60);snprintf(n,96,"tests/out/%s.ppm",f);FILE*o=fopen(n,"wb");fprintf(o,"P6 1024 600 255\n");
 for(int i=0;i<1024*600;i++){int c=cur[i];fputc(e((c>>11)/31.f),o);fputc(e((c>>5&63)/63.f/.68f),o);fputc(e((c&31)/31.f/.74f),o);}fclose(o);} // the panel: direct response, white short of red
static ui_net_t n={.mode=NET_ONLINE,.fc=FC_OK,.configured=1,.rssi=-61,.hub_age=2,.fc_age=700,.ssid="Home IoT",.upd=UPD_OK,.nstations=2,.station_id=8,.station={{7,"Home"},{8,"Lake Cabin"}},.naps=6,.ap={{"Home IoT",-55,0},{"Home IoT Garage",-62,0},{"Guest",-70,1},{"Neighbor 2.4",-81,0},{"A very long network name, 32 let",-83,0},{"Printer",-88,0}}};
static int bad;
#define OK(x) do{if(!(x)){bad++;printf("FAIL line %d: %s\n",__LINE__,#x);}}while(0)
int main(void){lv_init();lv_tick_set_cb(tk);lv_display_t*d=lv_display_create(1024,600);lv_display_set_color_format(d,LV_COLOR_FORMAT_RGB565);
lv_display_set_buffers(d,fb[0],fb[1],sizeof fb[0],LV_DISPLAY_RENDER_MODE_DIRECT);lv_display_set_flush_cb(d,fl);lv_indev_t*in=lv_indev_create();lv_indev_set_type(in,LV_INDEV_TYPE_POINTER);lv_indev_set_read_cb(in,rd);
ui_prefs_t p=UI_PREFS_DEFAULT;ui_init(&p,"v0.3.1 · 1a2b3c4");wx_t w={.strike_min=-1};
run(100);shot("01_start");
ui_net_t s={.mode=NET_SETUP,.ap_name="Tempest-Setup",.ap_pass="k7mq-2x9d",.hub_age=-1,.fc_age=-1};ui_net(&s);shot("02_setup");strcpy(s.ap_pass,"");ui_net(&s);shot("02b_ready");strcpy(s.ap_pass,"k7mq-2x9d");ui_net(&s);
tap(920,57);OK(setup==-1); // nothing to cancel on a new display
strcpy(s.problem,"That Wi-Fi password didn't work");s.configured=1;strcpy(s.ssid,"Home IoT");ui_net(&s);shot("03_setup_retry");tap(920,57);OK(setup==0);
ui_net_t c=n;c.mode=NET_CONNECTING;c.fc=FC_WAIT;c.hub_age=c.fc_age=-1;ui_net(&c);shot("04_connecting");
ui_net(&n);w=SAMPLES[0];ui_update(&w);shot("05_main");tap(500,60);tap(880,404);OK(setup==1);setup=0;tap(920,57); // the date opens settings too
w.wday=3;w.mon=9;w.mday=30;w.hour=12;w.min=45;ui_update(&w);shot("05b_widest");w=SAMPLES[0];ui_update(&w);
tap(730,57);shot("06_forecast");tap(930,57);tap(915,57);shot("07_tonight");tap(930,57);
tap(120,60);shot("08_settings");
px=735;py=145;dn=1;run(80);px=590;run(80);dn=0;run(80);OK(br>45&&br<60&&sv.bright==br&&sv.night==30); // day slider
px=475;py=219;dn=1;run(80);px=540;run(80);dn=0;run(80);OK(br>38&&br<50&&sv.night==br&&sv.bright>=sv.night); // night slider
px=540;py=219;dn=1;run(80);px=790;run(80);dn=0;run(80);OK(sv.night>80&&sv.bright==sv.night); // night pushes day up, never above it
px=790;py=145;dn=1;run(80);px=400;run(80);dn=0;run(80);OK(sv.bright<30&&sv.night==sv.bright);shot("08b_moved");
tap(427,315);OK(sv.dim==0&&sv.update==1);tap(917,315);OK(sv.update==0);shot("08c_off");tap(427,315);tap(917,315);OK(sv.dim==1&&sv.update==1);
tap(880,404);OK(setup==1);
/* Wi-Fi on the panel */
n.scanning=1;ui_net(&n);tap(145,404);OK(scans==1);shot("30_scanning");n.scanning=0;ui_net(&n);shot("31_networks");
tap(400,248);shot("32_keyboard"); // Home IoT Garage
#define KEY(c,r) tap(78+97*(c),235+79*(r))
#define GO tap(875,550)
GO;OK(joins==0);tap(100,472);KEY(1,1);tap(100,472);for(int i=0;i<5;i++)KEY(i,1);OK(joins==0);GO;OK(joins==0); // W + 5 = too short
tap(100,550);shot("33a_symbols");KEY(0,0);tap(100,550);KEY(1,0);tap(100,472);KEY(9,1);tap(100,472);shot("33_typed");tap(920,145);shot("34_shown");tap(920,145);GO;OK(joins==1&&!strcmp(js,"Home IoT Garage")&&!strcmp(jp,"Wqwert!2P"));if(strcmp(jp,"Wqwert!2P"))printf("typed [%s]\n",jp);shot("35_connecting");
n.join=JOIN_BUSY;n.mode=NET_CONNECTING;ui_net(&n);KEY(1,1);GO;OK(joins==1);
n.join=JOIN_FAILED;strcpy(n.problem,"That Wi-Fi password didn't work");ui_net(&n);shot("36_wrong");for(int i=0;i<10;i++)KEY(i,1);tap(920,472);tap(920,472);GO;OK(joins==2&&!strcmp(jp,"qwertyui"));
n.join=JOIN_BUSY;ui_net(&n);n.join=JOIN_OK;n.mode=NET_ONLINE;ui_net(&n);shot("37_joined");
tap(120,60);tap(145,404);tap(400,150);GO;OK(joins==3&&!strcmp(js,"Home IoT")&&!strcmp(jp,"(saved)"));ui_net_t z=n;z.hub_age=9;ui_net(&z);run(50); // the saved network needs no typing
tap(120,60);tap(145,404);tap(400,340);OK(joins==4&&!strcmp(js,"Guest")&&!jp[0]);z.hub_age=8;ui_net(&z); // open network
tap(120,60);tap(145,404);px=400;py=500;dn=1;run(60);for(int y=500;y>120;y-=20){py=y;run(20);}dn=0;run(600);shot("38_scrolled");tap(400,530);shot("39_name");KEY(0,1);KEY(1,1);GO;shot("39b_name_next");tap(920,57);
tap(920,57);tap(385,404);shot("40_stations");tap(400,150);OK(stat==7);
n.join=JOIN_NONE;n.choose=1;ui_net(&n);shot("41_choose");stat=-1;tap(920,57);OK(stat==8);n.choose=0;ui_net(&n);
tap(120,60);tap(630,404);shot("09_match");tap(930,330);OK(sv.white==4);tap(930,170);OK(sv.amber==4&&sv.white==4);tap(320,480);OK(sv.tile==0);shot("10_match2");
for(int k=0;k<40;k++)tap(320+151*(k%5),180+157*(k%3));tap(620,180);tap(620,330);tap(620,480);OK(sv.amber==2&&sv.white==2&&sv.tile==2);tap(930,57);tap(930,57);shot("11_back");
ui_lightning(19,0,1);shot("12_lightning");ui_lightning(17,1,1);tap(890,512);OK(oks==1);shot("13_after_ok");ui_lightning(5,3,1);run(50);ui_lightning(5,30,0);shot("14_cleared");
w=SAMPLES[1];ui_update(&w);shot("15_hot");w=SAMPLES[2];ui_update(&w);shot("16_cold");
w=SAMPLES[0];w.stale_min=14;w.has_night=0;w.fc_stale_h=7;ui_update(&w);n.hub_age=850;n.fc=FC_NO_INTERNET;ui_net(&n);shot("17_stale");tap(730,57);shot("18_fc_stale");tap(930,57);tap(915,57);shot("19_night_none");tap(930,57);
n.upd=UPD_ERROR;strcpy(n.upd_why,"download stopped at 100%");n.mode=NET_OFFLINE;w.stale_min=200;ui_update(&w);ui_net(&n);shot("20_nowifi");tap(150,130);shot("21_settings_bad");tap(930,57);
memset(&w,0,sizeof w);w.strike_min=-1;w.has_time=1;w.wday=3;w.mon=12;w.mday=30;w.hour=9;ui_update(&w);tap(730,57);shot("22_fc_none");
printf("%s\n",bad?"screens: FAILED":"screens ok");return bad!=0;}
