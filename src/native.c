/* Miggy Tower Defense on the Amiga: a 16-colour lores screen, two pages, all
 * of it drawn by the blitter. Rules: defense.c. */
#include "defense.h"
#include "art.h"
#include "brand.h"
#include <devices/timer.h>
#include <dos/dosextens.h>
#include <exec/memory.h>
#include <graphics/copper.h>
#include <hardware/custom.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/modeid.h>
#include <graphics/videocontrol.h>
#include <intuition/intuition.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/timer.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const char version[]="$VER: MiggyTD 2.0 (24.12.2026)";
enum { WIDTH=320, FIELD_Y=18, BOTTOM=FIELD_Y+FIELD_H, SMALL=200, TALL=256 };
enum { INK=8,WHITE,BLUE,ICE,GOLD,RED,LEAF,LIME };
#define custom (*(volatile struct Custom *)0xdff000)
struct GfxBase *GfxBase;
struct IntuitionBase *IntuitionBase;
struct Device *TimerBase;
extern const unsigned char tabletop_planes[];
static struct Screen *screen;
static struct Window *window;
static struct ScreenBuffer *pages[2];
static struct TextFont *font;
/* desk: the bare table. backdrop: it with the towers on, copied to a page
 * each frame before the bugs and the rest go on top. */
static struct BitMap *desk,*backdrop,*sheet,*big;
/* The pixel art (src/art.h, tools/make_art.py) in one sheet with a mask: the
 * towers, the rocks, the giants and then the enemies underneath. */
enum { GIANT_X=8*ART_TOWER, GIANT_W=24, GIANT_H=20, ENEMY_Y=20, SHEET_W=ART_ENEMIES*4*ART_ENEMY_W, SHEET_H=ENEMY_Y+ART_ENEMY_H };
static PLANEPTR sheet_mask;
static struct RastPort base,rp,table,wide;
static struct MsgPort *timer_port;
static struct timerequest *timer;
static unsigned draw=1,displayed;
static int height=SMALL;                 /* 256 lines: room for the tool bar */

enum { TITLE, PLAY, PAUSE, HELP };
enum { POP_NONE, POP_BUILD, POP_TOWER };
static Defense game;
static int page=TITLE,row,help_from,map,level=NORMAL,kind=BOLT,selected=-1,speed=1,quit,scared;
static int mx=160,my=100,pop,pop_x,pop_y,pop_at_x,pop_at_y;
static const char *notice="";static int notice_for;
static uint32_t best[MAPS][LEVELS];static int best_new;
static ULONG frames;
static struct { uint8_t type,level;uint16_t cell; } shown[MAX_TOWERS];
static uint8_t trail[64][2];static int trails;static unsigned trail_revision;
static const UWORD palette[16]={
 0x543,0x864,0xb97,0xdba,0x435,0x879,0xb99,0xfcb,
 0x123,0xffe,0x38c,0x8df,0xfb5,0xe55,0x495,0xbe6
};
static int imin(int a,int b){return a<b?a:b;}
static int imax(int a,int b){return a>b?a:b;}
static int cell_at(int col,int row_){return (row_+1)*COLS+col+1;}
static void say(const char *text){notice=text;notice_for=3*HZ;}
/* ---- drawing ------------------------------------------------------------ */
static void box(struct RastPort *p,int x,int y,int w,int h,int pen)
{
 int x1=imin(x+w,WIDTH)-1,y1=imin(y+h,height)-1;x=imax(x,0);y=imax(y,0);
 if(x1<x||y1<y)return;
 SetAPen(p,pen);RectFill(p,x,y,x1,y1);
}
static void frame(struct RastPort *p,int x,int y,int w,int h,int pen){box(p,x,y,w,1,pen);box(p,x,y+h-1,w,1,pen);box(p,x,y,1,h,pen);box(p,x+w-1,y,1,h,pen);}
static int in_field(int x,int y){return x>=0&&x<WIDTH&&y>=FIELD_Y&&y<BOTTOM;}
static void segment(struct RastPort *p,int x,int y,int xx,int yy,int pen)
{if(!in_field(x,y)||!in_field(xx,yy))return;SetAPen(p,pen);Move(p,x,y);Draw(p,xx,yy);}
static void label(struct RastPort *p,int x,int y,const char *s,int pen)
{int n=(int)strlen(s);n=imin(n,(WIDTH-x)/8);if(n<=0)return;SetAPen(p,pen);Move(p,x,y);Text(p,(STRPTR)s,n);}
static void labelf(struct RastPort *p,int x,int y,int pen,const char *format,...)
{char text[96];va_list a;va_start(a,format);vsnprintf(text,sizeof(text),format,a);va_end(a);label(p,x,y,text,pen);}
/* Text at twice the size, on ink. */
static void large(int x,int y,const char *s,int pen)
{
 struct BitScaleArgs a;int n=imin((int)strlen(s),20);
 SetRast(&wide,INK);label(&wide,0,6,s,pen);WaitBlit();
 memset(&a,0,sizeof(a));a.bsa_SrcWidth=a.bsa_XSrcFactor=n*8;a.bsa_SrcHeight=a.bsa_YSrcFactor=8;a.bsa_XDestFactor=n*16;a.bsa_YDestFactor=16;
 a.bsa_SrcBitMap=wide.BitMap;a.bsa_DestBitMap=rp.BitMap;a.bsa_DestX=x;a.bsa_DestY=y;BitMapScale(&a);WaitBlit();
}
static void ring(int x,int y,int r,int pen)
{
 static const int8_t s[16]={0,25,49,71,90,106,117,125,127,125,117,106,90,71,49,25};
 int step=r>20?1:2;SetAPen(&rp,pen);
 for(int i=0;i<32;i+=step){int c=(i+8)&31,sy=i&16?-s[i&15]:s[i&15],sx=c&16?-s[c&15]:s[c&15],px=x+sx*r/127,py=y+sy*r/127;
  if(in_field(px,py))WritePixel(&rp,px,py);}
}
static void sheet_put(int ox,int oy,const unsigned char *art,int w,int h)
{
 int bpr=sheet->BytesPerRow;
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){
  int pen=art[y*w+x],at=(oy+y)*bpr+((ox+x)>>3);UBYTE bit=(UBYTE)(0x80>>((ox+x)&7));
  if(!pen)continue;
  sheet_mask[at]|=bit;
  for(int p=0;p<4;p++)if(pen&(1<<p))sheet->Planes[p][at]|=bit;
 }
}
static int make_sheet(void)
{
 sheet=AllocBitMap(SHEET_W,SHEET_H,4,BMF_CLEAR,NULL);
 sheet_mask=AllocRaster(SHEET_W,SHEET_H);
 if(!sheet||!sheet_mask||sheet->BytesPerRow!=RASSIZE(SHEET_W,1))return 0;
 memset(sheet_mask,0,RASSIZE(SHEET_W,SHEET_H));
 for(int t=0;t<8;t++)sheet_put(t*ART_TOWER,0,art_tower[t],ART_TOWER,ART_TOWER);
 for(int g=0;g<4;g++)sheet_put(GIANT_X+g*GIANT_W,0,art_giant[g],GIANT_W,GIANT_H);
 for(int e=0;e<4*ART_ENEMIES;e++)sheet_put(e*ART_ENEMY_W,ENEMY_Y,art_enemy[e],ART_ENEMY_W,ART_ENEMY_H);
 return 1;
}
/* Clipped to lines top to end. */
static void stamp(struct RastPort *p,int sx,int sy,int x,int y,int w,int h,int top,int end)
{
 if(x<0){sx-=x;w+=x;x=0;}
 if(x+w>WIDTH)w=WIDTH-x;
 if(y<top){sy+=top-y;h-=top-y;y=top;}
 if(y+h>end)h=end-y;
 if(w>0&&h>0)BltMaskBitMapRastPort(sheet,sx,sy,p,x,y,w,h,(ABC|ABNC|ANBC),sheet_mask);
}
static void tower_art(struct RastPort *p,int type,int x,int y){stamp(p,(type-1)*ART_TOWER,0,x,y,ART_TOWER,ART_TOWER,0,height);}
/* A bug, by its middle. */
static void bug(struct RastPort *p,int k,int x,int y,int f,int cold,int top,int end)
{
 if(k==BOSS)stamp(p,GIANT_X+(cold*2+f)*GIANT_W,0,x-GIANT_W/2,y-GIANT_H/2,GIANT_W,GIANT_H,top,end);
 else stamp(p,((cold*ART_ENEMIES+k)*2+f)*ART_ENEMY_W,ENEMY_Y,x-ART_ENEMY_W/2,y-ART_ENEMY_H/2,ART_ENEMY_W,ART_ENEMY_H,top,end);
}
/* ---- the desk and its towers -------------------------------------------- */
static void bar_button(struct RastPort *p,int x,int w,const char *text){box(p,x,238,w,14,BLUE);frame(p,x,238,w,14,ICE);label(p,x+(w-(int)strlen(text)*8)/2,248,text,WHITE);}
static int edges;                       /* pages whose top and bottom are out of date */
/* The words round the desk go on the backdrop, and only when they change:
 * Text() is slow on a plain A1200. */
