#ifndef MIGGY_DEFENSE_H
#define MIGGY_DEFENSE_H
#include <stdint.h>
/* The rules, with no Amiga in them.
 *
 * The desk is 40 x 20 cells of 8 pixels, with a wall of cells round it. A
 * tower covers 2 x 2 cells and may stand on any of them, so towers can be put
 * half a tower out of line: that is what makes a good maze. */
enum { COLS=42, ROWS=22, CELLS=COLS*ROWS, CELL=8, FIELD_W=320, FIELD_H=160 };
enum { MAX_ENEMIES=72, MAX_SHOTS=48, MAX_TOWERS=200, HZ=25 };
enum { BOLT=1, SPRAY, MORTAR, FLAK, SHOCK, FROST, BOOST, TOWERS=BOOST, TOP_LEVEL=5 };
enum { BEETLE, ANT, SPIDER, BRUTE, WASP, MOTHER, MITE, BOSS, KINDS };
enum { BUILD, ATTACK, VICTORY, DEFEAT };
enum { OK, NO_CREDITS, OCCUPIED, BLOCKED, MAX_LEVEL };
enum { DESK, CROSSING, CLUTTER, MAPS };
enum { EASY, NORMAL, HARD, LEVELS };
enum { NOBODY=0, BLOCK=255 };           /* in grid[]: else a tower's number + 1 */
enum { FAR_OFF=0xffff, STEP=128 };
typedef struct { uint8_t type,level,wait,busy,full,boost;int16_t x,y;uint16_t cell;uint16_t paid; } Tower;
/* prog: 0 to STEP on the way from cell to next. x, y: where it is, in pixels. */
typedef struct { uint8_t live,kind,route,slow,cold,stun;uint16_t cell,next,left;int16_t prog,x,y;int32_t hp,full; } Enemy;
typedef struct { int16_t x,y,tx,ty;uint8_t ttl,kind; } Shot;
typedef struct {
 uint8_t grid[CELLS];
 uint16_t distance[2][CELLS];           /* to route 0's and route 1's way out */
 Tower towers[MAX_TOWERS];
 Enemy enemies[MAX_ENEMIES];
 Shot shots[MAX_SHOTS];
 uint32_t credits,score,kills,random;
 unsigned lives,wave,waves,remaining,spawn_wait,revision,next_wave,early,leaks;
 int state,map,level,routes,endless,wave_kind,top;   /* top: towers used so far */
} Defense;
struct tower_kind { const char *name,*about;uint16_t cost;uint8_t range,reload;uint16_t damage;uint8_t ground,air; };
struct enemy_kind { const char *name,*about;uint8_t speed;uint8_t health;uint8_t gold; };
extern const struct tower_kind tower_kind[TOWERS+1];
extern const struct enemy_kind enemy_kind[KINDS];
extern const char *const map_name[MAPS],*const level_name[LEVELS];
void defense_start(Defense *d,int map,int level);
int defense_stone(int map,int i);                      /* top left of a map's stones, or -1 */
int defense_fits(const Defense *d,int cell);          /* cell: the tower's top left */
int defense_place(Defense *d,int cell,int type);      /* OK, or why not */
int defense_at(const Defense *d,int cell);            /* the tower there, or -1 */
unsigned defense_upgrade_cost(const Tower *t);
unsigned defense_value(const Defense *d,const Tower *t);
unsigned defense_damage(const Tower *t);
unsigned defense_range(const Tower *t);
int defense_upgrade(Defense *d,int tower);
int defense_sell(Defense *d,int tower);
void defense_wave(Defense *d);                        /* start, or send the next one early */
int defense_kind(unsigned wave);                      /* what comes in a wave */
unsigned defense_count(const Defense *d,unsigned wave);
void defense_tick(Defense *d);
int defense_next(const Defense *d,int route,int cell);
int defense_door(const Defense *d,int route,int i);   /* its four cells in */
#endif
