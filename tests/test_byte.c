/* Byte: place points, walking, protocol lines, brain fallback, fake brain,
 * talking, and the log-summary menus. */
#include "desktop.h"
#include "byte.h"
#include "desktop_assets.h"
#include "runtime.h"
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/wait.h>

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

/* ---- talking and log summaries ---- */
static void test_replies(void){
 char reply[ZELL_BYTE_SAY_MAX+1];
 CHECK(zell_byte_parse_reply("say\tfake reply",reply,sizeof reply)==ZELL_BYTE_LINE_SAY&&!strcmp(reply,"fake reply"));
 CHECK(zell_byte_parse_reply("say\tdone\r",reply,sizeof reply)==ZELL_BYTE_LINE_SAY&&!strcmp(reply,"done"));
 CHECK(zell_byte_parse_reply("offer\tlogs\tWant a summary?",reply,sizeof reply)==ZELL_BYTE_LINE_OFFER&&!strcmp(reply,"Want a summary?"));
 CHECK(zell_byte_parse_reply("say\t",reply,sizeof reply)==ZELL_BYTE_LINE_SAY&&!reply[0]);
 const char *bad[]={"","say","sayhello","SAY\thi","say\ta\tb","offer\tlogs","offer\tother\thi","offer\tlogs\ta\tb","act\tdj\thi","status\tx","\xff\xfe"};
 for(size_t i=0;i<sizeof bad/sizeof *bad;i++)CHECK(zell_byte_parse_reply(bad[i],reply,sizeof reply)==ZELL_BYTE_LINE_BAD);
 /* Overlong: cut to 480 bytes, never inside a character. */
 char line[700];
 memcpy(line,"say\t",4);memset(line+4,'x',600);line[604]=0;
 CHECK(zell_byte_parse_reply(line,reply,sizeof reply)==ZELL_BYTE_LINE_SAY&&strlen(reply)==ZELL_BYTE_SAY_MAX);
 memset(line+4,'x',479);memcpy(line+483,"\xc3\xa9zz",5);
 CHECK(zell_byte_parse_reply(line,reply,sizeof reply)==ZELL_BYTE_LINE_SAY&&strlen(reply)==479);
 /* Control bytes are dropped; the act parser still rejects say lines. */
 CHECK(zell_byte_parse_reply("say\ta\x01" "b",reply,sizeof reply)==ZELL_BYTE_LINE_SAY&&!strcmp(reply,"ab"));
 char place[64],speech[ZELL_BYTE_LINE_MAX+1];
 CHECK(zell_byte_parse_line("say\thi",place,sizeof place,speech,sizeof speech)==ZELL_BYTE_LINE_BAD);
 /* The ask line. */
 char json[4096];
 CHECK(zell_byte_ask_json("why \"slow\"\\?",json,sizeof json)>0);
 CHECK(!strcmp(json,"{\"type\":\"ask\",\"text\":\"why \\\"slow\\\"\\\\?\"}\n"));
 char text[700];memset(text,'a',600);text[600]=0;
 CHECK(zell_byte_ask_json(text,json,sizeof json)==(int)(strlen("{\"type\":\"ask\",\"text\":\"\"}\n")+ZELL_BYTE_ASK_MAX));
 CHECK(zell_byte_ask_json("x",json,10)==-1);
}

static void test_talk_order(void){
 fresh(1000);
 zell_byte *b=&scene.byte;
 int target=b->target;
 zell_byte_open(&scene);
 CHECK(scene.mode==ZELL_MODE_BYTE&&b->talk==ZELL_BYTE_TALK_MENU);
 b->talk=ZELL_BYTE_TALK_ASK;b->ask_pending=true;
 /* World answers before the ask's answer are not it, and do not move him. */
 zell_byte_apply_line(b,"status\tthinking",1000);
 zell_byte_apply_line(b,"act\tdj\tWorld chatter",1000);
 CHECK(b->ask_pending&&b->answers==0&&b->target==target&&!b->reply[0]&&strcmp(b->speech,"World chatter"));
 zell_byte_apply_line(b,"garbage\tline",1000);
 zell_byte_apply_line(b,"say\tfirst answer",1100);
 CHECK(!b->ask_pending&&b->answers==1&&!strcmp(b->reply,"first answer")&&!strcmp(b->speech,"first answer"));
 /* An answer with no ask waiting is stale. */
 zell_byte_apply_line(b,"say\tstale",1200);
 CHECK(b->answers==1&&!strcmp(b->reply,"first answer"));
 /* An offer shows the reply, then asks for the log menu. */
 b->ask_pending=true;
 zell_byte_apply_line(b,"offer\tlogs\tWant a summary?",1300);
 CHECK(!strcmp(b->reply,"Want a summary?")&&b->talk==ZELL_BYTE_TALK_LISTING&&b->list_request&&b->talk_back==ZELL_BYTE_TALK_ASK);
 /* An empty reply still says something. */
 b->ask_pending=true;b->talk=ZELL_BYTE_TALK_ASK;
 zell_byte_apply_line(b,"say\t",1400);
 CHECK(!strcmp(b->reply,"Hmm."));
 b->talk=ZELL_BYTE_TALK_NONE;scene.mode=ZELL_MODE_WALK;
}

