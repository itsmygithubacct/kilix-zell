/* Byte: place points, walking, protocol lines, brain fallback, fake brain. */
#include "desktop.h"
#include "byte.h"
#include "desktop_assets.h"
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static zell_scene scene;
static int checks;
#define CHECK(x) do{assert(x);checks++;}while(0)

static void fresh(int64_t now){
 zell_scene_init(&scene,640,480);
 zell_desktop_init(&scene);
 scene.room=0;
 /* Kilix out of Byte's way, in the far bottom-left. */
 scene.x=230.f;scene.y=920.f;
 zell_byte_reset(&scene.byte,now);
}

static void test_places(void){
 fresh(0);
 for(int i=0;i<ZELL_BYTE_PLACES;i++){
  const zell_byte_place *p=&zell_byte_places[i];
  char slug[64];
  CHECK(p->station>=0&&p->station<ZELL_CAVE_STATIONS);
  zell_byte_slug(zell_stations[p->station].name,slug,sizeof slug);
  CHECK(!strcmp(slug,p->id));
  CHECK(zell_byte_place_index(p->id)==i);
  CHECK(!zell_desktop_blocked(&scene,p->x,p->y));
  CHECK(p->x>=ZELL_WORLD_W*.135f&&p->x<=ZELL_WORLD_W*.865f);
  CHECK(p->y>=zell_desktop_north(0)&&p->y<=ZELL_WORLD_H*.91f);
  /* Not on top of the station he stands beside. */
  float dx=p->x-zell_stations[p->station].x*ZELL_WORLD_W,dy=p->y-zell_stations[p->station].y*ZELL_WORLD_H;
  CHECK(dx*dx+dy*dy>=40.f*40.f);
 }
 char slug[64];
 zell_byte_slug("Wall clock",slug,sizeof slug);CHECK(!strcmp(slug,"wall-clock"));
 zell_byte_slug("  Kilix  TUI!",slug,sizeof slug);CHECK(!strcmp(slug,"kilix-tui"));
 CHECK(zell_byte_place_index("nowhere")==-1&&zell_byte_place_index("")==-1);
}

static void test_walk(void){
 /* Every place reaches every other one within the timeout. */
 for(int from=0;from<ZELL_BYTE_PLACES;from++)for(int to=0;to<ZELL_BYTE_PLACES;to++){
  if(from==to)continue;
  fresh(0);
  scene.byte.place=from;scene.byte.x=zell_byte_places[from].x;scene.byte.y=zell_byte_places[from].y;
  zell_byte_go(&scene.byte,to);
  int ticks=0;
  float speed=ZELL_WALK_SPEED*ZELL_BYTE_SPEED_FACTOR;
  while(scene.byte.target>=0&&ticks<ZELL_BYTE_WALK_TIMEOUT+5){
   float ox=scene.byte.x,oy=scene.byte.y;
   zell_byte_walk(&scene);ticks++;
   float mx=scene.byte.x-ox,my=scene.byte.y-oy;
   CHECK(mx==0.f||my==0.f);                      /* axis-aligned */
   CHECK(mx*mx+my*my<=speed*speed+.001f);        /* 0.6x Kilix */
  }
  if(scene.byte.place!=to)fprintf(stderr,"byte: %s -> %s stopped at %.0f,%.0f\n",zell_byte_places[from].id,zell_byte_places[to].id,scene.byte.x,scene.byte.y);
  CHECK(scene.byte.place==to&&scene.byte.step_ticks==0);
 }
 /* Kilix standing in the way: Byte waits, then gives up on the timeout. */
 fresh(0);
 zell_byte_go(&scene.byte,0); /* archivist -> wizard, walking left along y=400 */
 scene.x=zell_byte_places[1].x-20.f;scene.y=zell_byte_places[1].y;
 for(int i=0;i<ZELL_BYTE_WALK_TIMEOUT+2;i++)zell_byte_walk(&scene);
 CHECK(scene.byte.target==-1&&scene.byte.place==-1);
 CHECK(scene.byte.x==zell_byte_places[1].x);
 /* Animation frames come from his sheet. */
 scene.byte.step_ticks=3;scene.byte.direction=ZELL_DIR_LEFT;
 CHECK(zell_byte_art(&scene.byte,0)==ZELL_ART_GEEK+4);
 scene.byte.step_ticks=0;
 CHECK(zell_byte_art(&scene.byte,30)==ZELL_ART_GEEK_IDLE);
 CHECK(zell_art_get(ZELL_ART_GEEK)&&zell_art_get(ZELL_ART_GEEK_IDLE+3));
 CHECK(zell_art_get(ZELL_ART_GEEK)->height==112);
}

