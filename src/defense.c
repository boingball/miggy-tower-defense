#include "defense.h"
#include <string.h>

const struct tower_kind tower_kind[TOWERS+1]={{0},
 {"BOLT","CHEAP. HITS ANYTHING",5,44,20,10,1,1},
 {"SPRAY","VERY QUICK, SHORT RANGE",15,40,6,6,1,1},
 {"MORTAR","HITS A CROWD. NOT FLYERS",20,64,36,14,1,0},
 {"FLAK","FOUR AT ONCE. FLYERS ONLY",30,60,20,16,0,1},
 {"SHOCK","HITS ALL ROUND IT, STUNS",30,24,30,14,1,0},
 {"FROST","SLOWS THEM ALL. NOT FLYERS",40,40,22,4,1,0},
 {"BOOST","TOWERS TOUCHING IT HIT HARDER",80,20,0,0,0,0},
};
/* speed: 128ths of a cell a tick; health and gold: against a beetle's 16 and 4 */
const struct enemy_kind enemy_kind[KINDS]={
 {"BEETLES","",14,16,4},
 {"ANTS","THEY COME IN A CROWD",14,12,3},
 {"SPIDERS","QUICK",26,12,4},
 {"BRUTES","COLD DOES NOTHING TO THEM",12,20,5},
 {"WASPS","THEY FLY OVER YOUR MAZE",13,13,5},
 {"MOTHERS","TWO MITES COME OUT OF EACH",12,18,4},
 {"MITES","",18,6,1},
 {"A GIANT","SLOW, AND VERY TOUGH",9,160,60},
};
const char *const map_name[MAPS]={"THE DESK","CROSSROADS","CLUTTER"};
const char *const level_name[LEVELS]={"EASY","NORMAL","HARD"};
static const uint8_t level_waves[LEVELS]={20,30,40},level_growth[LEVELS]={12,16,18},level_lives[LEVELS]={20,20,15};
static const uint16_t level_credits[LEVELS]={120,90,80};