static void press(int move_y,bool confirm,bool cancel,const char *edits){
 zell_controls c={0};
 c.move_y=move_y;c.confirm=confirm;c.cancel=cancel;
 if(edits)snprintf(c.edits,sizeof c.edits,"%s",edits);
 scene.byte.menu_hold=0;scene.d3.menu_hold=0;
 zell_desktop_tick(&scene,&c);
}

static void test_reach_and_menu(void){
 setenv("ZELL_BYTE_BRAIN","/bin/false",1);
 fresh(0);
 zell_byte *b=&scene.byte;
 b->x=700.f;b->y=600.f;b->place=-1;b->target=3;
 scene.x=660.f;scene.y=600.f;
 int n=zell_desktop_near(&scene);
 CHECK(n<0||(scene.x-zell_stations[n].x*ZELL_WORLD_W)*(scene.x-zell_stations[n].x*ZELL_WORLD_W)+(scene.y-zell_stations[n].y*ZELL_WORLD_H)*(scene.y-zell_stations[n].y*ZELL_WORLD_H)>40.f*40.f);
 CHECK(zell_byte_in_reach(&scene));
 scene.x=600.f;CHECK(!zell_byte_in_reach(&scene));            /* 100 units: too far */
 scene.room=1;scene.x=660.f;CHECK(!zell_byte_in_reach(&scene));scene.room=0;
 /* A station nearer than Byte wins. */
 const zell_byte_place *p=&zell_byte_places[zell_byte_place_index("dj")];
 b->x=p->x;b->y=p->y;
 scene.x=zell_stations[p->station].x*ZELL_WORLD_W;scene.y=zell_stations[p->station].y*ZELL_WORLD_H+30.f;
 CHECK(!zell_byte_in_reach(&scene));
 /* Enter opens his menu; he stops and faces Kilix. */
 b->x=700.f;b->y=600.f;scene.x=660.f;scene.y=600.f;b->step_ticks=5;
 press(0,true,false,NULL);
 CHECK(scene.mode==ZELL_MODE_BYTE&&b->talk==ZELL_BYTE_TALK_MENU&&b->direction==ZELL_DIR_LEFT&&b->step_ticks==0);
 CHECK(zell_byte_art(b,0)==ZELL_ART_GEEK+4);
 zell_byte_update(&scene,10);
 CHECK(b->target==3&&b->x==700.f&&b->y==600.f);                 /* not walking */
 /* Menu: Talk, Summarize, Never mind; Escape backs out one level. */
 press(1,false,false,NULL);CHECK(b->menu_index==1);
 press(1,false,false,NULL);press(1,false,false,NULL);CHECK(b->menu_index==0);
 press(0,true,false,NULL);CHECK(b->talk==ZELL_BYTE_TALK_ASK);
 press(0,false,false,"hi wasd");CHECK(!strcmp(b->ask,"hi wasd")&&scene.x==660.f);
 press(0,false,false,"\b\b\b\b\b");CHECK(!strcmp(b->ask,"hi"));
 press(0,false,true,NULL);CHECK(b->talk==ZELL_BYTE_TALK_MENU&&scene.mode==ZELL_MODE_BYTE);
 press(0,false,true,NULL);CHECK(b->talk==ZELL_BYTE_TALK_NONE&&scene.mode==ZELL_MODE_WALK);
 press(0,true,false,NULL);press(1,false,false,NULL);press(1,false,false,NULL);press(0,true,false,NULL);
 CHECK(scene.mode==ZELL_MODE_WALK&&b->talk==ZELL_BYTE_TALK_NONE);  /* Never mind */
 /* He walks on afterwards. */
 zell_byte_update(&scene,20);
 CHECK(b->x!=700.f||b->y!=600.f||b->target<0);
 zell_byte_shutdown(b);
 unsetenv("ZELL_BYTE_BRAIN");
}

static int answered(void){return scene.byte.answers>0;}
static int listed(void){return scene.byte.talk!=ZELL_BYTE_TALK_LISTING;}
static int asked_out(void){return !scene.byte.ask_pending;}

static void test_offline(void){
 setenv("ZELL_BYTE_BRAIN","/bin/false",1);
 zell_scene_init(&scene,640,480);zell_desktop_init(&scene);scene.x=230.f;scene.y=920.f;
 int64_t now=0;
 CHECK(run_until(&now,5000,brain_gone));
 zell_byte_open(&scene);
 press(0,true,false,NULL);press(0,false,false,"hello?");press(0,true,false,NULL);
 CHECK(scene.byte.ask_request&&!strcmp(scene.byte.ask,"hello?"));
 zell_byte_update(&scene,now);
 CHECK(!scene.byte.ask_pending&&!strcmp(scene.byte.reply,ZELL_BYTE_OFFLINE)&&!strcmp(scene.byte.speech,ZELL_BYTE_OFFLINE));
 CHECK(!scene.byte.ask[0]&&scene.byte.talk==ZELL_BYTE_TALK_ASK);
 /* Enter on an empty box sends nothing. */
 press(0,true,false,NULL);CHECK(!scene.byte.ask_request);
 zell_byte_shutdown(&scene.byte);
 unsetenv("ZELL_BYTE_BRAIN");
}

