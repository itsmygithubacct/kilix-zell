/* Included after the Neuronte drawing adapters, so artwork and text use them. */
#include "desktop.h"
#include "desktop_assets.h"
#include "command_term.h"
#include <time.h>
#include <stdlib.h>
#include <math.h>
#ifndef desktop_cross
static void desktop_cross(sr_canvas *c,int cx,int cy,int reach,uint32_t rgb){
 sr_line(c,(float)(cx-reach),(float)(cy-reach),(float)(cx+reach),(float)(cy+reach),2,rgb,1,0,0);
 sr_line(c,(float)(cx-reach),(float)(cy+reach),(float)(cx+reach),(float)(cy-reach),2,rgb,1,0,0);
}
#endif
static void desktop_art(sr_canvas *c,int id,int x,int foot,int height){
 const zell_art *a=zell_art_get(id);if(!a)return;sr_canvas src;sr_canvas_wrap(&src,a->pixels,a->width,a->height);
 int width=height*a->width/a->height;sr_blit_scaled(c,&src,x-width/2,foot-height,width,height,1.0f);
}
/* A dialogue portrait in a bronze frame, top left at (x,y). With a name
 * the frame gets a plate under it; the plate adds ZELL_PORTRAIT_PLATE. */
#define ZELL_PORTRAIT_PLATE 22
static void desktop_portrait(sr_canvas *c,int portrait,int x,int y,int size,const char *name){
 const zell_art *a=zell_art_get(ZELL_ART_PORTRAIT+portrait);
 if(portrait<0||portrait>=ZELL_PORTRAITS||!a)return;
 sr_fill_rect(c,(float)(x-3),(float)(y-3),(float)(size+6),(float)(size+6),0x2a1d0cu,1);
 sr_canvas src;sr_canvas_wrap(&src,a->pixels,a->width,a->height);
 sr_blit_scaled(c,&src,x,y,size,size,1.0f);
 sr_stroke_rect(c,(float)(x-3),(float)(y-3),(float)(size+6),(float)(size+6),2,0xc9a25au,1);
 sr_stroke_rect(c,(float)(x-1),(float)(y-1),(float)(size+2),(float)(size+2),1,0x6b4e22u,1);
 if(!name||!*name)return;
 int w=sr_text_width_in(SR_FONT_FIXED_8X16,name,1);
 sr_fill_rect(c,(float)(x-3),(float)(y+size+4),(float)(size+6),18,0x2a1d0cu,1);
 sr_stroke_rect(c,(float)(x-3),(float)(y+size+4),(float)(size+6),18,1,0xc9a25au,1);
 if(w<=size)sr_text(c,(float)(x+(size-w)/2),(float)(y+size+5),name,0xf0d69bu,1,1);
}
static const char *portrait_name(int portrait){
 static const char *const names[ZELL_PORTRAITS]={"Wizard","Archivist","Administrator","Housekeeper","DJ","Librarian",
  "Git Wizard","Pilot","Key Master","Gatekeeper","Signalman","Merchant","Herald","Sentinel","Porter","Laundress",
  "Timekeeper","Vault Keeper","Tinkerer","Byte","d3","Kilix"};
 return portrait>=0&&portrait<ZELL_PORTRAITS?names[portrait]:"";
}
/* Draw one cutout mirrored left to right. The mirrored copy is built once. */
static void desktop_art_mirrored(sr_canvas *c,int id,int x,int foot,int height){
 static uint32_t *pixels;static int cached=-1;
 const zell_art *a=zell_art_get(id);if(!a)return;
 if(cached!=id){
  uint32_t *copy=realloc(pixels,(size_t)a->width*(size_t)a->height*sizeof *copy);if(!copy)return;
  pixels=copy;cached=id;
  for(int row=0;row<a->height;row++)for(int col=0;col<a->width;col++)
   pixels[row*a->width+col]=a->pixels[row*a->width+a->width-1-col];
 }
 sr_canvas src;sr_canvas_wrap(&src,pixels,a->width,a->height);
 int width=height*a->width/a->height;sr_blit_scaled(c,&src,x-width/2,foot-height,width,height,1.0f);
}
/* The stool sheet is the full room. Only its front rim and legs are opaque. */
static void desktop_stool_front(sr_canvas *c,int cx,int cy){
 const zell_art *a=zell_art_get(ZELL_ART_WORKSHOP_STOOL);if(!a)return;
 sr_canvas src;sr_canvas_wrap(&src,a->pixels,a->width,a->height);
 sr_blit_scaled(c,&src,-cx,-cy,a->width,a->height,1.f);
}
/* The chess stool's cushion front and legs, cut from the Game Room
 * foreground, go over his legs once he sits, as the Workshop stool's rim
 * does. The cut starts below the cushion's top so he sits on it. */
static void desktop_chess_stool_front(sr_canvas *c,int cx,int cy){
 enum { X0=317,X1=427,Y0=ZELL_CHESS_FRONT_TOP,Y1=640,W=X1-X0,H=Y1-Y0 };
 static uint32_t pixels[W*H];static bool ready;
 const zell_art *a=zell_art_get(ZELL_ART_GAME_FOREGROUND);
 if(!a||a->width!=ZELL_WORLD_W||a->height!=ZELL_WORLD_H)return;
 if(!ready){
  for(int y=0;y<H;y++)memcpy(&pixels[y*W],&a->pixels[(size_t)(Y0+y)*ZELL_WORLD_W+X0],W*sizeof pixels[0]);
  ready=true;
 }
 sr_canvas src;sr_canvas_wrap(&src,pixels,W,H);
 sr_blit_scaled(c,&src,X0-cx,Y0-cy,W,H,1.f);
}
/* The foreground pixels deeper than his feet, inside the box his sprite and
 * shadow cover, drawn back over him. */
static void desktop_front_over(const zell_scene *s,sr_canvas *c,int art,int cx,int cy){
 enum { SIDE=256 };
 static uint32_t patch[SIDE*SIDE];
 const zell_art *a=zell_art_get(art);
 int x0,y0,x1,y1;
 if(!a||!zell_desktop_kilix_box(s,&x0,&y0,&x1,&y1))return;
 if(x1-x0>SIDE)x1=x0+SIDE;
 if(y1-y0>SIDE)y1=y0+SIDE;
 int w=x1-x0,h=y1-y0;bool any=false;
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){
  int d=zell_desktop_front_depth(s->room,x0+x,y0+y);
  uint32_t px=(float)d>s->y?a->pixels[(size_t)(y0+y)*ZELL_WORLD_W+(size_t)(x0+x)]:0u;
  patch[y*w+x]=px;any=any||px;
 }
 if(!any)return;
 sr_canvas src;sr_canvas_wrap(&src,patch,w,h);
 sr_blit_scaled(c,&src,x0-cx,y0-cy,w,h,1.f);
}
/* Full-canvas foreground. The asset compiler keeps the 1536x1024 anchor. */
static void desktop_registered_front(sr_canvas *c,int art,int cx,int cy){
 const zell_art *sheet=zell_art_get(art);if(!sheet)return;
 sr_canvas src;sr_canvas_wrap(&src,sheet->pixels,sheet->width,sheet->height);
 sr_blit_scaled(c,&src,-cx,-cy,sheet->width,sheet->height,1.f);
}
static int desktop_room_background(int room){
 if(room==1)return ZELL_ART_COMMAND_ROOM;
 if(room==2)return ZELL_ART_LAUNDRY_ROOM;
 if(room==3)return ZELL_ART_VAULT_ROOM;
 if(room==4)return ZELL_ART_WORKSHOP_ROOM;
 if(room==5)return ZELL_ART_GAME_ROOM;
 if(room==6)return ZELL_ART_THEATER_ROOM;
 if(room==7)return ZELL_ART_MEDITATION_ROOM;
 if(room==8)return ZELL_ART_LIBRARY_ROOM;
 return 0;
}
static int desktop_room_foreground(int room){
 if(room==5)return ZELL_ART_GAME_FOREGROUND;
 if(room==6)return ZELL_ART_THEATER_FOREGROUND;
 if(room==7)return ZELL_ART_MEDITATION_FOREGROUND;
 if(room==8)return ZELL_ART_LIBRARY_FOREGROUND;
 return -1;
}
static const char *desktop_room_title(int room){
 if(room==1)return "ZELL / COMMAND";
 if(room==2)return "ZELL / LAUNDRY";
 if(room==3)return "ZELL / VAULT";
 if(room==4)return "ZELL / WORKSHOP";
 if(room==5)return "ZELL / GAME";
 if(room==6)return "ZELL / THEATER";
 if(room==7)return "ZELL / MEDITATION";
 if(room==8)return "ZELL / LIBRARY";
 return "ZELL / " ZELL_VERSION;
}
static void desktop_label(sr_canvas *c,int x,int y,const char *text,uint32_t color){
 int w=sr_text_width_in(SR_FONT_FIXED_8X16,text,1);
 /* Keep labels for wall objects inside the view. */
 if(w+16<=c->w){if(x>c->w-w/2-8)x=c->w-w/2-8;if(x<w/2+8)x=w/2+8;}
 sr_fill_rect(c,(float)(x-w/2-6),(float)(y-3),(float)(w+12),22,0x101f26u,.92f);
 sr_text(c,(float)(x-w/2),(float)y,text,color,1,1);
}
static void desktop_text(sr_canvas *c,int x,int y,const char *text,uint32_t color,int width);
static void desktop_hatch(sr_canvas *c,const zell_cave_hatch *hatch,int x,int y,bool selected){
 /* Each cutout is compiled at the height it is drawn at. */
 int art=selected?hatch->open_art:zell_stations[hatch->station].art;
 const zell_art *cut=zell_art_get(art);int height=cut?cut->height:76;
 if(selected)sr_fill_ellipse(c,(float)x,(float)(y+2),54,12,0x80e5c4u,.55f);
 desktop_art(c,art,x,y+ZELL_HATCH_FOOT_OFFSET,height);
 if(selected)desktop_label(c,x,y+28,hatch->label,0xa8f3d5u);
}
/* NeuroTerm owns VT state, colors and cell attributes. Cache the pixels at
 * the fitted terminal's resolution so even a small room has 8x16 text. */
static void cell_fill(void *canvas,int x,int y,int w,int h,uint32_t rgb){
 sr_fill_rect((sr_canvas *)canvas,(float)x,(float)y,(float)w,(float)h,rgb,1);
}
static void cell_glyph(void *canvas,uint32_t scalar,unsigned flags,int x,int y,int w,int h,uint32_t rgb){
 sr_canvas *c=canvas;
#ifdef ZELL_RENDER_NEURONTE
 if(!zell_neuronte_open())return;
 neuronte_draw_scalar(zn_text_font(scalar),c->px,c->w,c->w,c->h,x,y,w,h,scalar,zn_color(rgb,1));
 if(flags&NEUROTERM_BOLD)neuronte_draw_scalar(zn_text_font(scalar),c->px,c->w,c->w,c->h,x+1,y,w-1,h,scalar,zn_color(rgb,.66f));
#else
 (void)w;(void)h;
 char text[2]={(char)(scalar<128?scalar:'?'),0};
 sr_text(c,(float)x,(float)y,text,rgb,1,1);
 if(flags&NEUROTERM_BOLD)sr_text(c,(float)(x+1),(float)y,text,rgb,.66f,1);
#endif
}
enum { COMMAND_GLASS=0x090d12, FLOOR_GLASS=0x050809 };
static void desktop_cells(sr_canvas *c,int index,zell_rect body,bool focused){
 static struct {sr_canvas cells;unsigned long revision;bool focused;} cache[ZELL_ALL_TERMS];
 const zell_command_screen *screen=zell_command_term_screen(index);
 const neuroterm *t=&screen->terminal;
 if(!t->term||screen->message){
  desktop_text(c,body.x+4,body.y+4,screen->message?screen->message:"Opening shell...",0x97aab0u,body.w-8);
  return;
 }
 sr_canvas *cells=&cache[index].cells;
 int w=t->cols*ZELL_TERM_CELL_W,h=t->rows*ZELL_TERM_CELL_H;
 bool redraw=cache[index].revision!=screen->revision||cache[index].focused!=focused;
 if(cells->w!=w||cells->h!=h||!cells->px){
  sr_canvas_free(cells);
  if(!sr_canvas_init(cells,w,h))return;
  redraw=true;
 }
 if(redraw){
  sr_clear(cells,COMMAND_GLASS);
  VTermPos cursor=neuroterm_cursor(t);
  neuroterm_cell_style style={.foreground=NEUROTERM_FG,.background=COMMAND_GLASS,
      .focused=focused,.cursor_shape=t->cursor_shape};
  const neuroterm_painter painter={cells,cell_fill,cell_glyph};
  for(int row=0;row<t->rows;row++)for(int col=0;col<t->cols;){
   VTermScreenCell cell;
   if(!neuroterm_cell(t,col,row,&cell)){col++;continue;}
   int span=cell.width==2&&col+1<t->cols?2:1;
   style.cursor=t->cursor_visible&&row==cursor.row&&cursor.col>=col&&cursor.col<col+span;
   neuroterm_paint_cell(t->screen,&cell,col*ZELL_TERM_CELL_W,row*ZELL_TERM_CELL_H,
                        ZELL_TERM_CELL_W,ZELL_TERM_CELL_H,span,&style,&painter);
   col+=span;
  }
  cache[index].revision=screen->revision;cache[index].focused=focused;
 }
 sr_blit_scaled(c,cells,body.x,body.y,body.w,body.h,1);
}
static void screen_bezel(sr_canvas *c,zell_rect frame,const char *title,const char *action,bool focused){
 int x=frame.x,y=frame.y,w=frame.w;
 uint32_t accent=focused?0x9de6c9u:0x749c9fu;
 cell_fill(c,x,y,w,frame.h,0x44585cu);
 cell_fill(c,x+1,y+1,w-2,frame.h-2,COMMAND_GLASS);
 cell_fill(c,x+1,y+1,w-2,26,focused?0x20382fu:0x17252cu);
 cell_fill(c,x+1,y+27,w-2,1,0x32474bu);
 cell_fill(c,x+9,y+9,4,11,accent);
 desktop_text(c,x+21,y+6,title,0xe3eae7u,w/2);
 int label=(int)strlen(action)*8;
 desktop_text(c,x+w-label-12,y+6,action,accent,label);
}
static void desktop_monitor(const zell_scene *s,sr_canvas *c,int index,int cx,int cy){
 static const char *const titles[ZELL_COMMAND_TERMS]={"CONTROLLER","WORKER 1","WORKER 2","WORKER 3","WORKER 4","SHELL"};
 zell_rect frame,body;zell_command_term_layout(index,&frame,&body);
 frame.x-=cx;frame.y-=cy;body.x-=cx;body.y-=cy;
 bool focused=s->command_focus==index+1;
 screen_bezel(c,frame,titles[index],index==ZELL_COMMAND_SHELL?"New window":"Sessions",focused);
 desktop_cells(c,index,body,focused);
}
/* Four inset black-glass panels. Small chamfered corners and a light front
 * lip keep the metal frame legible against the stone floor. */
