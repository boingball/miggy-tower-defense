#include "defense.h"
#include <string.h>

enum { NO_ROUTE=255 };
const unsigned tower_cost[4]={0,40,60,80};
const char *const tower_name[4]={"","BOLT","FROST","MORTAR"};
static const uint8_t range[4]={0,47,43,64},reload[4]={0,11,15,24};
static const uint8_t damage[4]={0,11,5,20};
static const uint8_t wave_size[WAVES]={8,11,14,17,20,23,27,32};
static const uint8_t wave_delay[WAVES]={23,20,19,17,16,15,13,12};
static int neighbor(int cell,int direction){
 int x=cell%COLS,y=cell/COLS;
 switch(direction){
  case 0:return x+1<COLS?cell+1:-1;
  case 1:return y+1<ROWS?cell+COLS:-1;
  case 2:return y>0?cell-COLS:-1;
  default:return x>0?cell-1:-1;
 }
}
static void routes(const Defense *d,uint8_t distance[CELLS]){
 uint8_t queue[CELLS];unsigned head=0,tail=0;
 memset(distance,NO_ROUTE,CELLS);distance[EXIT]=0;queue[tail++]=EXIT;
 while(head<tail){
  int cell=queue[head++];
  for(int dir=0;dir<4;dir++){
   int n=neighbor(cell,dir);
   if(n>=0&&!d->towers[n].type&&distance[n]==NO_ROUTE){
    distance[n]=distance[cell]+1;queue[tail++]=(uint8_t)n;
   }
  }
 }
}
int defense_next(const Defense *d,int cell){
 if(cell<0||cell>=CELLS||d->distance[cell]==NO_ROUTE)return cell;
 for(int dir=0;dir<4;dir++){
  int n=neighbor(cell,dir);
  if(n>=0&&d->distance[n]<d->distance[cell])return n;
 }
 return cell;
}
void defense_start(Defense *d){
 static const uint8_t rocks[]={27,28,51,71,86,106,129,149,160,161,174};
 memset(d,0,sizeof(*d));
 for(unsigned i=0;i<sizeof(rocks);i++)d->towers[rocks[i]].type=ROCK;
 d->credits=150;d->lives=15;d->state=BUILD;d->revision=1;
 routes(d,d->distance);
}
int defense_place(Defense *d,unsigned cell,unsigned type){
 uint8_t distance[CELLS];
 if(cell>=CELLS||cell==START||cell==EXIT||type<BOLT||type>MORTAR||d->towers[cell].type)return OCCUPIED;
 if(d->credits<tower_cost[type])return NO_CREDITS;
 for(int i=0;i<MAX_ENEMIES;i++)if(d->enemies[i].live&&
   (d->enemies[i].cell==cell||d->enemies[i].next==cell))return OCCUPIED;
 d->towers[cell].type=(uint8_t)type;
 routes(d,distance);
 if(distance[START]==NO_ROUTE)goto blocked;
 for(int i=0;i<MAX_ENEMIES;i++)if(d->enemies[i].live&&
   (distance[d->enemies[i].cell]==NO_ROUTE||distance[d->enemies[i].next]==NO_ROUTE))goto blocked;
 d->credits-=tower_cost[type];
 d->towers[cell]=(Tower){(uint8_t)type,1,0,(uint16_t)tower_cost[type]};
 memcpy(d->distance,distance,CELLS);d->revision++;return OK;
blocked:
 d->towers[cell].type=0;return BLOCKED;
}
int defense_upgrade(Defense *d,unsigned cell){
 if(cell>=CELLS)return OCCUPIED;
 Tower *t=&d->towers[cell];
 if(!t->type||t->type>MORTAR)return OCCUPIED;
 if(t->level>=3)return MAX_LEVEL;
 unsigned cost=tower_cost[t->type]*t->level/2;
 if(d->credits<cost)return NO_CREDITS;
 d->credits-=cost;t->paid+=cost;t->level++;d->revision++;return OK;
}
int defense_sell(Defense *d,unsigned cell){
 if(cell>=CELLS||!d->towers[cell].type||d->towers[cell].type>MORTAR)return OCCUPIED;
 d->credits+=d->towers[cell].paid/2;
 d->towers[cell]=(Tower){0};routes(d,d->distance);d->revision++;return OK;
}
void defense_wave(Defense *d){
 if(d->state!=BUILD||d->wave>=WAVES)return;
 d->wave++;d->remaining=wave_size[d->wave-1];d->spawn_wait=1;d->state=ATTACK;
}
void enemy_position(const Enemy *e,int *x,int *y){
 int ex=e->cell%COLS,ey=e->cell/COLS;
 *x=ex*TILE+TILE/2+((int)(e->next%COLS)-ex)*e->progress;
 *y=ey*TILE+TILE/2+FIELD_Y+((int)(e->next/COLS)-ey)*e->progress;
}
static void hit(Defense *d,Enemy *e,unsigned power){
 if(!e->live)return;
 e->hp-=(int)power;
 if(e->hp<=0){
  e->live=0;d->kills++;
  d->score+=10+e->kind*10;d->credits+=7+e->kind*3;
 }
}
static void shoot(Defense *d,unsigned cell,Tower *t){
 int x=cell%COLS*TILE+8,y=cell/COLS*TILE+8+FIELD_Y;
 unsigned reach=range[t->type]+(t->level-1)*7;
 int target=-1,best=CELLS+1,tx=0,ty=0;
 for(int i=0;i<MAX_ENEMIES;i++)if(d->enemies[i].live){
  Enemy *e=&d->enemies[i];int dx,dy;
  if(d->distance[e->next]>=best)continue;
  enemy_position(e,&dx,&dy);dx-=x;dy-=y;
  if(dx*dx+dy*dy<=(int)(reach*reach)){target=i;best=d->distance[e->next];tx=x+dx;ty=y+dy;}
 }
 if(target<0)return;
 t->wait=reload[t->type]-(t->level-1)*2;
 Enemy *e=&d->enemies[target];
 hit(d,e,damage[t->type]*t->level);
 if(t->type==FROST&&e->live)e->slow=18+t->level*5;
 if(t->type==MORTAR)for(int i=0;i<MAX_ENEMIES;i++)if(i!=target&&d->enemies[i].live){
  int ex,ey;enemy_position(&d->enemies[i],&ex,&ey);ex-=tx;ey-=ty;
  if(ex*ex+ey*ey<16*16)hit(d,&d->enemies[i],damage[t->type]*t->level/2);
 }
 for(int i=0;i<MAX_SHOTS;i++)if(!d->shots[i].ttl){
  d->shots[i]=(Shot){(uint16_t)x,(uint16_t)tx,4,(uint8_t)y,(uint8_t)ty,t->type};break;
 }
}
void defense_tick(Defense *d){
 unsigned active=0;
 if(d->state!=ATTACK)return;
 for(int i=0;i<MAX_SHOTS;i++)if(d->shots[i].ttl)d->shots[i].ttl--;
 if(d->remaining&&(!d->spawn_wait||!--d->spawn_wait)){
  for(int i=0;i<MAX_ENEMIES;i++)if(!d->enemies[i].live){
   unsigned k=d->remaining;
   unsigned kind=(d->wave>=3&&k%4==0)?2:d->wave>=2&&k%3==0?1:0;
   d->enemies[i]=(Enemy){1,START,(uint8_t)defense_next(d,START),0,(uint8_t)kind,0,
       (int16_t)(14+d->wave*7+(kind==2?18:0))};
   d->remaining--;d->spawn_wait=wave_delay[d->wave-1];break;
  }
 }
 for(int i=0;i<MAX_ENEMIES;i++)if(d->enemies[i].live){
  Enemy *e=&d->enemies[i];
  /* Normalise at tile boundaries so a route edit takes effect exactly there. */
  unsigned speed=e->kind==1?2:1;
  if(e->slow){if(e->slow&1)speed=0;e->slow--;}
  e->progress+=speed;
  if(e->progress>=TILE){
   e->cell=e->next;e->progress-=TILE;
   if(e->cell==EXIT){
    e->live=0;
    if(!--d->lives){d->state=DEFEAT;return;}
    continue;
   }
   e->next=(uint8_t)defense_next(d,e->cell);
  }
  active++;
 }
 for(unsigned i=0;i<CELLS;i++){
  Tower *t=&d->towers[i];
  if(t->type&&t->type<=MORTAR){if(t->wait)t->wait--;else shoot(d,i,t);}
 }
 if(!active&&!d->remaining){
  d->credits+=20+d->wave*4;
  d->state=d->wave==WAVES?VICTORY:BUILD;
 }
}
