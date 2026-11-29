#ifndef MIGGY_DEFENSE_H
#define MIGGY_DEFENSE_H
#include <stdint.h>
enum { COLS=20, ROWS=10, CELLS=COLS*ROWS, MAX_ENEMIES=48, MAX_SHOTS=80 };
enum { BOLT=1, FROST, MORTAR, ROCK=255 };
enum { BUILD, ATTACK, VICTORY, DEFEAT };
enum { START=4*COLS, EXIT=6*COLS+COLS-1, WAVES=8, TILE=16, FIELD_Y=18 };
enum { OK, NO_CREDITS, OCCUPIED, BLOCKED, MAX_LEVEL };
typedef struct { uint8_t type,level,wait;uint16_t paid; } Tower;
typedef struct { uint8_t live,cell,next,progress,kind,slow; int16_t hp; } Enemy;
typedef struct { uint16_t x,tx;uint8_t ttl,y,ty,kind; } Shot;
typedef struct {
 Tower towers[CELLS];
 uint8_t distance[CELLS];
 Enemy enemies[MAX_ENEMIES];
 Shot shots[MAX_SHOTS];
 unsigned credits,lives,wave,remaining,spawn_wait,kills,score,revision;
 int state;
} Defense;
extern const unsigned tower_cost[4];
extern const char *const tower_name[4];
void defense_start(Defense *d);
int defense_place(Defense *d,unsigned cell,unsigned type);
int defense_upgrade(Defense *d,unsigned cell);
int defense_sell(Defense *d,unsigned cell);
void defense_wave(Defense *d);
void defense_tick(Defense *d);
int defense_next(const Defense *d,int cell);
void enemy_position(const Enemy *e,int *x,int *y);
#endif