static void floor_bezel(sr_canvas *c,zell_rect f,zell_rect g,uint32_t edge){
 int x=f.x,y=f.y,w=f.w,h=f.h;
 cell_fill(c,x+5,y+6,w-5,h,0x171815u);
 cell_fill(c,x+3,y,w-6,h,0x514b3du);
 cell_fill(c,x,y+3,w,h-7,0x514b3du);
 cell_fill(c,x+6,y,w-12,2,0xab9977u);
 cell_fill(c,x+3,y+h-4,w-6,3,0x756750u);
 cell_fill(c,g.x-1,g.y-1,g.w+2,g.h+2,0x293333u);
 cell_fill(c,g.x,g.y,g.w,g.h,FLOOR_GLASS);
 cell_fill(c,g.x+12,g.y+10,4,13,edge);
 cell_fill(c,g.x+12,g.y+29,g.w-24,1,0x293333u);
}
static void desktop_floor_panels(const zell_scene *s,sr_canvas *c,int cx,int cy){
 if(s->room!=1)return;
 static const char *const titles[]={"YOLO","AGENTS","SPARE","FLEET BOARD"};
 for(int i=0;i<ZELL_FLOOR_PANELS;i++){
  zell_rect frame,g;zell_floor_panel_layout(i,&frame,&g);
  frame.x-=cx;frame.y-=cy;g.x-=cx;g.y-=cy;
  uint32_t ink=0x9ba6a6u;
  const char *detail="Inactive";
  char count[48];
  bool progress=false;
  if(i==0){
   detail=!s->coding_yolo_ready?"Reading":s->coding_yolo?"Enabled":"Disabled";
   ink=!s->coding_yolo_ready?0xa8ada5u:s->coding_yolo?0xf3ac65u:0x8cccb5u;
  }else if(i==1){
   detail="Idle";ink=0x94c9cfu;
   if(s->update_job_active){
    if(!strcmp(s->update_state,"running")){
     snprintf(count,sizeof count,"%d/%d",s->update_done,s->update_total);
     detail=count;progress=s->update_total>0;ink=0xdca6d5u;
    }else if(!strcmp(s->update_state,"done"))detail="Done";
    else if(!strcmp(s->update_state,"failed")){detail="Failed";ink=0xea9879u;}
    else if(!strcmp(s->update_state,"cancelled"))detail="Cancelled";
   }
  }else if(i==3){detail="No saved fleets";ink=0xd7be8eu;}
  floor_bezel(c,frame,g,ink);
  desktop_text(c,g.x+23,g.y+8,titles[i],0xe5e8dfu,g.w-34);
  if(i==3&&s->fleet_count){
   for(int row=0;row<s->fleet_count&&row<4;row++){
    const zell_fleet_row *fleet=&s->fleet_rows[row];
    char state[48];snprintf(state,sizeof state,"%d/%d live",fleet->live_count,fleet->worker_count);
    int right=(int)strlen(state)*8,yy=g.y+32+16*row;
    desktop_text(c,g.x+12,yy,fleet->display_name,0xd0d7d4u,g.w-right-32);
    desktop_text(c,g.x+g.w-12-right,yy,state,ink,right);
   }
  }else{
   desktop_text(c,g.x+13,g.y+41,detail,ink,g.w-26);
   if(progress){
    int bw=g.w-26;
    cell_fill(c,g.x+13,g.y+72,bw,4,0x2e3334u);
    int filled=bw*s->update_done/s->update_total;
    if(filled>0)cell_fill(c,g.x+13,g.y+72,filled>bw?bw:filled,4,ink);
   }
  }
 }
}
static void desktop_mana_rows(const zell_scene *s,sr_canvas *c,int x,int y,int w,int row,int scale){
 static const char *const names[3]={"CODEX","CLAUDE","GROK"};
 for(int i=0;i<3;i++){
  int value=s->provider_mana_ready?s->provider_mana[i]:-1,yy=y+i*row;
  uint32_t ink=value==-2?0xf0b35eu:value<0?0x7b8990u:value<10?0xe18c70u:value<30?0xd6b867u:0x6cc9b7u;
  char text[24];if(value==-2)snprintf(text,sizeof text,"ASK");else if(value<0)snprintf(text,sizeof text,"?");else snprintf(text,sizeof text,"%d%%",value);
  int name_w=56*scale,value_w=40*scale,bar=w-name_w-value_w-8;
  sr_text(c,(float)x,(float)yy,names[i],0xc9dcd8u,(float)scale,1);
  if(bar>8){
   sr_fill_rect(c,(float)(x+name_w),(float)(yy+3*scale),(float)bar,(float)(9*scale),0x13262eu,1);
   if(value>0)sr_fill_rect(c,(float)(x+name_w),(float)(yy+3*scale),(float)(bar*value)/100,(float)(9*scale),ink,1);
  }
  sr_text(c,(float)(x+w-value_w+4),(float)yy,text,ink,(float)scale,1);
 }
}
static void desktop_mana_console(const zell_scene *s,sr_canvas *c,int cx,int cy){
 zell_rect frame,body;zell_mana_console_layout(&frame,&body);
 frame.x-=cx;frame.y-=cy;body.x-=cx;body.y-=cy;
 screen_bezel(c,frame,"MANA","Usage",false);
 desktop_mana_rows(s,c,body.x+5,body.y+1,body.w-10,19,1);
}
/* The console screen grows to fill the view before its browser tab opens. */
static void desktop_zoom(const zell_scene *s,sr_canvas *c){
 zell_rect frame,display;zell_mana_console_layout(&frame,&display);
 float x0,y0,x1,y1,dw,dh,t,x,y,w,h;
 zell_world_to_screen(s,(float)display.x,(float)display.y,&x0,&y0);
 zell_world_to_screen(s,(float)(display.x+display.w),(float)(display.y+display.h),&x1,&y1);
 dw=x1-x0;dh=y1-y0;
 t=(float)s->zoom_ticks/(float)ZELL_ZOOM_TICKS;if(t>1)t=1;t=t*t*(3-2*t);
 x=x0*(1-t);y=y0*(1-t);
 w=dw+((float)c->w-dw)*t;h=dh+((float)c->h-dh)*t;
 sr_fill_rect(c,x,y,w,h,0x07141au,1);
 sr_stroke_rect(c,x,y,w,h,2,0x96ead0u,1);
 int scale=t>.6f&&w>520?2:1;
 if(w>220&&h>120){
  sr_text(c,x+18,y+14,"MANA CONSOLE",0xe9d49fu,(float)scale,1);
  desktop_mana_rows(s,c,(int)x+18,(int)y+14+26*scale,(int)w-36,22*scale,scale);
  static const char *const pages[4]={"usage dashboard","Codex usage page","Claude usage page","Grok usage page"};
  char line[80];snprintf(line,sizeof line,"> opening the %s in a browser tab...",pages[s->menu_index>=0&&s->menu_index<4?s->menu_index:0]);
  sr_text(c,x+18,y+h-30*(float)scale,line,0x85f7b2u,(float)scale,1);
 }
}
/* The Game Room's small wall screen: a dark bronze-rimmed bezel, a glowing
 * teal face with its caption and three cabinet marks, and a slow scanline. */
static void desktop_arcade_setup(const zell_scene *s,sr_canvas *c,int cx,int cy,bool selected){
 float x=(float)(ZELL_ARCADE_SETUP_X-cx),y=(float)(ZELL_ARCADE_SETUP_Y-cy),w=ZELL_ARCADE_SETUP_W,h=ZELL_ARCADE_SETUP_H;
 sr_fill_rect(c,x+3,y+4,w,h,0x050a0cu,.45f);
 sr_fill_rect(c,x,y,w,h,0x14110du,1);
 sr_stroke_rect(c,x,y,w,h,2,selected?0xe9d49fu:0x8a6a3au,1);
 float sx=x+5,sy=y+5,sw=w-10,sh=h-10;
 float pulse=.75f+.25f*sinf((float)s->flame_tick*.06f);
 sr_fill_rect(c,sx,sy,sw,sh,0x0b2f2bu,1);
 sr_fill_rect(c,sx,sy,sw,sh,0x2fd6b0u,.10f*pulse);
 sr_text(c,sx+(sw-48)/2,sy+1,"ARCADE",0x9ff7d8u,.95f,1);
 sr_text(c,sx+(sw-40)/2,sy+16,"SETUP",0x9ff7d8u,.95f,1);
 for(int k=0;k<3;k++)sr_fill_rect(c,sx+sw/2-17+(float)k*13,sy+sh-5,8,3,k==(s->flame_tick/30)%3?0xffd27au:0x3fae93u,.9f);
 float scan=sy+(float)((s->flame_tick/2)%(int)sh);
 sr_fill_rect(c,sx,scan,sw,1,0xbffff0u,.18f);
}
/* A cabinet's monitor: its game's attract screen, drawn into a small
 * offscreen CRT at 5/4 of the glass and scaled onto it with the rest of the
 * room; the text is drawn afterwards straight onto the glass. */
#define ARCADE_OVERSAMPLE_NUM 5
#define ARCADE_OVERSAMPLE_DEN 4
static void arcade_outlined(sr_canvas *o,int x,int y,const char *text,uint32_t color){
 static const int dx[4]={-1,1,0,0},dy[4]={0,0,-1,1};
 for(int i=0;i<4;i++)sr_text(o,(float)(x+dx[i]),(float)(y+dy[i]),text,0x06040cu,.85f,1);
 sr_text(o,(float)x,(float)y,text,color,1,1);
}
static void desktop_arcade_screen(const zell_scene *s,sr_canvas *c,int cx,int cy,int slot,int station){
 static sr_canvas off[ZELL_ARCADES];
 zell_rect g=zell_arcade_screen(station);
 if(g.w<=0||slot<0||slot>=ZELL_ARCADES)return;
 int ow=g.w*ARCADE_OVERSAMPLE_NUM/ARCADE_OVERSAMPLE_DEN,oh=g.h*ARCADE_OVERSAMPLE_NUM/ARCADE_OVERSAMPLE_DEN;
 if(!off[slot].px&&!sr_canvas_init(&off[slot],ow,oh))return;
 sr_canvas *o=&off[slot];
 const char *id=zell_arcade_game_id(station),*title=zell_arcade_game(station);
 int art=zell_arcade_art(id);const zell_art *a=art>=0?zell_art_get(art):NULL;
 if(a){
  /* Fit and crop: cover the glass, centred. */
  sr_canvas src;sr_canvas_wrap(&src,a->pixels,a->width,a->height);
  int dw=ow,dh=a->height*ow/a->width;
  if(dh<oh){dh=oh;dw=a->width*oh/a->height;}
  sr_fill_rect(o,0,0,(float)ow,(float)oh,0x000000u,1);
  sr_blit_scaled(o,&src,(ow-dw)/2,(oh-dh)/2,dw,dh,1.0f);
 }else{
  /* No art for this game: a night-sky attract screen of its own. */
  for(int y=0;y<oh;y++){
   int t=y*255/(oh>1?oh-1:1);
   uint32_t col=(uint32_t)((10+t/6)<<16|(6+t/14)<<8|(36+t/4));
   sr_fill_rect(o,0,(float)y,(float)ow,1,col,1);
  }
  unsigned h=2166136261u;
  for(const char *p=id?id:"";*p;p++)h=(h^(unsigned char)*p)*16777619u;
  for(int k=0;k<28;k++){
   h=h*1103515245u+12345u;int x=(int)((h>>8)%(unsigned)ow);
   h=h*1103515245u+12345u;int y=(int)((h>>8)%(unsigned)oh);
   float tw=.45f+.55f*(float)(((s->flame_tick/6)+k)%7)/6.f;
   sr_fill_rect(o,(float)x,(float)y,k%5?1.f:2.f,k%5?1.f:2.f,0xd8e8ffu,tw);
  }
  sr_fill_rect(o,0,(float)(oh*3/4),(float)ow,(float)(oh/4),0x3a1656u,.55f);
 }
 /* The tube: scanlines, darker edges and corners. */
 for(int y=1;y<oh;y+=2)sr_fill_rect(o,0,(float)y,(float)ow,1,0x000000u,.2f);
 for(int r=0;r<6;r++)sr_stroke_rect(o,(float)r,(float)r,(float)(ow-2*r),(float)(oh-2*r),1,0x000000u,.32f-.05f*(float)r);
 for(int k=0;k<6;k++){
  float side=(float)(6-k)*2.f,al=.12f;
  sr_fill_rect(o,0,0,side,side,0,al);sr_fill_rect(o,(float)ow-side,0,side,side,0,al);
  sr_fill_rect(o,0,(float)oh-side,side,side,0,al);sr_fill_rect(o,(float)ow-side,(float)oh-side,side,side,0,al);
 }
 int x=g.x-cx,y=g.y-cy;
 /* A faint glow on the bezel, then the picture, then glass glare. */
 sr_fill_rect(c,(float)(x-3),(float)(y-3),(float)(g.w+6),(float)(g.h+6),0x9fe8ffu,.10f);
 sr_blit_scaled(c,o,x,y,g.w,g.h,1.0f);
 sr_fill_rect(c,(float)(x+3),(float)(y+2),(float)(g.w/3),1,0xffffffu,.18f);
 sr_fill_rect(c,(float)(x+2),(float)(y+3),1,(float)(g.h/4),0xffffffu,.12f);
 /* Overlays at the glass's own resolution with the font at whole-pixel
  * scale, so every stroke survives; only where the view keeps them readable. */
 if(zell_arcade_text_visible(s->room_view.scale>0.f?s->room_view.scale:1.f)){
  char text[32];int w=zell_arcade_title_fit(title,g.w-4,text,sizeof text);
  if(w>0)arcade_outlined(c,x+(g.w-w)/2,y+2,text,0xfff1a8u);
  int blink=zell_arcade_blink(zell_notice_clock_ms());
  const char *message=blink==1?"PRESS START":blink==2?"INSERT COIN":NULL;
  if(message){
   int mw=(int)strlen(message)*8;
   if(mw>g.w-2&&blink==1){message="START";mw=40;}
   if(mw>g.w-2&&blink==2){message="COIN";mw=32;}
   arcade_outlined(c,x+(g.w-mw)/2,y+g.h-17,message,blink==1?0x8ffcffu:0xff9be6u);
  }
 }
}
/* The Game Room's potted plant: a brass-banded wooden tub, dark soil and a
 * bush of broad leaves that sway a pixel or two in the lamplight. Rects,
 * circles and ellipses only, which every renderer draws. */