enum { S_WAVE,S_LIVES,S_GOLD,S_SCORE,S_LINE1,S_LINE2,S_NEXT,S_KIND,S_SEND,S_SPEED,S_COST,SLOTS=S_COST+TOWERS };
static char slot_text[SLOTS][44];static uint8_t slot_pen[SLOTS];
static void words(int slot,int x,int y,int chars,int pen,const char *format,...)
{
 char text[96];va_list a;va_start(a,format);vsnprintf(text,sizeof(text),format,a);va_end(a);
 text[imin(chars,43)]=0;
 if(!strcmp(text,slot_text[slot])&&slot_pen[slot]==pen)return;
 strcpy(slot_text[slot],text);slot_pen[slot]=(uint8_t)pen;edges=2;
 box(&base,x,y-7,chars*8,9,INK);label(&base,x,y,text,pen);
}
static void lay_desk(void)
{
 int stride=desk->BytesPerRow;
 SetRast(&table,0);WaitBlit();
 for(int plane=0;plane<2;plane++)for(int line=0;line<FIELD_H;line++)
  memcpy(desk->Planes[plane]+(FIELD_Y+line)*stride,tabletop_planes+(plane*FIELD_H+line)*40,40);
 for(int r=0;r<game.routes;r++)for(int i=0;i<4;i++){   /* the ways in and out */
  int c=defense_door(&game,r,i),x=(c%COLS-1)*CELL,y=(c/COLS-1)*CELL+FIELD_Y;
  if(r){box(&table,x,FIELD_Y,CELL,3,LEAF);box(&table,x,BOTTOM-3,CELL,3,RED);}
  else{box(&table,0,y,3,CELL,LEAF);box(&table,WIDTH-3,y,3,CELL,RED);}
 }
 for(int i=0,c;(c=defense_stone(game.map,i))>=0;i++)tower_art(&table,8,(c%COLS-1)*CELL,(c/COLS-1)*CELL+FIELD_Y);
 box(&table,0,0,WIDTH,FIELD_Y,INK);box(&table,0,BOTTOM,WIDTH,height-BOTTOM,INK);
 if(height==TALL){
  box(&table,0,201,WIDTH,1,BLUE);
  for(int t=1;t<=TOWERS;t++){int x=2+(t-1)*26;frame(&table,x,204,25,32,5);tower_art(&table,t,x+4,206);}
  bar_button(&table,2,58,"PAUSE");bar_button(&table,62,58,"SPEED");bar_button(&table,122,62,"HELP");
 }
 WaitBlit();BltBitMap(desk,0,0,backdrop,0,0,WIDTH,height,0xc0,0xf,NULL);WaitBlit();
 memset(shown,0,sizeof(shown));memset(slot_pen,0,sizeof(slot_pen));trail_revision=0;edges=2;
}
/* Only what has changed since the last frame. */
static void lay_towers(void)
{
 static unsigned revision;static const Defense *of;
 if(revision==game.revision&&of==&game&&trail_revision)return;
 revision=game.revision;of=&game;
 for(int pass=0;pass<2;pass++)for(int i=0;i<MAX_TOWERS;i++){
  const Tower *t=&game.towers[i];int type=t->busy?t->type|0x80:t->type;
  if(shown[i].type==type&&shown[i].level==t->level&&shown[i].cell==t->cell)continue;
  if(!pass){if(shown[i].type){int x=(shown[i].cell%COLS-1)*CELL,y=(shown[i].cell/COLS-1)*CELL+FIELD_Y;BltBitMap(desk,x,y,backdrop,x,y,16,16,0xc0,0xf,NULL);}continue;}
  shown[i].type=(uint8_t)type;shown[i].level=t->level;shown[i].cell=t->cell;
  if(!t->type)continue;
  int x=t->x-8,y=t->y-8+FIELD_Y;tower_art(&base,t->type,x,y);
  for(int l=0;l<t->level;l++)box(&base,x+3+l*2,y+14,1,1,GOLD);
  if(t->level==TOP_LEVEL)box(&base,x+3,y+14,10,1,WHITE);
  if(t->busy)frame(&base,x,y,16,16,GOLD);
 }
 /* the way a bug would walk now */
 trails=0;
 for(int r=0;r<game.routes;r++){int c=defense_door(&game,r,1);
  for(int n=0;n<CELLS;n++){int next=defense_next(&game,r,c);if(next==c)break;if(!(n&3)&&trails<64){trail[trails][0]=(uint8_t)(c%COLS-1);trail[trails++][1]=(uint8_t)(c/COLS-1);}c=next;}}
 trail_revision=game.revision;WaitBlit();
}
/* ---- a frame ------------------------------------------------------------- */
static struct MsgPort *swap_port;static int swapped;
/* The other page is free once the display has left it. */
static void page_ready(void)
{
 if(swapped){struct Message *m;while(!(m=GetMsg(swap_port)))WaitPort(swap_port);swapped=0;}
 rp.BitMap=pages[draw]->sb_BitMap;
}
static void flip(void)
{
 WaitBlit();
 pages[draw]->sb_DBufInfo->dbi_SafeMessage.mn_ReplyPort=swap_port;
 while(!ChangeScreenBuffer(screen,pages[draw]))WaitTOF();
 swapped=1;displayed=draw;draw^=1;frames++;
}
static void to_page(int y,int lines){BltBitMap(backdrop,0,y,rp.BitMap,0,y,WIDTH,lines,0xc0,0xf,NULL);}
static int ghost_cell(void){int c=(mx-4)>>3,r=(my-FIELD_Y-4)>>3;return cell_at(imin(imax(c,0),38),imin(imax(r,0),18));}
static int hovered(void){return in_field(mx,my)?defense_at(&game,cell_at(mx/CELL,(my-FIELD_Y)/CELL)):-1;}
enum { POP_W=TOWERS*26+4, POP_H=34, ACT_W=124, ACT_H=30 };
static void pop_size(int *w,int *h){*w=pop==POP_BUILD?POP_W:ACT_W;*h=pop==POP_BUILD?POP_H:ACT_H;}
static int pop_item(void)
{
 int w,h,x=mx-pop_x-2,y=my-pop_y-2;pop_size(&w,&h);
 if(!pop||x<0||y<0||x>=w-4||y>=h-4)return -1;
 return pop==POP_BUILD?x/26:y/13;
}
static void pop_open(int what,int x,int y)
{
 int w,h;pop=what;pop_size(&w,&h);pop_at_x=x;pop_at_y=y;
 pop_x=imin(imax(x-w/2,0),WIDTH-w);pop_y=y-h-5>=FIELD_Y?y-h-5:imin(y+7,height-h);
}
static void draw_pop(void)
{
 int w,h,on=pop_item();pop_size(&w,&h);
 box(&rp,pop_x,pop_y,w,h,INK);frame(&rp,pop_x,pop_y,w,h,ICE);
 if(pop==POP_BUILD)for(int t=1;t<=TOWERS;t++){int x=pop_x+2+(t-1)*26,cost=tower_kind[t].cost,can=(int)game.credits>=cost;
  if(on==t-1)box(&rp,x,pop_y+2,26,30,BLUE);
  tower_art(&rp,t,x+5,pop_y+4);labelf(&rp,x+(cost<10?9:5),pop_y+29,can?GOLD:RED,"%d",cost);}
 else if(selected>=0){const Tower *t=&game.towers[selected];
  if(on>=0)box(&rp,pop_x+2,pop_y+2+on*13,w-4,13,BLUE);
  if(t->level<TOP_LEVEL)labelf(&rp,pop_x+6,pop_y+11,game.credits>=defense_upgrade_cost(t)?GOLD:RED,"UPGRADE %5u",defense_upgrade_cost(t));else label(&rp,pop_x+6,pop_y+11,"TOP LEVEL",5);
  labelf(&rp,pop_x+6,pop_y+24,WHITE,"SELL FOR %4u",defense_value(&game,t));}
}
static void about_tower(int t,const Tower *own)
{
 const struct tower_kind *k=&tower_kind[t];
 if(own){if(t==BOOST)words(S_LINE1,4,187,39,GOLD,"BOOST %u  TOWERS TOUCHING IT +%u%%",own->level,(2+2*own->level)*100/16);
  else words(S_LINE1,4,187,39,GOLD,"%s %u  HIT %u  RANGE %u%s",k->name,own->level,defense_damage(own),defense_range(own),own->boost?"  BOOSTED":"");
  if(own->busy)words(S_LINE2,4,197,39,WHITE,"BEING UPGRADED...");
  else if(own->level<TOP_LEVEL)words(S_LINE2,4,197,39,WHITE,"U: UPGRADE %u   S: SELL %u",defense_upgrade_cost(own),defense_value(&game,own));
  else words(S_LINE2,4,197,39,WHITE,"TOP LEVEL   S: SELL %u",defense_value(&game,own));}
 else{words(S_LINE1,4,187,39,GOLD,"%d %s  %u GOLD",t,k->name,k->cost);words(S_LINE2,4,197,39,WHITE,"%s",k->about);}
}
static void draw_game(void)
{
 int over=game.state==VICTORY||game.state==DEFEAT,seen=hovered(),ghost=-1;
 lay_towers();
 if(selected>=0&&!game.towers[selected].type)selected=-1;
 /* the words */
 if(game.endless)words(S_WAVE,4,12,10,WHITE,"WAVE %u",game.wave);else words(S_WAVE,4,12,10,WHITE,"WAVE %u/%u",game.wave,game.waves);
 words(S_LIVES,92,12,8,game.lives>5?WHITE:RED,"LIVES %u",game.lives);words(S_GOLD,164,12,10,GOLD,"GOLD %lu",(unsigned long)game.credits);
 words(S_SCORE,WIDTH-68,12,8,WHITE,"%8lu",(unsigned long)game.score);
 if(notice_for){words(S_LINE1,4,187,39,WHITE,"%s",notice);words(S_LINE2,4,197,39,GOLD,"%s",game.wave?"":"RIGHT BUTTON: TOWERS   SPACE: START");}
 else if(pop==POP_BUILD&&pop_item()>=0)about_tower(pop_item()+1,0);
 else if(seen>=0||selected>=0){int n=seen>=0?seen:selected;about_tower(game.towers[n].type,&game.towers[n]);}
 else if(!game.wave){words(S_LINE1,4,187,39,WHITE,"%s: %u GOLD. LEFT BUTTON BUILDS",tower_kind[kind].name,tower_kind[kind].cost);words(S_LINE2,4,197,39,GOLD,"RIGHT BUTTON: TOWERS   SPACE: START");}
 else about_tower(kind,0);
 if(game.endless||game.wave<game.waves){int k=defense_kind(game.wave+1),in=(int)(game.next_wave+HZ-1)/HZ;   /* what is coming */
  if(height==TALL){static unsigned of;
   if(!game.wave)words(S_NEXT,190,212,16,WHITE,"FIRST");else if(game.next_wave)words(S_NEXT,190,212,16,WHITE,"NEXT IN %d",in);else words(S_NEXT,190,212,16,WHITE,"NEXT");
   if(!slot_pen[S_KIND]||of!=game.wave){of=game.wave;box(&base,188,214,132,23,INK);bug(&base,k,k==BOSS?204:200,225,0,0,214,236);
    slot_pen[S_KIND]=0;words(S_KIND,k==BOSS?220:212,228,12,ICE,"%u %s",defense_count(&game,game.wave+1),k==BOSS&&defense_count(&game,game.wave+1)>1?"GIANTS":k==BOSS?"GIANT":enemy_kind[k].name);}
   int state=game.remaining?1:game.wave?2:3;
   if(slot_pen[S_SEND]!=state){slot_pen[S_SEND]=(uint8_t)state;edges=2;box(&base,188,238,130,14,state==1?5:LEAF);frame(&base,188,238,130,14,LIME);label(&base,state==3?213:201,248,state==3?"START WAVE":state==2?"SEND NEXT NOW":"THEY COME...",WHITE);}
  }else if(game.wave&&game.next_wave&&!pop&&seen<0&&selected<0&&!notice_for)words(S_LINE2,4,197,39,ICE,"%s IN %d",enemy_kind[k].name,in);
 }
 if(height==TALL){static int was_kind;
  for(int t=1;t<=TOWERS;t++){int x=2+(t-1)*26,cost=tower_kind[t].cost;words(S_COST+t-1,x+(cost<10?9:5),233,cost<10?1:2,(int)game.credits>=cost?GOLD:RED,"%d",cost);}
  if(was_kind!=kind||!slot_pen[S_SPEED])for(int t=1;t<=TOWERS;t++)frame(&base,2+(t-1)*26,204,25,32,t==kind?WHITE:5);
  if(was_kind!=kind||slot_pen[S_SPEED]!=speed){was_kind=kind;slot_pen[S_SPEED]=(uint8_t)speed;edges=2;bar_button(&base,62,58,speed==1?"SPEED":speed==2?"FAST":"FASTER");}
 }
 if(pop||page==PAUSE||over)edges=2;       /* they may cover those */
 page_ready();to_page(FIELD_Y,FIELD_H);if(edges){to_page(0,FIELD_Y);to_page(BOTTOM,height-BOTTOM);edges--;}
 if(!game.wave||(frames&31)<20)for(int i=0;i<trails;i++)if(!game.wave||((i+(int)(frames>>3))&3)==0)box(&rp,trail[i][0]*CELL+3,trail[i][1]*CELL+3+FIELD_Y,2,2,game.wave?1:RED);
 for(int pass=0;pass<2;pass++)for(int i=0;i<MAX_ENEMIES;i++){ /* those that fly go over the rest */
  const Enemy *e=&game.enemies[i];if(!e->live||(e->kind==WASP)!=pass)continue;
  int y=e->y+FIELD_Y,flap=e->stun?0:(e->prog>>(pass?4:5))&1,half=e->kind==BOSS?12:6,up=e->kind==BOSS?12:7;
  if(pass){box(&rp,e->x-3,imin(y+9,BOTTOM-1),6,1,INK);y-=2;}
  bug(&rp,e->kind,e->x,y,flap,e->slow&&e->kind!=BRUTE,FIELD_Y,BOTTOM);
  if(e->hp<e->full&&y-up>=FIELD_Y){int part=(int)(e->hp/(e->full/(half*2)+1));box(&rp,e->x-half,y-up,half*2,2,INK);box(&rp,e->x-half,y-up,imax(part,1),1,part>half?LIME:part>half/2?GOLD:RED);}
 }
 for(int i=0;i<MAX_SHOTS;i++)if(game.shots[i].ttl){const Shot *s=&game.shots[i];int x=s->x,y=s->y+FIELD_Y-4,tx=s->tx,ty=s->ty+FIELD_Y;
  switch(s->kind){
   case BOLT:segment(&rp,x,y,tx,ty,s->ttl&1?WHITE:ICE);break;
   case SPRAY:segment(&rp,x,y,tx,ty,LIME);break;
   case MORTAR:if(s->ttl==5)segment(&rp,x,y,tx,ty,GOLD);ring(tx,ty,(6-s->ttl)*4,s->ttl&1?GOLD:RED);ring(tx,ty,(6-s->ttl)*2,WHITE);break;
   case FLAK:segment(&rp,x,y,tx,ty,s->ttl&1?RED:GOLD);break;
   case SHOCK:ring(x,y+4,s->tx*(5-s->ttl)/4,GOLD);break;
   case FROST:ring(x,y+4,s->tx*(5-s->ttl)/4,ICE);break;}}
 if(page==PLAY&&!over){
  int look=seen>=0?seen:selected;
  if(look>=0){const Tower *t=&game.towers[look];frame(&rp,t->x-8,t->y-8+FIELD_Y,16,16,look==selected?GOLD:WHITE);if(t->type!=BOOST)ring(t->x,t->y+FIELD_Y,(int)defense_range(t),WHITE);}
  if(seen<0&&!pop&&in_field(mx,my)){
   ghost=ghost_cell();int x=(ghost%COLS-1)*CELL,y=(ghost/COLS-1)*CELL+FIELD_Y,fits=defense_fits(&game,ghost),can=game.credits>=tower_kind[kind].cost;
   if(fits)tower_art(&rp,kind,x,y);
   frame(&rp,x,y,16,16,!fits?RED:can?WHITE:5);if(fits&&kind!=BOOST)ring(x+8,y+8,tower_kind[kind].range,WHITE);}
 }
 if(pop)draw_pop();
 if(over){
  box(&rp,40,56,240,84,INK);frame(&rp,40,56,240,84,game.state==VICTORY?LIME:RED);
  large(game.state==VICTORY?56:72,62,game.state==VICTORY?"DESK IS SAFE!":"OVERRUN!",game.state==VICTORY?LIME:RED);
  labelf(&rp,56,92,WHITE,"SCORE %lu   KILLS %lu",(unsigned long)game.score,(unsigned long)game.kills);
  if(best_new)label(&rp,56,104,"A NEW BEST SCORE!",GOLD);else labelf(&rp,56,104,6,"BEST %lu",(unsigned long)best[map][level]);
  label(&rp,56,118,game.state==VICTORY?"SPACE: GO ON FOR EVER":"SPACE: TRY AGAIN",WHITE);label(&rp,56,130,"ESC: TO THE TITLE",WHITE);
 }
 if(page==PAUSE){static const char *const rows[]={"GO ON","HELP","START AGAIN","TO THE TITLE"};
  box(&rp,80,50,160,86,INK);frame(&rp,80,50,160,86,ICE);large(112,55,"PAUSED",GOLD);
  for(int i=0;i<4;i++){if(i==row)box(&rp,84,75+i*14,152,13,BLUE);label(&rp,112,85+i*14,rows[i],i==row?WHITE:6);}
 }
 flip();
}
static void draw_title(void)
{
 static const char *const rows[]={"PLAY","MAP","LEVEL","HOW TO PLAY","QUIT"};int f=(int)(frames>>3)&1;
 page_ready();edges=2;
 BltBitMap(desk,0,0,rp.BitMap,0,0,WIDTH,BOTTOM,0xc0,0xf,NULL);
 box(&rp,0,0,WIDTH,44,INK);box(&rp,0,44,WIDTH,2,LEAF);large(8,14,"MIGGY TOWER DEFENSE",GOLD);
 for(int t=1;t<=TOWERS;t++)tower_art(&rp,t,t<5?266:290,t<5?40+t*19:t*19-26);
 for(int i=0;i<5;i++){int y=56+i*16;if(i==row)box(&rp,20,y,236,14,BLUE);else box(&rp,20,y,236,14,INK);
  int x=28;label(&rp,x,y+10,rows[i],i==row?WHITE:7);
  if(i==1)labelf(&rp,92,y+10,GOLD,"%s",map_name[map]);
  if(i==2)labelf(&rp,92,y+10,GOLD,"%s  %s",level_name[level],level==EASY?"20 WAVES":level==NORMAL?"30 WAVES":"40 WAVES");}
 box(&rp,0,140,WIDTH,height-140,INK);
 if(best[map][level])labelf(&rp,28,152,GOLD,"BEST SCORE HERE: %lu",(unsigned long)best[map][level]);
 else label(&rp,28,152,"BUILD A MAZE. SAVE THE DESK!",7);
 for(int k=0;k<KINDS;k++){int x=(int)((frames+(ULONG)k*48)%400)-30;bug(&rp,k,x,height==TALL?196:172,f,0,156,height);}
 label(&rp,28,height-6,"BOINGBALL.UK",ICE);label(&rp,WIDTH-40,height-6,"V2.0",5);
 flip();
}
static void draw_help(void)
{
 static const char *const words[]={
  "BUGS CROSS THE DESK FROM GREEN TO RED.","TOWERS BLOCK THEM: BUILD A MAZE SO THEY","WALK FURTHER. YOU CAN'T SHUT THE WAY.","",
  "LEFT BUTTON   BUILD, OR PICK A TOWER","RIGHT BUTTON  CHOOSE A TOWER TO BUILD","  ON A TOWER  UPGRADE OR SELL IT","1-7           TOWERS     U S  THE SAME","SPACE         START, OR SEND THE NEXT",
  "F  SPEED      P OR ESC   PAUSE","","SENDING BUGS EARLY EARNS MORE. WASPS FLY","OVER THE MAZE: ONLY BOLT, SPRAY AND FLAK","HIT THEM. BOOST HELPS TOWERS TOUCHING IT."};
 page_ready();edges=2;SetRast(&rp,INK);
 large(56,6,"HOW TO PLAY",GOLD);
 for(unsigned i=0;i<sizeof(words)/sizeof(words[0]);i++)label(&rp,0,36+(int)i*11,words[i],i<3||i>10?WHITE:ICE);
 label(&rp,88,194,"ANY KEY TO GO BACK",GOLD);flip();
}
/* ---- what the player does ------------------------------------------------ */
#define SCORES "PROGDIR:MiggyTD.scores"
static void scores_load(void)
{
 uint32_t in[MAPS*LEVELS+2],sum=0x4d544432;BPTR f=Open(SCORES,MODE_OLDFILE);if(!f)return;
 LONG n=Read(f,in,sizeof(in));Close(f);if(n!=sizeof(in)||in[0]!=0x4d544432)return;
 for(int i=1;i<=MAPS*LEVELS;i++)sum=sum*31+in[i];
 if(sum==in[MAPS*LEVELS+1])memcpy(best,in+1,sizeof(best));
}
static void scores_save(void)
{
 uint32_t out[MAPS*LEVELS+2],sum=0x4d544432;out[0]=sum;memcpy(out+1,best,sizeof(best));
 for(int i=1;i<=MAPS*LEVELS;i++)sum=sum*31+out[i];
 out[MAPS*LEVELS+1]=sum;BPTR f=Open(SCORES,MODE_NEWFILE);if(f){Write(f,out,sizeof(out));Close(f);}
}
static void to_title(void){page=TITLE;row=0;pop=POP_NONE;defense_start(&game,DESK,NORMAL);lay_desk();}
static void begin(void)
{
 defense_start(&game,map,level);selected=-1;pop=POP_NONE;speed=1;best_new=0;scared=0;page=PLAY;lay_desk();notice_for=0;
}
static void feedback(int result,const char *good)
{
 static const char *const why[]={"","NOT ENOUGH GOLD","NO ROOM THERE","THAT WOULD SHUT THE WAY","TOP LEVEL ALREADY"};
 say(result==OK?good:why[result]);if(result==OK)notice_for=HZ/2;
}
static void send_wave(void)
{
 if(game.state==VICTORY){game.endless=1;game.state=ATTACK;game.next_wave=0;scared=0;defense_wave(&game);return;}
 if(game.state==DEFEAT){begin();return;}
 if(game.remaining){say("THEY ARE STILL COMING IN");return;}
 defense_wave(&game);
 const struct enemy_kind *k=&enemy_kind[game.wave_kind];say(*k->about?k->about:"HERE THEY COME");
}
static void upgrade(void){if(selected>=0)feedback(defense_upgrade(&game,selected),"UPGRADING");}
static void sell(void){if(selected>=0){feedback(defense_sell(&game,selected),"SOLD");selected=-1;}}
static void faster(void){speed=speed%3+1;}
static void menu_do(int by)
{
 if(page==TITLE)switch(row){
  case 0:if(!by)begin();break;
  case 1:map=(map+MAPS+(by?by:1))%MAPS;break;
  case 2:level=(level+LEVELS+(by?by:1))%LEVELS;break;
  case 3:if(!by){help_from=TITLE;page=HELP;}break;
  case 4:if(!by)quit=1;break;}
 else if(page==PAUSE&&!by)switch(row){
  case 0:page=PLAY;break;
  case 1:help_from=PAUSE;page=HELP;break;
  case 2:begin();break;
  case 3:to_title();break;}
}
static int menu_row(void)
{
 if(page==TITLE&&mx>=20&&mx<256&&my>=56&&my<136)return (my-56)/16;
 if(page==PAUSE&&mx>=84&&mx<236&&my>=75&&my<131)return (my-75)/14;
 return -1;
}
static void key(int k)
{
 if(k&0x80)return;
 if(page==HELP){page=help_from;return;}
 if(page==TITLE||page==PAUSE){int n=page==TITLE?5:4;
  if(k==0x4c)row=(row+n-1)%n;if(k==0x4d)row=(row+1)%n;
  if(k==0x4e)menu_do(1);if(k==0x4f)menu_do(-1);
  if(k==0x44||k==0x43||k==0x40)menu_do(0);
  else if(k==0x45){if(page==TITLE)quit=1;else page=PLAY;}
  else if(k==0x19&&page==PAUSE)page=PLAY;
  return;}
 if(game.state==VICTORY||game.state==DEFEAT){if(k==0x40)send_wave();if(k==0x45)to_title();return;}
 if(k==0x45&&pop){pop=POP_NONE;return;}
 if(k==0x45||k==0x19){page=PAUSE;row=0;pop=POP_NONE;return;}
 if(k>=1&&k<=TOWERS){kind=k;selected=-1;pop=POP_NONE;notice_for=0;}
 if(k==0x40||k==0x36)send_wave();
 if(k==0x23)faster();
 if((k==0x16||k==0x21)&&hovered()>=0)selected=hovered();
 if(k==0x16)upgrade();if(k==0x21)sell();
}
static void choose(int item)
{
 if(pop==POP_BUILD){kind=item+1;selected=-1;notice_for=0;}
 else if(!item)upgrade();else sell();
 pop=POP_NONE;
}
static void button(int code)
{
 int item=pop_item();
 if(page==HELP){if(code==SELECTDOWN||code==MENUDOWN)page=help_from;return;}
 if(page!=PLAY){int r=menu_row();
  if(code==SELECTDOWN&&r>=0){row=r;menu_do(0);}
  else if(code==MENUDOWN&&page==PAUSE)page=PLAY;
  else if(code==MENUDOWN&&r>0){row=r;menu_do(-1);}
  return;}
 if(game.state==VICTORY||game.state==DEFEAT)return;
 if(code==MENUDOWN){
  if(pop){pop=POP_NONE;return;}
  int t=hovered();if(t>=0){selected=t;notice_for=0;pop_open(POP_TOWER,mx,my);}else{selected=-1;notice_for=0;pop_open(POP_BUILD,mx,my);}
  return;}
 if(code==MENUUP){if(item>=0)choose(item);return;}   /* held, and let go on one */
 if(code!=SELECTDOWN)return;
 if(pop){if(item>=0)choose(item);else pop=POP_NONE;return;}
 if(in_field(mx,my)){
  int t=hovered();if(t>=0){selected=t;notice_for=0;return;}
  int result=defense_place(&game,ghost_cell(),kind);selected=-1;feedback(result,"BUILT");return;}
 selected=-1;
 if(height==TALL&&my>=204&&my<236&&mx<2+TOWERS*26){kind=imin(imax((mx-2)/26,0),TOWERS-1)+1;notice_for=0;}
 if(height==TALL&&my>=238&&my<252){if(mx<60){page=PAUSE;row=0;}else if(mx<120)faster();else if(mx<184){help_from=PLAY;page=HELP;}else if(mx>=188)send_wave();}
}
static void poll(void)
{
 struct IntuiMessage *m;
 while((m=(struct IntuiMessage *)GetMsg(window->UserPort))){
  ULONG class=m->Class;UWORD code=m->Code;int was_x=mx,was_y=my,r;
  mx=m->MouseX;my=m->MouseY;ReplyMsg((struct Message *)m);
  if(class==IDCMP_RAWKEY)key(code);
  if(class==IDCMP_MOUSEBUTTONS)button(code);
  if((mx!=was_x||my!=was_y)&&(page==TITLE||page==PAUSE)&&(r=menu_row())>=0)row=r;
 }
 mx=imin(imax(window->MouseX,0),WIDTH-1);my=imin(imax(window->MouseY,0),height-1);
}
/* ---- opening and closing -------------------------------------------------- */
/* The boingball.uk screen: 26 colours, and the sky a colour a line by the
 * copper. Up for two and a half seconds, or until a key or button. */
