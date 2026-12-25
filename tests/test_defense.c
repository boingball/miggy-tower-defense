#include "defense.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int at(int col,int row){return (row+1)*COLS+col+1;}
static Defense d;
static void walk(void)
{
 for(int m=0;m<MAPS;m++){defense_start(&d,m,NORMAL);assert(d.routes==(m==CROSSING?2:1));
  for(int r=0;r<d.routes;r++)for(int i=0;i<4;i++){int c=defense_door(&d,r,i),n=0;
   while(d.distance[r][c]&&n++<CELLS){int next=defense_next(&d,r,c);assert(next!=c&&!d.grid[next]&&d.distance[r][next]<d.distance[r][c]);c=next;}
   assert(!d.distance[r][c]);}}
}
static void building(void)
{
 defense_start(&d,DESK,NORMAL);
 assert(!defense_fits(&d,at(0,8))&&!defense_fits(&d,at(0,7))&&defense_fits(&d,at(0,6))&&!defense_fits(&d,at(39,0))&&!defense_fits(&d,at(0,19))&&!defense_fits(&d,-1)&&!defense_fits(&d,CELLS));
 assert(defense_place(&d,at(5,5),BOOST)==OK&&d.credits==10);
 assert(defense_place(&d,at(6,6),BOLT)==OCCUPIED&&defense_place(&d,at(7,6),MORTAR)==NO_CREDITS);
 assert(defense_place(&d,at(7,6),BOLT)==OK&&d.top==2&&d.towers[1].boost==4&&defense_damage(&d.towers[1])==12);   /* half a tile out of line */
 assert(defense_at(&d,at(8,7))==1&&defense_at(&d,at(9,7))==-1);
 assert(defense_sell(&d,0)==OK&&d.credits==85&&!d.towers[1].boost&&!d.grid[at(5,5)]);   /* all back before the first wave */
 assert(defense_upgrade(&d,1)==OK&&d.towers[1].level==2&&d.credits==80);
 d.credits=10000;for(int i=0;i<2;i++)defense_tick(&d);
 for(int l=2;l<TOP_LEVEL;l++){unsigned cost=defense_upgrade_cost(&d.towers[1]),had=d.credits;assert(defense_upgrade(&d,1)==OK&&d.credits==had-cost);defense_tick(&d);defense_tick(&d);}
 assert(defense_upgrade(&d,1)==MAX_LEVEL&&defense_damage(&d.towers[1])==240);
 /* A wall may not shut the way; a refused tower leaves nothing behind. */
 defense_start(&d,DESK,NORMAL);d.credits=10000;
 for(int r=0;r<9;r++)assert(defense_place(&d,at(20,r*2),BOLT)==OK);
 static Defense before;before=d;assert(defense_place(&d,at(20,18),BOLT)==BLOCKED&&!memcmp(&before,&d,sizeof(d)));
 assert(d.distance[0][defense_door(&d,0,0)]>50);           /* and the maze is a longer walk */
 for(int c=0;c<CELLS;c++)defense_place(&d,c,1+c%TOWERS);
 for(int i=0;i<4;i++)assert(d.distance[0][defense_door(&d,0,i)]!=FAR_OFF);
}
/* Bugs walk round towers built in front of them, and are never walled in. */
static void chase(void)
{
 defense_start(&d,CROSSING,HARD);d.credits=100000;d.lives=1000;srand(4);defense_wave(&d);
 for(int t=0;t<30000;t++){
  if(!(t%7)){int c=at(rand()%39,rand()%19),n;if(t%14)defense_place(&d,c,1+rand()%TOWERS);else if((n=defense_at(&d,c))>=0){if(rand()&1)defense_sell(&d,n);else defense_upgrade(&d,n);}}
  d.credits=100000;d.lives=1000;defense_tick(&d);if(d.state==VICTORY){d.endless=1;d.state=ATTACK;d.next_wave=1;}
  for(int i=0;i<MAX_ENEMIES;i++){Enemy *e=&d.enemies[i];if(!e->live)continue;
   assert(e->hp>0&&e->hp<=e->full&&e->x>=0&&e->x<=FIELD_W&&e->y>=0&&e->y<=FIELD_H);
   if(e->kind!=WASP)assert(!d.grid[e->cell]&&!d.grid[e->next]&&d.distance[e->route][e->cell]!=FAR_OFF);}
  for(int c=0;c<CELLS;c++){int n=defense_at(&d,c);if(n>=0)assert(n<d.top&&d.towers[n].type);}
 }
 assert(d.kills>300);
}
static void kinds(void)
{
 /* Only some towers reach a wasp; cold leaves a brute alone; mothers carry mites. */
 for(int t=BOLT;t<=FROST;t++)for(int k=0;k<KINDS;k++){
  defense_start(&d,DESK,EASY);d.credits=1000;assert(defense_place(&d,at(4,9),t)==OK);
  defense_wave(&d);d.wave_kind=k;d.remaining=1;d.next_wave=0;unsigned hurt=0,cold=0,mites=0;
  for(int i=0;i<400&&d.state==ATTACK;i++){defense_tick(&d);for(int n=0;n<MAX_ENEMIES;n++){const Enemy *e=&d.enemies[n];if(e->live){hurt|=e->hp<e->full;cold|=e->slow;mites|=k==MOTHER&&e->kind==MITE;}}}
  hurt|=d.kills;
  assert(!!hurt==(k==WASP?tower_kind[t].air:tower_kind[t].ground));assert(!!cold==(t==FROST&&k!=WASP&&k!=BRUTE));
  if(k==MOTHER&&d.kills&&tower_kind[t].ground)assert(mites);}
 defense_start(&d,DESK,NORMAL);defense_wave(&d);unsigned long gold=d.credits;
 while(d.remaining)defense_tick(&d);
 defense_wave(&d);assert(d.wave==2&&d.score>0&&d.credits>=gold);   /* sent early: more points */
 defense_wave(&d);assert(d.wave==2);                                /* not while they come in */
}
/* Players: nothing built; a snake of towers; towers dotted about the middle. */
static int plan[200][2],plans;
static void think(int style)
{
 plans=0;
 if(style==1)for(int k=0;k<9;k++)for(int r=0;r<9;r++){plan[plans][0]=4+k*4;plan[plans++][1]=k&1?18-r*2:r*2;}
 if(style==2){for(int r=0;r<19;r+=3)for(int c=2;c<37;c+=3){plan[plans][0]=c;plan[plans++][1]=r;}
  for(int i=0;i<plans;i++)for(int k=i+1;k<plans;k++)if(abs(plan[k][0]-19)+abs(plan[k][1]-9)<abs(plan[i][0]-19)+abs(plan[i][1]-9))for(int z=0;z<2;z++){int t=plan[i][z];plan[i][z]=plan[k][z];plan[k][z]=t;}}
}
static int play(int map,int level,int style)
{
 static const int mix[]={BOLT,BOLT,SPRAY,BOLT,MORTAR,BOLT,FLAK,FROST,SPRAY,MORTAR,SHOCK,SPRAY,BOLT,FLAK};int next=0,tries=0;
 defense_start(&d,map,level);think(style);defense_wave(&d);
 while(d.state==ATTACK){
  if(!(tries++&7)){int bought=0;
   if(next<plans&&(next<14||tries&8)){int t=mix[next%14];
    if(d.credits>=tower_kind[t].cost){if(defense_place(&d,at(plan[next][0],plan[next][1]),t)!=NO_CREDITS)next++;bought=1;}else if(next<14)bought=1;}
   if(!bought){int b=-1;for(int i=0;i<d.top;i++)if(d.towers[i].type&&d.towers[i].level<TOP_LEVEL&&!d.towers[i].busy&&(b<0||defense_upgrade_cost(&d.towers[i])<defense_upgrade_cost(&d.towers[b])))b=i;if(b>=0)defense_upgrade(&d,b);}}
  defense_tick(&d);
 }
 static const char *const who[]={"nothing","a snake","dots"};
 printf("%-10s %-6s %-7s: %s at wave %u of %u, %u lives, score %lu\n",map_name[map],level_name[level],who[style],d.state==VICTORY?"won ":"lost",d.wave,d.waves,d.lives,(unsigned long)d.score);
 return d.state==VICTORY;
}
int main(void)
{
 walk();building();chase();kinds();
 for(int m=0;m<MAPS;m++)for(int l=0;l<LEVELS;l++){assert(!play(m,l,0)&&d.wave<4);assert(play(m,l,2)==(l!=HARD));if(m!=CROSSING&&l==EASY)assert(play(m,l,1));}
 play(DESK,HARD,1);assert(d.wave>30);
 defense_start(&d,DESK,EASY);assert(play(DESK,EASY,1));d.endless=1;d.state=ATTACK;defense_wave(&d);assert(d.wave==21&&d.remaining);
 puts("Miggy: routes, building, blocking, bugs against towers and every map and level passed.");return 0;
}