static void desktop_plant(const zell_scene *s,sr_canvas *c,int cx,int cy,bool lit){
 float x=(float)(ZELL_PLANT_X-cx),y=(float)(ZELL_PLANT_FOOT-cy);
 /* The painted monstera when it is compiled: two frames, a breath apart. */
 const zell_art *art=zell_prop_art(sinf((float)s->flame_tick*.045f)>0.f?ZELL_ART_PLANT_SWAY:ZELL_ART_PLANT);
 if(!art)art=zell_prop_art(ZELL_ART_PLANT);
 if(art){
  sr_fill_ellipse(c,x+3,y,30,6,0x1a0f08u,.4f);
  if(lit)sr_fill_ellipse(c,x,y-62,44,44,0xffc860u,.12f);
  sr_canvas src;sr_canvas_wrap(&src,art->pixels,art->width,art->height);
  sr_blit_scaled(c,&src,(int)x-art->width/2,(int)y-art->height+art->height/32,art->width,art->height,1);
  return;
 }
 sr_fill_ellipse(c,x+3,y,30,7,0x1a0f08u,.45f);
 sr_fill_ellipse(c,x,y-62,44,44,0xffc860u,lit?.16f:.07f);
 /* The tub tapers a pixel a row from rim to foot. */
 for(int r=0;r<34;r++){
  float half=21.f-(float)r*.18f;
  sr_fill_rect(c,x-half,y-34+(float)r,half*2,1,r%9<1?0x5a3018u:0x6e3c1fu,1);
 }
 for(int k=-2;k<=2;k++)sr_fill_rect(c,x+(float)k*8-1,y-32,1,30,0x4a2611u,.5f);
 sr_fill_rect(c,x-19,y-25,38,4,0xc48a2eu,1);sr_fill_rect(c,x-18,y-11,36,4,0xc48a2eu,1);
 sr_fill_rect(c,x-19,y-25,38,1,0xf6cc72u,.85f);sr_fill_rect(c,x-18,y-11,36,1,0xf6cc72u,.85f);
 sr_fill_circle(c,x-14,y-23,1.3f,0xfff0b0u,1);sr_fill_circle(c,x+14,y-23,1.3f,0xfff0b0u,1);
 sr_fill_rect(c,x-23,y-40,46,7,0xa8742au,1);
 sr_fill_rect(c,x-23,y-40,46,1,0xffd77au,.9f);sr_fill_rect(c,x-23,y-34,46,1,0x5a3a14u,.8f);
 sr_fill_ellipse(c,x,y-40,19,3,0x24160cu,1);
 /* Stems: chains of dots from the soil to each leaf, then the leaf itself,
  * darker underneath and lit on its upper edge. */
 static const struct { float dx,dy,rx,ry; uint32_t rgb; } leaves[]={
  {-30,-58,13,7,0x2b5f2au},{30,-60,13,7,0x2b5f2au},{-22,-82,12,8,0x377a34u},{24,-84,12,8,0x377a34u},
  {-36,-74,11,6,0x2f6a2du},{36,-76,11,6,0x2f6a2du},{-10,-100,10,9,0x47933fu},{12,-98,10,9,0x47933fu},
  {0,-70,12,9,0x55a84bu},{-14,-60,10,7,0x4a9a42u},{15,-62,10,7,0x4a9a42u},{1,-112,8,8,0x5fb653u}};
 float t=(float)s->flame_tick*.045f;
 for(size_t i=0;i<sizeof leaves/sizeof *leaves;i++){
  float sway=1.7f*sinf(t+(float)i*1.3f)*(-leaves[i].dy/110.f);
  float lx=x+leaves[i].dx+sway,ly=y+leaves[i].dy;
  for(int k=1;k<8;k++){
   float f=(float)k/8.f;
   sr_fill_circle(c,x+(lx-x)*f*.85f,y-40+(ly-(y-40))*f*.85f,1.2f,0x2c5a22u,1);
  }
 }
 for(size_t i=0;i<sizeof leaves/sizeof *leaves;i++){
  float sway=1.7f*sinf(t+(float)i*1.3f)*(-leaves[i].dy/110.f);
  float lx=x+leaves[i].dx+sway,ly=y+leaves[i].dy;
  sr_fill_ellipse(c,lx,ly+1,leaves[i].rx,leaves[i].ry,0x1e4220u,.9f);
  sr_fill_ellipse(c,lx,ly,leaves[i].rx-1,leaves[i].ry-1,leaves[i].rgb,1);
  sr_fill_ellipse(c,lx-leaves[i].rx*.2f,ly-leaves[i].ry*.35f,leaves[i].rx*.55f,leaves[i].ry*.3f,0xb4e07au,.35f);
  sr_fill_rect(c,lx-leaves[i].rx*.7f,ly,leaves[i].rx*1.4f,1,0x9fd06cu,.35f);
 }
}
/* The Game Room's card table: the painted prop when compiled, otherwise a
 * round wooden table with a green felt top and brass rim, a fanned hand and
 * a deck on it, on one pedestal. */
static void desktop_card_table(sr_canvas *c,int cx,int cy,bool lit){
 float x=(float)(ZELL_CARD_TABLE_X-cx),y=(float)(ZELL_CARD_TABLE_FOOT-cy);
 sr_fill_ellipse(c,x+4,y,44,9,0x1a0f08u,.45f);
 if(lit)sr_fill_ellipse(c,x,y-50,70,46,0xffc860u,.12f);
 const zell_art *art=zell_prop_art(ZELL_ART_CARD_TABLE);
 if(art){
  sr_canvas src;sr_canvas_wrap(&src,art->pixels,art->width,art->height);
  sr_blit_scaled(c,&src,(int)x-art->width/2,(int)y-art->height+art->height/28,art->width,art->height,1);
  return;
 }
 /* Pedestal and its foot. */
 sr_fill_ellipse(c,x,y-4,30,7,0x5a3018u,1);sr_fill_ellipse(c,x,y-6,26,5,0x7a4422u,1);
 sr_fill_rect(c,x-8,y-56,16,50,0x6e3c1fu,1);sr_fill_rect(c,x-8,y-56,4,50,0x8e5428u,.8f);
 sr_fill_rect(c,x-11,y-30,22,4,0xc48a2eu,1);sr_fill_rect(c,x-11,y-30,22,1,0xf6cc72u,.85f);
 /* Apron, brass rim and felt. */
 sr_fill_ellipse(c,x,y-58,56,22,0x5a3018u,1);
 sr_fill_ellipse(c,x,y-62,56,22,0xb07a28u,1);
 sr_fill_ellipse(c,x,y-63,53,20,0xe2b45au,.35f);
 sr_fill_ellipse(c,x,y-63,50,18,0x1f5a36u,1);
 sr_fill_ellipse(c,x-10,y-67,30,9,0x2f7a4au,.45f);
 /* The deck, a few cards thick, and a fanned hand. */
 for(int k=0;k<4;k++)sr_fill_rect(c,x+18,y-72-(float)k,14,19,k==3?0xf4efe2u:0xcfc6b0u,1);
 sr_fill_rect(c,x+20,y-73,10,15,0x9c2a2au,1);sr_stroke_rect(c,x+21,y-72,8,13,1,0xe6c27au,.8f);
 for(int k=0;k<5;k++){
  float fx=x-30+(float)k*7,fy=y-70+(float)(k==2?-3:k==1||k==3?-2:0);
  sr_fill_rect(c,fx+1,fy+1,12,17,0x000000u,.25f);
  sr_fill_rect(c,fx,fy,12,17,0xfaf6ea,1);sr_stroke_rect(c,fx,fy,12,17,1,0x8a7a5au,.8f);
  sr_fill_rect(c,fx+2,fy+2,3,4,k%2?0xc0262eu:0x18181cu,1);
 }
}
/* The Game Room's fish tank: the painted tank and fish when compiled,
 * otherwise a glass box of blue water and simple fish. The fish and the
 * bubbles follow the scene clock (zell_fish_at). */
static void desktop_fish_tank(const zell_scene *s,sr_canvas *c,int cx,int cy,bool lit){
 float x=(float)(ZELL_FISH_TANK_X-cx),y=(float)(ZELL_FISH_TANK_FOOT-cy);
 float left=x-(float)ZELL_FISH_TANK_W/2,top=y-(float)ZELL_FISH_TANK_H+(float)(ZELL_FISH_TANK_H/32);
 zell_rect w=zell_fish_water();
 float wx=(float)(w.x-cx),wy=(float)(w.y-cy);
 sr_fill_ellipse(c,x+4,y,70,8,0x1a0f08u,.45f);
 if(lit)sr_fill_ellipse(c,x,y-70,96,60,0x8fe8ffu,.10f);
 const zell_art *tank=zell_prop_art(ZELL_ART_FISHTANK);
 if(tank){
  sr_canvas src;sr_canvas_wrap(&src,tank->pixels,tank->width,tank->height);
  sr_blit_scaled(c,&src,(int)left,(int)top,tank->width,tank->height,1);
 }else{
  /* Stand, glass, water and a sand floor around the swim rect. */
  sr_fill_rect(c,left+14,top+72,ZELL_FISH_TANK_W-28,50,0x5a3018u,1);
  sr_fill_rect(c,left+14,top+72,ZELL_FISH_TANK_W-28,4,0xc48a2eu,1);
  sr_fill_rect(c,left+18,top+10,ZELL_FISH_TANK_W-36,62,0x1d6f8au,1);
  sr_fill_rect(c,left+18,top+10,ZELL_FISH_TANK_W-36,6,0x7fd6e8u,.5f);
  sr_fill_rect(c,left+18,top+62,ZELL_FISH_TANK_W-36,10,0xd8c08au,.9f);
  sr_stroke_rect(c,left+18,top+10,ZELL_FISH_TANK_W-36,62,2,0xbfe8f0u,.8f);
  sr_fill_rect(c,left+14,top+6,ZELL_FISH_TANK_W-28,5,0x6e3c1fu,1);
 }
 unsigned tick=(unsigned)s->flame_tick;
 /* Bubbles rise from three spots in the sand and fade at the top. */
 for(int k=0;k<5;k++){
  float span=(float)w.h,rise=fmodf((float)tick*.35f+(float)k*23.f,span+8.f);
  float bx=wx+(float)(w.w*(1+(k*3)%5))/6.f+1.5f*sinf((float)tick*.08f+(float)k);
  float by=wy+span-rise;
  if(by<wy)continue;
  sr_fill_circle(c,bx,by,k%2?1.2f:1.6f,0xe8fbffu,.55f);
 }
 static const uint32_t body[ZELL_FISH_COUNT]={0xff7a1fu,0x2f6fe0u,0xffd92eu,0x9b4fd8u,0xf2f2e6u,0x2fb8a8u};
 static const uint32_t fin[ZELL_FISH_COUNT]={0xffffffu,0xffe04au,0xf0c020u,0xffd23au,0x202020u,0xff8a3au};
 for(int i=0;i<ZELL_FISH_COUNT;i++){
  zell_fish f=zell_fish_at(i,tick);
  float fx=f.x-(float)cx,fy=f.y-(float)cy;
  const zell_art *a=zell_prop_art(ZELL_ART_FISH+i*2+f.frame);
  if(a){
   sr_canvas src;sr_canvas_wrap(&src,a->pixels,a->width,a->height);
   /* The sprites face right; a negative width mirrors them. */
   /* The sprites face right; a fish swimming left uses its mirror, made once. */
   static uint32_t mirrored[ZELL_FISH_COUNT*2][64*32];static bool made[ZELL_FISH_COUNT*2];
   int id=i*2+f.frame;
   if(!f.right&&a->width<=64&&a->height<=32){
    if(!made[id]){
     for(int yy=0;yy<a->height;yy++)for(int xx=0;xx<a->width;xx++)
      mirrored[id][yy*a->width+xx]=a->pixels[(size_t)yy*(size_t)a->width+(size_t)(a->width-1-xx)];
     made[id]=true;
    }
    sr_canvas_wrap(&src,mirrored[id],a->width,a->height);
   }
   sr_blit_scaled(c,&src,(int)fx,(int)fy,a->width,a->height,1);
   continue;
  }
  /* Stand-in: an oval body, a tail that wiggles, an eye. */
  float cxf=fx+ZELL_FISH_W*.55f,cyf=fy+ZELL_FISH_H*.5f,dir=f.right?1.f:-1.f;
  float tail=cxf-dir*ZELL_FISH_W*.45f,wag=f.frame?1.f:-1.f;
  sr_fill_ellipse(c,tail,cyf+wag,2.5f,3.5f,fin[i],1);
  sr_fill_ellipse(c,cxf,cyf,ZELL_FISH_W*.36f,ZELL_FISH_H*.36f,body[i],1);
  sr_fill_rect(c,cxf-1,cyf-ZELL_FISH_H*.3f,1.5f,ZELL_FISH_H*.6f,fin[i],.8f);
  sr_fill_circle(c,cxf+dir*3.f,cyf-1,.9f,0x101010u,1);
 }
}
/* The pinball machine's backglass lamps and star run an attract chase
 * while Kilix is at it: the four corner lamps in turn, the star breathing. */
