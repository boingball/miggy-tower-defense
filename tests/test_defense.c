#include "defense.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void route_checks(void){
 Defense d;
 defense_start(&d);
 assert(d.distance[START]<255);
 int cell=START,count=0;
 while(cell!=EXIT&&count++<CELLS)cell=defense_next(&d,cell);
 assert(cell==EXIT);
 assert(defense_place(&d,START,BOLT)==OCCUPIED);
 assert(defense_place(&d,EXIT,FROST)==OCCUPIED);
 d.credits=10000;
 int blocked=0;
 for(int y=0;y<ROWS;y++){
  Defense before=d;
  int result=defense_place(&d,y*COLS+10,BOLT);
  if(result==BLOCKED){
   blocked=1;assert(!memcmp(&before,&d,sizeof(d)));
  }
 }
 assert(blocked);
 defense_start(&d);defense_wave(&d);defense_tick(&d);
 assert(d.enemies[0].live);
 assert(defense_place(&d,d.enemies[0].next,BOLT)==OCCUPIED);
}
static void loss(void){
 Defense d;defense_start(&d);d.lives=1;defense_wave(&d);
 for(int i=0;i<3000&&d.state==ATTACK;i++)defense_tick(&d);
 assert(d.state==DEFEAT&&!d.lives);
}
static void victory(void){
 Defense d;defense_start(&d);
 assert(defense_place(&d,3*COLS+2,MORTAR)==OK);
 assert(defense_place(&d,4*COLS+3,BOLT)==OK);
 assert(defense_upgrade(&d,4*COLS+3)==OK);
 assert(defense_sell(&d,4*COLS+3)==OK);
 assert(defense_place(&d,4*COLS+3,BOLT)==OK);
 for(unsigned wave=1;wave<=WAVES;wave++){
  if(wave>=2){
   while(d.credits>=20&&defense_upgrade(&d,3*COLS+2)==OK){}
   while(d.credits>=20&&defense_upgrade(&d,4*COLS+3)==OK){}
   if(d.credits>=tower_cost[FROST])defense_place(&d,4*COLS+2,FROST);
   if(d.credits>=tower_cost[MORTAR])defense_place(&d,5*COLS+5,MORTAR);
   if(d.credits>=tower_cost[MORTAR])defense_place(&d,4*COLS+7,MORTAR);
   if(d.credits>=tower_cost[MORTAR])defense_place(&d,5*COLS+10,MORTAR);
  }
  defense_wave(&d);
  for(int i=0;i<4500&&d.state==ATTACK;i++)defense_tick(&d);
  printf("wave %u kills %u lives %u credits %u\n",wave,d.kills,d.lives,d.credits);
  assert(d.wave==wave&&d.state==(wave==WAVES?VICTORY:BUILD));
 }
}
int main(void){
 route_checks();loss();victory();puts("Miggy: route rollback, occupied tile, upgrades, loss and eight-wave victory passed.");return 0;
}