static void test_logs_json(void){
 zell_byte_logs logs;
 CHECK(zell_byte_parse_logs("{\"sources\":[{\"id\":\"journal\",\"title\":\"System journal\",\"available\":true},"
  "{\"id\":\"boot\",\"available\":false},{\"id\":\"--all\",\"title\":\"x\"},{\"title\":\"no id\"},7,"
  "{\"id\":\"esc\",\"title\":\"a\\\"b\\\\c\\u00e9\\ud83d\\ude00\\n\"}],"
  "\"models\":[{\"id\":\"kilix-harness\",\"title\":\"Harness\",\"available\":false}],\"note\":{\"k\":[true,null,-1.5e2]}}",&logs));
 CHECK(logs.sources==3&&logs.models==1);
 CHECK(!strcmp(logs.source[0].id,"journal")&&!strcmp(logs.source[0].title,"System journal")&&logs.source[0].available);
 CHECK(!strcmp(logs.source[1].id,"boot")&&!strcmp(logs.source[1].title,"boot")&&!logs.source[1].available);
 CHECK(!strcmp(logs.source[2].title,"a\"b\\c\xc3\xa9\xf0\x9f\x98\x80 "));
 CHECK(!strcmp(logs.model[0].id,"kilix-harness")&&logs.model[0].available);
 CHECK(zell_byte_parse_logs(" {} \n",&logs)&&logs.sources==0&&logs.models==0);
 /* A long title is cut; a long id drops the row. */
 char big[600];
 snprintf(big,sizeof big,"{\"sources\":[{\"id\":\"a\",\"title\":\"%0200d\"},{\"id\":\"%0150d\"}]}",0,0);
 CHECK(zell_byte_parse_logs(big,&logs)&&logs.sources==1&&strlen(logs.source[0].title)==ZELL_BYTE_ID_MAX-1);
 const char *bad[]={"","[]","{","{\"sources\":[{\"id\":\"journal\"","{\"sources\":{}}","{\"sources\":[]} extra",
  "{\"sources\":[{\"id\":\"a\"}],}","{'sources':[]}","{\"sources\":[{\"id\":\"a\\x\"}]}","{\"a\":tru}","{\"s\":\"\\ud800\"}",
  "{\"s\":\"raw\ncontrol\"}","{\"sources\":[{\"id\":\"a\"}{\"id\":\"b\"}]}","null"};
 for(size_t i=0;i<sizeof bad/sizeof *bad;i++)CHECK(!zell_byte_parse_logs(bad[i],&logs));
 /* Deep nesting is refused rather than recursing without end. */
 char nest[300];size_t k=0;k+=(size_t)snprintf(nest,sizeof nest,"{\"x\":");
 for(int i=0;i<60;i++)nest[k++]='[';
 for(int i=0;i<60;i++)nest[k++]=']';
 nest[k++]='}';nest[k]=0;
 CHECK(!zell_byte_parse_logs(nest,&logs));
 CHECK(zell_byte_valid_id("ollama:qwen3.5:4b")&&!zell_byte_valid_id("-x")&&!zell_byte_valid_id("a b")&&!zell_byte_valid_id(""));
}

static void test_logs_argv(const char *fake_logs){
 char buf[4096];char *argv[32];
 unsetenv("ZELL_BYTE_LOGS");unsetenv("ZELL_BYTE_BRAIN");
 CHECK(zell_byte_logs_argv(buf,sizeof buf,argv,32)==2&&!strcmp(argv[0],"kilix-npc-llm")&&!strcmp(argv[1],"logs")&&!argv[2]);
 setenv("ZELL_BYTE_BRAIN","python3 /opt/kilix/kilix-npc-llm ambient /usr/share/zell/byte.json",1);
 CHECK(zell_byte_logs_argv(buf,sizeof buf,argv,32)==3&&!strcmp(argv[0],"python3")&&!strcmp(argv[1],"/opt/kilix/kilix-npc-llm")&&!strcmp(argv[2],"logs"));
 setenv("ZELL_BYTE_BRAIN","tests/fake-byte-brain",1);   /* no kilix-npc-llm in it */
 CHECK(zell_byte_logs_argv(buf,sizeof buf,argv,32)==2&&!strcmp(argv[0],"kilix-npc-llm"));
 setenv("ZELL_BYTE_LOGS","  /x/my-logs   logs  ",1);
 CHECK(zell_byte_logs_argv(buf,sizeof buf,argv,32)==2&&!strcmp(argv[0],"/x/my-logs")&&!strcmp(argv[1],"logs"));
 setenv("ZELL_BYTE_LOGS",fake_logs,1);
 /* The summary command: argv entries, not shell text. */
 int n=zell_byte_summarize_argv("journal","ollama:qwen3.5:4b",buf,sizeof buf,argv,32);
 CHECK(n==6);
 const char *want[]={fake_logs,"summarize","--source","journal","--model","ollama:qwen3.5:4b"};
 for(int i=0;i<6;i++)CHECK(!strcmp(argv[i],want[i]));
 CHECK(argv[6]==NULL);
 CHECK(zell_byte_summarize_argv("-rf","m",buf,sizeof buf,argv,32)==-1);
 CHECK(zell_byte_summarize_argv("journal","a b",buf,sizeof buf,argv,32)==-1);
 CHECK(zell_byte_summarize_argv("journal","m",buf,20,argv,32)==-1);
 /* The panel keeps the summary and how it ended, not the progress. */
 char out[256];
 snprintf(out,sizeof out,"Byte: reading x...\nByte: 3 lines.\n\nDisk full.\nUSB flapping.\n\nByte: done in 2 s.\nByte: saved to /s.md\n");
 zell_byte_tidy_summary(out);
 CHECK(!strcmp(out,"Disk full.\nUSB flapping.\n\nByte: saved to /s.md\n"));
 snprintf(out,sizeof out,"Byte: the summary failed. boom");
 zell_byte_tidy_summary(out);CHECK(!strcmp(out,"Byte: the summary failed. boom"));
 unsetenv("ZELL_BYTE_BRAIN");
}