static void desktop_pinball_attract(const zell_scene *s,sr_canvas *c,int cx,int cy){
 static const float lamps[4][2]={{1392,315},{1462,318},{1462,386},{1392,372}};
 int lit=(int)((s->flame_tick/10)%4);
 for(int k=0;k<4;k++){
  float x=lamps[k][0]-(float)cx,y=lamps[k][1]-(float)cy,on=k==lit?1.f:k==(lit+3)%4?.45f:.12f;
  sr_fill_circle(c,x,y,11,0xffd27au,.22f*on);
  sr_fill_circle(c,x,y,5,0xfff4c8u,.75f*on);
 }
 float pulse=.5f+.5f*sinf((float)s->flame_tick*.12f);
 sr_fill_circle(c,1428.f-(float)cx,350.f-(float)cy,26,0xffc45au,.10f+.16f*pulse);
 sr_fill_circle(c,1428.f-(float)cx,350.f-(float)cy,9,0xfff6d8u,.25f+.35f*pulse);
}
static bool desktop_npc_shown(const zell_scene *s,const zell_byte *b);
static void desktop_npc(const zell_scene *s,const zell_byte *b,sr_canvas *c,int cx,int cy);
static void desktop_room(const zell_scene *s,sr_canvas *c,int cx,int cy,bool front){
 int near=zell_desktop_near(s);
 /* The plant stands at the wall: behind him unless he is behind it. */
 if(s->room==5&&(s->y<(float)ZELL_PLANT_FOOT)==front)desktop_plant(s,c,cx,cy,near==ZELL_POTTED_PLANT);
 if(s->room==5&&(s->y<(float)ZELL_CARD_TABLE_FOOT)==front)desktop_card_table(c,cx,cy,near==ZELL_CARD_TABLE);
 if(s->room==5&&(s->y<(float)ZELL_FISH_TANK_FOOT)==front)desktop_fish_tank(s,c,cx,cy,near==ZELL_FISH_TANK);
 if(s->room==5&&!front&&near==ZELL_PINBALL_MACHINE&&s->seat_ticks<=0)desktop_pinball_attract(s,c,cx,cy);
 /* The Game Room's cabinets play their games' attract screens. */
 if(!front&&s->room==5){
  static const int cabinets[ZELL_ARCADES]={ZELL_LANDER_ARCADE,ZELL_PUZZLLM_ARCADE,ZELL_TANKS_ARCADE};
  for(int i=0;i<ZELL_ARCADES;i++)desktop_arcade_screen(s,c,cx,cy,i,cabinets[i]);
 }
 /* d3 stands on the Game Room floor: behind Kilix or in front, by their feet. */
 if(desktop_npc_shown(s,&s->d3)&&(s->d3.y>s->y)==front)desktop_npc(s,&s->d3,c,cx,cy);
 /* Floor pass, before Kilix and before anything that stands over him. */
 if(!front)desktop_floor_panels(s,c,cx,cy);
 for(int i=15;i<ZELL_STATIONS;i++){
  if(i==ZELL_ARCADE_SETUP){
   if(!zell_desktop_station_visible(s,i))continue;
   if(!front)desktop_arcade_setup(s,c,cx,cy,i==near);
   if(i!=near||s->seat_ticks>0)continue;
   int x=(int)(zell_stations[i].x*ZELL_WORLD_W)-cx,y=(int)(zell_stations[i].y*ZELL_WORLD_H)-cy;
   if(!front)sr_fill_ellipse(c,(float)x,(float)y,40,6,0x80e5c4u,.65f);
   else {desktop_label(c,x,y+15,"Arcade setup",0xb9f8dbu);desktop_label(c,x,y+40,"Enter: choose games",0xa8f3d5u);}
   continue;
  }
  /* The stool and cabinet are painted in the room. Mark them only when near:
   * the glow on the floor under him, the labels over the furniture. */
  if(i==ZELL_CHESS_STOOL||zell_arcade_game(i)||i==ZELL_BONSAI_COMPUTER||i==ZELL_POOL_TABLE||i==ZELL_POTTED_PLANT||i==ZELL_CARD_TABLE||i==ZELL_FISH_TANK||i==ZELL_PINBALL_MACHINE){
   if(!zell_desktop_station_visible(s,i)||i!=near||s->seat_ticks>0)continue;
   int x=(int)(zell_stations[i].x*ZELL_WORLD_W)-cx,y=(int)(zell_stations[i].y*ZELL_WORLD_H)-cy;
   if(!front)sr_fill_ellipse(c,(float)x,(float)y,40,6,0x80e5c4u,.65f);
   else if(i==ZELL_PINBALL_MACHINE){
    desktop_label(c,1430-cx,236-cy,"Kilix Pinball",0xb9f8dbu);desktop_label(c,1430-cx,260-cy,"Enter: play",0xa8f3d5u);
   }
   else if(i==ZELL_FISH_TANK){
    desktop_label(c,ZELL_FISH_TANK_X-cx,ZELL_FISH_TANK_FOOT-cy-158,"Kilix Fishtank",0xb9f8dbu);desktop_label(c,ZELL_FISH_TANK_X-cx,ZELL_FISH_TANK_FOOT-cy-133,"Enter: look",0xa8f3d5u);
   }
   else if(i==ZELL_CARD_TABLE){
    desktop_label(c,ZELL_CARD_TABLE_X-cx,ZELL_CARD_TABLE_FOOT-cy-140,"Card games",0xb9f8dbu);desktop_label(c,ZELL_CARD_TABLE_X-cx,ZELL_CARD_TABLE_FOOT-cy-115,"Enter: play",0xa8f3d5u);
   }
   else if(i==ZELL_POTTED_PLANT){
    desktop_label(c,ZELL_PLANT_X-cx,ZELL_PLANT_FOOT-cy-158,"Plant Grower",0xb9f8dbu);desktop_label(c,ZELL_PLANT_X-cx,ZELL_PLANT_FOOT-cy-133,"Enter: play",0xa8f3d5u);
   }
   else if(i==ZELL_POOL_TABLE){
    /* Over the table's apron: below his feet is the pinball's front, which
     * stands over him. */
    desktop_label(c,x-40,y-150,"Kilix Billiards",0xb9f8dbu);desktop_label(c,x-40,y-125,"Enter: play",0xa8f3d5u);
   }
   else {
    desktop_label(c,x,y+15,i==ZELL_CHESS_STOOL?"Chess Bash":i==ZELL_BONSAI_COMPUTER?"Bonsai Image":zell_arcade_game(i),0xb9f8dbu);
    desktop_label(c,x,y+40,i==ZELL_CHESS_STOOL?"Enter: hop up and play":i==ZELL_BONSAI_COMPUTER?"Enter: generate images":"Enter: play",0xa8f3d5u);
   }
   continue;
  }
  if(!zell_desktop_station_visible(s,i)||zell_desktop_station_in_front(s,i)!=front)continue;
  if(i==ZELL_COMMAND_COMPUTER){if(!front)desktop_monitor(s,c,ZELL_COMMAND_SHELL,cx,cy);continue;}
  int x=(int)(zell_stations[i].x*ZELL_WORLD_W)-cx,y=(int)(zell_stations[i].y*ZELL_WORLD_H)-cy;
  const zell_cave_hatch *hatch=zell_station_hatch(i);
  if(hatch){desktop_hatch(c,hatch,x,y,i==near);continue;}
  if(i>=ZELL_WORKSHOP_COMPUTER)continue;
  if(i==ZELL_MANA_CONSOLE){desktop_mana_console(s,c,cx,cy);continue;}
  if(i>=46)continue;
  if(i==28)continue;
  if(i>=29){
   zell_actor_pose staff=i<32?zell_desktop_pose(s,i-23):(zell_actor_pose){zell_stations[i].art+(s->flame_tick/20+i)%4,0,0};
   /* Staff are shown as the cave's first six are: a glow and a name only
    * while Kilix stands by them. */
   if(i==near)sr_fill_ellipse(c,(float)x,(float)y,128*.42f,6,0x80e5c4u,.65f);
   sr_fill_ellipse(c,(float)x,(float)y,24,7,0x071719u,.45f);
   desktop_art(c,staff.art,x+staff.offset_x,y+staff.offset_y,128);
   /* The Key Master's lines go in the strip under the AGENTS panel, right
    * aligned (see ZELL_KEY_MASTER_LABEL_RIGHT): above his head they would
    * cover that panel, and under his feet the status bar. */
   if(i==31){
    if(i==near){
     int right=ZELL_KEY_MASTER_LABEL_RIGHT-cx,top=ZELL_KEY_MASTER_LABEL_TOP-cy;
     int name_w=sr_text_width_in(SR_FONT_FIXED_8X16,zell_stations[i].name,1),hint_w=sr_text_width_in(SR_FONT_FIXED_8X16,ZELL_KEY_MASTER_HINT,1);
     desktop_label(c,right-6-name_w/2,top+3,zell_stations[i].name,0xb9f8dbu);
     desktop_label(c,right-6-hint_w/2,top+28,ZELL_KEY_MASTER_HINT,0xa8f3d5u);
    }
    continue;
   }
   if(i==near&&(i==29||i==30)){
    desktop_label(c,x,y-161,zell_stations[i].name,0xb9f8dbu);
    desktop_label(c,x,y-138,i==29?"Enter: projects and Git":"Enter: coding fleets",0xa8f3d5u);
    continue;
   }
   if(i==near)desktop_label(c,x,y+15,zell_stations[i].name,0xb9f8dbu);
   if(i==near)desktop_label(c,x,y+40,i==29?"Enter: projects and Git":i==30?"Enter: coding fleets":"Enter: tasks",0xa8f3d5u);
   continue;
  }
  if(s->room==1){desktop_monitor(s,c,i-15,cx,cy);continue;}
  int bin=i-20,percent=s->disk_used[bin];
  uint32_t color=percent<0?0x7b8990u:percent>=90?0xe18c70u:percent>=75?0xd6b867u:0x6cc9b7u;
  desktop_art(c,ZELL_ART_BIN,x,y,164);
  /* The generated bin's dark front window remains a live capacity gauge. */
  int width=70,top=y-94,height=28;
  sr_fill_rect(c,(float)(x-width/2),(float)top,(float)width,(float)height,0x071318u,1);
  if(percent>0)sr_fill_rect(c,(float)(x-width/2),(float)top,(float)(width*percent)/100,(float)height,color,.7f);
  char value[24];if(percent<0)snprintf(value,sizeof value,"?");else snprintf(value,sizeof value,"%d%%",percent);
  sr_text(c,(float)(x-sr_text_width_in(SR_FONT_FIXED_8X16,value,1)/2),(float)(top+6),value,0xf3eee0u,1,1);
  if(i==near)sr_stroke_rect(c,(float)(x-70),(float)(y-164),140,166,2,0x96ead0u,1);
  char label[28];snprintf(label,sizeof label,"%.27s",s->disk_labels[bin]);desktop_label(c,x,y+16,label,color);
  if(i==near)desktop_label(c,x,y+40,"Enter: dig through drive",0xa8f3d5u);
 }
 if(!front&&s->room==2&&s->disk_count==0)desktop_label(c,ZELL_WORLD_W/2-cx,ZELL_WORLD_H/2-cy,s->disks_ready?"No eligible mounted disks found":"Reading mounted drives...",0xc9d8d2u);
}
static void desktop_vitals(const zell_scene *s,sr_canvas *c){
 int span=c->w-24;if(span>420)span=420;int width=(span-16)/3;
 if(width<32)return;
 int values[3]={s->hp,s->mana,s->stamina};const char *names[3]={"HEALTH","MANA","STAMINA"};
 uint32_t colors[3]={0xde8a79u,0x8ea6efu,0x87c5a4u};
 for(int i=0;i<3;i++){
  int x=12+i*(width+8);char label[40];
  if(values[i]<0)snprintf(label,sizeof label,"%s ?",names[i]);else snprintf(label,sizeof label,"%s %d%s",width<110?(i==0?"HP":i==1?"MP":"FT"):names[i],values[i],i==1&&s->mana_age>=3600?"*":"%");
  sr_fill_rect(c,(float)x,ZELL_ROOM_VITALS_Y,(float)width,ZELL_ROOM_VITALS_H,0x0c1921u,.95f);
  sr_text(c,(float)(x+4),ZELL_ROOM_VITALS_Y+3,label,colors[i],1,1);
  sr_fill_rect(c,(float)(x+4),ZELL_ROOM_VITALS_Y+25,(float)(width-8),7,0x263940u,1);
  if(values[i]>0)sr_fill_rect(c,(float)(x+4),ZELL_ROOM_VITALS_Y+25,(float)(width-8)*(float)values[i]/100,7,colors[i],1);
 }
 if(s->hp>=0&&s->hp<100&&s->room==0&&s->mode==ZELL_MODE_WALK)sr_text(c,12,83,s->restart_needed?"Restart needed: visit Gatekeeper":s->dirty_files>0?"Health low: hover bar for details":"Admin: OS update due",0xe5ad87u,1,1);
 if(s->mouse_valid&&s->mouse_x>=12&&s->mouse_x<12+width&&s->mouse_y>=ZELL_ROOM_VITALS_Y&&s->mouse_y<ZELL_ROOM_HUD_BOTTOM){
  char tip[600];
  char os[240],git[200];
  if(s->update_age_days<0)snprintf(os,sizeof os,"OS upgrade history is unknown; no age penalty is assumed.");
  else if(s->os_health>=100)snprintf(os,sizeof os,"OS health is full: upgraded less than 24 hours ago.");
  else snprintf(os,sizeof os,"OS upgrade was %d full days ago: OS health %d%%. Age costs 10 points/day from day two, floor 10%%.",s->update_age_days,s->os_health);
  if(s->dirty_files>0)snprintf(git,sizeof git,"%d dirty files in watched Git projects: minus %d points (combined floor 1%%). Visit Git Wizard downstairs.",s->dirty_files,s->dirty_files);
  else if(s->dirty_files<0)snprintf(git,sizeof git,"Some watched repositories are unavailable. Open Git Wizard for errors and known penalties.");
  else snprintf(git,sizeof git,"No known dirty-file penalty. Register watches with Git Wizard in Command Center.");
  snprintf(tip,sizeof tip,"%s %s %s Movement speed: %.0f%%.",os,git,s->restart_needed?"Restart needed: Gatekeeper shows installed kernel/driver changes.":"Administrator > Update OS restores OS health.",100*zell_desktop_speed_factor(s));
  int tw=c->w-32;if(tw>430)tw=430;int lines=wrap_count(tip,tw-24),height=lines*18+24;
  sr_fill_rect(c,12,105,(float)tw,(float)height,0x10232cu,.98f);sr_stroke_rect(c,12,105,(float)tw,(float)height,1,0xd6ba87u,1);
  draw_wrapped(c,24,117,tw-24,tip,0xf0e5cdu,0,lines);
 }
}
static void desktop_weather(const zell_scene *s,sr_canvas *c,int cx,int cy){
 if(s->room!=0||!s->weather_state)return;
 int x=157-cx,y=244-cy;
 int art=s->weather_icon>=0&&s->weather_icon<8?s->weather_icon:7;
 sr_fill_ellipse(c,(float)x,(float)(y-40),54,39,0x133a43u,.35f);
 desktop_art(c,ZELL_ART_WEATHER+art,x,y,s->weather_state==1?88:64);
 char label[96];
 if(s->weather_state==1)snprintf(label,sizeof label,"%s / %s",s->weather_temperature,s->weather_condition);
 else snprintf(label,sizeof label,"%s",s->weather_condition);
 desktop_label(c,x,y+6,label,0xffe7a6u);
}
static void desktop_cave_station(const zell_scene *s,sr_canvas *c,int cx,int cy,int i,int near,int height){
  const zell_station *p=&zell_stations[i];int x=(int)(p->x*(float)ZELL_WORLD_W)-cx,y=(int)(p->y*(float)ZELL_WORLD_H)-cy;
  const zell_cave_hatch *hatch=zell_station_hatch(i);
  if(hatch){desktop_hatch(c,hatch,x,y,i==near);return;}
  if(i>=ZELL_WORKSHOP_COMPUTER)return;
  int h=(i<6||(i>=32&&i<42))?height:height*3/4;
  if(i==12){x+=ZELL_SWITCH_WALL_DX;y+=ZELL_SWITCH_WALL_DY;}
  /* A floor glow under a wall fitting would hang in the air; its label marks it. */
  if(i==near&&i!=12){sr_fill_ellipse(c,(float)x,(float)y, (float)h*.42f,6,0x80e5c4u,.65f);}
  if(i<6){zell_actor_pose pose=zell_desktop_pose(s,i);sr_fill_ellipse(c,(float)x,(float)y,23,7,0x071719u,.45f);desktop_art(c,pose.art,x+pose.offset_x,y+pose.offset_y,h);}
  /* The later staff stand as the first six do: a shadow, and no name until
   * Kilix is beside them, when the last line here gives it. */
  if(i>=32&&i<42){sr_fill_ellipse(c,(float)x,(float)y,23,7,0x071719u,.45f);desktop_art(c,p->art+(s->flame_tick/20+i)%4,x,y,h);}
  /* The lever hangs on the east wall beside the shell desk, mirrored to face
   * the room. Its interaction point stays on the reachable floor edge. */
  if(i==12){desktop_art_mirrored(c,ZELL_ART_SWITCH,x,y+22,62);if(i!=near)desktop_label(c,x,y+28,"N-SHELL",0x91e9d8u);}
  if(i==6||i==7)desktop_label(c,x,y+8,i==6?"TUI":"SHELL",0x91e9d8u);
  if(i==near)desktop_label(c,x,y+(i==12?28:8),p->name,0xb9f8dbu);
}
/* Byte stands on the floor like the staff. Shadow, then his frame. */
static bool desktop_npc_shown(const zell_scene *s,const zell_byte *b){
 return b->active&&s->room==(b->def?b->def->room:zell_byte_def.room);
}
static bool desktop_byte_shown(const zell_scene *s){return desktop_npc_shown(s,&s->byte);}
static void desktop_npc(const zell_scene *s,const zell_byte *b,sr_canvas *c,int cx,int cy){
 int x=(int)b->x-cx,y=(int)b->y-cy;
 sr_fill_ellipse(c,(float)x,(float)y,20,6,0x071719u,.45f);
 desktop_art(c,zell_byte_art(b,s->flame_tick),x,y,112);
}
static void desktop_byte(const zell_scene *s,sr_canvas *c,int cx,int cy){desktop_npc(s,&s->byte,c,cx,cy);}
/* One pass of the cave. Standing staff are ordered against Byte by their
 * feet; floor and wall fittings always go under him. Byte himself is in the
 * front pass when his feet are nearer the viewer than Kilix's. */