static int at(int col,int row){return (row+1)*COLS+col+1;}
static unsigned chance(Defense *d,unsigned n){d->random=d->random*1103515245+12345;return (unsigned)(d->random>>16)%n;}
int defense_door(const Defense *d,int route,int i){(void)d;return route?at(18+i,0):at(0,8+i);}
static int exit_cell(int route,int i){return route?at(18+i,19):at(39,8+i);}
static void routes(const Defense *d,int route,uint16_t *distance)
{
 static uint16_t queue[CELLS];static const int8_t step[4]={1,COLS,-COLS,-1};
 unsigned head=0,tail=0;const uint8_t *grid=d->grid;
 for(int i=0;i<CELLS;i++)distance[i]=FAR_OFF;
 for(int i=0;i<4;i++){int c=exit_cell(route,i);distance[c]=0;queue[tail++]=(uint16_t)c;}
 while(head<tail){int c=queue[head++];unsigned far_=distance[c]+1u;
  for(int k=0;k<4;k++){int n=c+step[k];if(!grid[n]&&distance[n]==FAR_OFF){distance[n]=(uint16_t)far_;queue[tail++]=(uint16_t)n;}}}
}
/* One cell on: the one nearest the way out, corners cut where there is room. */
int defense_next(const Defense *d,int route,int cell)
{
 static const int8_t step[8]={1,COLS,-COLS,-1,COLS+1,-COLS+1,COLS-1,-COLS-1};
 const uint16_t *far_=d->distance[route];unsigned best=far_[cell];int to=cell;
 if(best==FAR_OFF)return cell;
 for(int k=0;k<8;k++){int n=cell+step[k];
  if(far_[n]>=best)continue;
  if(k>=4){int dy=step[k]>0?COLS:-COLS,dx=step[k]-dy;if(d->grid[cell+dx]||d->grid[cell+dy])continue;}
  best=far_[n];to=n;}
 return to;
}
static void place_enemy(Enemy *e)
{
 int c=e->cell%COLS-1,r=e->cell/COLS-1,dc=e->next%COLS-1-c,dr=e->next/COLS-1-r;
 e->x=(int16_t)(c*CELL+4+dc*e->prog/16);e->y=(int16_t)(r*CELL+4+dr*e->prog/16);
}
int defense_stone(int map,int i)
{
 static const uint8_t mess[][2]={{8,3},{10,3},{8,13},{14,8},{14,10},{20,2},{22,15},{24,15},{28,7},{28,9},{33,3},{32,14},{5,17},{19,17},{36,17}};
 return map==CLUTTER&&i<(int)(sizeof(mess)/2)?at(mess[i][0],mess[i][1]):-1;
}
void defense_start(Defense *d,int map,int level)
{
 memset(d,0,sizeof(*d));
 for(int i=0;i<COLS;i++)d->grid[i]=d->grid[CELLS-1-i]=BLOCK;
 for(int i=0;i<ROWS;i++)d->grid[i*COLS]=d->grid[i*COLS+COLS-1]=BLOCK;
 d->map=map;d->level=level;d->routes=map==CROSSING?2:1;
 for(int i=0,c;(c=defense_stone(map,i))>=0;i++)for(int k=0;k<4;k++)d->grid[c+(k&1)+(k>>1)*COLS]=BLOCK;
 d->waves=level_waves[level];d->lives=level_lives[level];d->credits=level_credits[level];d->state=BUILD;d->revision=1;d->random=1;
 for(int r=0;r<d->routes;r++)routes(d,r,d->distance[r]);
}
int defense_at(const Defense *d,int cell){int v=cell>=0&&cell<CELLS?d->grid[cell]:0;return v&&v!=BLOCK?v-1:-1;}
static const int8_t four[4]={0,1,COLS,COLS+1};
int defense_fits(const Defense *d,int cell)
{
 int col=cell%COLS-1,row=cell/COLS-1;
 if(cell<0||cell>=CELLS||col<0||row<0||col>38||row>18)return 0;
 for(int k=0;k<4;k++){int c=cell+four[k];
  if(d->grid[c])return 0;
  for(int r=0;r<d->routes;r++)for(int i=0;i<4;i++)if(c==defense_door(d,r,i)||c==exit_cell(r,i))return 0;}
 for(int i=0;i<MAX_ENEMIES;i++){const Enemy *e=&d->enemies[i];if(e->live&&e->kind!=WASP)for(int k=0;k<4;k++)if(e->cell==cell+four[k]||e->next==cell+four[k])return 0;}
 return 1;
}
/* What the boosters touching each tower add, in sixteenths. */
static void boosts(Defense *d)
{
 for(int i=0;i<d->top;i++){Tower *t=&d->towers[i];int sum=0;if(!t->type)continue;
  for(int k=0;k<d->top;k++){const Tower *b=&d->towers[k];int dx=b->x-t->x,dy=b->y-t->y;if(b->type==BOOST&&k!=i&&dx>=-16&&dx<=16&&dy>=-16&&dy<=16)sum+=2+2*b->level;}
  t->boost=(uint8_t)(sum>48?48:sum);}
}
int defense_place(Defense *d,int cell,int type)
{
 static uint16_t distance[2][CELLS];int n=0;
 if(type<BOLT||type>TOWERS||!defense_fits(d,cell))return OCCUPIED;
 if(d->credits<tower_kind[type].cost)return NO_CREDITS;
 while(n<MAX_TOWERS&&d->towers[n].type)n++;
 if(n==MAX_TOWERS)return OCCUPIED;
 for(int k=0;k<4;k++)d->grid[cell+four[k]]=(uint8_t)(n+1);
 for(int r=0;r<d->routes;r++){
  routes(d,r,distance[r]);
  for(int i=0;i<4;i++)if(distance[r][defense_door(d,r,i)]==FAR_OFF)goto blocked;
 }
 for(int i=0;i<MAX_ENEMIES;i++){const Enemy *e=&d->enemies[i];if(e->live&&e->kind!=WASP&&distance[e->route][e->next]==FAR_OFF)goto blocked;}
 for(int r=0;r<d->routes;r++)memcpy(d->distance[r],distance[r],sizeof(distance[r]));
 d->credits-=tower_kind[type].cost;
 d->towers[n]=(Tower){.type=(uint8_t)type,.level=1,.x=(int16_t)((cell%COLS-1)*CELL+8),.y=(int16_t)((cell/COLS-1)*CELL+8),.cell=(uint16_t)cell,.paid=tower_kind[type].cost};
 if(n>=d->top)d->top=n+1;
 boosts(d);d->revision++;return OK;
blocked:
 for(int k=0;k<4;k++)d->grid[cell+four[k]]=0;
 return BLOCKED;
}
unsigned defense_upgrade_cost(const Tower *t){return t->level>=TOP_LEVEL?0:(unsigned)tower_kind[t->type].cost<<(t->level-1);}
/* All of it back before the first wave; three quarters after. */
unsigned defense_value(const Defense *d,const Tower *t){return d->wave?t->paid*3u/4:t->paid;}
unsigned defense_damage(const Tower *t){unsigned hit=(unsigned)tower_kind[t->type].damage<<(t->level-1);if(t->level==TOP_LEVEL)hit+=hit/2;return hit+hit*t->boost/16;}
unsigned defense_range(const Tower *t){return tower_kind[t->type].range+(t->type==BOOST?0:(t->level-1)*(t->type==SHOCK?1:3));}
int defense_upgrade(Defense *d,int n)
{
 Tower *t=&d->towers[n];unsigned cost;
 if(n<0||n>=d->top||!t->type||t->busy)return OCCUPIED;
 if(t->level>=TOP_LEVEL)return MAX_LEVEL;
 cost=defense_upgrade_cost(t);if(d->credits<cost)return NO_CREDITS;
 d->credits-=cost;t->paid=(uint16_t)(t->paid+cost);t->level++;
 t->busy=t->full=(uint8_t)(d->wave?t->level*HZ/2:1);    /* it can't fire while the work goes on */
 boosts(d);d->revision++;return OK;
}
int defense_sell(Defense *d,int n)
{
 Tower *t=&d->towers[n];
 if(n<0||n>=d->top||!t->type)return OCCUPIED;
 d->credits+=defense_value(d,t);
 for(int k=0;k<4;k++)d->grid[t->cell+four[k]]=0;
 *t=(Tower){0};while(d->top&&!d->towers[d->top-1].type)d->top--;
 for(int r=0;r<d->routes;r++)routes(d,r,d->distance[r]);
 boosts(d);d->revision++;return OK;
}
int defense_kind(unsigned wave)
{
 static const uint8_t order[10]={BEETLE,ANT,SPIDER,WASP,BRUTE,MOTHER,BEETLE,ANT,WASP,BOSS};
 if(wave%10==7)return wave>10?SPIDER:BEETLE;
 return order[(wave+9)%10];
}
unsigned defense_count(const Defense *d,unsigned wave)
{
 int k=defense_kind(wave);unsigned n=k==BOSS?1+wave/20:k==ANT?14:k==MOTHER?8:10;
 return k!=BOSS&&d->routes==2?n+2:n;
}
static int32_t health(const Defense *d,int kind)
{
 /* A beetle's, growing by level_growth/128 and a bit each wave. */
 uint32_t h=18;for(unsigned w=1;w<d->wave&&h<100000000;w++)h+=h*level_growth[d->level]/128+2;
 if(d->level==EASY)h=h*7/8;
 h=h*enemy_kind[kind].health/16;return (int32_t)(h?h:1);
}
void defense_wave(Defense *d)
{
 if(d->state==VICTORY||d->state==DEFEAT||d->remaining||(d->wave>=d->waves&&!d->endless))return;
 if(d->state==ATTACK){d->score+=d->next_wave/HZ*(5+d->wave);d->credits+=d->next_wave/HZ/6;d->early++;}   /* sent early */
 d->wave++;d->wave_kind=defense_kind(d->wave);d->remaining=defense_count(d,d->wave);d->spawn_wait=1;d->next_wave=(d->wave_kind==BOSS?32:22)*HZ;d->state=ATTACK;
}
static void hatch(Defense *d,int kind,int route,int cell,int next,int prog)
{
 for(int i=0;i<MAX_ENEMIES;i++)if(!d->enemies[i].live){Enemy *e=&d->enemies[i];
  *e=(Enemy){.live=1,.kind=(uint8_t)kind,.route=(uint8_t)route,.cell=(uint16_t)cell,.next=(uint16_t)next,.prog=(int16_t)prog};
  e->full=e->hp=health(d,kind);e->left=d->distance[route][cell];place_enemy(e);return;}
}
static void hit(Defense *d,Enemy *e,unsigned power)
{
 if(!e->live)return;
 e->hp-=(int32_t)power;if(e->hp>0)return;
 e->live=0;d->kills++;d->score+=enemy_kind[e->kind].gold*(4u+d->wave);
 d->credits+=(enemy_kind[e->kind].gold*(8u+d->wave)+chance(d,32))/32;
 if(e->kind==MOTHER)for(int i=0;i<2;i++)hatch(d,MITE,e->route,e->cell,e->next,i?e->prog:e->prog/2);
}
static int splash(int32_t dx,int32_t dy,int reach){return dx<=reach&&dx>=-reach&&dy<=reach&&dy>=-reach&&dx*dx+dy*dy<=reach*reach;}
static void show(Defense *d,int x,int y,int tx,int ty,int kind,int ttl)
{for(int i=0;i<MAX_SHOTS;i++)if(!d->shots[i].ttl){d->shots[i]=(Shot){(int16_t)x,(int16_t)y,(int16_t)tx,(int16_t)ty,(uint8_t)ttl,(uint8_t)kind};return;}}
static void shoot(Defense *d,Tower *t)
{
 const struct tower_kind *k=&tower_kind[t->type];int reach=(int)defense_range(t),x=t->x,y=t->y,many=0;unsigned best=FAR_OFF;Enemy *target=0;
 unsigned power=defense_damage(t);
 for(Enemy *e=d->enemies;e<d->enemies+MAX_ENEMIES;e++){
  if(!e->live||!(e->kind==WASP?k->air:k->ground))continue;
  int dx=e->x-x,dy=e->y-y;
  if(!splash(dx,dy,reach))continue;
  if(t->type==FLAK){hit(d,e,power);show(d,x,y,x+dx,y+dy,FLAK,4);if(++many==4)break;continue;}
  if(t->type==SHOCK||t->type==FROST){many++;
   if(t->type==FROST&&e->kind!=BRUTE){e->slow=(uint8_t)(HZ+t->level*6);if(e->cold<t->level)e->cold=t->level;}
   if(t->type==SHOCK&&e->kind!=BOSS&&!chance(d,8))e->stun=(uint8_t)(8+3*t->level);
   hit(d,e,power);continue;}
  if(e->left<best){best=e->left;target=e;}
 }
 if(target){int tx=target->x,ty=target->y;many=1;show(d,x,y,tx,ty,t->type,t->type==SPRAY?2:t->type==MORTAR?5:3);hit(d,target,power);
  if(t->type==MORTAR)for(Enemy *e=d->enemies;e<d->enemies+MAX_ENEMIES;e++)if(e!=target&&e->live&&e->kind!=WASP&&splash(e->x-tx,e->y-ty,18))hit(d,e,power/2);}
 else if(many&&t->type!=FLAK)show(d,x,y,reach,0,t->type,4);
 t->wait=many?k->reload:3;               /* nobody there: look again soon, not at once */
}
static void leak(Defense *d,Enemy *e)
{
 unsigned cost=e->kind==BOSS?5:1;e->live=0;d->leaks++;
 if(d->lives<=cost){d->lives=0;d->state=DEFEAT;}else d->lives-=cost;
}
void defense_tick(Defense *d)
{
 unsigned active=0;
 for(int i=0;i<MAX_SHOTS;i++)if(d->shots[i].ttl)d->shots[i].ttl--;
 for(int i=0;i<d->top;i++){Tower *t=&d->towers[i];if(t->busy&&!--t->busy)d->revision++;}
 if(d->state!=ATTACK)return;
 if(d->remaining&&!--d->spawn_wait){
  int route=d->routes==2?(int)(d->remaining&1):0,door=defense_door(d,route,(int)chance(d,4)),k=d->wave_kind;
  hatch(d,k,route,door,k==WASP?door:defense_next(d,route,door),0);
  d->remaining--;d->spawn_wait=k==ANT?6:k==BOSS?60:k==SPIDER?16:20;
 }
 if(d->next_wave&&(d->wave<d->waves||d->endless)&&!--d->next_wave){d->next_wave=1;if(!d->remaining){d->next_wave=0;d->early--;defense_wave(d);}}
 for(Enemy *e=d->enemies;e<d->enemies+MAX_ENEMIES;e++)if(e->live){
  int speed=enemy_kind[e->kind].speed;active++;
  if(e->stun){e->stun--;continue;}
  if(e->slow){speed=speed*(13-e->cold-(e->kind==BOSS?-3:0))/20;if(!--e->slow)e->cold=0;}
  if(e->kind==WASP){                    /* straight across, whatever stands there */
   e->prog=(int16_t)(e->prog+speed);int along=e->prog/16,c=e->cell;
   e->x=(int16_t)((c%COLS-1)*CELL+4+(e->route?0:along));e->y=(int16_t)((c/COLS-1)*CELL+4+(e->route?along:0));
   e->left=(uint16_t)(((e->route?FIELD_H:FIELD_W)-along)/CELL);
   if(along>=(e->route?FIELD_H:FIELD_W)-CELL){leak(d,e);if(d->state==DEFEAT)return;}
   continue;}
  int turn=e->next-e->cell;if(turn!=1&&turn!=-1&&turn!=COLS&&turn!=-COLS&&turn)speed=(speed*181+128)>>8;
  e->prog=(int16_t)(e->prog+speed);
  if(e->prog>=STEP||!turn){
   e->cell=e->next;e->prog=(int16_t)(turn?e->prog-STEP:0);
   e->left=d->distance[e->route][e->cell];
   if(!e->left){leak(d,e);if(d->state==DEFEAT)return;continue;}
   e->next=(uint16_t)defense_next(d,e->route,e->cell);
  }
  place_enemy(e);
 }
 for(int i=0;i<d->top;i++){Tower *t=&d->towers[i];
  if(!t->type||t->type==BOOST||t->busy)continue;
  if(t->wait)t->wait--;else shoot(d,t);}
 if(!active&&!d->remaining){
  int last=d->wave>=d->waves&&!d->endless;
  if(last){d->score+=d->lives*50u*(unsigned)(1+d->level);d->state=VICTORY;}
  else if(d->next_wave>5*HZ)d->next_wave=5*HZ;                  /* nothing left to wait for */
 }
}