/* The log menus against tests/fake-byte-logs, whose summarize prints a
 * fixed summary that must land in Byte's panel. */
static void test_log_menus(const char *fake_logs){
 setenv("ZELL_BYTE_BRAIN","/bin/false",1);
 setenv("ZELL_BYTE_LOGS",fake_logs,1);
 char dir[]="/tmp/zell-byte-test-XXXXXX";
 CHECK(mkdtemp(dir)!=NULL);
 char python[256],record[256],path[8300];
 snprintf(python,sizeof python,"%s/python3",dir);snprintf(record,sizeof record,"%s/argv",dir);
 FILE *f=fopen(python,"w");CHECK(f!=NULL);
 fprintf(f,"#!/bin/sh\nfor a in \"$@\"; do printf '%%s\\n' \"$a\"; done > '%s'\n",record);
 fclose(f);chmod(python,0700);
 const char *old_path=getenv("PATH");char saved[4096];snprintf(saved,sizeof saved,"%s",old_path?old_path:"/usr/bin:/bin");
 snprintf(path,sizeof path,"%s:%s",dir,saved);setenv("PATH",path,1);

 zell_scene_init(&scene,640,480);zell_desktop_init(&scene);scene.x=230.f;scene.y=920.f;
 int64_t now=0;
 CHECK(run_until(&now,5000,brain_gone));
 zell_byte *b=&scene.byte;
 /* Good list: sources, the unavailable one passed over, then models. */
 unsetenv("FAKE_BYTE_LOGS");
 zell_byte_open(&scene);press(1,false,false,NULL);press(0,true,false,NULL);
 CHECK(b->talk==ZELL_BYTE_TALK_LISTING&&b->list_request);
 CHECK(run_until(&now,now+5000,listed));
 CHECK(b->talk==ZELL_BYTE_TALK_SOURCES&&b->logs.sources==3&&b->logs.models==2&&b->menu_index==0);
 CHECK(!strcmp(b->logs.source[1].title,"Kilix \xc3\xa9 logs")&&!b->logs.source[1].available);
 CHECK(!strcmp(b->logs.source[2].id,"rollouts"));
 press(1,false,false,NULL);CHECK(b->menu_index==2);           /* skips "kilix" */
 press(-1,false,false,NULL);CHECK(b->menu_index==0);
 b->menu_index=1;press(0,true,false,NULL);CHECK(b->talk==ZELL_BYTE_TALK_SOURCES); /* greyed: no */
 b->menu_index=0;press(0,true,false,NULL);CHECK(b->talk==ZELL_BYTE_TALK_MODELS&&b->source_pick==0);
 press(0,false,true,NULL);CHECK(b->talk==ZELL_BYTE_TALK_SOURCES&&b->menu_index==0);
 press(0,true,false,NULL);press(1,false,false,NULL);CHECK(b->menu_index==1);
 press(0,true,false,NULL);
 CHECK(b->summarize_request&&b->talk==ZELL_BYTE_TALK_ASK&&scene.mode==ZELL_MODE_BYTE);
 zell_byte_update(&scene,now);
 CHECK(b->summaries==1&&b->summarize_pid>0&&b->summarize_fd>=0&&!strcmp(b->speech,ZELL_BYTE_ON_IT));
 CHECK(!strncmp(b->reply,"Byte: summarizing System journal",32));
 /* No asks while it streams. */
 b->ask_request=true;snprintf(b->ask,sizeof b->ask,"hi");zell_byte_update(&scene,now);
 CHECK(!b->ask_pending&&!b->ask[0]);
 for(int i=0;i<500&&b->summarize_pid>0;i++){usleep(10000);zell_byte_update(&scene,now);}
 CHECK(b->summarize_pid==0&&b->summarize_fd<0&&!strcmp(b->speech,ZELL_BYTE_SUMMARY_READY));
 CHECK(!strcmp(b->reply,"The journal shows 2 warnings.\n\nByte: saved to /tmp/s.md\n")&&b->scroll==0);
 /* A failing summary keeps everything it printed. */
 setenv("FAKE_BYTE_SUMMARY","fail",1);
 b->summarize_request=true;zell_byte_update(&scene,now);
 for(int i=0;i<500&&b->summarize_pid>0;i++){usleep(10000);zell_byte_update(&scene,now);}
 CHECK(!strcmp(b->speech,ZELL_BYTE_SUMMARY_FAILED)&&strstr(b->reply,"Byte: the summary failed. no model")!=NULL);
 unsetenv("FAKE_BYTE_SUMMARY");
 /* Escape from the source menu goes back to his menu. */
 zell_byte_open(&scene);press(1,false,false,NULL);press(0,true,false,NULL);
 CHECK(run_until(&now,now+5000,listed)&&b->talk==ZELL_BYTE_TALK_SOURCES);
 press(0,false,true,NULL);CHECK(b->talk==ZELL_BYTE_TALK_MENU&&b->menu_index==1);
 /* Malformed JSON, no output, and a hang each end in one short line. */
 struct { const char *mode, *line; } fails[]={
  {"bad","The log list came back garbled."},
  {"fail","I couldn't run the logs command."},
  {"slow","The log list took too long - try again in a bit."}};
 for(size_t i=0;i<sizeof fails/sizeof *fails;i++){
  setenv("FAKE_BYTE_LOGS",fails[i].mode,1);
  press(0,true,false,NULL);CHECK(b->talk==ZELL_BYTE_TALK_LISTING);
  int64_t start=now;
  CHECK(run_until(&now,now+8000,listed));
  CHECK(b->talk==ZELL_BYTE_TALK_MENU&&!strcmp(b->speech,fails[i].line)&&b->list_pid==0&&b->list_fd<0);
  if(!strcmp(fails[i].mode,"slow"))CHECK(now-start>=ZELL_BYTE_LIST_TIMEOUT_MS);
  else CHECK(now-start<ZELL_BYTE_LIST_TIMEOUT_MS);
 }
 /* Escape while listing stops the child. */
 press(0,true,false,NULL);zell_byte_update(&scene,now);
 pid_t pid=b->list_pid;CHECK(pid>0);
 press(0,false,true,NULL);CHECK(b->talk==ZELL_BYTE_TALK_MENU&&b->list_pid==0);
 for(int i=0;i<100&&kill(pid,0)==0;i++){usleep(10000);zell_byte_update(&scene,now);}
 CHECK(kill(pid,0)!=0);
 unsetenv("FAKE_BYTE_LOGS");
 /* A missing logs command. */
 setenv("ZELL_BYTE_LOGS","/nonexistent/kilix-npc-llm logs",1);
 press(0,true,false,NULL);
 CHECK(run_until(&now,now+5000,listed)&&!strcmp(b->speech,"I couldn't run the logs command."));
 zell_byte_shutdown(b);
 setenv("PATH",saved,1);
 unlink(record);unlink(python);rmdir(dir);
 unsetenv("ZELL_BYTE_LOGS");unsetenv("ZELL_BYTE_BRAIN");
}