static void brand(void)
{
 struct Screen *s=OpenScreenTags(NULL,SA_DisplayID,LORES_KEY,SA_Width,WIDTH,SA_Height,BRAND_LINES,SA_Quiet,TRUE,SA_ShowTitle,FALSE,SA_Depth,5,SA_Type,CUSTOMSCREEN,TAG_DONE);
 if(!s)return;
 static ULONG table_[2+3*(BRAND_PENS+1)];struct Window *w=0;struct UCopList *copper=0;
 const uint8_t *r=brand_runs;
 table_[0]=(ULONG)(BRAND_PENS+1)<<16;
 for(int i=0;i<=BRAND_PENS;i++){uint32_t c=i?brand_palette[i-1]:brand_sky[0];for(int k=0;k<3;k++)table_[1+i*3+k]=((c>>(16-8*k))&255)*0x01010101u;}
 {static ULONG dark[2+3*32];dark[0]=32ul<<16;LoadRGB32(&s->ViewPort,dark);}   /* unseen until it is all there */
 for(int y=0;y<BRAND_LINES;y++)for(int x=0;x<WIDTH;){
  int run=*r++,pen=run&31,n=pen?(run>>5)+1:*r++;
  if(pen){SetAPen(&s->RastPort,pen);RectFill(&s->RastPort,x,y,x+n-1,y);}
  x+=n;
 }
 WaitBlit();LoadRGB32(&s->ViewPort,table_);
 copper=AllocMem(sizeof(*copper),MEMF_PUBLIC|MEMF_CLEAR);
 if(copper){UWORD last=0xffff;CINIT(copper,2*BRAND_LINES+4);
  for(int y=0;y<BRAND_LINES;y++){uint32_t c=brand_sky[y];UWORD v=(UWORD)((c>>12&0xf00)|(c>>8&0xf0)|(c>>4&15));if(v!=last){CWAIT(copper,y,0);CMOVE(copper,custom.color[0],v);last=v;}}
  CEND(copper);Forbid();s->ViewPort.UCopIns=copper;Permit();RethinkDisplay();}
 w=OpenWindowTags(NULL,WA_CustomScreen,(ULONG)s,WA_Width,WIDTH,WA_Height,BRAND_LINES,WA_Borderless,TRUE,WA_Activate,TRUE,WA_RMBTrap,TRUE,WA_IDCMP,IDCMP_RAWKEY|IDCMP_MOUSEBUTTONS,TAG_DONE);
 for(int i=0,done=0;i<125&&!done;i++){struct IntuiMessage *m;WaitTOF();if(w)while((m=(struct IntuiMessage *)GetMsg(w->UserPort))){if(!(m->Code&0x80))done=1;ReplyMsg((struct Message *)m);}}
 if(w)CloseWindow(w);
 CloseScreen(s);                          /* frees the copper list too */
}
static struct TextAttr topaz={(STRPTR)"topaz.font",8,0,FPF_ROMFONT};
static int open_game(int smoke)
{
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",39);
 IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",39);
 if(!GfxBase||!IntuitionBase)return 0;
 timer_port=CreateMsgPort();swap_port=CreateMsgPort();if(!swap_port)return 0;
 if(timer_port)timer=(struct timerequest *)CreateIORequest(timer_port,sizeof(*timer));
 if(!timer||OpenDevice(TIMERNAME,UNIT_ECLOCK,(struct IORequest *)timer,0))return 0;
 TimerBase=timer->tr_node.io_Device;
 if(!smoke)brand();
 height=GfxBase->DisplayFlags&PAL?TALL:SMALL;
 screen=OpenScreenTags(NULL,SA_DisplayID,LORES_KEY,SA_Width,WIDTH,SA_Height,height,
   SA_Quiet,TRUE,SA_ShowTitle,FALSE,SA_Depth,4,SA_Font,(ULONG)&topaz,SA_Type,CUSTOMSCREEN,TAG_DONE);
 if(!screen)return 0;
 LoadRGB4(&screen->ViewPort,(UWORD *)palette,16);
 SetRGB4(&screen->ViewPort,17,14,5,5);SetRGB4(&screen->ViewPort,18,1,2,3);SetRGB4(&screen->ViewPort,19,15,15,14);
 window=OpenWindowTags(NULL,WA_CustomScreen,(ULONG)screen,WA_Width,WIDTH,WA_Height,height,
   WA_Borderless,TRUE,WA_Activate,TRUE,WA_RMBTrap,TRUE,WA_ReportMouse,TRUE,
   WA_IDCMP,IDCMP_RAWKEY|IDCMP_MOUSEBUTTONS|IDCMP_MOUSEMOVE,TAG_DONE);
 if(!window)return 0;
 pages[0]=AllocScreenBuffer(screen,NULL,SB_SCREEN_BITMAP);
 pages[1]=AllocScreenBuffer(screen,NULL,SB_COPY_BITMAP);
 desk=AllocBitMap(WIDTH,height,4,BMF_CLEAR,screen->RastPort.BitMap);
 backdrop=AllocBitMap(WIDTH,height,4,BMF_CLEAR,screen->RastPort.BitMap);
 big=AllocBitMap(WIDTH,8,4,BMF_CLEAR,screen->RastPort.BitMap);
 font=OpenFont(&topaz);
 if(!pages[0]||!pages[1]||!desk||!backdrop||!big||!font||!make_sheet())return 0;
 InitRastPort(&base);base.BitMap=backdrop;SetFont(&base,font);SetDrMd(&base,JAM1);InitRastPort(&table);table.BitMap=desk;InitRastPort(&wide);wide.BitMap=big;InitRastPort(&rp);
 SetFont(&rp,font);SetDrMd(&rp,JAM1);SetFont(&wide,font);SetDrMd(&wide,JAM1);SetFont(&table,font);SetDrMd(&table,JAM1);
 return 1;
}
static void cleanup(void)
{
 if(window)CloseWindow(window);
 if(screen){
  WaitBlit();
  if(swapped)page_ready();
  if(displayed){pages[0]->sb_DBufInfo->dbi_SafeMessage.mn_ReplyPort=NULL;while(!ChangeScreenBuffer(screen,pages[0]))WaitTOF();WaitTOF();WaitTOF();}
  if(desk)FreeBitMap(desk);
  if(backdrop)FreeBitMap(backdrop);
  if(big)FreeBitMap(big);
  if(sheet)FreeBitMap(sheet);
  if(sheet_mask)FreeRaster(sheet_mask,SHEET_W,SHEET_H);
  if(pages[1])FreeScreenBuffer(screen,pages[1]);
  if(pages[0])FreeScreenBuffer(screen,pages[0]);
  CloseScreen(screen);
 }
 if(font)CloseFont(font);
 if(swap_port)DeleteMsgPort(swap_port);
 if(TimerBase)CloseDevice((struct IORequest *)timer);
 if(timer)DeleteIORequest((struct IORequest *)timer);
 if(timer_port)DeleteMsgPort(timer_port);
}
static void sorry(int wb)
{
 static struct EasyStruct ask={sizeof(ask),0,(UBYTE *)"Miggy Tower Defense",(UBYTE *)"This game needs AmigaOS 3.0,\na 68020 and 250K of chip memory.",(UBYTE *)"OK"};
 if(wb&&IntuitionBase)EasyRequestArgs(NULL,&ask,NULL,NULL);
 else puts("Miggy needs AmigaOS 3.0, a 68020 and 250K of chip memory.");
}
int main(int argc,char **argv)
{
 int smoke=argc>1&&!strcmp(argv[1],"SMOKE"),bench=argc>1&&!strcmp(argv[1],"BENCH"),demo=argc>1&&!strcmp(argv[1],"DEMO"),failed=0;
 struct EClockVal now,previous;
 unsigned steps=0;
 ULONG carry=0,busy=0,drawn=0;
 struct Process *me=(struct Process *)FindTask(NULL);APTR requesters=me->pr_WindowPtr;
 if(!open_game(smoke||bench||demo)){cleanup();sorry(!argc);failed=20;goto end;}
 ULONG second=ReadEClock(&previous),period=second/HZ;
 if(!period){cleanup();failed=20;goto end;}
 me->pr_WindowPtr=(APTR)-1;               /* no requester for a write-protected disk */
 scores_load();to_title();
 if(smoke){map=DESK;level=NORMAL;begin();defense_place(&game,cell_at(4,6),BOLT);defense_place(&game,cell_at(4,8),BOLT);defense_place(&game,cell_at(4,10),BOLT);defense_place(&game,cell_at(4,12),BOLT);send_wave();}
 if(bench||demo){                               /* a full desk: sixty towers, wave after wave */
  begin();game.credits=100000;game.lives=250;for(int i=0;i<60;i++)defense_place(&game,cell_at(4+i/8*4,(i/8&1?18:0)+(i/8&1?-2:2)*(i%8)),1+i%TOWERS);send_wave();
  if(demo){speed=3;kind=BOLT;for(int i=0;i<game.top;i++)for(int l=1;l<1+i%4;l++){game.towers[i].busy=0;defense_upgrade(&game,i);}}}
 while(!quit){
  poll();if(quit)break;
  ReadEClock(&now);ULONG elapsed=now.ev_lo-previous.ev_lo;
  previous=now;carry+=elapsed>4*period?4*period:elapsed;
  if(bench)carry=period;
  if(carry<period){WaitTOF();continue;}
  while(carry>=period){carry-=period;steps++;if(notice_for)notice_for--;
   if(page==PLAY)for(int i=0;i<speed;i++){defense_tick(&game);if(bench&&!game.remaining)defense_wave(&game);}}
  if(page!=TITLE&&!scared&&(game.state==VICTORY||game.state==DEFEAT)){
   scared=1;pop=POP_NONE;best_new=0;if(game.score>best[map][level]&&!smoke&&!bench&&!demo){best[map][level]=game.score;best_new=1;scores_save();}}
  if(page==TITLE)draw_title();else if(page==HELP)draw_help();else draw_game();
  if(bench){ReadEClock(&now);busy+=now.ev_lo-previous.ev_lo;if(++drawn==200){break;}}
  if(smoke&&steps>=200)break;
 }
 if(smoke)printf("Miggy wave=%u ticks=%u kills=%lu\n",game.wave,steps,(unsigned long)game.kills);
 if(bench)printf("Miggy bench: 200 frames, %lu ms a frame, %d towers, wave %u\n",(unsigned long)(busy/200*1000/second),game.top,game.wave);
 me->pr_WindowPtr=requesters;cleanup();
end:
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);
 if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 return failed;
}