static void desktop_cave(const zell_scene *s,sr_canvas *c,int cx,int cy,bool front){
 int near=zell_desktop_near(s);int height=112;
 if(s->room!=0)return;
 bool byte_here=desktop_byte_shown(s)&&(s->byte.y>s->y)==front;
 float by=s->byte.y;
 for(int i=0;i<ZELL_STATIONS;i++){
  if(!zell_desktop_station_visible(s,i)||zell_desktop_station_in_front(s,i)!=front)continue;
  bool stands=i<6||(i>=32&&i<=41);
  if(byte_here&&stands&&zell_stations[i].y*(float)ZELL_WORLD_H>by)continue;
  desktop_cave_station(s,c,cx,cy,i,near,height);
 }
 if(!byte_here)return;
 desktop_byte(s,c,cx,cy);
 for(int i=0;i<ZELL_STATIONS;i++){
  if(!zell_desktop_station_visible(s,i)||zell_desktop_station_in_front(s,i)!=front)continue;
  bool stands=i<6||(i>=32&&i<=41);
  if(stands&&zell_stations[i].y*(float)ZELL_WORLD_H>by)desktop_cave_station(s,c,cx,cy,i,near,height);
 }
}
/* Byte's speech bubble, wrapped, above his head. It stays inside the part
 * of the world the camera shows between the HUD and the status strip, and
 * flips under his feet when there is no room above. */
static void desktop_byte_bubble(const zell_scene *s,const zell_byte *b,sr_canvas *c,int cx,int cy){
 if(!desktop_npc_shown(s,b)||!b->speech[0])return;
 int portrait=b==&s->d3?ZELL_PORTRAIT_D3:ZELL_PORTRAIT_BYTE,face=ZELL_PORTRAIT_BUBBLE+8;
 float vx0,vy0,vx1,vy1;
 zell_screen_to_world(s,0.f,(float)ZELL_ROOM_HUD_BOTTOM,&vx0,&vy0);
 zell_screen_to_world(s,(float)s->width,(float)(s->height-ZELL_ROOM_STATUS_STRIP),&vx1,&vy1);
 vx0-=(float)cx;vx1-=(float)cx;vy0-=(float)cy;vy1-=(float)cy;
 if(vx0<0)vx0=0;
 if(vy0<0)vy0=0;
 if(vx1>(float)c->w)vx1=(float)c->w;
 if(vy1>(float)c->h)vy1=(float)c->h;
 int span=208;
 if(vx1-vx0-24.f-(float)face<(float)span)span=(int)(vx1-vx0)-24-face;
 /* A cramped view keeps the text and drops the face. */
 if(span<48){face=0;span=208;if(vx1-vx0-24<(float)span)span=(int)(vx1-vx0)-24;}
 if(span<48)return;
 char lines[8][96];int rows=0,widest=0;
 const char *cursor=b->speech;
 while(rows<8&&pull_line(&cursor,span,lines[rows],(int)sizeof lines[rows])>=0){
  int w=sr_text_width_in(SR_FONT_FIXED_8X16,lines[rows],1);
  if(w>widest)widest=w;
  rows++;
 }
 if(!rows)return;
 if(cursor&&*cursor&&rows==8){size_t n=strlen(lines[7]);if(n>3)memcpy(lines[7]+n-3,"...",3);}
 int line_h=sr_font_height(SR_FONT_FIXED_8X16)+2;
 int bw=widest+16+face,bh=rows*line_h+10;
 if(face&&bh<ZELL_PORTRAIT_BUBBLE+10)bh=ZELL_PORTRAIT_BUBBLE+10;
 int hx=(int)b->x-cx,foot=(int)b->y-cy,head=foot-112;
 int bx=hx-bw/2,by=head-12-bh;bool below=false;
 if((float)by<vy0){by=foot+12;below=true;}
 if((float)(by+bh)>vy1)by=(int)vy1-bh;
 if((float)by<vy0)by=(int)vy0;
 if((float)bx<vx0+4)bx=(int)vx0+4;
 if((float)(bx+bw)>vx1-4)bx=(int)vx1-4-bw;
 int tail=hx<bx+12?bx+12:hx>bx+bw-12?bx+bw-12:hx;
 sr_fill_rect(c,(float)bx,(float)by,(float)bw,(float)bh,0xf6f1e3u,.96f);
 sr_stroke_rect(c,(float)bx,(float)by,(float)bw,(float)bh,2,0x1d2a30u,1);
 if(below)sr_fill_rect(c,(float)(tail-4),(float)(by-6),8,6,0xf6f1e3u,.96f);
 else sr_fill_rect(c,(float)(tail-4),(float)(by+bh),8,6,0xf6f1e3u,.96f);
 if(face){
  const zell_art *a=zell_art_get(ZELL_ART_PORTRAIT+portrait);
  if(a){sr_canvas src;sr_canvas_wrap(&src,a->pixels,a->width,a->height);sr_blit_scaled(c,&src,bx+5,by+5,ZELL_PORTRAIT_BUBBLE,ZELL_PORTRAIT_BUBBLE,1.0f);}
  sr_stroke_rect(c,(float)(bx+4),(float)(by+4),(float)(ZELL_PORTRAIT_BUBBLE+2),(float)(ZELL_PORTRAIT_BUBBLE+2),1,0xa07c3au,1);
 }
 for(int r=0;r<rows;r++)sr_text(c,(float)(bx+8+face),(float)(by+5+r*line_h),lines[r],0x1d2a30u,1,1);
}
static int desktop_view_identity(const zell_scene *s){
 float x,y;
 if(s->room_view.scale!=1.f)return 0;
 zell_world_to_screen(s,0.f,0.f,&x,&y);
 return x==0.f&&y==0.f;
}
/* Copy one world-pixel room through the fitted view. HUD is drawn later. */
static void desktop_present_room(const zell_scene *s,sr_canvas *dst,const sr_canvas *world){
 sr_clear(dst,0x081319u);
 if(!world->px)return;
 if(desktop_view_identity(s)&&dst->w==world->w&&dst->h==world->h){
  memcpy(dst->px,world->px,(size_t)dst->w*(size_t)dst->h*4u);
  return;
 }
 for(int sy=0;sy<dst->h;sy++)for(int sx=0;sx<dst->w;sx++){
  float wx,wy;int ix,iy;
  zell_screen_to_world(s,(float)sx,(float)sy,&wx,&wy);
  ix=(int)floorf(wx);iy=(int)floorf(wy);
  if(ix<0||iy<0||ix>=world->w||iy>=world->h)continue;
  dst->px[(size_t)sy*(size_t)dst->w+(size_t)sx]=world->px[(size_t)iy*(size_t)world->w+(size_t)ix];
 }
}
/* Right side of the bottom strip. Hints stay on the left. Elapsed time, not frames. */
static void zell_notice_show(const zell_scene *s,sr_canvas *c,const char *hint){
 char line[160];
 int hint_w,left,right,room,width;
 size_t len;
 if(!s->notice_text[0]||s->notice_until_ms<=zell_notice_clock_ms())return;
 hint_w=hint&&hint[0]?sr_text_width_in(SR_FONT_FIXED_8X16,hint,1):0;
 if(hint_w<0)hint_w=0;
 left=12+hint_w+16;
 right=c->w-12;
 if(right-left<8)return;
 room=right-left;
 len=strlen(s->notice_text);
 if(len>159)len=159;
 memcpy(line,s->notice_text,len);
 line[len]=0;
 while(len>0&&sr_text_width_in(SR_FONT_FIXED_8X16,line,1)>room){
  len--;
  line[len]=0;
  if(len>=3)memcpy(line+len-3,"...",3);
 }
 if(!line[0])return;
 width=sr_text_width_in(SR_FONT_FIXED_8X16,line,1);
 if(width<1||width>room)return;
 sr_text(c,(float)(right-width),(float)(c->h-22),line,0xe9d49fu,1,1);
}
/* Stretch only the straight rails of the original controller bezel. The
 * corner plates and the turquoise crest keep their shape at wall scale. */