/* Talking to the fake brain: an answer, then an offer that opens the log menu. */
static void test_fake_talk(const char *fake,const char *fake_logs){
 setenv("ZELL_BYTE_BRAIN",fake,1);
 setenv("ZELL_BYTE_LOGS",fake_logs,1);
 unsetenv("FAKE_BYTE_LOGS");
 zell_scene_init(&scene,640,480);zell_desktop_init(&scene);scene.x=230.f;scene.y=920.f;
 int64_t now=0;
 zell_byte *b=&scene.byte;
 /* Let a world line go out first so its act and the ask's say interleave. */
 CHECK(run_until(&now,20000,spoke));
 zell_byte_open(&scene);press(0,true,false,NULL);
 press(0,false,false,"what is this machine?");press(0,true,false,NULL);
 zell_byte_update(&scene,now);
 CHECK(b->ask_pending);
 press(0,false,false,"again");press(0,true,false,NULL);    /* no second ask while one is out */
 CHECK(!b->ask_request);
 CHECK(run_until(&now,now+10000,answered));
 CHECK(!strcmp(b->reply,"fake reply")&&!strcmp(b->speech,"fake reply")&&b->talk==ZELL_BYTE_TALK_ASK);
 b->ask[0]=0;
 press(0,false,false,"summarize my logs");press(0,true,false,NULL);
 CHECK(run_until(&now,now+10000,asked_out));
 CHECK(b->answers==2&&!strcmp(b->reply,"Want a summary?"));
 CHECK(run_until(&now,now+5000,listed)&&b->talk==ZELL_BYTE_TALK_SOURCES);
 press(0,false,true,NULL);CHECK(b->talk==ZELL_BYTE_TALK_ASK);   /* back to the talk */
 /* The brain dying mid-ask gives the offline line. */
 press(0,false,false,"hello");press(0,true,false,NULL);zell_byte_update(&scene,now);
 CHECK(b->ask_pending);
 kill(b->pid,SIGKILL);
 CHECK(run_until(&now,now+5000,asked_out));
 CHECK(!strcmp(b->reply,ZELL_BYTE_OFFLINE));
 zell_byte_shutdown(b);
 unsetenv("ZELL_BYTE_BRAIN");unsetenv("ZELL_BYTE_LOGS");
}

