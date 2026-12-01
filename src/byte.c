#include "byte.h"
#include "desktop.h"
#include "desktop_assets.h"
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
int zell_byte_place_index(const char *id){
 if(!id||!*id)return -1;
 for(int i=0;i<ZELL_BYTE_PLACES;i++)if(!strcmp(id,zell_byte_places[i].id))return i;
 return -1;
}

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
 bool disabled=b->disabled;
 memset(b,0,sizeof *b);
 b->disabled=disabled;b->active=true;
 b->in_fd=b->out_fd=-1;b->pid=0;
 b->place=1;b->target=-1;
 b->x=zell_byte_places[1].x;b->y=zell_byte_places[1].y;
 b->direction=ZELL_DIR_DOWN;
 b->rng=(unsigned)now_ms^0x5bd1e995u;
 b->idle_since_ms=now_ms;b->last_world_ms=now_ms;
 schedule_wander(b,now_ms);
}
void zell_byte_go(zell_byte *b,int place){
 if(place<0||place>=ZELL_BYTE_PLACES||place==b->place)return;
 b->target=place;b->walk_ticks=0;b->place=-1;b->corridor=false;
}
void zell_byte_say(zell_byte *b,const char *text,int64_t now_ms){
 if(!text||!*text)return;
 snprintf(b->speech,sizeof b->speech,"%s",text);
 snprintf(b->last_speech,sizeof b->last_speech,"%s",text);
 b->speech_until_ms=now_ms+zell_byte_speech_ms(text);
}
bool zell_byte_idle(const zell_byte *b,int64_t now_ms){return b->active&&b->target<0&&now_ms>=b->speech_until_ms;}
void zell_byte_apply_line(zell_byte *b,const char *line,int64_t now_ms){
 char place[64],speech[ZELL_BYTE_LINE_MAX+1];
 int kind=zell_byte_parse_line(line,place,sizeof place,speech,sizeof speech);
 if(kind==ZELL_BYTE_LINE_ACT){
  b->brain_error=false;b->acts++;
  int index=zell_byte_place_index(place);
  if(index>=0)zell_byte_go(b,index);
  zell_byte_say(b,speech,now_ms);
 }else if(kind==ZELL_BYTE_LINE_ERROR){
  b->brain_error=true;
  if(b->next_wander_ms<now_ms)schedule_wander(b,now_ms);
 }
}