static void desktop_command_surround(sr_canvas *background){
 const zell_art *art=zell_art_get(ZELL_ART_MONITOR_CONTROLLER);
 if(!art)return;
 zell_rect wall=zell_command_wall_bounds(),upper,lower,body;
 zell_command_term_layout(1,&upper,&body);
 zell_command_term_layout(3,&lower,&body);
 int mid=wall.x+wall.w/2,right=wall.x+wall.w,bottom=wall.y+wall.h;
 const int sx[]={46,128,302,466,640,723},sy[]={260,325,692,737};
 const int dx[]={wall.x,wall.x+36,mid-36,mid+36,right-36,right};
 const int dy[]={wall.y,upper.y,lower.y+lower.h,bottom};
 for(int row=0;row<3;row++)for(int col=0;col<5;col++){
  if(row==1&&col>0&&col<4)continue;
  sr_canvas strip;
  if(!sr_canvas_init(&strip,sx[col+1]-sx[col],sy[row+1]-sy[row]))return;
  for(int y=0;y<strip.h;y++)
   memcpy(strip.px+(size_t)y*(size_t)strip.w,art->pixels+(size_t)(sy[row]+y)*(size_t)art->width+(size_t)sx[col],(size_t)strip.w*sizeof *strip.px);
  sr_blit_scaled(background,&strip,dx[col],dy[row],dx[col+1]-dx[col],dy[row+1]-dy[row],1);
  sr_canvas_free(&strip);
 }
}
/* The Meditation room's Bonsai computer, drawn at its compiled size. */
static void desktop_bonsai_computer(sr_canvas *c,int cx,int cy){
 const zell_art *a=zell_art_get(ZELL_ART_BONSAI_COMPUTER);
 if(a)desktop_art(c,ZELL_ART_BONSAI_COMPUTER,ZELL_BONSAI_DESK_X-cx,ZELL_BONSAI_DESK_FOOT-cy,a->height);
}
static void desktop_world_layer(const zell_scene *s,sr_canvas *c,int cx,int cy){
 static sr_canvas backgrounds[9];
 int room=s->room>=0&&s->room<9?s->room:0;
 sr_canvas *background=&backgrounds[room];
 const zell_art *a=zell_art_get(desktop_room_background(room));
 if(!background->px&&a&&sr_canvas_init(background,ZELL_WORLD_W,ZELL_WORLD_H)){
  sr_canvas src;sr_canvas_wrap(&src,a->pixels,a->width,a->height);
  sr_blit_scaled(background,&src,0,0,ZELL_WORLD_W,ZELL_WORLD_H,1);
  if(room==1)desktop_command_surround(background);
 }
 sr_clear(c,0x081319u);
 if(background->px){for(int y=0;y<c->h&&y+cy<ZELL_WORLD_H;y++){int w=c->w;if(w+cx>ZELL_WORLD_W)w=ZELL_WORLD_W-cx;memcpy(c->px+(size_t)y*(size_t)c->w,background->px+(size_t)(y+cy)*ZELL_WORLD_W+(size_t)cx,(size_t)w*4);}}
 if(s->room)desktop_room(s,c,cx,cy,false);
 desktop_weather(s,c,cx,cy);
 desktop_cave(s,c,cx,cy,false);
 if(s->room==0){
  bool enabled[3]={s->voice_on,s->dictation_on,!s->music_muted};
  const char *names[3]={"VOICE","DICTATE","MUSIC"};
  for(int i=0;i<3;i++){
   int x=98+21*i-cx,y=349-cy;
   float mwx,mwy;int mx=s->mouse_x,my=s->mouse_y;
   if(s->mouse_valid){zell_screen_to_world(s,(float)s->mouse_x,(float)s->mouse_y,&mwx,&mwy);mx=(int)floorf(mwx)-cx;my=(int)floorf(mwy)-cy;}
   sr_fill_circle(c,(float)x,(float)y,5,enabled[i]?0x85f7b2u:0x775446u,1);
   if(s->mouse_valid&&mx>=x-10&&mx<x+11&&my>=298-cy&&my<375-cy){
    char label[64];snprintf(label,sizeof label,"%s / %s",names[i],i==2?(s->music_muted?"PAUSED":s->dj_active?"DJ":"ON"):(enabled[i]?"ON":"OFF"));desktop_label(c,120-cx,386-cy,label,0xe9d49fu);
   }
  }
 }
 int front=desktop_room_foreground(s->room);
 bool by_depth=front>=0&&zell_desktop_foreground_by_depth(s->room);
 bool front_hides=front>=0&&!by_depth&&zell_desktop_foreground_in_front(s);
 /* The whole layer goes under him; its deeper pixels come back over him. */
 if(front>=0&&!front_hides)desktop_registered_front(c,front,cx,cy);
 /* The desk stands in front of the right bench. He is nearer than it, or it
  * goes over him; zell_desktop_foreground_in_front keeps the bench under it. */
 bool desk_under=s->room==7&&s->y>=(float)ZELL_BONSAI_DESK_FOOT;
 if(desk_under)desktop_bonsai_computer(c,cx,cy);
 if(s->mode==ZELL_MODE_WALK&&s->running){
  float px=s->x-(float)cx,py=s->y-(float)cy;
   float dx=s->direction==2?-1.0f:s->direction==3?1.0f:0;
   float dy=s->direction==1?-1.0f:s->direction==0?1.0f:0;
   for(int dust=0;dust<3;dust++){
    float age=(float)((s->flame_tick+4*dust)%12),back=8+age*2;
    sr_fill_ellipse(c,px-dx*back+(dy!=0?(float)(dust-1)*5:0),py-dy*back-2,2+age*.3f,1+age*.15f,0xd6c5a2u,(12-age)/24);
   }
 }
 zell_actor_pose pose=zell_desktop_pose(s,-1);
 int seat_dy=zell_seat_draw_dy(s);
 float shadow=1.f;
 if(s->seat_ticks>0&&s->seat_ticks<ZELL_SEAT_HOP_TICKS){
  int lift=zell_seat_lift(s->seat_ticks);
  if(lift>0)shadow=1.f-0.55f*(float)lift/(float)ZELL_SEAT_LIFT_PEAK;
 }
 /* The shadow stays on the floor line and shrinks as the hop lifts him. */
 sr_fill_ellipse(c,s->x-(float)cx,s->y-(float)cy,ZELL_FOOT_RADIUS_X*shadow,ZELL_FOOT_RADIUS_Y*shadow,0x071719u,.45f);
 desktop_art(c,pose.art,(int)s->x-cx+pose.offset_x,(int)s->y-cy+pose.offset_y+seat_dy,ZELL_KILIX_DRAW_HEIGHT);
 if(s->room==4&&s->seated&&s->seat_ticks==ZELL_SEAT_HOP_TICKS)desktop_stool_front(c,cx,cy);
 if(s->room==5&&s->seated&&s->seat_ticks==ZELL_SEAT_HOP_TICKS)desktop_chess_stool_front(c,cx,cy);
 if(front_hides)desktop_registered_front(c,front,cx,cy);
 else if(by_depth&&s->seat_ticks==0)desktop_front_over(s,c,front,cx,cy);
 if(s->room==7&&!desk_under)desktop_bonsai_computer(c,cx,cy);
 if(s->room)desktop_room(s,c,cx,cy,true);else desktop_cave(s,c,cx,cy,true);
 desktop_byte_bubble(s,&s->byte,c,cx,cy);
 desktop_byte_bubble(s,&s->d3,c,cx,cy);
 if(s->debug_blocks[0].enabled){
  int blocks=zell_desktop_block_count(s);
  for(int i=0;i<blocks;i++){
   float x0,y0,x1,y1;
   zell_desktop_block_rect(s,i,&x0,&y0,&x1,&y1);
   sr_stroke_rect(c,x0-(float)cx,y0-(float)cy,x1-x0,y1-y0,2.f,0xff3040u,1.f);
  }
 }
}
static void desktop_chrome(const zell_scene *s,sr_canvas *c,int cx,int cy){
 int near=zell_desktop_near(s);
 (void)cx;(void)cy;
 /* The wall screens and theater use the full space below the vitals. */
 if(c->w>=500&&s->mode==ZELL_MODE_WALK&&s->room!=6&&s->room!=1){
  int mx=c->w-140,my=42;sr_fill_rect(c,(float)mx,(float)my,128,88,0x0c1921u,.9f);
  sr_stroke_rect(c,(float)mx,(float)my,128,88,1,0x4b7777u,1);
  for(int i=0;i<ZELL_STATIONS;i++){
   if(!zell_desktop_station_visible(s,i))continue;
   if(i>=ZELL_WORKSHOP_COMPUTER&&i!=ZELL_COMMAND_COMPUTER&&!zell_station_hatch(i))continue;
   sr_fill_circle(c,(float)(mx+4)+zell_stations[i].x*120,(float)(my+4)+zell_stations[i].y*80,2,0xd9ba79u,1);
  }
  {
   float x0,y0,x1,y1;
   zell_screen_to_world(s,0.f,0.f,&x0,&y0);
   zell_screen_to_world(s,(float)c->w,(float)c->h,&x1,&y1);
   sr_stroke_rect(c,(float)(mx+4)+(x0/(float)ZELL_WORLD_W)*120,(float)(my+4)+(y0/(float)ZELL_WORLD_H)*80,((x1-x0)/(float)ZELL_WORLD_W)*120,((y1-y0)/(float)ZELL_WORLD_H)*80,1,0x407b85u,1);
  }
  sr_fill_circle(c,(float)(mx+4)+s->x/ZELL_WORLD_W*120,(float)(my+4)+s->y/ZELL_WORLD_H*80,3,0x8af8d4u,1);
 }
 sr_fill_rect(c,0,0,(float)c->w,30,0x0c1921u,.97f);
 sr_text(c,12,7,desktop_room_title(s->room),0xf0d69bu,1,1);
 if(s->dictation_on)desktop_label(c,c->w/2,82,"Listening / click dictation to finish",0xb7f3d5u);
 char status[100];time_t now=time(NULL);struct tm local;localtime_r(&now,&local);
 snprintf(status,sizeof status,"%02d:%02d  %d fps",local.tm_hour,local.tm_min,s->frame_rate);
 int sw=sr_text_width_in(SR_FONT_FIXED_8X16,status,1);sr_text(c,(float)(c->w-sw-12),7,status,0xa6d9ccu,1,1);
 sr_fill_rect(c,0,(float)(c->h-ZELL_ROOM_STATUS_STRIP),(float)c->w,ZELL_ROOM_STATUS_STRIP,0x0c1921u,.97f);
 const char *hint=s->mode==ZELL_MODE_WALK&&s->running?"Running | Release Shift to walk":s->mode==ZELL_MODE_SERVICE?"Station window | Esc back":s->mode==ZELL_MODE_BYTE?(s->d3.talk!=ZELL_BYTE_TALK_NONE?"Talking to d3 | Esc back":"Talking to Byte | Esc back"):zell_byte_in_reach(s)?"Enter talk to Byte | Tab stations":zell_d3_in_reach(s)?"Enter talk to d3 | Tab stations":near>=0?"Enter interact | Tab stations":c->w<500?"WASD | Shift run | Tab":"WASD walk | Hold Shift run | Tab stations";
 if(s->room==1&&s->mode==ZELL_MODE_WALK){
  if(s->command_focus)hint="F6 next shell | Alt+Esc walk";
  else if(near<0)hint="Click a shell or F6 | WASD walk | Tab stations";
 }
 if(s->room==5&&s->seated&&s->mode==ZELL_MODE_WALK)hint="Enter play Chess Bash | WASD hop down";
 sr_text(c,12,(float)(c->h-22),hint,0xc7d8dau,1,1);
 /* L8 calls zell_notice_show. */
 zell_notice_show(s,c,hint);
 desktop_vitals(s,c);
}
static void desktop_panes_button(sr_canvas *c,zell_rect r,const char *label,uint32_t fill,uint32_t edge,uint32_t ink){
 sr_fill_rect(c,(float)r.x,(float)r.y,(float)r.w,(float)r.h,fill,1);
 sr_stroke_rect(c,(float)r.x,(float)r.y,(float)r.w,(float)r.h,1,edge,1);
 int tw=sr_text_width_in(SR_FONT_FIXED_8X16,label,1);
 sr_text(c,(float)(r.x+(r.w-tw)/2),(float)(r.y+(r.h-16)/2),label,ink,1,1);
}
/* The Hotkeys window, over the panes below the walkway: the keys in a
 * column, what they do beside them, each cut to fit; on a Zell too short
 * for them all, the lines from its top and a line saying there are more. */
static void desktop_panes_hotkeys(sr_canvas *c){
 int line_h=ZELL_PANES_HOTKEYS_LINE_H,keys_w=27*8,w=c->w-32<820?c->w-32:820;
 int fit=zell_panes_hotkeys_fit(c->h),top=zell_panes_hotkeys_top(c->h),more=fit<zell_panes_hotkeys_lines;
 int h=(fit+more)*line_h+ZELL_PANES_HOTKEYS_EDGES;
 if(w<120||h>c->h-ZELL_PANES_WALK_H-8)return;
 int x=(c->w-w)/2,y=ZELL_PANES_WALK_H+8;
 sr_fill_rect(c,0,(float)ZELL_PANES_WALK_H,(float)c->w,(float)(c->h-ZELL_PANES_WALK_H),0x05090cu,.55f);
 sr_fill_rect(c,(float)x,(float)y,(float)w,(float)h,0x101b24u,.97f);
 sr_stroke_rect(c,(float)x,(float)y,(float)w,(float)h,2,0xd9ba79u,1);
 desktop_text(c,x+14,y+8,"Hotkeys",0xd9ba79u,w-28);
 desktop_text(c,x+w-14-15*8,y+8,"Esc closes",0x9fb4c0u,15*8);
 int row=y+34;
 if(more){
  char note[96];
  snprintf(note,sizeof note,"Up / Down or the wheel for more: lines %d-%d of %d",top+1,top+fit,zell_panes_hotkeys_lines);
  desktop_text(c,x+14,y+34+fit*line_h,note,0xd9ba79u,w-28);
 }
 for(int i=top;i<top+fit&&i<zell_panes_hotkeys_lines;i++,row+=line_h){
  const char *text=zell_panes_hotkeys_text[i],*bar=strchr(text,'|');
  if(text[0]=='#'){desktop_text(c,x+14,row,text+1,0x9ff0c8u,w-28);continue;}
  if(!bar){desktop_text(c,x+14,row,text,0x9fb4c0u,w-28);continue;}
  char keys[64];size_t n=(size_t)(bar-text)<sizeof keys-1?(size_t)(bar-text):sizeof keys-1;
  memcpy(keys,text,n);keys[n]=0;
  if(w>keys_w+120){
   desktop_text(c,x+22,row,keys,0xffffffu,keys_w-12);
   desktop_text(c,x+22+keys_w,row,bar+1,0xd6e4ecu,w-36-keys_w);
  }else desktop_text(c,x+14,row,n?keys:bar+1,n?0xffffffu:0xd6e4ecu,w-28);
 }
}
/* A pane room is the walkway, the panes' title bars and their cells, edge
 * to edge: no HUD, no status strip, no border. The thin green line at the
 * walkway's end is the way back. */