/* ---- d3, the second instance ---- */
static void fresh_d3(int64_t now){
 fresh(now);
 scene.byte.active=false;scene.byte.disabled=true;
 scene.room=5;scene.x=768.f;scene.y=950.f;
 scene.d3.def=&zell_d3_def;
 zell_byte_reset(&scene.d3,now);
}
static void test_d3_places_and_walk(void){
 fresh_d3(0);
 CHECK(scene.d3.def==&zell_d3_def&&scene.byte.def==NULL);
 for(int i=0;i<ZELL_D3_PLACES;i++){
  const zell_byte_place *p=&zell_d3_places[i];
  CHECK(zell_npc_place_index(&zell_d3_def,p->id)==i);
  CHECK(!zell_desktop_blocked(&scene,p->x,p->y));
  CHECK(p->x>=ZELL_WORLD_W*.135f&&p->x<=ZELL_WORLD_W*.865f);
  CHECK(p->y>=zell_desktop_north(5)&&p->y<=ZELL_WORLD_H*.91f);
  /* Never on a Game Room station's own floor point. */
  for(int st=0;st<ZELL_STATIONS;st++){
   if(!zell_desktop_station_visible(&scene,st))continue;
   float dx=p->x-zell_stations[st].x*ZELL_WORLD_W,dy=p->y-zell_stations[st].y*ZELL_WORLD_H;
   CHECK(dx*dx+dy*dy>=ZELL_BYTE_BODY*ZELL_BYTE_BODY*2.f);
  }
 }
 CHECK(zell_npc_place_index(&zell_d3_def,"wizard")==-1&&zell_byte_place_index("pool-table")==-1);
 for(int from=0;from<ZELL_D3_PLACES;from++)for(int to=0;to<ZELL_D3_PLACES;to++){
  if(from==to)continue;
  fresh_d3(0);
  zell_byte *d=&scene.d3;
  d->place=from;d->x=zell_d3_places[from].x;d->y=zell_d3_places[from].y;
  zell_byte_go(d,to);
  for(int ticks=0;d->target>=0&&ticks<ZELL_BYTE_WALK_TIMEOUT+5;ticks++)zell_npc_walk(&scene,d);
  if(d->place!=to)fprintf(stderr,"d3: %s -> %s stopped at %.0f,%.0f\n",zell_d3_places[from].id,zell_d3_places[to].id,d->x,d->y);
  CHECK(d->place==to);
 }
 /* His own sheet. */
 fresh_d3(0);
 scene.d3.step_ticks=3;scene.d3.direction=ZELL_DIR_RIGHT;
 CHECK(zell_byte_art(&scene.d3,0)==ZELL_ART_GAMER+8);
 scene.d3.step_ticks=0;
 CHECK(zell_byte_art(&scene.d3,30)==ZELL_ART_GAMER_IDLE);
 CHECK(zell_art_get(ZELL_ART_GAMER)&&zell_art_get(ZELL_ART_GAMER_IDLE+3)&&zell_art_get(ZELL_ART_GAMER)->height==112);
 CHECK(ZELL_ART_PORTRAIT==ZELL_ART_GAMER+20);
}
static void test_d3_rooms(void){
 setenv("ZELL_D3_BRAIN","/bin/false",1);setenv("ZELL_BYTE_BRAIN","/bin/false",1);
 fresh(0);
 zell_byte *d=&scene.d3;
 /* The first update makes him; ZELL_D3=off keeps him away. */
 setenv("ZELL_D3","off",1);
 zell_d3_update(&scene,0);
 CHECK(!d->active&&d->disabled&&d->def==&zell_d3_def);
 unsetenv("ZELL_D3");d->disabled=false;
 zell_d3_update(&scene,0);
 CHECK(d->active&&d->place==zell_d3_def.start_place&&scene.byte.def==NULL);
 /* Only in the Game Room: reach, body and walking. */
 scene.room=0;scene.x=d->x+30.f;scene.y=d->y;
 CHECK(!zell_d3_in_reach(&scene));
 CHECK(!zell_byte_blocks_kilix(&scene,d->x+40.f,d->y,d->x+10.f,d->y)||scene.byte.active);
 zell_byte_go(d,0);
 zell_d3_update(&scene,10);
 CHECK(d->x==zell_d3_places[zell_d3_def.start_place].x&&d->target==0);  /* waits while Kilix is away */
 scene.room=5;
 CHECK(zell_d3_in_reach(&scene)&&!zell_byte_in_reach(&scene));
 CHECK(zell_byte_blocks_kilix(&scene,d->x+40.f,d->y,d->x+10.f,d->y));
 CHECK(!zell_byte_blocks_kilix(&scene,d->x+10.f,d->y,d->x+20.f,d->y));
 scene.x=768.f;scene.y=950.f;
 zell_d3_update(&scene,20);
 CHECK(d->x!=zell_d3_places[zell_d3_def.start_place].x||d->y!=zell_d3_places[zell_d3_def.start_place].y);
 /* His world line names the Game Room and its places. */
 char line[768];
 CHECK(zell_npc_world_json(&scene,d,1000,line,sizeof line)>0);
 CHECK(strstr(line,"\"room\":\"game-room\"")&&strstr(line,"\"pool-table\"")&&strstr(line,"\"arcade-setup\"")&&!strstr(line,"wizard"));
 zell_byte_shutdown(d);
 unsetenv("ZELL_D3_BRAIN");unsetenv("ZELL_BYTE_BRAIN");
}
static void test_d3_menu(void){
 char reply[ZELL_BYTE_SAY_MAX+1];
 CHECK(zell_npc_parse_reply("offer\tgames\tLet's go!",reply,sizeof reply,"games")==ZELL_BYTE_LINE_OFFER&&!strcmp(reply,"Let's go!"));
 CHECK(zell_npc_parse_reply("offer\tgames\tLet's go!",reply,sizeof reply,"logs")==ZELL_BYTE_LINE_BAD);
 CHECK(zell_byte_parse_reply("offer\tgames\tLet's go!",reply,sizeof reply)==ZELL_BYTE_LINE_BAD);
 CHECK(zell_npc_parse_reply("offer\tlogs\tLogs!",reply,sizeof reply,"games")==ZELL_BYTE_LINE_BAD);
 fresh_d3(0);
 zell_byte *d=&scene.d3;
 scene.x=d->x-40.f;scene.y=d->y;
 if(zell_desktop_near(&scene)>=0){scene.x=d->x;scene.y=d->y+40.f;}
 CHECK(zell_d3_in_reach(&scene));
 press(0,true,false,NULL);
 CHECK(scene.mode==ZELL_MODE_BYTE&&d->talk==ZELL_BYTE_TALK_MENU&&zell_npc_talker(&scene)==d&&scene.byte.talk==ZELL_BYTE_TALK_NONE);
 CHECK(!strcmp(zell_d3_def.menu[1],"Play Pong against me"));
 /* Play Pong: the model menu, 2b first; Escape goes back to his menu. */
 press(1,false,false,NULL);press(0,true,false,NULL);
 CHECK(d->talk==ZELL_BYTE_TALK_PONG&&d->menu_index==0);
 CHECK(strstr(zell_d3_model_titles[0],"d3:2b")&&strstr(zell_d3_model_titles[0],"recommended"));
 CHECK(strstr(zell_d3_model_titles[3],"d3:27b")&&strstr(zell_d3_model_titles[3],"slow"));
 for(int i=0;i<ZELL_D3_MODELS;i++)press(1,false,false,NULL);
 CHECK(d->menu_index==0);
 press(0,false,true,NULL);CHECK(d->talk==ZELL_BYTE_TALK_MENU&&d->menu_index==1);
 press(0,true,false,NULL);press(1,false,false,NULL);press(0,true,false,NULL);
 CHECK(d->talk==ZELL_BYTE_TALK_NONE&&scene.mode==ZELL_MODE_WALK&&d->pong_request&&d->pong_model==1);
 /* Asking for a match: the offer opens the same model menu. */
 d->pong_request=false;
 press(0,true,false,NULL);press(0,true,false,NULL);
 CHECK(d->talk==ZELL_BYTE_TALK_ASK);
 d->ask_pending=true;
 zell_byte_apply_line(d,"offer\tgames\tLet's go! Pick how big a brain I bring.",100);
 CHECK(d->talk==ZELL_BYTE_TALK_PONG&&!strcmp(d->reply,"Let's go! Pick how big a brain I bring."));
 press(0,false,true,NULL);CHECK(d->talk==ZELL_BYTE_TALK_ASK);
 /* Byte's logs offer is not his. */
 d->ask_pending=true;
 zell_byte_apply_line(d,"offer\tlogs\tLogs!",200);
 CHECK(d->ask_pending&&d->talk==ZELL_BYTE_TALK_ASK);
 press(0,false,true,NULL);press(0,false,true,NULL);
 CHECK(scene.mode==ZELL_MODE_WALK&&d->talk==ZELL_BYTE_TALK_NONE);
}
static void wait_pong(zell_byte *d){
 for(int i=0;i<300&&(d->pong_pid>0||d->pong_request);i++){
  zell_d3_update(&scene,1000+i);
  struct timespec ts={0,10*1000*1000};nanosleep(&ts,NULL);
 }
}
static void test_d3_pong(void){
 char buf[2048];char *argv[8];
 setenv("ZELL_D3_PONG_HELPER","/x/helper",1);
 CHECK(zell_d3_pong_argv(0,buf,sizeof buf,argv,8)==3);
 CHECK(!strcmp(argv[0],"/x/helper")&&!strcmp(argv[1],"--d3-pong")&&!strcmp(argv[2],"d3:2b")&&!argv[3]);
 CHECK(zell_d3_pong_argv(3,buf,sizeof buf,argv,8)==3&&!strcmp(argv[2],"d3:27b"));
 CHECK(zell_d3_pong_argv(8,buf,sizeof buf,argv,8)==-1&&zell_d3_pong_argv(-1,buf,sizeof buf,argv,8)==-1);
 CHECK(zell_d3_pong_argv(7,buf,sizeof buf,argv,8)==3&&!strcmp(argv[2],"qwen")&&strstr(zell_d3_model_titles[7],"llama.cpp"));
 unsetenv("ZELL_D3_PONG_HELPER");
 if(zell_d3_pong_argv(0,buf,sizeof buf,argv,8)==4)
  CHECK(!strcmp(argv[0],"python3")&&strstr(argv[1],"desktop.py")&&!strcmp(argv[2],"--d3-pong"));
 /* A fake helper: exit 0 is hype, 3 is "I need the new build". */
 char dir[]="/tmp/zell-d3-test-XXXXXX";CHECK(mkdtemp(dir)!=NULL);
 char helper[128],log[128];
 snprintf(helper,sizeof helper,"%s/helper",dir);snprintf(log,sizeof log,"%s/args",dir);
 FILE *f=fopen(helper,"w");CHECK(f!=NULL);
 fprintf(f,"#!/bin/sh\necho \"$@\" > '%s'\nexit \"${FAKE_PONG_CODE:-0}\"\n",log);fclose(f);
 chmod(helper,0755);
 setenv("ZELL_D3_PONG_HELPER",helper,1);setenv("ZELL_D3_BRAIN","/bin/false",1);setenv("KILIX_ZELL_STATE",dir,1);
 fresh_d3(0);
 zell_byte *d=&scene.d3;
 d->pong_model=0;d->pong_request=true;
 wait_pong(d);
 CHECK(d->pong_pid==0&&d->pongs==1&&!strcmp(d->speech,ZELL_D3_HYPE));
 char args[128]="";f=fopen(log,"r");if(f){if(!fgets(args,sizeof args,f))args[0]=0;fclose(f);}
 CHECK(!strcmp(args,"--d3-pong d3:2b\n"));
 setenv("FAKE_PONG_CODE","3",1);
 d->pong_model=2;d->pong_request=true;
 wait_pong(d);
 CHECK(!strcmp(d->speech,ZELL_D3_NEEDS_BUILD));
 setenv("FAKE_PONG_CODE","1",1);
 d->pong_request=true;wait_pong(d);
 CHECK(!strcmp(d->speech,ZELL_D3_PONG_FAILED));
 unsetenv("FAKE_PONG_CODE");
 zell_byte_shutdown(d);
 unlink(log);unlink(helper);
 /* The last match: parsed, remembered on the first read, said once on return. */
 char id[48],result[8];int mine,theirs;
 CHECK(zell_d3_parse_match("17-a\twin\t11-3\n",id,sizeof id,result,sizeof result,&mine,&theirs));
 CHECK(!strcmp(id,"17-a")&&!strcmp(result,"win")&&mine==11&&theirs==3);
 CHECK(zell_d3_parse_match("9\tquit\t2-4",id,sizeof id,result,sizeof result,&mine,&theirs)&&!strcmp(result,"quit"));
 const char *bad[]={"","x\twin","x\tdraw\t1-2","x y\twin\t1-2","x\twin\t1-","x\twin\t-1-2","x\twin\t1234-2","x\twin\t1-2\textra"};
 for(size_t i=0;i<sizeof bad/sizeof *bad;i++)CHECK(!zell_d3_parse_match(bad[i],id,sizeof id,result,sizeof result,&mine,&theirs));
 char line[160];
 zell_d3_match_line("win",11,3,line,sizeof line);CHECK(strstr(line,"gg ez")&&strstr(line,"11-3"));
 zell_d3_match_line("loss",3,11,line,sizeof line);CHECK(strstr(line,"gg")&&strstr(line,"11-3")&&strstr(line,"Rematch"));
 zell_d3_match_line("quit",0,2,line,sizeof line);CHECK(strstr(line,"Rage quit"));
 const char *path=zell_d3_match_path();
 CHECK(!strncmp(path,dir,strlen(dir)));
 f=fopen(path,"w");fputs("1\tloss\t4-11\n",f);fclose(f);
 fresh(0);scene.room=0;scene.byte.disabled=true;
 d=&scene.d3;d->def=NULL;
 zell_d3_update(&scene,0);                           /* remembers match 1 */
 CHECK(d->active&&d->match_ready&&!strcmp(d->match_seen,"1")&&!d->speech[0]);
 f=fopen(path,"w");fputs("2\twin\t11-7\n",f);fclose(f);
 zell_d3_update(&scene,100000);
 CHECK(!d->speech[0]);                               /* not while Kilix is elsewhere */
 scene.room=5;scene.x=768.f;scene.y=950.f;
 zell_d3_update(&scene,100001);
 CHECK(strstr(d->speech,"gg ez")&&strstr(d->speech,"11-7")&&!strcmp(d->match_seen,"2"));
 d->speech[0]=0;
 zell_d3_update(&scene,200000);
 CHECK(!d->speech[0]);                               /* said once */
 zell_byte_shutdown(d);
 unlink(path);rmdir(dir);
 unsetenv("ZELL_D3_PONG_HELPER");unsetenv("ZELL_D3_BRAIN");unsetenv("KILIX_ZELL_STATE");
}

int main(int argc,char **argv){
 signal(SIGPIPE,SIG_IGN);
 test_places();
 test_walk();
 test_lines();
 test_fallback();
 test_kilix_solid();
 test_d3_places_and_walk();
 test_d3_rooms();
 test_d3_menu();
 test_d3_pong();
 const char *fake=argc>1?argv[1]:"tests/fake-byte-brain",*fake_logs=argc>2?argv[2]:"tests/fake-byte-logs";
 test_replies();
 test_talk_order();
 test_reach_and_menu();
 test_offline();
 test_logs_json();
 test_logs_argv(fake_logs);
 test_log_menus(fake_logs);
 test_fake_brain(fake);
 test_fake_talk(fake,fake_logs);
 printf("test-byte: %d checks passed\n",checks);
 return 0;
}
