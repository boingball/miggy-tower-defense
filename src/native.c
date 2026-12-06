#include "defense.h"
#include "art.h"
#include <devices/timer.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/timer.h>
#include <stdio.h>
#include <string.h>

enum { WIDTH=320,HEIGHT=200,BOTTOM=FIELD_Y+TILE*ROWS };
enum { INK=8,WHITE,BLUE,ICE,GOLD,RED,LEAF,LIME };
struct GfxBase *GfxBase;
struct IntuitionBase *IntuitionBase;
struct Device *TimerBase;
extern const unsigned char tabletop_planes[];
static struct Screen *screen;
static struct Window *window;
static struct ScreenBuffer *pages[2];
static struct BitMap *backdrop;
/* The pixel art (src/art.h, tools/make_art.py) in one sheet with a mask:
 * the four towers (16x16) at x 0-63, then twelve 12x10 enemy frames
 * (frozen 0-1, kind 0-2, frame 0-1). Plain planar, no friend bitmap, so
 * its rows match the mask's; drawn with BltMaskBitMapRastPort. */
enum { SHEET_W=4*ART_TOWER+12*ART_ENEMY_W, SHEET_H=ART_TOWER };
static struct BitMap *sheet;
static PLANEPTR sheet_mask;
static struct RastPort base,rp;
static struct MsgPort *timer_port;
static struct timerequest *timer;
static unsigned draw=1,displayed,backdrop_revision;
static Defense game;
static unsigned kind=BOLT;
static int selected=-1,hover=-1;
static const char *notice="PLACE TOWERS, THEN START WAVE 1";
static const UWORD palette[16]={
 0x543,0x864,0xb97,0xdba,0x435,0x879,0xb99,0xfcb,
 0x123,0xffe,0x38c,0x8df,0xfb5,0xe55,0x495,0xbe6
};
static void box(struct RastPort *p,int x,int y,int w,int h,int pen){
 SetAPen(p,pen);RectFill(p,x,y,x+w-1,y+h-1);
}
static void segment(struct RastPort *p,int x,int y,int xx,int yy,int pen){
 SetAPen(p,pen);Move(p,x,y);Draw(p,xx,yy);
}
static void label(struct RastPort *p,int x,int y,const char *s,int pen){
 SetAPen(p,pen);Move(p,x,y);Text(p,(STRPTR)s,strlen(s));
}
static void cell_xy(int cell,int *x,int *y){*x=cell%COLS*TILE;*y=FIELD_Y+cell/COLS*TILE;}
static void sheet_put(int ox,const unsigned char *art,int w,int h){
 int bpr=sheet->BytesPerRow;
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){
  int pen=art[y*w+x],at=y*bpr+((ox+x)>>3);UBYTE bit=(UBYTE)(0x80>>((ox+x)&7));
  if(!pen)continue;
  sheet_mask[at]|=bit;
  for(int p=0;p<4;p++)if(pen&(1<<p))sheet->Planes[p][at]|=bit;
 }
}
static int make_sheet(void){
 sheet=AllocBitMap(SHEET_W,SHEET_H,4,BMF_CLEAR,NULL);
 sheet_mask=AllocRaster(SHEET_W,SHEET_H);
 if(!sheet||!sheet_mask||sheet->BytesPerRow!=RASSIZE(SHEET_W,1))return 0;
 memset(sheet_mask,0,RASSIZE(SHEET_W,SHEET_H));
 for(int t=0;t<4;t++)sheet_put(t*ART_TOWER,art_tower[t],ART_TOWER,ART_TOWER);
 for(int z=0;z<2;z++)for(int k=0;k<3;k++)for(int f=0;f<2;f++)
  sheet_put(4*ART_TOWER+((z*3+k)*2+f)*ART_ENEMY_W,art_enemy[z][k][f],ART_ENEMY_W,ART_ENEMY_H);
 return 1;
}
static void stamp(struct RastPort *p,int sx,int x,int y,int w,int h){
 BltMaskBitMapRastPort(sheet,sx,0,p,x,y,w,h,(ABC|ABNC|ANBC),sheet_mask);
}
static void static_field(void){
 SetRast(&base,0);WaitBlit();
 int stride=backdrop->BytesPerRow;
 for(int plane=0;plane<2;plane++)for(int row=0;row<TILE*ROWS;row++)
  memcpy(backdrop->Planes[plane]+(FIELD_Y+row)*stride,tabletop_planes+(plane*TILE*ROWS+row)*40,40);
 SetAPen(&base,1);
 for(int y=1;y<ROWS;y++)for(int x=1;x<COLS;x++)WritePixel(&base,x*TILE,FIELD_Y+y*TILE);
 /* The highlighted route is the route a newly spawned enemy takes. */
 for(int c=START,n=0;c!=EXIT&&n<CELLS;n++){
  int next=defense_next(&game,c),x,y,xx,yy;
  if(next==c)break;
  cell_xy(c,&x,&y);cell_xy(next,&xx,&yy);
  segment(&base,x+8,y+8,xx+8,yy+8,1);c=next;
 }
 for(unsigned i=0;i<CELLS;i++)if(game.towers[i].type){
  Tower *t=&game.towers[i];int x,y;cell_xy(i,&x,&y);
  stamp(&base,(t->type==ROCK?3:t->type-BOLT)*ART_TOWER,x,y,ART_TOWER,ART_TOWER);
  /* upgrade pips on the plinth */
  if(t->type!=ROCK)for(int level=0;level<t->level;level++)box(&base,x+4+level*3,y+14,2,1,GOLD);
 }
 box(&base,0,FIELD_Y+(START/COLS)*TILE+3,5,10,LEAF);
 box(&base,WIDTH-5,FIELD_Y+(EXIT/COLS)*TILE+3,5,10,RED);
 box(&base,0,0,WIDTH,FIELD_Y,INK);box(&base,0,BOTTOM,WIDTH,HEIGHT-BOTTOM,INK);
 backdrop_revision=game.revision;
 WaitBlit();
}
static void draw_game(void){
 char text[88];
 if(backdrop_revision!=game.revision)static_field();
 rp.BitMap=pages[draw]->sb_BitMap;
 BltBitMap(backdrop,0,0,rp.BitMap,0,0,WIDTH,HEIGHT,0xc0,0xf,NULL);
 WaitBlit();
 snprintf(text,sizeof(text),"WAVE %u/%u  CORE %u  CREDITS %u",game.wave,WAVES,game.lives,game.credits);
 label(&rp,6,12,text,WHITE);
 for(int i=0;i<MAX_SHOTS;i++)if(game.shots[i].ttl){
  const Shot *s=&game.shots[i];
  segment(&rp,s->x,s->y,s->tx,s->ty,s->kind==FROST?ICE:GOLD);
 }
 for(int i=0;i<MAX_ENEMIES;i++)if(game.enemies[i].live){
  const Enemy *e=&game.enemies[i];int x,y;enemy_position(e,&x,&y);
  /* the walking frame follows its progress through the tile */
  int k=e->kind<3?e->kind:0,f=(e->progress>>2)&1,z=e->slow?1:0;
  x-=ART_ENEMY_W/2;y-=ART_ENEMY_H/2;
  if(x<0)x=0;
  if(x>WIDTH-ART_ENEMY_W)x=WIDTH-ART_ENEMY_W;
  if(y<FIELD_Y)y=FIELD_Y;
  if(y>BOTTOM-ART_ENEMY_H)y=BOTTOM-ART_ENEMY_H;
  stamp(&rp,4*ART_TOWER+((z*3+k)*2+f)*ART_ENEMY_W,x,y,ART_ENEMY_W,ART_ENEMY_H);
 }
 for(int pass=0;pass<2;pass++){
  int marked=pass?selected:hover;
  if(marked<0||(pass==0&&marked==selected))continue;
  int x,y,pen=pass?GOLD:WHITE;cell_xy(marked,&x,&y);
  segment(&rp,x,y,x+15,y,pen);segment(&rp,x,y+15,x+15,y+15,pen);
  segment(&rp,x,y,x,y+15,pen);segment(&rp,x+15,y,x+15,y+15,pen);
 }
 if(game.state==DEFEAT||game.state==VICTORY){
  box(&rp,56,66,208,54,INK);
  label(&rp,72,81,game.state==VICTORY?"THE CORE IS SAFE":"THE CORE WAS LOST",game.state==VICTORY?LIME:RED);
  snprintf(text,sizeof(text),"SCORE %u   KILLS %u",game.score,game.kills);
  label(&rp,72,96,text,WHITE);label(&rp,72,112,"R RETRY   ESC QUIT",GOLD);
 }
 label(&rp,4,187,notice,WHITE);
 if(selected>=0){
  Tower *t=&game.towers[selected];
  if(t->level<3)snprintf(text,sizeof(text),"%s L%u  U:%u S:%u  SPACE WAVE",tower_name[t->type],t->level,
       tower_cost[t->type]*t->level/2,t->paid/2);
  else snprintf(text,sizeof(text),"%s L3 MAX  S:%u  SPACE WAVE",tower_name[t->type],t->paid/2);
 }else snprintf(text,sizeof(text),"1-3 %s %u  SPACE START WAVE",tower_name[kind],tower_cost[kind]);
 label(&rp,4,197,text,GOLD);
 WaitBlit();
 while(!ChangeScreenBuffer(screen,pages[draw]))WaitTOF();
 WaitTOF();displayed=draw;draw^=1;
}
static int locate(int x,int y){
 if(x<0||x>=WIDTH||y<FIELD_Y||y>=BOTTOM)return -1;
 return ((y-FIELD_Y)/TILE)*COLS+x/TILE;
}
static void feedback(int result,const char *success){
 static const char *const message[]={"","NOT ENOUGH CREDITS","TILE OCCUPIED","KEEP A ROUTE TO THE CORE","MAXIMUM TOWER LEVEL"};
 notice=result==OK?success:message[result];
}
static int poll(void){
 struct IntuiMessage *m;
 int quit=0;
 hover=locate(window->MouseX,window->MouseY);
 while((m=(struct IntuiMessage *)GetMsg(window->UserPort))){
  ULONG class=m->Class;UWORD code=m->Code;int x=m->MouseX,y=m->MouseY;
  ReplyMsg((struct Message *)m);
  if(class==IDCMP_RAWKEY){
   if(code==0x45)quit=1;
   if(code==0x13&&(game.state==DEFEAT||game.state==VICTORY)){defense_start(&game);backdrop_revision=0;selected=-1;notice="PLACE TOWERS, THEN START WAVE 1";}
   if(code>=1&&code<=3){kind=code;selected=-1;notice=tower_name[kind];}
   if(code==0x40&&game.state==BUILD){defense_wave(&game);notice="WAVE INCOMING";}
   if((game.state==BUILD||game.state==ATTACK)&&selected>=0){
    if(code==0x16)feedback(defense_upgrade(&game,selected),"TOWER UPGRADED");
    if(code==0x21){
     int result=defense_sell(&game,selected);
     if(result==OK)selected=-1;
     feedback(result,"TOWER SOLD");
    }
   }
  }
  if(class==IDCMP_MOUSEBUTTONS){
   int cell=locate(x,y);
   if(code==MENUDOWN){selected=-1;notice="SELECT A TOWER OR AN EMPTY TILE";}
   if(code==SELECTDOWN&&cell>=0&&(game.state==BUILD||game.state==ATTACK)){
    Tower *t=&game.towers[cell];
    if(t->type>=BOLT&&t->type<=MORTAR){selected=cell;notice="U UPGRADES   S SELLS";}
    else{
     int result=defense_place(&game,cell,kind);
     if(result==OK)selected=cell;
     feedback(result,"TOWER BUILT");
    }
   }
  }
 }
 return !quit;
}
static int open_game(void){
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",39);
 IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",39);
 if(!GfxBase||!IntuitionBase)return 0;
 timer_port=CreateMsgPort();
 if(timer_port)timer=(struct timerequest *)CreateIORequest(timer_port,sizeof(*timer));
 if(!timer||OpenDevice(TIMERNAME,UNIT_WAITECLOCK,(struct IORequest *)timer,0))return 0;
 TimerBase=timer->tr_node.io_Device;
 screen=OpenScreenTags(NULL,SA_DisplayID,LORES_KEY,SA_Width,WIDTH,SA_Height,HEIGHT,
   SA_Quiet,TRUE,SA_ShowTitle,FALSE,SA_Depth,4,SA_Type,CUSTOMSCREEN,TAG_DONE);
 if(!screen)return 0;
 LoadRGB4(&screen->ViewPort,(UWORD *)palette,16);
 window=OpenWindowTags(NULL,WA_CustomScreen,(ULONG)screen,WA_Width,WIDTH,WA_Height,HEIGHT,
   WA_Borderless,TRUE,WA_Activate,TRUE,WA_RMBTrap,TRUE,WA_ReportMouse,TRUE,
   WA_IDCMP,IDCMP_RAWKEY|IDCMP_MOUSEBUTTONS|IDCMP_MOUSEMOVE,TAG_DONE);
 if(!window)return 0;
 pages[0]=AllocScreenBuffer(screen,NULL,SB_SCREEN_BITMAP);
 pages[1]=AllocScreenBuffer(screen,NULL,SB_COPY_BITMAP);
 backdrop=AllocBitMap(WIDTH,HEIGHT,4,BMF_CLEAR,screen->RastPort.BitMap);
 if(!pages[0]||!pages[1]||!backdrop||!make_sheet())return 0;
 InitRastPort(&base);base.BitMap=backdrop;InitRastPort(&rp);
 SetFont(&rp,screen->RastPort.Font);SetDrMd(&rp,JAM1);
 return 1;
}
static void cleanup(void){
 if(window)CloseWindow(window);
 if(screen){
  WaitBlit();
  if(displayed){while(!ChangeScreenBuffer(screen,pages[0]))WaitTOF();WaitTOF();WaitTOF();}
  if(backdrop)FreeBitMap(backdrop);
  if(sheet)FreeBitMap(sheet);
  if(sheet_mask)FreeRaster(sheet_mask,SHEET_W,SHEET_H);
  if(pages[1])FreeScreenBuffer(screen,pages[1]);
  if(pages[0])FreeScreenBuffer(screen,pages[0]);
  CloseScreen(screen);
 }
 if(TimerBase)CloseDevice((struct IORequest *)timer);
 if(timer)DeleteIORequest((struct IORequest *)timer);
 if(timer_port)DeleteMsgPort(timer_port);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);
 if(GfxBase)CloseLibrary((struct Library *)GfxBase);
}
int main(int argc,char **argv){
 int smoke=argc>1&&!strcmp(argv[1],"SMOKE");
 struct EClockVal now,previous;
 unsigned steps=0;
 ULONG carry=0;
 if(!open_game()){cleanup();puts("Miggy needs an AmigaOS 3.x screen and timer.device.");return 20;}
 ULONG period=ReadEClock(&previous)/25;
 if(!period){cleanup();return 20;}
 defense_start(&game);
 if(smoke){defense_place(&game,61,BOLT);defense_place(&game,62,MORTAR);defense_wave(&game);}
 while(poll()){
  ReadEClock(&now);ULONG elapsed=now.ev_lo-previous.ev_lo;
  previous=now;carry+=elapsed>4*period?4*period:elapsed;
  if(carry<period){WaitTOF();continue;}
  int state=game.state;
  while(carry>=period){defense_tick(&game);carry-=period;steps++;}
  if(state==ATTACK&&game.state==BUILD)notice="WAVE CLEAR. BUILD OR PRESS SPACE.";
  if(game.state==VICTORY)notice="ALL EIGHT WAVES CLEARED";
  if(game.state==DEFEAT)notice="R TO TRY AGAIN";
  draw_game();
  if(smoke&&steps>=120)break;
 }
 if(smoke)printf("Miggy wave=%u ticks=%u kills=%u\n",game.wave,steps,game.kills);
 cleanup();return 0;
}