static void test_lines(void){
 char place[64],speech[ZELL_BYTE_LINE_MAX+1];
 CHECK(zell_byte_parse_line("act\tdj\tHello there",place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_ACT);
 CHECK(!strcmp(place,"dj")&&!strcmp(speech,"Hello there"));
 CHECK(zell_byte_parse_line("act\t\tJust talking",place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_ACT);
 CHECK(!place[0]&&!strcmp(speech,"Just talking"));
 CHECK(zell_byte_parse_line("act\twall-clock\t",place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_ACT);
 CHECK(!strcmp(place,"wall-clock")&&!speech[0]);
 CHECK(zell_byte_parse_line("act\twizard",place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_ACT);
 CHECK(!strcmp(place,"wizard")&&!speech[0]);
 CHECK(zell_byte_parse_line("act\t\t\r",place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_ACT);
 CHECK(zell_byte_parse_line("status\tloading model",place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_STATUS);
 CHECK(zell_byte_parse_line("error\tno model",place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_ERROR);
 const char *bad[]={"","act","garbage","ACT\tdj\thi","act\tdj\thi\textra","{\"act\":1}","status","hello\tworld"};
 for(size_t i=0;i<sizeof bad/sizeof *bad;i++)CHECK(zell_byte_parse_line(bad[i],place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_BAD);
 char line[400];
 snprintf(line,sizeof line,"act\tdj\t");
 memset(line+7,'x',300);line[307]=0;
 CHECK(zell_byte_parse_line(line,place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_BAD);
 line[ZELL_BYTE_LINE_MAX]=0; /* exactly 240 bytes is allowed */
 CHECK(zell_byte_parse_line(line,place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_ACT);
 /* Applying: unknown ids are ignored, speech still shows. */
 fresh(1000);
 zell_byte_apply_line(&scene.byte,"act\tmoon\tTo the moon",1000);
 CHECK(scene.byte.target==-1&&!strcmp(scene.byte.speech,"To the moon"));
 CHECK(scene.byte.speech_until_ms==1000+3000+3*300);
 zell_byte_apply_line(&scene.byte,"act\tlibrarian\t",1000);
 CHECK(scene.byte.target==zell_byte_place_index("librarian"));
 zell_byte_apply_line(&scene.byte,"nonsense",1000);
 CHECK(scene.byte.acts==2);
 CHECK(zell_byte_speech_ms("")==3000&&zell_byte_speech_ms("one two")==3600);
 CHECK(zell_byte_speech_ms("a b c d e f g h i j k l m n o p q r s t u v w x y z a b c d e f g")==12000);
 /* The world line. */
 char json[512];
 fresh(0);scene.x=zell_byte_places[1].x+100.f;scene.y=zell_byte_places[1].y;
 CHECK(zell_byte_world_json(&scene,7500,json,sizeof json)>0);
 CHECK(strstr(json,"{\"type\":\"world\",\"room\":\"cave\",\"at\":\"archivist\",\"player\":\"near\",\"places\":[\"wizard\",")==json);
 CHECK(strstr(json,"\"idle_seconds\":7.5}\n"));
 scene.x=230.f;scene.y=920.f;
 zell_byte_world_json(&scene,0,json,sizeof json);CHECK(strstr(json,"\"player\":\"far\""));
}

/* Drive zell_byte_update with a fake clock until done() or the deadline. */
static int run_until(int64_t *now,int64_t limit,int (*done)(void)){
 for(int i=0;i<20000&&*now<limit;i++){
  zell_byte_update(&scene,*now);
  if(done())return 1;
  *now+=16;
  if(i%8==0)usleep(1000);
 }
 return done();
}
static int brain_gone(void){return !scene.byte.brain_live&&scene.byte.pid==0;}
static int left_place(void){return scene.byte.target>=0;}
static int spoke(void){return scene.byte.acts>0;}

static void test_fallback(void){
 setenv("ZELL_BYTE_BRAIN","/bin/false",1);
 unsetenv("ZELL_BYTE");
 zell_scene_init(&scene,640,480);zell_desktop_init(&scene);scene.x=230.f;scene.y=920.f;
 int64_t now=0;
 CHECK(run_until(&now,5000,brain_gone));        /* EOF, reaped */
 CHECK(scene.byte.active&&scene.byte.brain_started);
 int64_t gone=now;
 CHECK(run_until(&now,gone+25000,left_place));  /* timer wander */
 CHECK(now-gone>=9000&&!scene.byte.speech[0]);
 zell_byte_shutdown(&scene.byte);
 /* A missing program behaves the same way. */
 setenv("ZELL_BYTE_BRAIN","/nonexistent/byte-brain --flag",1);
 zell_scene_init(&scene,640,480);zell_desktop_init(&scene);
 now=0;CHECK(run_until(&now,5000,brain_gone));
 zell_byte_shutdown(&scene.byte);
 /* ZELL_BYTE=off keeps him away entirely. */
 setenv("ZELL_BYTE","off",1);
 zell_scene_init(&scene,640,480);zell_desktop_init(&scene);
 zell_byte_update(&scene,0);
 CHECK(!scene.byte.active&&!scene.byte.brain_started&&scene.byte.disabled);
 unsetenv("ZELL_BYTE");
}

static void test_fake_brain(const char *fake){
 setenv("ZELL_BYTE_BRAIN",fake,1);
 zell_scene_init(&scene,640,480);zell_desktop_init(&scene);scene.x=230.f;scene.y=920.f;
 int64_t now=0;
 zell_byte_update(&scene,now);
 CHECK(scene.byte.brain_live&&scene.byte.pid>0);
 /* No world line before 6 s; then one, and the answer moves him. */
 CHECK(run_until(&now,20000,spoke));
 CHECK(now>=ZELL_BYTE_WORLD_GAP_MS);
 CHECK(scene.byte.target==zell_byte_place_index("dj"));
 CHECK(!strcmp(scene.byte.speech,"The DJ has a new playlist."));
 CHECK(scene.byte.brain_live&&!scene.byte.brain_error);
 pid_t pid=scene.byte.pid;
 zell_byte_shutdown(&scene.byte);
 CHECK(scene.byte.pid==0&&scene.byte.in_fd==-1&&kill(pid,0)!=0);
 unsetenv("ZELL_BYTE_BRAIN");
}

/* Kilix cannot walk through Byte, and can always step away from him. */
static void test_kilix_solid(void){
 fresh(0);
 setenv("ZELL_BYTE_BRAIN","/bin/true",1);
 const zell_byte_place *p=&zell_byte_places[zell_byte_place_index("dj")];
 scene.byte.active=true;scene.byte.x=p->x;scene.byte.y=p->y;scene.byte.target=-1;
 /* Direct: a step into his body is refused, a step out of it is not. */
 float bx=scene.byte.x,by=scene.byte.y;
 CHECK(zell_byte_blocks_kilix(&scene,bx-40,by,bx-20,by));
 CHECK(!zell_byte_blocks_kilix(&scene,bx-40,by,bx-40,by-5));
 CHECK(!zell_byte_blocks_kilix(&scene,bx-10,by,bx-20,by));
 scene.room=1;CHECK(!zell_byte_blocks_kilix(&scene,bx-40,by,bx-20,by));scene.room=0;
 scene.byte.active=false;CHECK(!zell_byte_blocks_kilix(&scene,bx-40,by,bx-20,by));scene.byte.active=true;
 /* Walking: Kilix heads straight at Byte for two seconds and stops at his edge. */
 bool clear=true;
 for(float dx=-90;dx>=-200&&clear;dx-=10){
  clear=false;
  for(float x=bx+dx;x<=bx-30;x+=2)if(zell_desktop_blocked(&scene,x,by)){clear=true;break;}
  if(!clear){scene.x=bx+dx;scene.y=by;}
 }
 CHECK(!clear);
 zell_controls right={0};right.move_x=1;
 for(int t=0;t<120;t++){
  zell_desktop_tick(&scene,&right);
  scene.byte.x=bx;scene.byte.y=by;   /* hold Byte still */
  float dx=scene.x-bx,dy=scene.y-by;
  CHECK(dx*dx+dy*dy>=ZELL_BYTE_BODY*ZELL_BYTE_BODY-1.f);
 }
 CHECK(scene.x<bx&&scene.x>bx-ZELL_BYTE_BODY-12.f);   /* reached him, did not pass */
 /* Starting inside him (he walked up), Kilix can still leave. */
 scene.x=bx-5;scene.y=by;
 zell_controls left={0};left.move_x=-1;
 for(int t=0;t<30;t++)zell_desktop_tick(&scene,&left);
 CHECK(scene.x<bx-ZELL_BYTE_BODY);
 unsetenv("ZELL_BYTE_BRAIN");
 zell_byte_shutdown(&scene.byte);
}

int main(int argc,char **argv){
 signal(SIGPIPE,SIG_IGN);
 test_places();
 test_walk();
 test_lines();
 test_fallback();
 test_kilix_solid();
 test_fake_brain(argc>1?argv[1]:"tests/fake-byte-brain");
 printf("test-byte: %d checks passed\n",checks);
 return 0;
}
