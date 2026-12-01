#include "byte.h"
#include "desktop.h"
#include "desktop_assets.h"
#include "draw.h"
#include "runtime.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Floor points beside each cave station Byte may visit, in world units.
 * Staff points sit about 60 units off the staff member's feet, so neither
 * Byte nor Kilix's 26-unit staff collision overlaps. Wall fittings put Byte
 * on the floor in front of them. The three lever switches and the hatches
 * are left out: standing on a hatch or under a lever reads as a bug. */
const zell_byte_place zell_byte_places[ZELL_BYTE_PLACES]={
 {"wizard",0,410.f,400.f},
 {"archivist",1,830.f,400.f},
 {"administrator",2,1090.f,400.f},
 {"housekeeper",3,280.f,800.f},
 {"dj",4,990.f,830.f},
 {"librarian",5,1220.f,820.f},
 {"kilix-tui",6,250.f,560.f},
 {"kilix-shell",7,1290.f,560.f},
 {"wall-map",8,260.f,380.f},
 {"noticeboard",9,1305.f,440.f},
 {"wall-clock",11,1300.f,370.f}
};
/* d3's Game Room: the floor in front of each cabinet, beside the Arcade
 * setup screen, the chess table, the pool table and the pinball, the
 * bookshelf, and the open middle. None sits on a station's own point. */
const zell_byte_place zell_d3_places[ZELL_D3_PLACES]={
 {"lander-cabinet",ZELL_LANDER_ARCADE,547.f,445.f},
 {"puzzllm-cabinet",ZELL_PUZZLLM_ARCADE,768.f,445.f},
 {"tanks-cabinet",ZELL_TANKS_ARCADE,993.f,445.f},
 {"arcade-setup",ZELL_ARCADE_SETUP,1000.f,560.f},
 {"chess-table",ZELL_CHESS_STOOL,540.f,660.f},
 {"pool-table",-1,1150.f,600.f},
 {"pinball",-1,1290.f,690.f},
 {"bookshelf",-1,440.f,470.f},
 {"middle",-1,768.f,620.f}
};
/* d3's own sizes first, then the other local models Kilix Pong can play
 * (its controllers needle2, needle3, lfm2 and qwen). */
const char *const zell_d3_models[ZELL_D3_MODELS]={"d3:2b","d3:4b","d3:9b","d3:27b","needle2","needle3","lfm2","qwen"};
const char *const zell_d3_model_titles[ZELL_D3_MODELS]={
 "d3:2b (quick, recommended)","d3:4b (often answers late here)",
 "d3:9b (mostly answers late here)","d3:27b (very slow here)",
 "Needle 2 (tiny and fast: the toughest)","Needle 3 (Kilix commands tune)",
 "LFM2 (slow on the CPU)","Qwen 3.5 0.8B on llama.cpp (slow on the CPU)"};
const zell_npc_def zell_byte_def={
 "Byte","BYTE / COMPUTER GEEK","Need something? I know this machine inside out.",
 "Ask Byte about this computer, or about your logs.",
 {"Talk","Summarize a log","Never mind"},
 0,"cave",zell_byte_places,ZELL_BYTE_PLACES,1,ZELL_BYTE_CORRIDOR_Y,
 "ZELL_BYTE_BRAIN","ZELL_BYTE","byte.json","logs",ZELL_ART_GEEK,ZELL_ART_GEEK_IDLE};
const zell_npc_def zell_d3_def={
 "d3","D3 / EXTREME GAMER","Yo! Think you can beat me? Step up.",
 "Ask d3 about games, your record, or challenge him.",
 {"Talk","Play Pong against me","Never mind"},
 5,"game-room",zell_d3_places,ZELL_D3_PLACES,8,690.f,
 "ZELL_D3_BRAIN","ZELL_D3","d3.json","games",ZELL_ART_GAMER,ZELL_ART_GAMER_IDLE};
static const zell_npc_def *npc(const zell_byte *b){return b->def?b->def:&zell_byte_def;}

void zell_byte_slug(const char *name,char *out,size_t cap){
 size_t n=0;bool dash=false;
 if(!out||cap==0)return;
 for(;name&&*name&&n+1<cap;name++){
  unsigned char ch=(unsigned char)*name;
  if(isalnum(ch)){
   if(dash&&n>0&&n+2<cap)out[n++]='-';
   dash=false;out[n++]=(char)tolower(ch);
  }else dash=true;
 }
 out[n]=0;
}
int zell_npc_place_index(const zell_npc_def *def,const char *id){
 if(!id||!*id)return -1;
 for(int i=0;i<def->place_count;i++)if(!strcmp(id,def->places[i].id))return i;
 return -1;
}
int zell_byte_place_index(const char *id){return zell_npc_place_index(&zell_byte_def,id);}

/* Copy one field, dropping control bytes. False when it does not fit. */
static bool copy_field(char *dst,size_t cap,const char *src,size_t n){
 size_t k=0;
 if(cap==0)return false;
 for(size_t i=0;i<n;i++){
  unsigned char ch=(unsigned char)src[i];
  if(ch<32||ch==127)continue;
  if(k+1>=cap){dst[0]=0;return false;}
  dst[k++]=(char)ch;
 }
 dst[k]=0;
 return true;
}
int zell_byte_parse_line(const char *line,char *place,size_t place_cap,char *speech,size_t speech_cap){
 const char *field[4];size_t len[4];int count=0;
 if(place&&place_cap)place[0]=0;
 if(speech&&speech_cap)speech[0]=0;
 if(!line||!place||!speech||!place_cap||!speech_cap)return ZELL_BYTE_LINE_BAD;
 size_t n=strlen(line);
 if(n&&line[n-1]=='\r')n--;
 if(n==0||n>ZELL_BYTE_LINE_MAX)return ZELL_BYTE_LINE_BAD;
 const char *at=line,*end=line+n;
 while(count<4){
  const char *tab=memchr(at,'\t',(size_t)(end-at));
  field[count]=at;len[count]=(size_t)((tab?tab:end)-at);count++;
  if(!tab)break;
  at=tab+1;
 }
 if(count==4)return ZELL_BYTE_LINE_BAD; /* a fourth field: not this protocol */
 if(len[0]==3&&!memcmp(field[0],"act",3)){
  if(count<2)return ZELL_BYTE_LINE_BAD;
  /* An overlong place cannot be a known id: treat it as "stay". */
  if(!copy_field(place,place_cap,field[1],len[1]))place[0]=0;
  if(count==3&&!copy_field(speech,speech_cap,field[2],len[2]))return ZELL_BYTE_LINE_BAD;
  return ZELL_BYTE_LINE_ACT;
 }
 if(count==2&&((len[0]==6&&!memcmp(field[0],"status",6))||(len[0]==5&&!memcmp(field[0],"error",5)))){
  if(!copy_field(speech,speech_cap,field[1],len[1]))speech[0]=0;
  return len[0]==6?ZELL_BYTE_LINE_STATUS:ZELL_BYTE_LINE_ERROR;
 }
 return ZELL_BYTE_LINE_BAD;
}
int zell_byte_speech_ms(const char *text){
 int words=0;bool in=false;
 for(;text&&*text;text++){bool sp=isspace((unsigned char)*text)!=0;if(!sp&&!in)words++;in=!sp;}
 int ms=3000+300*words;
 return ms>12000?12000:ms;
}

static unsigned next_rand(zell_byte *b){b->rng=b->rng*1103515245u+12345u;return (b->rng>>16)&0x7fffu;}
static void schedule_wander(zell_byte *b,int64_t now_ms){b->next_wander_ms=now_ms+10000+(int64_t)(next_rand(b)%10001u);}