static void desktop_panes_room(const zell_scene *s,sr_canvas *c){
 int w=0,h=0,count=zell_panes_count(s->room),focus=zell_panes_focus(s->room),zoom=zell_panes_zoom(s->room);
 bool typing=zell_panes_keys_to_pane();
 const uint32_t *pixels=zell_panes_frame(s->room,&w,&h);
 sr_clear(c,0x0b1218u);
 /* The walkway: a stone back wall with the buttons on it, then planks. Its
  * edge is lit while Kilix has the keys. */
 sr_fill_rect(c,0,0,(float)c->w,34,0x16222bu,1);
 for(int x=0;x<c->w;x+=48)sr_fill_rect(c,(float)x,(float)((x/48)%2?0:17),1,17,0x0f181eu,1);
 sr_fill_rect(c,0,17,(float)c->w,1,0x0f181eu,1);
 sr_fill_rect(c,0,34,(float)c->w,(float)(ZELL_PANES_WALK_H-36),0x26343cu,1);
 for(int x=0;x<c->w;x+=32)sr_fill_rect(c,(float)x,34,1,(float)(ZELL_PANES_WALK_H-36),0x1b272eu,1);
 sr_fill_rect(c,0,(float)(ZELL_PANES_WALK_H-2),(float)c->w,2,typing?0x2a3a44u:0xd9ba79u,1);
 /* What Enter would press where Kilix stands is lit, and only that. */
 int aim_index,aim_which,aim=zell_panes_aim(s,&aim_index,&aim_which);
 for(int index=0;index<count;index++){
  zell_rect bar;zell_panes_chrome_rect(s,index,&bar);
  if(!bar.w)continue;
  for(int agent=0;agent<zell_panes_agent_count();agent++){
   zell_rect b;zell_panes_button_rect(s,index,agent,&b);
   if(!b.w)break;
   bool under=aim==ZELL_PANES_AIM_AGENT&&aim_index==index&&aim_which==agent;
   desktop_panes_button(c,b,zell_panes_agent_label(agent),under?0x2f5a4cu:0x1f3444u,under?0x9ff0c8u:0x5f8faeu,0xe8f2f6u);
  }
  zell_rect pad;zell_panes_pad_rect(s,index,&pad);
  if(pad.w){
   bool under=aim==ZELL_PANES_AIM_PAD&&aim_index==index;
   desktop_panes_button(c,pad,"Type",under?0x5a4a24u:0x1b2a33u,under?0xd9ba79u:0x4f6a7au,under?0xffffffu:0xb9c8d0u);
  }
  /* The title bar: brightest on the pane that has the keys; edged in gold
   * on the pane Enter would give them to. */
  bool focused=index==focus,keys=focused&&typing;
  sr_fill_rect(c,(float)bar.x,(float)bar.y,(float)bar.w,(float)bar.h,keys?0x2f5878u:focused?0x23394bu:0x18242eu,1);
  if(keys)sr_fill_rect(c,(float)bar.x,(float)bar.y,3,(float)bar.h,0xd9ba79u,1);
  if((aim==ZELL_PANES_AIM_PANE||aim==ZELL_PANES_AIM_PAD)&&aim_index==index)
   sr_fill_rect(c,(float)bar.x,(float)bar.y,(float)bar.w,2,0xd9ba79u,1);
  zell_rect zoom_b,restart_b,end_b;
  zell_panes_chrome_button(s,index,ZELL_PANES_ZOOM,&zoom_b);zell_panes_chrome_button(s,index,ZELL_PANES_RESTART,&restart_b);
  zell_panes_chrome_button(s,index,ZELL_PANES_END,&end_b);
  char text[160];const char *notice=zell_panes_notice(s->room,index),*title=zell_panes_title(s->room,index);
  unsigned long long back=(unsigned long long)zell_panes_lines_back(s->room,index);
  if(notice)snprintf(text,sizeof text,"%d %s",index+1,notice);
  else if(back)snprintf(text,sizeof text,"%d %s  %llu %s back",index+1,title[0]?title:"shell",back,back==1?"line":"lines");
  else snprintf(text,sizeof text,"%d %s",index+1,title[0]?title:"shell");
  int room_for=(end_b.w?end_b.x:zoom_b.w?zoom_b.x:bar.x+bar.w)-bar.x-16;
  desktop_text(c,bar.x+8,bar.y+2,text,notice?0xe5ad87u:keys?0xffffffu:0x9fb4c0u,room_for);
  bool aimed=aim==ZELL_PANES_AIM_CHROME&&aim_index==index;
  if(end_b.w){
   bool under=aimed&&aim_which==ZELL_PANES_END;
   desktop_panes_button(c,end_b,"End",under?0x3f7a64u:0x2f5a4cu,under?0xffffffu:0x9ff0c8u,0xe8f2f6u);
  }
  if(zoom_b.w){
   bool under=aimed&&aim_which==ZELL_PANES_ZOOM;
   desktop_panes_button(c,zoom_b,zoom==index?"Unzoom":"Zoom",under?0x2f5a4cu:0x1f3444u,under?0x9ff0c8u:0x5f8faeu,0xd6e4ec);
  }
  if(restart_b.w){
   bool sure=zell_panes_confirming(s->room,index),under=aimed&&aim_which==ZELL_PANES_RESTART;
   desktop_panes_button(c,restart_b,sure?"Sure?":"Restart",sure?0x6a2c2cu:under?0x2f5a4cu:0x1f3444u,sure?0xe5ad87u:under?0x9ff0c8u:0x5f8faeu,0xd6e4ec);
  }
 }
 if(pixels){
  sr_canvas frame;sr_canvas_wrap(&frame,(uint32_t *)pixels,w,h);
  sr_blit_scaled(c,&frame,0,ZELL_PANES_CELLS_Y,w,h,1);
  /* Over the cells, a pane's scrollbar while it is scrolled back or the
   * pointer is on it. */
  for(int index=0;index<count;index++){
   zell_rect track,thumb;zell_panes_scrollbar_rect(s,index,&track,&thumb);
   bool hover=zell_panes_bar_hover()==index;
   if(!track.w||(!hover&&!zell_panes_lines_back(s->room,index)))continue;
   sr_fill_rect(c,(float)track.x,(float)track.y,(float)track.w,(float)track.h,0x0b1218u,.75f);
   sr_fill_rect(c,(float)thumb.x,(float)thumb.y,(float)thumb.w,(float)thumb.h,hover?0x9ff0c8u:0x5f8faeu,1);
  }
 }else{
  char text[200];const char *error=zell_panes_error();
  if(error[0])snprintf(text,sizeof text,"%s",error);
  else snprintf(text,sizeof text,"Opening %d panes...",count);
  desktop_label(c,c->w/2,ZELL_PANES_CELLS_Y+(c->h-ZELL_PANES_CELLS_Y)/2,text,error[0]?0xe5ad87u:0xb9f8dbu);
 }
 zell_rect hotkeys;zell_panes_hotkeys_rect(s,&hotkeys);
 if(hotkeys.w){
  bool under=aim==ZELL_PANES_AIM_HOTKEYS||zell_panes_hotkeys_open();
  desktop_panes_button(c,hotkeys,ZELL_PANES_HOTKEYS_LABEL,under?0x5a4a24u:0x2a2f45u,under?0xd9ba79u:0x8f8fd0u,0xffffffu);
 }
 zell_rect exit;zell_panes_exit_rect(s,&exit);
 sr_fill_rect(c,(float)exit.x,(float)exit.y,(float)exit.w,(float)exit.h,ZELL_PANES_EXIT_RGB,1);
 zell_actor_pose pose=zell_desktop_pose(s,-1);
 sr_fill_ellipse(c,s->x,s->y,12.f,4.f,0x071719u,.45f);
 desktop_art(c,pose.art,(int)s->x+pose.offset_x,(int)s->y+pose.offset_y,ZELL_PANES_KILIX_H);
 if(zell_panes_hotkeys_open())desktop_panes_hotkeys(c);
}
static void desktop_base(const zell_scene *s,sr_canvas *c){
 if(ZELL_ROOM_IS_PANES(s->room)){desktop_panes_room(s,c);return;}
 int cx,cy;zell_desktop_camera(s,&cx,&cy);
 static sr_canvas world;
 if(!world.px&&!sr_canvas_init(&world,ZELL_WORLD_W,ZELL_WORLD_H)){
  desktop_world_layer(s,c,cx,cy);
  desktop_chrome(s,c,cx,cy);
  zell_theater_draw(s,c);
  return;
 }
 /* Every room is drawn in world pixels, then placed with one transform. */
 desktop_world_layer(s,&world,0,0);
 desktop_present_room(s,c,&world);
 desktop_chrome(s,c,cx,cy);
 zell_theater_draw(s,c);
}
static void desktop_text(sr_canvas *c,int x,int y,const char *text,uint32_t color,int width){
 char line[160];int cap=width/8;if(cap<1)return;if(cap>159)cap=159;
 size_t n=strlen(text);if(n>(size_t)cap){memcpy(line,text,(size_t)cap);if(cap>3)memcpy(line+cap-3,"...",3);line[cap]=0;}else{memcpy(line,text,n+1);}
 sr_text(c,(float)x,(float)y,line,color,1,1);
}
static void desktop_panel(const zell_scene *s,sr_canvas *c){
 int launch=s->mode==ZELL_MODE_LAUNCHER;
 int count=launch?zell_desktop_launcher_count(s):zell_desktop_actions(s->station);
 int width=c->w-48;if(width>640)width=640;int x=(c->w-width)/2;
 int rows=(c->h-150)/26;if(rows<1)rows=1;if(rows>count)rows=count;
 int first=s->menu_index>=rows?s->menu_index-rows+1:0;
 int height=88+rows*26;
 /* The staff member speaks from a framed portrait at the left. */
 int portrait=launch?ZELL_PORTRAIT_NONE:zell_station_portrait(s->station);
 int ind=c->h>=220?zell_portrait_indent(width-36,portrait,ZELL_PORTRAIT_SIZE):0;
 if(ind&&height<ZELL_PORTRAIT_SIZE+ZELL_PORTRAIT_PLATE+36)height=ZELL_PORTRAIT_SIZE+ZELL_PORTRAIT_PLATE+36;
 int y=(c->h-height)/2;
 sr_fill_rect(c,0,30,(float)c->w,(float)(c->h-60),0x061017u,.68f);
 sr_fill_rect(c,(float)x,(float)y,(float)width,(float)height,0x10232cu,.98f);
 sr_stroke_rect(c,(float)x,(float)y,(float)width,(float)height,1,0x5b9989u,1);
 if(ind)desktop_portrait(c,portrait,x+16,y+16,ZELL_PORTRAIT_SIZE,portrait_name(portrait));
 x+=ind;width-=ind;
 desktop_text(c,x+18,y+14,launch?"ZELL / STATIONS AND ACTIONS":zell_stations[s->station].name,0xf0d69bu,width-36);
 char warning[120];snprintf(warning,sizeof warning,"OS upgrade overdue: health %d%%. Choose Update OS.",s->hp);
 desktop_text(c,x+18,y+36,(!launch&&s->station==2&&s->hp>=0&&s->hp<100)?warning:launch?(s->launcher_query[0]?s->launcher_query:"Type to search every action in every room"):zell_stations[s->station].role,0x89aaa9u,width-36);
 for(int r=0;r<rows;r++){int i=r+first,yy=y+56+r*26;bool selected=i==s->menu_index;
 if(selected)sr_fill_rect(c,(float)(x+10),(float)(yy-4),(float)(width-20),27,0x254b50u,1);
 char label[240];if(launch)zell_desktop_launcher_label(s,i,label,sizeof label);
 desktop_text(c,x+20,yy,launch?label:zell_desktop_action(s->station,i),selected?0xe8ffe9u:0xb5c9cdu,width-40);
 }
 desktop_text(c,x+18,y+height-25,width<400?"Enter open | Esc back":"Up/Down choose  Enter open  Esc back",0x89aaa9u,width-36);
}

/* Kilix types into the ask box beside his own small portrait. Returns the
 * box's left edge; *y is moved down so the portrait fits above the next row. */
static int desktop_kilix_ask(sr_canvas *c,int left,int width,int *y){
 if(c->h<300||!zell_portrait_indent(width,ZELL_PORTRAIT_KILIX,ZELL_PORTRAIT_BUBBLE))return left;
 desktop_portrait(c,ZELL_PORTRAIT_KILIX,left+3,*y-4,ZELL_PORTRAIT_BUBBLE,NULL);
 *y+=7;
 return left+ZELL_PORTRAIT_BUBBLE+ZELL_PORTRAIT_GAP;
}
static void desktop_dialogue(const zell_scene *s,sr_canvas *c) {
 int left=20,top=44,width=c->w-40;
 sr_fill_rect(c,8,36,(float)(c->w-16),(float)(c->h-72),0x10232cu,.98f);
 int wizard=c->h>=260?zell_portrait_indent(width,ZELL_PORTRAIT_WIZARD,ZELL_PORTRAIT_SIZE):0;
 if(s->mode==ZELL_MODE_ANSWER){
  int y,rows,span;answer_layout(c->w,c->h-42,&y,&rows,&span);y=72;
  span=zell_desktop_answer_span(c->w);
  if(!wizard)span=c->w-40<8?8:c->w-40;
  if(wizard)desktop_portrait(c,ZELL_PORTRAIT_WIZARD,left+3,y+3,ZELL_PORTRAIT_SIZE,"Wizard");
  desktop_text(c,left+wizard,top,s->answerer,0xf0d69bu,width-wizard);
  draw_wrapped(c,left+wizard,y,span,s->answer,0xe3efe8u,s->answer_scroll,rows);
  desktop_text(c,left,c->h-54,"Up/Down scroll | Enter close",0x89aaa9u,width);
  return;
 }
 if(s->mode==ZELL_MODE_WAIT){
  if(wizard)desktop_portrait(c,ZELL_PORTRAIT_WIZARD,left+3,top+3,ZELL_PORTRAIT_SIZE,"Wizard");
  desktop_text(c,left+wizard,top,"The wizard is thinking...",0xf0d69bu,width-wizard);
  desktop_text(c,left+wizard,top+26,s->answerer,0x9edecbu,width-wizard);
  desktop_text(c,left,c->h-54,"Esc cancels the question",0x89aaa9u,width);
  return;
 }
 desktop_text(c,left,top,"WIZARD / ASK",0xf0d69bu,width);
 int field_y=top+24,field_x=desktop_kilix_ask(c,left,width,&field_y),field_w=width-(field_x-left);
 int visible=(field_w-16)/8;if(visible<1)visible=1;
 int offset=s->question_len>visible?s->question_len-visible:0;
 input_field(c,field_x,field_y,field_w,s->question+offset,s->question_len-offset);
 if(s->mode==ZELL_MODE_QUESTION){
  int count=zell_scene_choice_rows(s)+1,below=field_y-top-24+56+(field_x>left?8:0);
  int rows=(c->h-154-(below-56))/22;if(rows<1)rows=1;if(rows>count)rows=count;
  int first=s->menu_index>=rows?s->menu_index-rows+1:0;
  for(int r=0;r<rows;r++){
   int i=first+r,y=top+below+r*22;
   if(i==s->menu_index)sr_fill_rect(c,(float)(left-4),(float)(y-2),(float)(width+8),21,0x254b50u,1);
   const char *label=i==count-1?(s->history_on?"History [ON] - toggle":"History [OFF] - toggle"):zell_scene_choice(s,i);
   desktop_text(c,left,y,label,i==s->menu_index?0xf5dda7u:0xc7d8dau,width);
  }
 }
 desktop_text(c,left,c->h-54,"Enter ask | Esc back",0x89aaa9u,width);
}

/* Byte's talk panel: the wizard's ask box, then his reply below it. */
/* The reply sits right of the speaker's portrait when the panel is wide
 * enough; *indent is where its column starts. */
static void byte_talk_layout(int w,int h,int portrait,int *y,int *rows,int *span,int *indent){
 int line=sr_font_height(SR_FONT_FIXED_8X16)+2;
 int column=w-40;
 int ind=h>=300?zell_portrait_indent(column,portrait,ZELL_PORTRAIT_SIZE):0;
 *y=44+60+(ind?12:0);*span=column-ind;if(*span<8)*span=8;
 *rows=line>0?(h-58-*y)/line:1;if(*rows<1)*rows=1;
 if(indent)*indent=ind;
}
static int talker_portrait(const zell_scene *s,const zell_byte *b){return b==&s->d3?ZELL_PORTRAIT_D3:ZELL_PORTRAIT_BYTE;}
int zell_byte_talk_span(const zell_scene *s){
 int y,rows,span;byte_talk_layout(s->width,s->height,talker_portrait(s,zell_npc_talker((zell_scene *)s)),&y,&rows,&span,NULL);
 return span;
}
int zell_byte_scroll_limit(const zell_scene *s){
 int y,rows,span;byte_talk_layout(s->width,s->height,talker_portrait(s,zell_npc_talker((zell_scene *)s)),&y,&rows,&span,NULL);
 int total=wrap_count(zell_npc_talker((zell_scene *)s)->reply,span);
 return total>rows?total-rows:0;
}
static void desktop_byte_talk(const zell_scene *s,sr_canvas *c){
 const zell_byte *b=zell_npc_talker((zell_scene *)s);
 const zell_npc_def *def=b->def?b->def:&zell_byte_def;
 char heading[64],thinking[64];
 snprintf(heading,sizeof heading,"%s / TALK",b==&s->d3?"D3":"BYTE");
 snprintf(thinking,sizeof thinking,"%s is thinking...",def->name);
 int left=20,top=44,width=c->w-40;
 sr_fill_rect(c,8,36,(float)(c->w-16),(float)(c->h-72),0x10232cu,.98f);
 desktop_text(c,left,top,heading,0xf0d69bu,width);
 int y,rows,span,ind;byte_talk_layout(c->w,c->h,talker_portrait(s,b),&y,&rows,&span,&ind);
 int field_y=top+24,field_x=ind?desktop_kilix_ask(c,left,width,&field_y):left,field_w=width-(field_x-left);
 int len=(int)strlen(b->ask),visible=(field_w-16)/8;if(visible<1)visible=1;
 int offset=len>visible?len-visible:0;
 input_field(c,field_x,field_y,field_w,b->ask+offset,len-offset);
 if(ind)desktop_portrait(c,talker_portrait(s,b),left+3,y+3,ZELL_PORTRAIT_SIZE,def->name);
 int tx=left+ind,tw=width-ind;
 if(b->ask_pending)desktop_text(c,tx,y,thinking,0x9edecbu,tw);
 else if(b->summarize_fd>=0&&!b->reply[0])desktop_text(c,tx,y,"Byte is summarizing...",0x9edecbu,tw);
 else if(b->reply[0]){
  int limit=zell_byte_scroll_limit(s),skip=b->scroll>limit?limit:b->scroll;
  draw_wrapped(c,tx,y,span,b->reply,0xe3efe8u,skip,rows);
 }else desktop_text(c,tx,y,def->ask_hint,0x89aaa9u,tw);
 desktop_text(c,left,c->h-54,b->summarize_fd>=0?"Summarizing... | Up/Down scroll | Esc back":
              width<400?"Enter ask | Esc back":"Enter ask | Up/Down scroll | Esc back",0x89aaa9u,width);
}
/* Byte's menus, drawn like a station's action panel. */
static void desktop_byte_panel(const zell_scene *s,sr_canvas *c){
 const zell_byte *b=zell_npc_talker((zell_scene *)s);
 const zell_npc_def *def=b->def?b->def:&zell_byte_def;
 if(b->talk==ZELL_BYTE_TALK_ASK){desktop_byte_talk(s,c);return;}
 const char *const *menu=def->menu;
 const char *title=def->title,*line=def->greeting;
 int count=ZELL_BYTE_MENU_ITEMS;
 if(b->talk==ZELL_BYTE_TALK_LISTING){title="BYTE / SUMMARIZE A LOG";line="Byte is checking the logs...";count=0;}
 else if(b->talk==ZELL_BYTE_TALK_SOURCES){title="BYTE / SUMMARIZE A LOG";line="Which log should I read?";count=b->logs.sources;}
 else if(b->talk==ZELL_BYTE_TALK_MODELS){title="BYTE / CHOOSE A MODEL";line="Which model should write the summary?";count=b->logs.models;}
 else if(b->talk==ZELL_BYTE_TALK_PONG){title="D3 / KILIX PONG";line="How big a brain do I bring? You're left, I'm right.";count=ZELL_D3_MODELS;}
 /* What he just said stays readable over the dimmed cave. */
 if(b->speech[0]&&b->talk!=ZELL_BYTE_TALK_LISTING)line=b->speech;
 int width=c->w-48;if(width>640)width=640;int x=(c->w-width)/2;
 int rows=(c->h-150)/26;if(rows<1)rows=1;if(rows>count)rows=count;
 int first=b->menu_index>=rows?b->menu_index-rows+1:0;
 int height=88+(rows?rows:1)*26;
 int portrait=talker_portrait(s,b);
 int ind=c->h>=220?zell_portrait_indent(width-36,portrait,ZELL_PORTRAIT_SIZE):0;
 if(ind&&height<ZELL_PORTRAIT_SIZE+ZELL_PORTRAIT_PLATE+36)height=ZELL_PORTRAIT_SIZE+ZELL_PORTRAIT_PLATE+36;
 int y=(c->h-height)/2;
 sr_fill_rect(c,0,30,(float)c->w,(float)(c->h-60),0x061017u,.68f);
 sr_fill_rect(c,(float)x,(float)y,(float)width,(float)height,0x10232cu,.98f);
 sr_stroke_rect(c,(float)x,(float)y,(float)width,(float)height,1,0x5b9989u,1);
 if(ind)desktop_portrait(c,portrait,x+16,y+16,ZELL_PORTRAIT_SIZE,def->name);
 x+=ind;width-=ind;
 desktop_text(c,x+18,y+14,title,0xf0d69bu,width-36);
 desktop_text(c,x+18,y+36,line,0x89aaa9u,width-36);
 if(!count)desktop_label(c,c->w/2,y+66,"Working...",0xb9f8dbu);
 for(int r=0;r<rows;r++){
  int i=r+first,yy=y+56+r*26;bool selected=i==b->menu_index;
  const char *label=menu[i<ZELL_BYTE_MENU_ITEMS?i:0];bool usable=true;char text[ZELL_BYTE_ID_MAX+16];
  if(b->talk==ZELL_BYTE_TALK_SOURCES){
   usable=b->logs.source[i].available;
   snprintf(text,sizeof text,"%s%s",b->logs.source[i].title,usable?"":" (unavailable)");label=text;
  }else if(b->talk==ZELL_BYTE_TALK_MODELS)label=b->logs.model[i].title;
  else if(b->talk==ZELL_BYTE_TALK_PONG)label=zell_d3_model_titles[i];
  if(selected&&usable)sr_fill_rect(c,(float)(x+10),(float)(yy-4),(float)(width-20),27,0x254b50u,1);
  desktop_text(c,x+20,yy,label,!usable?0x5d6f72u:selected?0xe8ffe9u:0xb5c9cdu,width-40);
 }
 desktop_text(c,x+18,y+height-25,width<400?"Enter choose | Esc back":"Up/Down choose  Enter choose  Esc back",0x89aaa9u,width-36);
}