/* Floor Byte may not step on: walls, furniture, standing staff, and Kilix. */
static bool byte_blocked(const zell_scene *s,float x,float y){
 if(x<(float)ZELL_WORLD_W*.135f||x>(float)ZELL_WORLD_W*.865f)return true;
 if(y<zell_desktop_north(0)||y>(float)ZELL_WORLD_H*.91f)return true;
 if(zell_desktop_blocked(s,x,y))return true;
 for(int i=0;i<ZELL_STATIONS;i++){
  if(!(i<6||(i>=32&&i<=41))||!zell_desktop_station_visible(s,i))continue;
  float dx=x-zell_stations[i].x*(float)ZELL_WORLD_W,dy=y-zell_stations[i].y*(float)ZELL_WORLD_H;
  if(dx*dx+dy*dy<26.f*26.f)return true;
 }
 return false;
}
static bool kilix_in_way(const zell_scene *s,float x,float y){
 float dx=x-s->x,dy=y-s->y;
 return s->room==0&&dx*dx+dy*dy<30.f*30.f;
}
bool zell_byte_blocks_kilix(const zell_scene *s,float fromx,float fromy,float x,float y){
 if(!s||s->room!=0||!s->byte.active)return false;
 float dx=x-s->byte.x,dy=y-s->byte.y,ox=fromx-s->byte.x,oy=fromy-s->byte.y;
 float d=dx*dx+dy*dy;
 return d<ZELL_BYTE_BODY*ZELL_BYTE_BODY&&d<ox*ox+oy*oy;
}
void zell_byte_walk(zell_scene *s){
 zell_byte *b=&s->byte;
 if(b->target<0)return;
 const zell_byte_place *p=&zell_byte_places[b->target];
 if(++b->walk_ticks>ZELL_BYTE_WALK_TIMEOUT){b->target=-1;b->step_ticks=0;b->direction=ZELL_DIR_DOWN;return;}
 float speed=ZELL_WALK_SPEED*ZELL_BYTE_SPEED_FACTOR;
 float gx=p->x,gy=p->y;
 /* Detour: up or down to the open row, across, then to the place. Every
  * place has a clear vertical line to that row. */
 if(b->corridor&&fabsf(b->x-p->x)>=.01f){gy=ZELL_BYTE_CORRIDOR_Y;if(fabsf(b->y-gy)>=.01f)gx=b->x;}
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
  if(kilix_in_way(s,nx,ny)){b->step_ticks=0;return;}
  if(byte_blocked(s,nx,ny))continue;
  b->x=nx;b->y=ny;b->step_ticks++;
  return;
 }
 /* On the detour, a blocked vertical leg backs off one step in x. */
 if(b->corridor&&fabsf(p->x-b->x)>=.01f){
  float back=p->x>b->x?-speed:speed;
  if(!byte_blocked(s,b->x+back,b->y)&&!kilix_in_way(s,b->x+back,b->y)){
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
static void brain_argv(char *buf,size_t cap,char **argv,int max){
 const char *env=getenv("ZELL_BYTE_BRAIN");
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
 int w=snprintf(buf,cap,"kilix-npc-llm%cambient%c%s/byte.json",0,0,exe);
 if(w<0||(size_t)w>=cap){buf[0]=0;argv[0]=NULL;return;}
 char *doc=buf+strlen(buf)+1+strlen("ambient")+1;
 if(access(doc,R_OK)!=0)snprintf(doc,cap-(size_t)(doc-buf),"%s/src/byte.json",exe);
 argv[0]=buf;argv[1]=buf+strlen(buf)+1;argv[2]=doc;argv[3]=NULL;(void)max;
}
static void brain_start(zell_byte *b,int64_t now_ms){
 char buf[4096];char *argv[17];
 int to_child[2],from_child[2];
 b->brain_started=true;
 brain_argv(buf,sizeof buf,argv,17);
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
   /* Allow 240 bytes plus a carriage return; longer lines are dropped. */
   if(b->rlen>=ZELL_BYTE_LINE_MAX+1){b->discarding=true;b->rlen=0;continue;}
   b->rbuf[b->rlen++]=ch;
  }
 }
}
int zell_byte_world_json(const zell_scene *s,int64_t now_ms,char *out,size_t cap){
 const zell_byte *b=&s->byte;
 float dx=s->x-b->x,dy=s->y-b->y;
 bool near=s->room==0&&dx*dx+dy*dy<=ZELL_BYTE_NEAR*ZELL_BYTE_NEAR;
 int64_t since=b->idle_since_ms>b->speech_until_ms?b->idle_since_ms:b->speech_until_ms;
 double idle=now_ms>since?(double)(now_ms-since)/1000.0:0.0;
 int n=snprintf(out,cap,"{\"type\":\"world\",\"room\":\"cave\",\"at\":\"%s\",\"player\":\"%s\",\"places\":[",
  b->place>=0?zell_byte_places[b->place].id:"",near?"near":"far");
 for(int i=0;i<ZELL_BYTE_PLACES&&n>0&&(size_t)n<cap;i++)
  n+=snprintf(out+n,cap-(size_t)n,"%s\"%s\"",i?",":"",zell_byte_places[i].id);
 if(n>0&&(size_t)n<cap)n+=snprintf(out+n,cap-(size_t)n,"],\"idle_seconds\":%.1f}\n",idle);
 return n>0&&(size_t)n<cap?n:-1;
}
static void brain_send_world(zell_scene *s,int64_t now_ms){
 zell_byte *b=&s->byte;char line[512];
 int n=zell_byte_world_json(s,now_ms,line,sizeof line);
 b->last_world_ms=now_ms;
 if(n<=0)return;
 ssize_t put=write(b->in_fd,line,(size_t)n);
 /* A full pipe drops this update; a closed one ends the brain. */
 if(put<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)brain_dead(b,now_ms);
}
void zell_byte_update(zell_scene *s,int64_t now_ms){
 zell_byte *b=&s->byte;
 if(!b->active){
  if(b->disabled)return;
  const char *env=getenv("ZELL_BYTE");
  if(env&&(!strcmp(env,"off")||!strcmp(env,"0")||!strcmp(env,"no"))){b->disabled=true;return;}
  zell_byte_reset(b,now_ms);
 }
 if(!b->brain_started)brain_start(b,now_ms);
 brain_pump(b,now_ms);
 bool was_walking=b->target>=0;
 if(s->room==0)zell_byte_walk(s);
 if(was_walking&&b->target<0)b->idle_since_ms=now_ms;
 if(b->speech[0]&&now_ms>=b->speech_until_ms)b->speech[0]=0;
 if(!zell_byte_idle(b,now_ms))return;
 if(b->brain_live&&!b->brain_error){
  if(now_ms-b->last_world_ms>=ZELL_BYTE_WORLD_GAP_MS)brain_send_world(s,now_ms);
  return;
 }
 if(now_ms>=b->next_wander_ms){
  int pick=(int)(next_rand(b)%(ZELL_BYTE_PLACES-1));
  if(b->place>=0&&pick>=b->place)pick++;
  zell_byte_go(b,pick);
  schedule_wander(b,now_ms);
 }
}
void zell_byte_shutdown(zell_byte *b){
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
 if(b->step_ticks>0){
  int row=b->direction==ZELL_DIR_DOWN?0:b->direction==ZELL_DIR_LEFT?1:b->direction==ZELL_DIR_RIGHT?2:3;
  return ZELL_ART_GEEK+row*4+((b->step_ticks-1)/8)%4;
 }
 /* Idle row: neutral, blink, push glasses, talking. */
 if(b->speech[0])return ZELL_ART_GEEK_IDLE+((tick/9)%2?3:0);
 int beat=tick%240;
 if(beat<6)return ZELL_ART_GEEK_IDLE+1;
 if(beat>=120&&beat<140&&(tick/240)%3==1)return ZELL_ART_GEEK_IDLE+2;
 return ZELL_ART_GEEK_IDLE;
}