void zell_byte_reset(zell_byte *b,int64_t now_ms){
 bool disabled=b->disabled;const zell_npc_def *def=b->def;
 memset(b,0,sizeof *b);
 b->def=def;def=npc(b);
 b->disabled=disabled;b->active=true;
 b->in_fd=b->out_fd=-1;b->pid=0;b->list_fd=-1;b->summarize_fd=-1;
 b->place=def->start_place;b->target=-1;b->last_room=-1;
 b->x=def->places[b->place].x;b->y=def->places[b->place].y;
 b->direction=ZELL_DIR_DOWN;
 b->rng=(unsigned)now_ms^0x5bd1e995u;
 b->idle_since_ms=now_ms;b->last_world_ms=now_ms;
 schedule_wander(b,now_ms);
}
void zell_byte_go(zell_byte *b,int place){
 if(place<0||place>=npc(b)->place_count||place==b->place)return;
 b->target=place;b->walk_ticks=0;b->place=-1;b->corridor=false;
}
void zell_byte_say(zell_byte *b,const char *text,int64_t now_ms){
 if(!text||!*text)return;
 snprintf(b->speech,sizeof b->speech,"%s",text);
 snprintf(b->last_speech,sizeof b->last_speech,"%s",text);
 b->speech_until_ms=now_ms+zell_byte_speech_ms(text);
}
bool zell_byte_idle(const zell_byte *b,int64_t now_ms){return b->active&&b->target<0&&now_ms>=b->speech_until_ms;}
static void talk_answer(zell_byte *b,const char *reply,int kind,int64_t now_ms);
void zell_byte_apply_line(zell_byte *b,const char *line,int64_t now_ms){
 char place[64],speech[ZELL_BYTE_SAY_MAX+1];
 int reply=zell_npc_parse_reply(line,speech,sizeof speech,npc(b)->offer);
 if(reply!=ZELL_BYTE_LINE_BAD){talk_answer(b,speech,reply,now_ms);return;}
 int kind=zell_byte_parse_line(line,place,sizeof place,speech,sizeof speech);
 if(kind==ZELL_BYTE_LINE_ACT){
  b->brain_error=false;b->acts++;
  /* Talking with Kilix: he stays put and keeps his answer on show. */
  if(b->talk!=ZELL_BYTE_TALK_NONE)return;
  int index=zell_npc_place_index(npc(b),place);
  if(index>=0)zell_byte_go(b,index);
  zell_byte_say(b,speech,now_ms);
 }else if(kind==ZELL_BYTE_LINE_ERROR){
  b->brain_error=true;
  if(b->next_wander_ms<now_ms)schedule_wander(b,now_ms);
 }
}

/* Floor Byte may not step on: walls, furniture, standing staff, and Kilix.
 * Only called while Kilix is in the NPC's room, so the room's blocks apply. */
static bool byte_blocked(const zell_scene *s,const zell_byte *b,float x,float y){
 int room=npc(b)->room;
 if(x<(float)ZELL_WORLD_W*.135f||x>(float)ZELL_WORLD_W*.865f)return true;
 if(y<zell_desktop_north(room)||y>(float)ZELL_WORLD_H*.91f)return true;
 if(zell_desktop_blocked(s,x,y))return true;
 /* The other NPC is a body too. */
 const zell_byte *other=b==&s->byte?&s->d3:&s->byte;
 if(other->active&&npc(other)->room==room){
  float ox=x-other->x,oy=y-other->y;
  if(ox*ox+oy*oy<ZELL_BYTE_BODY*ZELL_BYTE_BODY)return true;
 }
 if(room!=0)return false;
 for(int i=0;i<ZELL_STATIONS;i++){
  if(!(i<6||(i>=32&&i<=41))||!zell_desktop_station_visible(s,i))continue;
  float dx=x-zell_stations[i].x*(float)ZELL_WORLD_W,dy=y-zell_stations[i].y*(float)ZELL_WORLD_H;
  if(dx*dx+dy*dy<26.f*26.f)return true;
 }
 return false;
}
static bool kilix_in_way(const zell_scene *s,const zell_byte *b,float x,float y){
 float dx=x-s->x,dy=y-s->y;
 return s->room==npc(b)->room&&dx*dx+dy*dy<30.f*30.f;
}
static bool npc_blocks(const zell_scene *s,const zell_byte *b,float fromx,float fromy,float x,float y){
 if(s->room!=npc(b)->room||!b->active)return false;
 float dx=x-b->x,dy=y-b->y,ox=fromx-b->x,oy=fromy-b->y;
 float d=dx*dx+dy*dy;
 return d<ZELL_BYTE_BODY*ZELL_BYTE_BODY&&d<ox*ox+oy*oy;
}
bool zell_byte_blocks_kilix(const zell_scene *s,float fromx,float fromy,float x,float y){
 if(!s)return false;
 return npc_blocks(s,&s->byte,fromx,fromy,x,y)||npc_blocks(s,&s->d3,fromx,fromy,x,y);
}
void zell_byte_walk(zell_scene *s){zell_npc_walk(s,&s->byte);}
void zell_npc_walk(zell_scene *s,zell_byte *b){
 if(b->target<0)return;
 const zell_byte_place *p=&npc(b)->places[b->target];
 if(++b->walk_ticks>ZELL_BYTE_WALK_TIMEOUT){b->target=-1;b->step_ticks=0;b->direction=ZELL_DIR_DOWN;return;}
 float speed=ZELL_WALK_SPEED*ZELL_BYTE_SPEED_FACTOR;
 float gx=p->x,gy=p->y;
 /* Detour: up or down to the open row, across, then to the place. Every
  * place has a clear vertical line to that row. */
 if(b->corridor&&fabsf(b->x-p->x)>=.01f){gy=npc(b)->corridor_y;if(fabsf(b->y-gy)>=.01f)gx=b->x;}
 float dx=gx-b->x,dy=gy-b->y;
 if(fabsf(p->x-b->x)<.01f&&fabsf(p->y-b->y)<.01f){
  b->x=p->x;b->y=p->y;b->place=b->target;b->target=-1;b->step_ticks=0;b->direction=ZELL_DIR_DOWN;
  return;
 }
 /* Axis-aligned legs: x first, y when x is done or blocked. */
 for(int attempt=0;attempt<2;attempt++){
  bool along_x=attempt==0?fabsf(dx)>=.01f:false;
  if(attempt==1&&fabsf(dy)<.01f)break;
  if(attempt==0&&!along_x)continue;
  float d=along_x?dx:dy,step=fabsf(d)<speed?d:(d<0?-speed:speed);
  float nx=b->x+(along_x?step:0.f),ny=b->y+(along_x?0.f:step);
  b->direction=along_x?(step<0?ZELL_DIR_LEFT:ZELL_DIR_RIGHT):(step<0?ZELL_DIR_UP:ZELL_DIR_DOWN);
  /* Kilix has right of way: Byte waits rather than pushes. */
  if(kilix_in_way(s,b,nx,ny)){b->step_ticks=0;return;}
  if(byte_blocked(s,b,nx,ny))continue;
  b->x=nx;b->y=ny;b->step_ticks++;
  return;
 }
 /* On the detour, a blocked vertical leg backs off one step in x. */
 if(b->corridor&&fabsf(p->x-b->x)>=.01f){
  float back=p->x>b->x?-speed:speed;
  if(!byte_blocked(s,b,b->x+back,b->y)&&!kilix_in_way(s,b,b->x+back,b->y)){
   b->x+=back;b->direction=back<0?ZELL_DIR_LEFT:ZELL_DIR_RIGHT;b->step_ticks++;return;
  }
 }
 /* Both legs blocked: take the detour from here on, or wait for the timeout. */
 b->corridor=true;
 b->step_ticks=0;
}