/* Window buttons: 0 minimize (bar at the foot), 1 maximize (one frame),
 * 2 restore (two overlapped frames), 3 close (a cross). */
static void desktop_button(const zell_scene *s,sr_canvas *c,const zell_rect *r,int kind){
 bool hover=s->mouse_valid&&s->mouse_x>=r->x&&s->mouse_x<r->x+r->w&&s->mouse_y>=r->y&&s->mouse_y<r->y+r->h;
 uint32_t ink=hover?0xf4ffe9u:0xabc8c0u;
 sr_fill_rect(c,(float)r->x,(float)r->y,(float)r->w,(float)r->h,hover?0x2f5f63u:0x1b3a42u,1);
 sr_stroke_rect(c,(float)r->x,(float)r->y,(float)r->w,(float)r->h,1,0x74b8a9u,1);
 int cx=r->x+r->w/2,cy=r->y+r->h/2;
 if(kind==0)sr_fill_rect(c,(float)(cx-6),(float)(cy+4),12,2,ink,1);
 else if(kind==1)sr_stroke_rect(c,(float)(cx-6),(float)(cy-5),12,10,2,ink,1);
 else if(kind==3)desktop_cross(c,cx,cy,5,ink);
 else {sr_stroke_rect(c,(float)(cx-3),(float)(cy-6),10,8,1,ink,1);sr_fill_rect(c,(float)(cx-7),(float)(cy-2),10,8,hover?0x2f5f63u:0x1b3a42u,1);sr_stroke_rect(c,(float)(cx-7),(float)(cy-2),10,8,1,ink,1);}
}
/* The minimized terminal: a button on the bottom bar, in every mode. */
static void desktop_terminal_tab(const zell_scene *s,sr_canvas *c){
 if(!s->terminal_minimized||s->service_phase!=5)return;
 zell_terminal_layout l;zell_terminal_layout_for(s,c->w,c->h,&l);
 bool hover=s->mouse_valid&&s->mouse_x>=l.tab.x&&s->mouse_x<l.tab.x+l.tab.w&&s->mouse_y>=l.tab.y&&s->mouse_y<l.tab.y+l.tab.h;
 sr_fill_rect(c,(float)l.tab.x,(float)l.tab.y,(float)l.tab.w,(float)l.tab.h,hover?0x2f5f63u:0x10232cu,.97f);
 sr_stroke_rect(c,(float)l.tab.x,(float)l.tab.y,(float)l.tab.w,(float)l.tab.h,2,0x74b8a9u,1);
 /* A blinking lamp says the command is still running behind the button. */
 sr_fill_rect(c,(float)(l.tab.x+8),(float)(l.tab.y+9),8,8,(s->flame_tick/16)%2?0x7bd88fu:0x2f6b45u,1);
 char title[120];snprintf(title,sizeof title,"%s",s->terminal_title[0]?s->terminal_title:"Neuronte terminal");
 desktop_text(c,l.tab.x+24,l.tab.y+5,title,hover?0xf4ffe9u:0xe5cf98u,l.tab.w-30);
}
/* The scene keeps animating beneath every station conversation. */
static void desktop_service(const zell_scene *s,sr_canvas *c){
 if(s->service_phase==5){
  zell_terminal_layout l;zell_terminal_layout_for(s,c->w,c->h,&l);
  int w=l.image.w,h=l.image.h,x=l.image.x,y=l.image.y;
  sr_fill_rect(c,0,30,(float)c->w,(float)(c->h-60),0x041017u,.35f);
  if(s->terminal_pixels&&w>0&&h>0){
   /* A game window sits in card-table felt with a brass rim. */
   sr_fill_rect(c,(float)l.frame.x,(float)l.frame.y,(float)l.frame.w,(float)l.frame.h,s->terminal_game?0x1d4a32u:0x10232cu,1);
   sr_stroke_rect(c,(float)l.frame.x,(float)l.frame.y,(float)l.frame.w,(float)l.frame.h,2,s->terminal_game?0xc89a3eu:0x74b8a9u,1);
   sr_canvas frame;sr_canvas_wrap(&frame,s->terminal_pixels,w,h);sr_blit_scaled(c,&frame,x,y,w,h,1);
   /* The Command computer's shell is known by the terminal's own title,
    * which stays with it: Kilix may stand at another station by the time a
    * minimised terminal is brought back. */
   bool shell=!strcmp(s->terminal_title,zell_stations[ZELL_COMMAND_COMPUTER].name);
   char title[160];snprintf(title,sizeof title,"%s / %s",s->terminal_title[0]?s->terminal_title:"ZELL",s->terminal_game?"GAME":shell?"SHELL":s->terminal_private?"PRIVATE TERMINAL":"INTERACTIVE TERMINAL");
   desktop_text(c,x,y-23,title,0xe5cf98u,w-104);
   desktop_button(s,c,&l.minimize,0);
   desktop_button(s,c,&l.maximize,s->terminal_maximized?2:1);
   desktop_button(s,c,&l.close,3);
   desktop_text(c,x,y+h+7,s->terminal_game?"Keys and mouse go to the game | Esc Esc or the close button leaves":shell?"Keyboard goes to the shell | type exit to leave":s->terminal_private?"Hidden secret input | Ctrl-C cancels":"Type here for sudo | Ctrl-C interrupts command",0xabc8c0u,w);
  }else desktop_label(c,c->w/2,c->h/2,"Opening Neuronte terminal...",0xc9e4d5u);
  return;
 }

 if(c->w<240||c->h<220){
  sr_fill_rect(c,0,30,(float)c->w,(float)(c->h-60),0x10232cu,1);
  desktop_text(c,8,40,"Enlarge the pane",0xf0d69bu,c->w-16);
  desktop_text(c,8,62,"for station windows",0xc7d8dau,c->w-16);
  return;
 }
 int width=c->w-32;if(width>900)width=900;if(width<64)width=64;
 int x=(c->w-width)/2,top=44,bottom=c->h-44;
 sr_fill_rect(c,0,30,(float)c->w,(float)(c->h-60),0x061017u,.58f);
 sr_fill_rect(c,(float)x,36,(float)width,(float)(c->h-72),0x10232cu,.98f);
 sr_stroke_rect(c,(float)x,36,(float)width,(float)(c->h-72),1,0x5b9989u,1);
 /* A station with staff: the speaker's portrait, and every line right of it. */
 int portrait=zell_station_portrait(s->station);
 int ind=zell_portrait_indent(width-24,portrait,ZELL_PORTRAIT_SIZE);
 if(ind)desktop_portrait(c,portrait,x+15,top+3,ZELL_PORTRAIT_SIZE,portrait_name(portrait));
 x+=ind;width-=ind;
 desktop_text(c,x+12,top,zell_stations[s->station].name,0xf0d69bu,width-24);
 if(s->service_phase==2){
  desktop_text(c,x+12,top+24,s->service_title,0x9edecbu,width-24);
  int rows=(bottom-top-74)/24;if(rows<1)rows=1;if(rows>s->service_count)rows=s->service_count;
  int first=s->service_index>=rows?s->service_index-rows+1:0;
  for(int r=0;r<rows;r++){
   int index=first+r,y=top+50+r*24;bool selected=index==s->service_index;
   if(selected)sr_fill_rect(c,(float)(x+6),(float)(y-3),(float)(width-12),24,0x254b50u,1);
   desktop_text(c,x+14,y,s->service_choices[index],selected?0xe8ffe9u:0xb5c9cdu,width-28);
  }
 }else{
  int reserved=s->service_phase==1?100:32;
  int rows=(bottom-top-28-reserved)/18;if(rows<1)rows=1;
  draw_wrapped(c,x+12,top+28,width-24,s->service_text,0xe3efe8u,s->service_scroll,rows);
  if(s->service_phase==1){
   desktop_text(c,x+12,bottom-80,s->service_title,0x9edecbu,width-24);
   int visible=(width-32)/8;if(visible<1)visible=1;
   int length=(int)strlen(s->service_input),offset=length>visible?length-visible:0;
   input_field(c,x+12,bottom-54,width-24,s->service_input+offset,length-offset);
  }
 }
 const char *hint=s->service_phase==0?"Working... | Esc cancel":s->service_phase==2?"Up/Down choose | Enter select | Esc back":s->service_phase==1?"Enter submit | Up/Down scroll | Esc back":s->service_phase==4?"Up/Down scroll | Enter return to station":"Up/Down scroll | Enter continue | Esc back";
 desktop_text(c,x+12,bottom-18,hint,0x89aaa9u,width-24);
}
/* Theater chrome. These live in the draw unit so the Neuronte macros apply. */
void zell_ui_fill(struct sr_canvas *canvas,int x,int y,int w,int h,uint32_t color,float alpha){
 if(!canvas||w<1||h<1)return;
 sr_fill_rect(canvas,(float)x,(float)y,(float)w,(float)h,color,alpha);
}
void zell_ui_stroke(struct sr_canvas *canvas,int x,int y,int w,int h,float thickness,uint32_t color,float alpha){
 if(!canvas||w<1||h<1)return;
 sr_stroke_rect(canvas,(float)x,(float)y,(float)w,(float)h,thickness,color,alpha);
}
static int ui_utf8_len(const char *s){
 unsigned char c;int n,i;
 if(!s||!s[0])return 0;
 c=(unsigned char)s[0];
 if((c&0x80u)==0)return 1;
 if((c&0xe0u)==0xc0u)n=2;
 else if((c&0xf0u)==0xe0u)n=3;
 else if((c&0xf8u)==0xf0u)n=4;
 else return 1;
 for(i=1;i<n;i++)if(((unsigned char)s[i]&0xc0u)!=0x80u)return 1;
 return n;
}
void zell_ui_text(struct sr_canvas *canvas,int x,int y,const char *text,uint32_t color,int width){
 char line[512];int cap,fit,out;const char *p;
 if(!canvas||!text)return;
 cap=width/8;if(cap<1)return;if(cap>511)cap=511;
 fit=0;
 for(p=text;*p&&*p!='\n';){
  int n=ui_utf8_len(p);
  if(fit+n>cap)break;
  fit+=n;p+=n;
 }
 if(*p==0||*p=='\n'){memcpy(line,text,(size_t)fit);line[fit]=0;}
 else{
  int budget=cap>3?cap-3:cap;
  out=0;
  for(p=text;*p&&*p!='\n';){
   int n=ui_utf8_len(p);
   if(out+n>budget||out+n>511)break;
   memcpy(line+out,p,(size_t)n);out+=n;p+=n;
  }
  if(cap>3&&out+3<=511){memcpy(line+out,"...",3);out+=3;}
  line[out]=0;
 }
 sr_text(canvas,(float)x,(float)y,line,color,1.f,1);
}
void zell_ui_blit(struct sr_canvas *canvas,int dx,int dy,int dw,int dh,const uint32_t *pixels,int src_w,int src_h){
 sr_canvas src;int x,y,w,h;
 if(!canvas||!pixels||dw<1||dh<1||src_w<1||src_h<1)return;
 sr_fill_rect(canvas,(float)dx,(float)dy,(float)dw,(float)dh,0x000000u,1.f);
 zell_theater_contain(src_w,src_h,dw,dh,&x,&y,&w,&h);
 if(w<1||h<1)return;
 sr_canvas_wrap(&src,(uint32_t *)pixels,src_w,src_h);
 sr_blit_scaled(canvas,&src,dx+x,dy+y,w,h,1.f);
}

#include "desktop_hud.inc"