/* ---- brain process ---- */
static void brain_close(zell_byte *b){
 if(b->in_fd>=0)close(b->in_fd);
 if(b->out_fd>=0)close(b->out_fd);
 b->in_fd=b->out_fd=-1;
 b->brain_live=false;b->rlen=0;b->discarding=false;
}
static void brain_reap(zell_byte *b){
 if(b->pid>0&&waitpid(b->pid,NULL,WNOHANG)==b->pid)b->pid=0;
}
static void brain_dead(zell_byte *b,int64_t now_ms){
 brain_close(b);brain_reap(b);
 if(b->next_wander_ms<now_ms)schedule_wander(b,now_ms);
}
static void brain_argv(const zell_npc_def *def,char *buf,size_t cap,char **argv,int max){
 const char *env=getenv(def->brain_env);
 int n=0;
 if(env&&*env){
  snprintf(buf,cap,"%s",env);
  for(char *tok=strtok(buf," ");tok&&n<max-1;tok=strtok(NULL," "))argv[n++]=tok;
  argv[n]=NULL;
  return;
 }
 /* <datadir>/byte.json: the directory holding the running binary, where
  * make install puts it; a source checkout falls back to src/byte.json. */
 char exe[2048];
 ssize_t len=readlink("/proc/self/exe",exe,sizeof exe-1);
 if(len<0)len=0;
 exe[len]=0;
 char *slash=strrchr(exe,'/');
 if(slash)*slash=0;else snprintf(exe,sizeof exe,".");
 int w=snprintf(buf,cap,"kilix-npc-llm%cambient%c%s/%s",0,0,exe,def->doc);
 if(w<0||(size_t)w>=cap){buf[0]=0;argv[0]=NULL;return;}
 char *doc=buf+strlen(buf)+1+strlen("ambient")+1;
 if(access(doc,R_OK)!=0)snprintf(doc,cap-(size_t)(doc-buf),"%s/src/%s",exe,def->doc);
 argv[0]=buf;argv[1]=buf+strlen(buf)+1;argv[2]=doc;argv[3]=NULL;(void)max;
}
static void brain_start(zell_byte *b,int64_t now_ms){
 char buf[4096];char *argv[17];
 int to_child[2],from_child[2];
 b->brain_started=true;
 brain_argv(npc(b),buf,sizeof buf,argv,17);
 if(!argv[0]){brain_dead(b,now_ms);return;}
 if(pipe(to_child)!=0){brain_dead(b,now_ms);return;}
 if(pipe(from_child)!=0){close(to_child[0]);close(to_child[1]);brain_dead(b,now_ms);return;}
 pid_t pid=fork();
 if(pid<0){close(to_child[0]);close(to_child[1]);close(from_child[0]);close(from_child[1]);brain_dead(b,now_ms);return;}
 if(pid==0){
  /* The pane is drawing graphics: the brain's stderr goes nowhere. */
  int null=open("/dev/null",O_WRONLY);
  dup2(to_child[0],0);dup2(from_child[1],1);
  if(null>=0)dup2(null,2);
  for(int fd=3;fd<256;fd++)close(fd);
  signal(SIGPIPE,SIG_DFL);
  execvp(argv[0],argv);
  _exit(127);
 }
 close(to_child[0]);close(from_child[1]);
 b->pid=pid;b->in_fd=to_child[1];b->out_fd=from_child[0];
 fcntl(b->in_fd,F_SETFD,FD_CLOEXEC);fcntl(b->out_fd,F_SETFD,FD_CLOEXEC);
 fcntl(b->in_fd,F_SETFL,fcntl(b->in_fd,F_GETFL)|O_NONBLOCK);
 fcntl(b->out_fd,F_SETFL,fcntl(b->out_fd,F_GETFL)|O_NONBLOCK);
 b->brain_live=true;
}
static void brain_pump(zell_byte *b,int64_t now_ms){
 if(!b->brain_live){brain_reap(b);return;}
 for(;;){
  char chunk[512];
  ssize_t got=read(b->out_fd,chunk,sizeof chunk);
  if(got<0&&errno==EINTR)continue;
  if(got<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return;
  if(got<=0){brain_dead(b,now_ms);return;}
  for(ssize_t i=0;i<got;i++){
   char ch=chunk[i];
   if(ch=='\n'){
    if(!b->discarding){b->rbuf[b->rlen]=0;zell_byte_apply_line(b,b->rbuf,now_ms);}
    b->rlen=0;b->discarding=false;
    continue;
   }
   if(b->discarding)continue;
   /* Allow a full reply line plus a carriage return; longer lines are
    * dropped. Act lines keep their own 240-byte limit in the parser. */
   if(b->rlen>=ZELL_BYTE_READ_MAX+1){b->discarding=true;b->rlen=0;continue;}
   b->rbuf[b->rlen++]=ch;
  }
 }
}
int zell_byte_world_json(const zell_scene *s,int64_t now_ms,char *out,size_t cap){
 return zell_npc_world_json(s,&s->byte,now_ms,out,cap);
}
int zell_npc_world_json(const zell_scene *s,const zell_byte *b,int64_t now_ms,char *out,size_t cap){
 const zell_npc_def *def=npc(b);
 float dx=s->x-b->x,dy=s->y-b->y;
 bool near=s->room==def->room&&dx*dx+dy*dy<=ZELL_BYTE_NEAR*ZELL_BYTE_NEAR;
 int64_t since=b->idle_since_ms>b->speech_until_ms?b->idle_since_ms:b->speech_until_ms;
 double idle=now_ms>since?(double)(now_ms-since)/1000.0:0.0;
 int n=snprintf(out,cap,"{\"type\":\"world\",\"room\":\"%s\",\"at\":\"%s\",\"player\":\"%s\",\"places\":[",
  def->room_id,b->place>=0?def->places[b->place].id:"",near?"near":"far");
 for(int i=0;i<def->place_count&&n>0&&(size_t)n<cap;i++)
  n+=snprintf(out+n,cap-(size_t)n,"%s\"%s\"",i?",":"",def->places[i].id);
 if(n>0&&(size_t)n<cap)n+=snprintf(out+n,cap-(size_t)n,"],\"idle_seconds\":%.1f}\n",idle);
 return n>0&&(size_t)n<cap?n:-1;
}
static void brain_send_world(zell_scene *s,zell_byte *b,int64_t now_ms){
 char line[768];
 int n=zell_npc_world_json(s,b,now_ms,line,sizeof line);
 b->last_world_ms=now_ms;
 if(n<=0)return;
 ssize_t put=write(b->in_fd,line,(size_t)n);
 /* A full pipe drops this update; a closed one ends the brain. */
 if(put<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)brain_dead(b,now_ms);
}
/* ---- talking and log summaries (.briefs/byte-talk-protocol.md) ---- */
/* Bytes of s[0..n) to keep so at most max remain, never splitting a character. */
static size_t utf8_cut(const char *s,size_t n,size_t max){
 if(n<=max)return n;
 size_t k=max;
 while(k>0&&((unsigned char)s[k]&0xc0u)==0x80u)k--;
 return k;
}
int zell_byte_parse_reply(const char *line,char *reply,size_t cap){
 return zell_npc_parse_reply(line,reply,cap,"logs");
}
int zell_npc_parse_reply(const char *line,char *reply,size_t cap,const char *offer){
 if(reply&&cap)reply[0]=0;
 if(!line||!reply||!cap||!offer)return ZELL_BYTE_LINE_BAD;
 size_t n=strlen(line),on=strlen(offer);
 if(n&&line[n-1]=='\r')n--;
 const char *body;int kind;
 if(n>=4&&!memcmp(line,"say\t",4)){body=line+4;kind=ZELL_BYTE_LINE_SAY;}
 else if(n>=7+on&&!memcmp(line,"offer\t",6)&&!memcmp(line+6,offer,on)&&line[6+on]=='\t'){body=line+7+on;kind=ZELL_BYTE_LINE_OFFER;}
 else return ZELL_BYTE_LINE_BAD;
 size_t len=n-(size_t)(body-line);
 if(memchr(body,'\t',len))return ZELL_BYTE_LINE_BAD;
 len=utf8_cut(body,len,ZELL_BYTE_SAY_MAX);
 size_t k=0;
 for(size_t i=0;i<len&&k+1<cap;i++){
  unsigned char ch=(unsigned char)body[i];
  if(ch<32||ch==127)continue;
  reply[k++]=(char)ch;
 }
 reply[k]=0;
 return kind;
}

static bool put_text(char *out,size_t cap,size_t *at,const char *text,size_t n){
 if(*at+n+1>cap)return false;
 memcpy(out+*at,text,n);*at+=n;out[*at]=0;
 return true;
}
int zell_byte_ask_json(const char *text,char *out,size_t cap){
 static const char head[]="{\"type\":\"ask\",\"text\":\"",tail[]="\"}\n";
 size_t at=0,n=text?utf8_cut(text,strlen(text),ZELL_BYTE_ASK_MAX):0;
 if(!out||cap==0)return -1;
 out[0]=0;
 if(!put_text(out,cap,&at,head,sizeof head-1))return -1;
 for(size_t i=0;i<n;i++){
  unsigned char ch=(unsigned char)text[i];char esc[8];size_t len;
  if(ch=='"'||ch=='\\'){esc[0]='\\';esc[1]=(char)ch;len=2;}
  else if(ch<32||ch==127){snprintf(esc,sizeof esc,"\\u%04x",(unsigned)ch);len=6;}
  else {esc[0]=(char)ch;len=1;}
  if(!put_text(out,cap,&at,esc,len))return -1;
 }
 if(!put_text(out,cap,&at,tail,sizeof tail-1))return -1;
 return (int)at;
}

bool zell_byte_valid_id(const char *id){
 if(!id||!*id||*id=='-')return false;
 size_t n=0;
 for(;*id;id++,n++){unsigned char ch=(unsigned char)*id;if(ch<=32||ch==127)return false;}
 return n<ZELL_BYTE_ID_MAX;
}

/* A small JSON reader for the one `logs list` object. */
typedef struct { const char *p; int depth; } json_in;
static void json_ws(json_in *j){while(*j->p==' '||*j->p=='\t'||*j->p=='\n'||*j->p=='\r')j->p++;}
static bool json_lit(json_in *j,const char *word){
 size_t n=strlen(word);
 if(strncmp(j->p,word,n))return false;
 j->p+=n;return true;
}
static int hex4(const char *p){
 int v=0;
 for(int i=0;i<4;i++){
  char ch=p[i];int d=ch>='0'&&ch<='9'?ch-'0':ch>='a'&&ch<='f'?ch-'a'+10:ch>='A'&&ch<='F'?ch-'A'+10:-1;
  if(d<0)return -1;
  v=v*16+d;
 }
 return v;
}
/* A string into out (NULL to skip). *fit goes false when it was cut. */
static bool json_string(json_in *j,char *out,size_t cap,bool *fit){
 size_t k=0;
 if(fit)*fit=true;
 if(out&&cap)out[0]=0;
 if(*j->p!='"')return false;
 j->p++;
 for(;;){
  unsigned char ch=(unsigned char)*j->p;
  char buf[4];size_t len=0;
  if(ch==0||ch<32)return false;
  j->p++;
  if(ch=='"')break;
  if(ch!='\\'){buf[0]=(char)ch;len=1;}
  else {
   char e=*j->p++;
   switch(e){
    case '"':case '\\':case '/':buf[0]=e;len=1;break;
    case 'b':case 'f':case 'n':case 'r':case 't':buf[0]=' ';len=1;break;
    case 'u':{
     long cp=hex4(j->p);
     if(cp<0)return false;
     j->p+=4;
     if(cp>=0xd800&&cp<0xdc00){
      if(j->p[0]!='\\'||j->p[1]!='u')return false;
      long lo=hex4(j->p+2);
      if(lo<0xdc00||lo>0xdfff)return false;
      j->p+=6;cp=0x10000+((cp-0xd800)<<10)+(lo-0xdc00);
     }else if(cp>=0xdc00&&cp<0xe000)return false;
     if(cp<0x80){buf[0]=(char)(cp<32?' ':cp);len=1;}
     else if(cp<0x800){buf[0]=(char)(0xc0|(cp>>6));buf[1]=(char)(0x80|(cp&0x3f));len=2;}
     else if(cp<0x10000){buf[0]=(char)(0xe0|(cp>>12));buf[1]=(char)(0x80|((cp>>6)&0x3f));buf[2]=(char)(0x80|(cp&0x3f));len=3;}
     else {buf[0]=(char)(0xf0|(cp>>18));buf[1]=(char)(0x80|((cp>>12)&0x3f));buf[2]=(char)(0x80|((cp>>6)&0x3f));buf[3]=(char)(0x80|(cp&0x3f));len=4;}
     break;
    }
    default:return false;
   }
  }
  if(!out)continue;
  if(k+len+1>cap){if(fit)*fit=false;continue;}
  memcpy(out+k,buf,len);k+=len;out[k]=0;
 }
 return true;
}
static bool json_skip(json_in *j){
 json_ws(j);
 if(++j->depth>32)return false;
 bool ok=true;
 char ch=*j->p;
 if(ch=='"')ok=json_string(j,NULL,0,NULL);
 else if(ch=='{'||ch=='['){
  char end=ch=='{'?'}':']';
  j->p++;json_ws(j);
  if(*j->p==end)j->p++;
  else for(;;){
   if(ch=='{'){json_ws(j);if(!json_string(j,NULL,0,NULL)){ok=false;break;}json_ws(j);if(*j->p!=':'){ok=false;break;}j->p++;}
   if(!json_skip(j)){ok=false;break;}
   json_ws(j);
   if(*j->p==','){j->p++;continue;}
   if(*j->p==end){j->p++;break;}
   ok=false;break;
  }
 }else if(ch=='t')ok=json_lit(j,"true");
 else if(ch=='f')ok=json_lit(j,"false");
 else if(ch=='n')ok=json_lit(j,"null");
 else if(ch=='-'||(ch>='0'&&ch<='9')){
  const char *start=j->p;
  while(*j->p=='-'||*j->p=='+'||*j->p=='.'||*j->p=='e'||*j->p=='E'||(*j->p>='0'&&*j->p<='9'))j->p++;
  ok=j->p>start;
 }else ok=false;
 j->depth--;
 return ok;
}
/* One {"id":..,"title":..,"available":..} row. A row with an unusable id is
 * read but not kept (*keep false). */
static bool json_row(json_in *j,zell_byte_log_row *row,bool *keep){
 bool have_id=false,id_fit=true;
 memset(row,0,sizeof *row);row->available=true;*keep=false;
 json_ws(j);
 if(*j->p!='{')return json_skip(j);
 j->p++;json_ws(j);
 if(*j->p=='}'){j->p++;return true;}
 for(;;){
  char key[16];bool fit;
  json_ws(j);
  if(!json_string(j,key,sizeof key,&fit))return false;
  json_ws(j);
  if(*j->p!=':')return false;
  j->p++;json_ws(j);
  if(fit&&!strcmp(key,"id")&&*j->p=='"'){if(!json_string(j,row->id,sizeof row->id,&id_fit))return false;have_id=true;}
  else if(fit&&!strcmp(key,"title")&&*j->p=='"'){if(!json_string(j,row->title,sizeof row->title,&fit))return false;}
  else if(fit&&!strcmp(key,"available")&&(*j->p=='t'||*j->p=='f')){row->available=*j->p=='t';if(!json_skip(j))return false;}
  else if(!json_skip(j))return false;
  json_ws(j);
  if(*j->p==','){j->p++;continue;}
  if(*j->p=='}'){j->p++;break;}
  return false;
 }
 if(!have_id||!id_fit||!zell_byte_valid_id(row->id))return true;
 if(!row->title[0])snprintf(row->title,sizeof row->title,"%s",row->id);
 *keep=true;
 return true;
}
static bool json_rows(json_in *j,zell_byte_log_row *rows,int *count){
 *count=0;
 json_ws(j);
 if(*j->p!='[')return false;
 j->p++;json_ws(j);
 if(*j->p==']'){j->p++;return true;}
 for(;;){
  zell_byte_log_row row;bool keep;
  if(!json_row(j,&row,&keep))return false;
  if(keep&&*count<ZELL_BYTE_LOG_ROWS)rows[(*count)++]=row;
  json_ws(j);
  if(*j->p==','){j->p++;continue;}
  if(*j->p==']'){j->p++;return true;}
  return false;
 }
}
bool zell_byte_parse_logs(const char *json,zell_byte_logs *out){
 json_in j={json,0};
 if(!json||!out)return false;
 memset(out,0,sizeof *out);
 json_ws(&j);
 if(*j.p!='{')return false;
 j.p++;json_ws(&j);
 if(*j.p=='}')j.p++;
 else for(;;){
  char key[16];bool fit;
  json_ws(&j);
  if(!json_string(&j,key,sizeof key,&fit))return false;
  json_ws(&j);
  if(*j.p!=':')return false;
  j.p++;
  if(fit&&!strcmp(key,"sources")){if(!json_rows(&j,out->source,&out->sources))return false;}
  else if(fit&&!strcmp(key,"models")){if(!json_rows(&j,out->model,&out->models))return false;}
  else if(!json_skip(&j))return false;
  json_ws(&j);
  if(*j.p==','){j.p++;continue;}
  if(*j.p=='}'){j.p++;break;}
  return false;
 }
 json_ws(&j);
 if(*j.p)return false;
 for(int i=0;i<out->models;i++)out->model[i].available=true;
 return true;
}

/* Append one word to buf as a new argv entry. */
static bool argv_add(char *buf,size_t cap,size_t *at,char **argv,int *n,int max,const char *word){
 size_t len=strlen(word);
 if(*n>=max-1||*at+len+1>cap)return false;
 memcpy(buf+*at,word,len+1);
 argv[(*n)++]=buf+*at;*at+=len+1;argv[*n]=NULL;
 return true;
}
static bool argv_words(char *buf,size_t cap,size_t *at,char **argv,int *n,int max,const char *text,const char *stop){
 char word[1024];
 while(text&&*text){
  while(*text==' ')text++;
  if(!*text)break;
  size_t len=0;
  while(text[len]&&text[len]!=' ')len++;
  if(len>=sizeof word)return false;
  memcpy(word,text,len);word[len]=0;text+=len;
  if(!argv_add(buf,cap,at,argv,n,max,word))return false;
  if(stop){const char *base=strrchr(word,'/');if(!strcmp(base?base+1:word,stop))return true;}
 }
 return !stop;
}
int zell_byte_logs_argv(char *buf,size_t cap,char **argv,int max){
 size_t at=0;int n=0;
 if(!buf||!argv||max<3||cap==0)return 0;
 argv[0]=NULL;
 const char *env=getenv("ZELL_BYTE_LOGS");
 if(env&&strspn(env," ")<strlen(env)){
  if(!argv_words(buf,cap,&at,argv,&n,max,env,NULL))n=0;
  argv[n]=NULL;
  return n;
 }
 /* The brain's own program, up to kilix-npc-llm, with "logs" for "ambient ...". */
 const char *brain=getenv("ZELL_BYTE_BRAIN");
 if(brain&&*brain&&argv_words(buf,cap,&at,argv,&n,max,brain,"kilix-npc-llm")&&argv_add(buf,cap,&at,argv,&n,max,"logs"))return n;
 at=0;n=0;
 if(!argv_add(buf,cap,&at,argv,&n,max,"kilix-npc-llm")||!argv_add(buf,cap,&at,argv,&n,max,"logs"))n=0;
 argv[n]=NULL;
 return n;
}
int zell_byte_summarize_argv(const char *source,const char *model,
                             char *buf,size_t cap,char **argv,int max){
 size_t at=0;int n=0;
 if(!buf||!argv||max<1||!zell_byte_valid_id(source)||!zell_byte_valid_id(model))return -1;
 argv[0]=NULL;
 char words[2048];char *cmd[24];
 int count=zell_byte_logs_argv(words,sizeof words,cmd,24);
 if(count<1)return -1;
 for(int i=0;i<count;i++)if(!argv_add(buf,cap,&at,argv,&n,max,cmd[i]))return -1;
 const char *tail[]={"summarize","--source",source,"--model",model};
 for(size_t i=0;i<sizeof tail/sizeof *tail;i++)if(!argv_add(buf,cap,&at,argv,&n,max,tail[i]))return -1;
 return n;
}
void zell_byte_tidy_summary(char *text){
 if(!text)return;
 char *out=text,*line=text;
 while(*line){
  char *end=strchr(line,'\n');size_t len=end?(size_t)(end-line)+1:strlen(line);
  bool progress=!strncmp(line,"Byte: ",6);
  bool keep=!progress;
  if(progress){
   char save=line[len-(end?1:0)];line[len-(end?1:0)]=0;
   keep=strstr(line,"failed")||strstr(line,"empty")||strstr(line,"saved to");
   line[len-(end?1:0)]=save;
  }
  if(keep){memmove(out,line,len);out+=len;}
  line+=len;
 }
 *out=0;
 /* Leading blank lines left by the dropped progress lines. */
 char *start=text;while(*start=='\n')start++;
 if(start!=text)memmove(text,start,strlen(start)+1);
}

static bool npc_in_reach(const zell_scene *s,const zell_byte *b){
 if(!s||!b->active||s->room!=npc(b)->room)return false;
 float dx=s->x-b->x,dy=s->y-b->y,d=sqrtf(dx*dx+dy*dy);
 if(d>ZELL_BYTE_TALK_NEAR)return false;
 int n=zell_desktop_near(s);
 if(n<0)return true;
 float sx=s->x-zell_stations[n].x*(float)ZELL_WORLD_W,sy=s->y-zell_stations[n].y*(float)ZELL_WORLD_H;
 return d<sqrtf(sx*sx+sy*sy);
}
bool zell_byte_in_reach(const zell_scene *s){return s&&npc_in_reach(s,&s->byte);}
bool zell_d3_in_reach(const zell_scene *s){return s&&npc_in_reach(s,&s->d3);}
static void face_kilix(zell_scene *s,zell_byte *b){
 float dx=s->x-b->x,dy=s->y-b->y;
 if(fabsf(dx)>fabsf(dy))b->direction=dx<0?ZELL_DIR_LEFT:ZELL_DIR_RIGHT;
 else b->direction=dy<0?ZELL_DIR_UP:ZELL_DIR_DOWN;
}
static void npc_open(zell_scene *s,zell_byte *b){
 b->talk=ZELL_BYTE_TALK_MENU;b->talk_back=ZELL_BYTE_TALK_MENU;
 b->menu_index=0;b->menu_hold=0;b->scroll=0;
 s->mode=ZELL_MODE_BYTE;s->running=false;s->step=0;s->step_ticks=0;
 b->step_ticks=0;face_kilix(s,b);
}
void zell_byte_open(zell_scene *s){npc_open(s,&s->byte);}
void zell_d3_open(zell_scene *s){npc_open(s,&s->d3);}
zell_byte *zell_npc_talker(zell_scene *s){
 return s->d3.talk!=ZELL_BYTE_TALK_NONE?&s->d3:&s->byte;
}

static void list_stop(zell_byte *b){
 if(b->list_fd>=0)close(b->list_fd);
 b->list_fd=-1;
 if(b->list_pid>0){
  kill(b->list_pid,SIGKILL);
  if(waitpid(b->list_pid,NULL,WNOHANG)!=b->list_pid){
   int i=0;
   while(i<4&&b->list_reap[i]>0)i++;
   if(i==4){waitpid(b->list_reap[0],NULL,WNOHANG);i=0;}
   b->list_reap[i]=b->list_pid;
  }
 }
 b->list_pid=0;b->list_len=0;
}
static int talk_rows(const zell_byte *b){
 if(b->talk==ZELL_BYTE_TALK_MENU)return ZELL_BYTE_MENU_ITEMS;
 if(b->talk==ZELL_BYTE_TALK_SOURCES)return b->logs.sources;
 if(b->talk==ZELL_BYTE_TALK_MODELS)return b->logs.models;
 if(b->talk==ZELL_BYTE_TALK_PONG)return ZELL_D3_MODELS;
 return 0;
}
static bool row_ok(const zell_byte *b,int i){
 return b->talk!=ZELL_BYTE_TALK_SOURCES||(i>=0&&i<b->logs.sources&&b->logs.source[i].available);
}
static void talk_close(zell_scene *s,zell_byte *b){
 list_stop(b);
 b->talk=ZELL_BYTE_TALK_NONE;
 if(s->mode==ZELL_MODE_BYTE)s->mode=ZELL_MODE_WALK;
 s->menu_hold=0;
}
static void talk_escape(zell_scene *s,zell_byte *b){
 switch(b->talk){
  case ZELL_BYTE_TALK_PONG:b->talk=b->talk_back;b->menu_index=b->talk==ZELL_BYTE_TALK_MENU?1:0;break;
  case ZELL_BYTE_TALK_ASK:b->talk=ZELL_BYTE_TALK_MENU;b->menu_index=0;break;
  case ZELL_BYTE_TALK_LISTING:case ZELL_BYTE_TALK_SOURCES:
   list_stop(b);b->list_request=false;
   b->talk=b->talk_back;b->menu_index=b->talk==ZELL_BYTE_TALK_MENU?1:0;break;
  case ZELL_BYTE_TALK_MODELS:b->talk=ZELL_BYTE_TALK_SOURCES;b->menu_index=b->source_pick;break;
  default:talk_close(s,b);break;
 }
}
void zell_byte_controls(zell_scene *s,const zell_controls *c){
 zell_byte *b=zell_npc_talker(s);
 s->running=false;s->step=0;s->step_ticks=0;
 if(b->talk==ZELL_BYTE_TALK_NONE||!b->active){talk_close(s,b);return;}
 if(c->cancel){talk_escape(s,b);return;}
 if(b->talk==ZELL_BYTE_TALK_ASK){
  zell_edit_text(b->ask,sizeof b->ask,c->edits);
  if(c->move_y&&b->menu_hold==0){
   int limit=zell_byte_scroll_limit(s);
   b->scroll+=c->move_y;
   if(b->scroll>limit)b->scroll=limit;
   if(b->scroll<0)b->scroll=0;
   b->menu_hold=8;
  }else if(!c->move_y)b->menu_hold=0;else b->menu_hold--;
  if(c->confirm&&b->ask[0]&&!b->ask_pending)b->ask_request=true;
  return;
 }
 int rows=talk_rows(b);
 if(!rows)return;
 if(c->move_y&&b->menu_hold==0){
  /* Greyed sources are passed over. */
  int i=b->menu_index;
  for(int step=0;step<rows;step++){i=(i+c->move_y+rows)%rows;if(row_ok(b,i))break;}
  if(row_ok(b,i))b->menu_index=i;
  b->menu_hold=9;
 }else if(!c->move_y)b->menu_hold=0;else b->menu_hold--;
 if(!c->confirm||b->menu_index<0||b->menu_index>=rows||!row_ok(b,b->menu_index))return;
 switch(b->talk){
  case ZELL_BYTE_TALK_MENU:
   if(b->menu_index==0){b->talk=ZELL_BYTE_TALK_ASK;b->ask[0]=0;b->scroll=0;b->menu_hold=0;}
   else if(b->menu_index==1&&!strcmp(npc(b)->offer,"games")){b->talk_back=ZELL_BYTE_TALK_MENU;b->talk=ZELL_BYTE_TALK_PONG;b->menu_index=0;b->menu_hold=9;}
   else if(b->menu_index==1){b->talk_back=ZELL_BYTE_TALK_MENU;b->talk=ZELL_BYTE_TALK_LISTING;b->list_request=true;}
   else talk_close(s,b);
   break;
  case ZELL_BYTE_TALK_PONG:b->pong_model=b->menu_index;b->pong_request=true;talk_close(s,b);break;
  case ZELL_BYTE_TALK_SOURCES:b->source_pick=b->menu_index;b->talk=ZELL_BYTE_TALK_MODELS;b->menu_index=0;break;
  case ZELL_BYTE_TALK_MODELS:b->model_pick=b->menu_index;b->summarize_request=true;
   b->talk=ZELL_BYTE_TALK_ASK;b->talk_back=ZELL_BYTE_TALK_MENU;break;
  default:break;
 }
}

/* Byte's answer: in his bubble and, for the talk panel, in reply. */
static void talk_show(zell_byte *b,const char *text,int64_t now_ms){
 snprintf(b->reply,sizeof b->reply,"%s",text);
 b->scroll=0;
 zell_byte_say(b,text,now_ms);
}
static void talk_answer(zell_byte *b,const char *reply,int kind,int64_t now_ms){
 /* Answers come in order; one with no ask waiting is stale. */
 if(!b->ask_pending)return;
 b->ask_pending=false;b->answers++;
 talk_show(b,reply[0]?reply:"Hmm.",now_ms);
 if(kind==ZELL_BYTE_LINE_OFFER&&b->talk==ZELL_BYTE_TALK_ASK){
  b->talk_back=ZELL_BYTE_TALK_ASK;
  if(!strcmp(npc(b)->offer,"games")){b->talk=ZELL_BYTE_TALK_PONG;b->menu_index=0;b->menu_hold=9;}
  else {b->talk=ZELL_BYTE_TALK_LISTING;b->list_request=true;}
 }
}
static void brain_kill(zell_byte *b,int64_t now_ms){
 if(b->pid>0)kill(b->pid,SIGTERM);
 brain_dead(b,now_ms);
}
static void ask_send(zell_byte *b,int64_t now_ms){
 char line[ZELL_BYTE_ASK_MAX*6+64];
 int n=zell_byte_ask_json(b->ask,line,sizeof line);
 b->ask[0]=0;
 if(!b->brain_live||n<=0){talk_show(b,ZELL_BYTE_OFFLINE,now_ms);return;}
 ssize_t put=write(b->in_fd,line,(size_t)n);
 if(put==n){b->ask_pending=true;b->ask_sent_ms=now_ms;b->reply[0]=0;b->scroll=0;return;}
 /* A part line would garble the protocol: that brain is done. */
 if(put>0||(put<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR))brain_kill(b,now_ms);
 talk_show(b,ZELL_BYTE_OFFLINE,now_ms);
}
static void list_fail(zell_byte *b,const char *why,int64_t now_ms){
 list_stop(b);
 if(b->talk==ZELL_BYTE_TALK_LISTING){b->talk=b->talk_back;b->menu_index=b->talk==ZELL_BYTE_TALK_MENU?1:0;}
 talk_show(b,why,now_ms);
}
static void list_start(zell_byte *b,int64_t now_ms){
 char buf[4096];char *argv[26];int out[2];
 int n=zell_byte_logs_argv(buf,sizeof buf,argv,25);
 list_stop(b);
 if(n<1){list_fail(b,"I don't know which logs command to run.",now_ms);return;}
 argv[n++]="list";argv[n]=NULL;
 if(pipe(out)!=0){list_fail(b,"I couldn't start the log list.",now_ms);return;}
 pid_t pid=fork();
 if(pid<0){close(out[0]);close(out[1]);list_fail(b,"I couldn't start the log list.",now_ms);return;}
 if(pid==0){
  int null=open("/dev/null",O_RDWR);
  if(null>=0){dup2(null,0);dup2(null,2);}
  dup2(out[1],1);
  for(int fd=3;fd<256;fd++)close(fd);
  signal(SIGPIPE,SIG_DFL);
  execvp(argv[0],argv);
  _exit(127);
 }
 close(out[1]);
 fcntl(out[0],F_SETFD,FD_CLOEXEC);
 fcntl(out[0],F_SETFL,fcntl(out[0],F_GETFL)|O_NONBLOCK);
 b->list_pid=pid;b->list_fd=out[0];b->list_len=0;b->list_started_ms=now_ms;
}
static void list_done(zell_byte *b,int64_t now_ms){
 b->list_buf[b->list_len]=0;
 bool empty=strspn(b->list_buf," \t\r\n")==b->list_len;
 zell_byte_logs logs;
 if(empty){list_fail(b,"I couldn't run the logs command.",now_ms);return;}
 if(!zell_byte_parse_logs(b->list_buf,&logs)){list_fail(b,"The log list came back garbled.",now_ms);return;}
 int first=-1;
 for(int i=0;i<logs.sources&&first<0;i++)if(logs.source[i].available)first=i;
 if(!logs.sources){list_fail(b,"I don't see any logs to summarize.",now_ms);return;}
 if(first<0){list_fail(b,"None of those logs are available right now.",now_ms);return;}
 if(!logs.models){list_fail(b,"I have no model to summarize with.",now_ms);return;}
 list_stop(b);
 b->logs=logs;
 if(b->talk==ZELL_BYTE_TALK_LISTING){b->talk=ZELL_BYTE_TALK_SOURCES;b->menu_index=first;b->menu_hold=0;}
}
static void list_pump(zell_byte *b,int64_t now_ms){
 if(b->list_fd<0)return;
 for(;;){
  char chunk[1024];
  ssize_t got=read(b->list_fd,chunk,sizeof chunk);
  if(got<0&&errno==EINTR)continue;
  if(got<0&&(errno==EAGAIN||errno==EWOULDBLOCK))break;
  if(got<=0){list_done(b,now_ms);return;}
  if(b->list_len+(size_t)got>=sizeof b->list_buf){list_fail(b,"The log list came back garbled.",now_ms);return;}
  memcpy(b->list_buf+b->list_len,chunk,(size_t)got);b->list_len+=(size_t)got;
 }
 if(now_ms-b->list_started_ms>=ZELL_BYTE_LIST_TIMEOUT_MS)list_fail(b,"The log list took too long - try again in a bit.",now_ms);
}
static void summarize_start(zell_byte *b,int64_t now_ms){
 char buf[8192];char *argv[40];int pipefd[2];
 if(b->source_pick<0||b->source_pick>=b->logs.sources||b->model_pick<0||b->model_pick>=b->logs.models)return;
 if(b->summarize_pid>0){zell_byte_say(b,"One summary at a time - I'm still on the last one.",now_ms);return;}
 const zell_byte_log_row *src=&b->logs.source[b->source_pick],*model=&b->logs.model[b->model_pick];
 if(zell_byte_summarize_argv(src->id,model->id,buf,sizeof buf,argv,40)<0){talk_show(b,"I can't build that summary command.",now_ms);return;}
 if(pipe(pipefd)!=0){talk_show(b,"I couldn't start the summary.",now_ms);return;}
 pid_t pid=fork();
 if(pid<0){close(pipefd[0]);close(pipefd[1]);talk_show(b,"I couldn't start the summary.",now_ms);return;}
 if(pid==0){
  int null=open("/dev/null",O_RDONLY);
  if(null>=0)dup2(null,0);
  dup2(pipefd[1],1);dup2(pipefd[1],2);
  for(int fd=3;fd<256;fd++)close(fd);
  signal(SIGPIPE,SIG_DFL);
  execvp(argv[0],argv);
  _exit(127);
 }
 close(pipefd[1]);
 fcntl(pipefd[0],F_SETFL,fcntl(pipefd[0],F_GETFL)|O_NONBLOCK);
 fcntl(pipefd[0],F_SETFD,FD_CLOEXEC);
 b->summarize_pid=pid;b->summarize_fd=pipefd[0];b->summaries++;
 snprintf(b->reply,sizeof b->reply,"Byte: summarizing %s with %s...\n",src->title[0]?src->title:src->id,model->title[0]?model->title:model->id);
 b->scroll=0;
 zell_byte_say(b,ZELL_BYTE_ON_IT,now_ms);
}
/* Reads the summary's output into his panel as it arrives, following the
 * newest line; when it ends, keeps just the summary and says so. */
static void summarize_pump(zell_byte *b,int64_t now_ms){
 if(b->summarize_fd<0)return;
 char chunk[4096];
 for(;;){
  ssize_t got=read(b->summarize_fd,chunk,sizeof chunk);
  if(got<0&&errno==EINTR)continue;
  if(got<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return;
  if(got<=0)break;
  size_t len=strlen(b->reply),room=sizeof b->reply-1-len;
  size_t take=(size_t)got<room?(size_t)got:room;
  for(size_t i=0;i<take;i++){unsigned char c=(unsigned char)chunk[i];b->reply[len++]=(c<32&&c!='\n'&&c!='\t')||c==127?' ':(char)c;}
  b->reply[len]=0;
  b->scroll=1<<20;  /* the panel clamps this to its last page */
 }
 close(b->summarize_fd);b->summarize_fd=-1;
 int status=0;pid_t done=waitpid(b->summarize_pid,&status,0);
 b->summarize_pid=0;
 bool ok=done>0&&WIFEXITED(status)&&WEXITSTATUS(status)==0;
 if(ok)zell_byte_tidy_summary(b->reply);
 if(!b->reply[0])snprintf(b->reply,sizeof b->reply,"%s","The summary came back empty.");
 b->scroll=0;
 zell_byte_say(b,ok?ZELL_BYTE_SUMMARY_READY:ZELL_BYTE_SUMMARY_FAILED,now_ms);
}
static void talk_update(zell_scene *s,zell_byte *b,int64_t now_ms){
 /* Something else took the screen (a room change, a panel): the talk ends. */
 if(b->talk!=ZELL_BYTE_TALK_NONE&&(s->mode!=ZELL_MODE_BYTE||s->room!=npc(b)->room))talk_close(s,b);
 if(b->ask_request){
  b->ask_request=false;
  if(b->summarize_fd>=0){b->ask[0]=0;zell_byte_say(b,"Hang on, I'm in the middle of a summary!",now_ms);}
  else if(!b->ask_pending)ask_send(b,now_ms);
 }
 if(b->ask_pending&&(!b->brain_live||now_ms-b->ask_sent_ms>=ZELL_BYTE_ASK_TIMEOUT_MS)){
  b->ask_pending=false;
  if(b->brain_live)brain_kill(b,now_ms);
  talk_show(b,ZELL_BYTE_OFFLINE,now_ms);
 }
 if(b->list_request){b->list_request=false;if(b->talk==ZELL_BYTE_TALK_LISTING)list_start(b,now_ms);}
 list_pump(b,now_ms);
 if(b->summarize_request){b->summarize_request=false;summarize_start(b,now_ms);}
 summarize_pump(b,now_ms);
 for(int i=0;i<4;i++)if(b->list_reap[i]>0&&waitpid(b->list_reap[i],NULL,WNOHANG)!=0)b->list_reap[i]=0;
}
static void pong_update(zell_scene *s,zell_byte *b,int64_t now_ms);
static void npc_update(zell_scene *s,zell_byte *b,int64_t now_ms){
 if(!b->active){
  if(b->disabled)return;
  const char *env=getenv(npc(b)->enable_env);
  if(env&&(!strcmp(env,"off")||!strcmp(env,"0")||!strcmp(env,"no"))){b->disabled=true;return;}
  zell_byte_reset(b,now_ms);
 }
 if(!b->brain_started)brain_start(b,now_ms);
 brain_pump(b,now_ms);
 talk_update(s,b,now_ms);
 if(!strcmp(npc(b)->offer,"games"))pong_update(s,b,now_ms);
 if(b->talk!=ZELL_BYTE_TALK_NONE){
  /* Stopped mid-walk, facing Kilix. The walk picks up where it left off. */
  b->step_ticks=0;face_kilix(s,b);
  if(b->speech[0]&&now_ms>=b->speech_until_ms)b->speech[0]=0;
  b->idle_since_ms=now_ms;
  return;
 }
 bool was_walking=b->target>=0;
 if(s->room==npc(b)->room)zell_npc_walk(s,b);
 if(was_walking&&b->target<0)b->idle_since_ms=now_ms;
 if(b->speech[0]&&now_ms>=b->speech_until_ms)b->speech[0]=0;
 if(!zell_byte_idle(b,now_ms))return;
 if(b->brain_live&&!b->brain_error){
  if(now_ms-b->last_world_ms>=ZELL_BYTE_WORLD_GAP_MS)brain_send_world(s,b,now_ms);
  return;
 }
 if(now_ms>=b->next_wander_ms){
  int pick=(int)(next_rand(b)%(unsigned)(npc(b)->place_count-1));
  if(b->place>=0&&pick>=b->place)pick++;
  zell_byte_go(b,pick);
  schedule_wander(b,now_ms);
 }
}
void zell_byte_update(zell_scene *s,int64_t now_ms){npc_update(s,&s->byte,now_ms);}
void zell_d3_update(zell_scene *s,int64_t now_ms){
 if(!s->d3.def)s->d3.def=&zell_d3_def;
 npc_update(s,&s->d3,now_ms);
}
void zell_byte_shutdown(zell_byte *b){
 if(b->active)list_stop(b);
 if(b->pong_pid>0){waitpid(b->pong_pid,NULL,WNOHANG);b->pong_pid=0;}
 for(int i=0;i<4;i++)if(b->list_reap[i]>0){waitpid(b->list_reap[i],NULL,WNOHANG);b->list_reap[i]=0;}
 brain_close(b);
 if(b->pid>0){
  kill(b->pid,SIGTERM);
  for(int i=0;i<20&&b->pid>0;i++){
   if(waitpid(b->pid,NULL,WNOHANG)==b->pid){b->pid=0;break;}
   struct timespec ts={0,10*1000*1000};nanosleep(&ts,NULL);
  }
  if(b->pid>0){kill(b->pid,SIGKILL);waitpid(b->pid,NULL,0);b->pid=0;}
 }
 b->brain_started=false;
}
int zell_byte_art(const zell_byte *b,int tick){
 /* Talking, he turns toward Kilix: the first frame of that walk row. */
 int walk=npc(b)->art_walk,idle_art=npc(b)->art_idle;
 if(b->talk!=ZELL_BYTE_TALK_NONE&&b->direction!=ZELL_DIR_DOWN){
  int row=b->direction==ZELL_DIR_LEFT?1:b->direction==ZELL_DIR_RIGHT?2:3;
  return walk+row*4;
 }
 if(b->step_ticks>0){
  int row=b->direction==ZELL_DIR_DOWN?0:b->direction==ZELL_DIR_LEFT?1:b->direction==ZELL_DIR_RIGHT?2:3;
  return walk+row*4+((b->step_ticks-1)/8)%4;
 }
 /* Idle row: neutral, blink, a flourish (Byte's glasses, d3's hype), talking. */
 if(b->speech[0])return idle_art+((tick/9)%2?3:0);
 int beat=tick%240;
 if(beat<6)return idle_art+1;
 if(beat>=120&&beat<140&&(tick/240)%3==1)return idle_art+2;
 return idle_art;
}

/* ---- d3's Pong ---- */
int zell_d3_pong_argv(int model,char *buf,size_t cap,char **argv,int max){
 size_t at=0;int n=0;
 if(model<0||model>=ZELL_D3_MODELS||!buf||!argv||max<1)return -1;
 argv[0]=NULL;
 const char *helper=getenv("ZELL_D3_PONG_HELPER");
 if(helper&&*helper){if(!argv_add(buf,cap,&at,argv,&n,max,helper))return -1;}
 else {
  char script[1024];
  if(!zell_runtime_tool_path(script,sizeof script,"desktop.py"))return -1;
  if(!argv_add(buf,cap,&at,argv,&n,max,"python3")||!argv_add(buf,cap,&at,argv,&n,max,script))return -1;
 }
 if(!argv_add(buf,cap,&at,argv,&n,max,"--d3-pong")||!argv_add(buf,cap,&at,argv,&n,max,zell_d3_models[model]))return -1;
 return n;
}
static void pong_start(zell_byte *b,int64_t now_ms){
 char buf[2048];char *argv[8];
 if(b->pong_pid>0){zell_byte_say(b,"Hold up, the table's still setting up!",now_ms);return;}
 if(zell_d3_pong_argv(b->pong_model,buf,sizeof buf,argv,8)<0){zell_byte_say(b,ZELL_D3_PONG_FAILED,now_ms);return;}
 pid_t pid=fork();
 if(pid<0){zell_byte_say(b,ZELL_D3_PONG_FAILED,now_ms);return;}
 if(pid==0){
  /* The helper only opens a Kilix tab; its output would land on the pane. */
  int null=open("/dev/null",O_RDWR);
  if(null>=0){dup2(null,0);dup2(null,1);dup2(null,2);}
  for(int fd=3;fd<256;fd++)close(fd);
  signal(SIGPIPE,SIG_DFL);
  execvp(argv[0],argv);
  _exit(127);
 }
 b->pong_pid=pid;b->pongs++;
 zell_byte_say(b,"Setting up the table...",now_ms);
}
const char *zell_d3_match_path(void){
 static char path[400];
 const char *env=getenv("KILIX_ZELL_STATE"),*home=getenv("GPU_TERMINAL_HOME");int wrote;
 if(env&&*env)wrote=snprintf(path,sizeof path,"%s/d3-last-match.txt",env);
 else if(home&&*home)wrote=snprintf(path,sizeof path,"%s/kilix-zell/state/d3-last-match.txt",home);
 else{home=getenv("HOME");wrote=snprintf(path,sizeof path,"%s/.local/gpu_terminal/kilix-zell/state/d3-last-match.txt",home&&*home?home:".");}
 return wrote<0||(size_t)wrote>=sizeof path?"d3-last-match.txt":path;
}
static bool small_number(const char *s,size_t n,int *out){
 if(n<1||n>3)return false;
 int v=0;
 for(size_t i=0;i<n;i++){if(s[i]<'0'||s[i]>'9')return false;v=v*10+(s[i]-'0');}
 *out=v;return true;
}
bool zell_d3_parse_match(const char *text,char *id,size_t id_cap,char *result,size_t result_cap,int *d3_score,int *player_score){
 if(!text||!id||!result||!d3_score||!player_score||id_cap<2||result_cap<5)return false;
 id[0]=result[0]=0;
 size_t n=strcspn(text,"\n");
 if(n&&text[n-1]=='\r')n--;
 const char *t1=memchr(text,'\t',n),*t2=t1?memchr(t1+1,'\t',n-(size_t)(t1+1-text)):NULL;
 if(!t2)return false;
 size_t idn=(size_t)(t1-text),rn=(size_t)(t2-t1-1),sn=n-(size_t)(t2+1-text);
 if(idn==0||idn>=id_cap||idn>40)return false;
 for(size_t i=0;i<idn;i++)if(!isalnum((unsigned char)text[i])&&text[i]!='-')return false;
 if(!((rn==3&&!memcmp(t1+1,"win",3))||(rn==4&&!memcmp(t1+1,"loss",4))||(rn==4&&!memcmp(t1+1,"quit",4))))return false;
 const char *dash=memchr(t2+1,'-',sn);
 if(!dash||!small_number(t2+1,(size_t)(dash-t2-1),d3_score)||!small_number(dash+1,sn-(size_t)(dash-t2),player_score))return false;
 memcpy(id,text,idn);id[idn]=0;
 memcpy(result,t1+1,rn);result[rn]=0;
 return true;
}
void zell_d3_match_line(const char *result,int d3_score,int player_score,char *out,size_t cap){
 if(!strcmp(result,"win"))snprintf(out,cap,"gg ez! %d-%d me. Run it back?",d3_score,player_score);
 else if(!strcmp(result,"loss"))snprintf(out,cap,"gg, you got me %d-%d. Clutch. Rematch - I'm locking in.",player_score,d3_score);
 else snprintf(out,cap,"Rage quit at %d-%d? The table's still warm, come finish it!",player_score,d3_score);
}
/* The last match, read when Kilix comes into the room and every few
 * seconds while he is there. The first read only remembers it. */
static void match_check(zell_scene *s,zell_byte *b,int64_t now_ms){
 bool entered=s->room==npc(b)->room&&b->last_room!=s->room;
 b->last_room=s->room;
 if(b->match_ready&&s->room!=npc(b)->room)return;
 if(b->match_ready&&!entered&&now_ms<b->match_check_ms)return;
 b->match_check_ms=now_ms+ZELL_D3_MATCH_CHECK_MS;
 char text[256],id[48],result[8];int mine=0,theirs=0;size_t n=0;
 FILE *f=fopen(zell_d3_match_path(),"r");
 if(f){n=fread(text,1,sizeof text-1,f);fclose(f);}
 text[n]=0;
 bool ok=n>0&&zell_d3_parse_match(text,id,sizeof id,result,sizeof result,&mine,&theirs);
 if(!b->match_ready){b->match_ready=true;if(ok)snprintf(b->match_seen,sizeof b->match_seen,"%s",id);return;}
 if(!ok||!strcmp(id,b->match_seen))return;
 snprintf(b->match_seen,sizeof b->match_seen,"%s",id);
 char line[160];zell_d3_match_line(result,mine,theirs,line,sizeof line);
 zell_byte_say(b,line,now_ms);
}
static void pong_update(zell_scene *s,zell_byte *b,int64_t now_ms){
 if(b->pong_request){b->pong_request=false;pong_start(b,now_ms);}
 if(b->pong_pid>0){
  int status=0;pid_t done=waitpid(b->pong_pid,&status,WNOHANG);
  if(done==b->pong_pid||done<0){
   b->pong_pid=0;
   int code=done>0&&WIFEXITED(status)?WEXITSTATUS(status):-1;
   zell_byte_say(b,code==0?ZELL_D3_HYPE:code==3?ZELL_D3_NEEDS_BUILD:ZELL_D3_PONG_FAILED,now_ms);
  }
 }
 match_check(s,b,now_ms);
}
