#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <intuition/intuition.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/timer.h>

#define SCREEN_WIDTH 640
#define SCREEN_HEIGHT 512
#define GRID_SIZE 32
#define MAX_TOWERS 50
#define MAX_ENEMIES 10
#define MAX_BULLETS 100
#define TOWER_COLOR 2  // Red
#define BULLET_COLOR 3  // Blue
#define ENEMY_COLOR 4   // Green
#define BACKGROUND_COLOR 0
#define LIFE_COLOR 5    // Yellow for lives display
#define STATUS_BAR_HEIGHT 16
#define RENDER_FREQUENCY 2
#define TRAPPED_THRESHOLD 12         // Number of frames with minimal movement to consider trapped
#define PATH_CACHE_SIZE 256
struct {
    int x;
    int y;
    int direction;
    int result;
    int valid;
} path_cache[PATH_CACHE_SIZE];

// Fix the lives issue by resetting player_lives in both the global declaration and at the start of main()
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Screen *screen;
struct Window *window;
struct RastPort *rastport;

// Use double buffering to reduce flicker
struct RastPort offscreen_rastport;
struct BitMap *offscreen_bitmap = NULL;

struct Tower {
    int x, y;
    int range;
    int damage;
    int cooldown;
    int cooldown_timer;
};

struct Enemy {
    int x, y;
    int health;
    int speed;
    int direction;   // 0 = right, 1 = down, 2 = left, 3 = up
    int active;
};

struct Bullet {
    int x, y;
    int target_enemy;
    int damage;
    int speed;
    int active;
};

// Global variables - IMPORTANT: All global values are reset to their defaults here
struct Tower towers[MAX_TOWERS];
struct Enemy enemies[MAX_ENEMIES];
struct Bullet bullets[MAX_BULLETS];
// Add these global variables for tracking trapped enemies
int trapped_detection[MAX_ENEMIES];  // Counter for detecting trapped enemies
int last_x[MAX_ENEMIES];             // Track previous positions
int last_y[MAX_ENEMIES];

// Destination point for enemies (global declaration)
int escape_x = SCREEN_WIDTH;
int escape_y = SCREEN_HEIGHT / 2; // Default value that will be changed
ULONG frames_since_last_render = 0;

// Reset player lives to 20 here at declaration 
int player_lives = 20;

int enemy_spawn_timer = 0;
int enemy_spawn_rate = 100; // Frames between enemy spawns
int score = 0;
int goldcoin = 0;

// Performance optimization - only update game every other frame
int skip_frame = 0;

// Add a variable to track which tower the mouse is hovering over
int hover_tower = -1;

// Function prototypes
// Forward declarations
void cleanup();
void init_game();
void spawn_enemy();
int check_path(int x, int y, int direction);
void shoot_tower(int tower_index);
void update_bullets();
void init_double_buffer();
void free_double_buffer();
void init_window();
void set_escape_point();
void init_path_cache();
void reset_path_cache();
int is_tower_at(int x, int y);
int is_completely_trapped(int enemy_index);  // Add this line
void find_escape_route(int enemy_index);     // Add this line
void init_trapped_detection();               // Add this line

void init_double_buffer() {
    // Allocate bitmap for offscreen drawing with same properties as screen bitmap
    if (screen) {
        // Try to allocate with safer flags
        offscreen_bitmap = AllocBitMap(SCREEN_WIDTH, SCREEN_HEIGHT, 
                                      screen->BitMap.Depth, 
                                      BMF_CLEAR, 
                                      &screen->BitMap);
        if (offscreen_bitmap) {
            // Initialize offscreen rastport
            InitRastPort(&offscreen_rastport);
            offscreen_rastport.BitMap = offscreen_bitmap;
            
            // Clear the bitmap completely
            SetRast(&offscreen_rastport, BACKGROUND_COLOR);
            
            printf("[DEBUG] Double buffering initialized\n");
        } else {
            printf("[ERROR] Failed to allocate bitmap for double buffering\n");
        }
    }
}

void free_double_buffer() {
    if (offscreen_bitmap) {
        FreeBitMap(offscreen_bitmap);
        offscreen_bitmap = NULL;
    }
}

void cleanup() {
    printf("[DEBUG] Cleaning up...\n");
    free_double_buffer();
    if (window) CloseWindow(window);
    if (screen) CloseScreen(screen);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
}

void setup_colors() {
    static UWORD colors[] = {
        0x000, // Black (Background)
        0xFFF, // White (Grid)
        0xF00, // Red (Towers)
        0x00F, // Blue (Bullets)
        0x0F0, // Green (Enemies)
        0xFF0  // Yellow (Lives)
    };
    if (screen) {
        LoadRGB4(&screen->ViewPort, colors, 6);
        MakeScreen(screen);
        RethinkDisplay();
    }
}

void clear_screen() {
    // Use the appropriate rastport
    struct RastPort *rp = offscreen_bitmap ? &offscreen_rastport : rastport;
    
    // Clear only the game area, not the status bar
    SetRast(rp, BACKGROUND_COLOR);
    SetAPen(rp, BACKGROUND_COLOR);
    RectFill(rp, 0, 16, SCREEN_WIDTH-1, SCREEN_HEIGHT-1);
    
    // Status bar will be cleared and redrawn separately in draw_lives()
}

void draw_grid() {
    // Use the appropriate rastport
    struct RastPort *rp = offscreen_bitmap ? &offscreen_rastport : rastport;
    
    // Draw grid lines
    SetAPen(rp, 1);
    
    // Draw horizontal lines
    for (int y = STATUS_BAR_HEIGHT; y < SCREEN_HEIGHT; y += GRID_SIZE) {
        Move(rp, 0, y);
        Draw(rp, SCREEN_WIDTH, y);
    }
    
    // Draw vertical lines
    for (int x = 0; x < SCREEN_WIDTH; x += GRID_SIZE) {
        Move(rp, x, STATUS_BAR_HEIGHT);
        Draw(rp, x, SCREEN_HEIGHT);
    }
}

// Function to check if tower is out of bounds
int is_out_of_bounds(int x, int y, int radius) {
    return (x - radius < 0 || x + radius >= SCREEN_WIDTH || 
            y - radius < 16 || y + radius >= SCREEN_HEIGHT);
}

// Add this helper function to ensure enemies can't move onto tower positions
int is_valid_position(int x, int y) {
    // Check if position is out of bounds
    if (x < 0 || x >= SCREEN_WIDTH || y < STATUS_BAR_HEIGHT || y >= SCREEN_HEIGHT) {
        return 0;
    }
    
    // Check if position is occupied by a tower
    if (is_tower_at(x, y)) {
        return 0;
    }
    
    // If we got here, position is valid
    return 1;
}

// Optimized tower range drawing with Bresenham's circle algorithm
void draw_tower_range(struct RastPort *rp, int cx, int cy, int radius) {
    // Skip if the center point is out of valid drawing bounds
    if (cx < 0 || cx >= SCREEN_WIDTH || cy < STATUS_BAR_HEIGHT || cy >= SCREEN_HEIGHT) {
        return;
    }
    
    SetAPen(rp, 1); // White color
    
    // Use Bresenham's circle algorithm - much faster than using sqrt() for each point
    int x = 0;
    int y = radius;
    int d = 3 - 2 * radius;
    
    // Define a pattern for drawing (every 3rd point)
    int pattern_counter = 0;
    
    // Helper function to draw a pixel if it's in bounds and matches our pattern
    void plot_if_visible(int px, int py) {
        // Only draw every 3rd point for a sparser pattern
        pattern_counter = (pattern_counter + 1) % 3;
        if (pattern_counter != 0) return;
        
        // Check boundaries
        if (px >= 0 && px < SCREEN_WIDTH && py >= STATUS_BAR_HEIGHT && py < SCREEN_HEIGHT) {
            WritePixel(rp, px, py);
        }
    }
    
    // Draw the 8 segments of the circle using symmetry
    while (x <= y) {
        plot_if_visible(cx + x, cy + y);
        plot_if_visible(cx + y, cy + x);
        plot_if_visible(cx - y, cy + x);
        plot_if_visible(cx - x, cy + y);
        plot_if_visible(cx - x, cy - y);
        plot_if_visible(cx - y, cy - x);
        plot_if_visible(cx + y, cy - x);
        plot_if_visible(cx + x, cy - y);
        
        if (d < 0) {
            d = d + 4 * x + 6;
        } else {
            d = d + 4 * (x - y) + 10;
            y--;
        }
        x++;
    }
}

void draw_towers() {
    // Use the appropriate rastport
    struct RastPort *rp = offscreen_bitmap ? &offscreen_rastport : rastport;
    
    // First, draw the range indicator for the hovered tower
    // Drawing the range before the towers ensures towers appear on top
    if (hover_tower >= 0 && hover_tower < MAX_TOWERS) {
        if (towers[hover_tower].x > 0 && towers[hover_tower].y > 0) {
            int cx = towers[hover_tower].x + (GRID_SIZE / 2);
            int cy = towers[hover_tower].y + (GRID_SIZE / 2);
            draw_tower_range(rp, cx, cy, towers[hover_tower].range);
        }
    }
    
    // Then draw all towers
    SetAPen(rp, TOWER_COLOR);
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x > 0 && towers[i].y > 0) {
            // Draw the tower
            RectFill(rp, towers[i].x, towers[i].y, 
                     towers[i].x + GRID_SIZE - 1, 
                     towers[i].y + GRID_SIZE - 1);
        }
    }
}

void draw_enemies() {
    // Use the appropriate rastport
    struct RastPort *rp = offscreen_bitmap ? &offscreen_rastport : rastport;
    
    SetAPen(rp, ENEMY_COLOR);
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (enemies[i].active && enemies[i].health > 0) {
            // Draw enemy with simplified shape (rectangle instead of full health drawing)
            RectFill(rp, enemies[i].x, enemies[i].y, 
                     enemies[i].x + GRID_SIZE / 2, 
                     enemies[i].y + GRID_SIZE / 2);
            
            // Only draw health bars for enemies that are damaged
            if (enemies[i].health < 100) {
                SetAPen(rp, 1);  // White color for health bar
                
                // Calculate health bar width based on health percentage
                int health_width = (enemies[i].health * (GRID_SIZE / 2)) / 100;
                
                // Draw a simple line instead of a rectangle for the health bar
                Move(rp, enemies[i].x, enemies[i].y - 2);
                Draw(rp, enemies[i].x + health_width, enemies[i].y - 2);
                
                // Set color back for remaining enemies
                SetAPen(rp, ENEMY_COLOR);
            }
        }
    }
}

void draw_bullets() {
    // Use the appropriate rastport
    struct RastPort *rp = offscreen_bitmap ? &offscreen_rastport : rastport;
    
    SetAPen(rp, BULLET_COLOR);
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].active) {
            RectFill(rp, bullets[i].x - 2, bullets[i].y - 2, 
                     bullets[i].x + 2, bullets[i].y + 2);
        }
    }
}

// Fix to ensure lives are properly displayed
void draw_lives() {
    // Use the appropriate rastport
    struct RastPort *rp = offscreen_bitmap ? &offscreen_rastport : rastport;
    
    // Draw background for status bar area
    SetAPen(rp, BACKGROUND_COLOR);
    RectFill(rp, 0, 0, SCREEN_WIDTH-1, STATUS_BAR_HEIGHT-1);
    
    // Set yellow color for UI text
    SetAPen(rp, LIFE_COLOR);
    
    // Draw text for lives as a simple number
    char lives_text[40];
    sprintf(lives_text, "LIVES: %ld", (long)player_lives);
    Move(rp, 10, 10);
    Text(rp, lives_text, strlen(lives_text));
    
    // Draw score
    char score_text[20];
    sprintf(score_text, "SCORE: %ld",(long)score);
    Move(rp, SCREEN_WIDTH + 150, 10);
    Text(rp, score_text, strlen(score_text));

    // Draw Gold Coins
    char gold_text[20];
    sprintf(gold_text, "Coins: %ld",(long)goldcoin);
    Move(rp, SCREEN_WIDTH + 220, 10);
    Text(rp, gold_text, strlen(gold_text));
    
    // Draw escape point indicator (arrow pointing to escape)
    SetAPen(rp, 1); // White
    int arrow_x = SCREEN_WIDTH - 10;
    int arrow_y = escape_y;
    if (arrow_y < STATUS_BAR_HEIGHT) arrow_y = STATUS_BAR_HEIGHT;
    if (arrow_y >= SCREEN_HEIGHT) arrow_y = SCREEN_HEIGHT - 5;
    
    // Only draw if within visible range
    if (arrow_y >= STATUS_BAR_HEIGHT && arrow_y < SCREEN_HEIGHT) {
        Move(rp, arrow_x - 10, arrow_y);
        Draw(rp, arrow_x, arrow_y);
        Draw(rp, arrow_x - 4, arrow_y - 4);
        Move(rp, arrow_x, arrow_y);
        Draw(rp, arrow_x - 4, arrow_y + 4);
    }
}

void init_path_cache() {
    for (int i = 0; i < PATH_CACHE_SIZE; i++) {
        path_cache[i].valid = 0;
    }
}

int is_tower_at(int x, int y) {
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x > 0 && towers[i].y > 0) {
            if ((x >= towers[i].x && x < towers[i].x + GRID_SIZE) &&
                (y >= towers[i].y && y < towers[i].y + GRID_SIZE)) {
                return 1;
            }
        }
    }
    return 0;
}

// Implementation of is_completely_trapped function
int is_completely_trapped(int enemy_index) {
    int x = enemies[enemy_index].x;
    int y = enemies[enemy_index].y;
    
    // Check if enemy has moved significantly since last frame
    int distance_moved = abs(x - last_x[enemy_index]) + abs(y - last_y[enemy_index]);
    
    // Update last position
    last_x[enemy_index] = x;
    last_y[enemy_index] = y;
    
    // If enemy has moved very little
    if (distance_moved < 2) {
        trapped_detection[enemy_index]++;
    } 
    // If enemy moved a small amount but not significantly
    else if (distance_moved < 5) {
        // Increment counter more slowly for small movement
        if (rand() % 3 == 0) {  // Only increment 1/3 of the time
            trapped_detection[enemy_index]++;
        }
    }
    // If there's significant movement, reduce the counter
    else {
        // Reset more aggressively
        trapped_detection[enemy_index] = trapped_detection[enemy_index] / 2;
    }
    
    // Check all 4 directions to see if the enemy is boxed in
    int can_move_right = check_path(x, y, 0);
    int can_move_down = check_path(x, y, 1);
    int can_move_left = check_path(x, y, 2);
    int can_move_up = check_path(x, y, 3);
    
    // Count available directions
    int available_dirs = can_move_right + can_move_down + can_move_left + can_move_up;
    
    // Strong immediate trap detection - completely surrounded
    if (available_dirs == 0) {
        printf("[DEBUG] Enemy %d completely surrounded (no directions available)\n", enemy_index);
        return 1;
    }
    
    // Check for being in a long corridor with no escape - only if we've been here a while
    if (available_dirs <= 1 && trapped_detection[enemy_index] >= TRAPPED_THRESHOLD/2) {
        // Check if we're making progress toward the escape
        int dx = escape_x - x;
        int dy = escape_y - y;
        
        // If our only available direction isn't getting us closer to escape
        if (
            (can_move_right && dx <= 0) || 
            (can_move_left && dx >= 0) || 
            (can_move_down && dy <= 0) || 
            (can_move_up && dy >= 0)
        ) {
            printf("[DEBUG] Enemy %d in dead-end corridor\n", enemy_index);
            return 1;
        }
    }
    
    // Standard persistent trap detection
    if (trapped_detection[enemy_index] >= TRAPPED_THRESHOLD) {
        printf("[DEBUG] Enemy %d stuck for too long (%d frames)\n", enemy_index, trapped_detection[enemy_index]);
        return 1;
    }
    
    return 0;
}

// More conservative escape route finder
void find_escape_route(int enemy_index) {
    int x = enemies[enemy_index].x;
    int y = enemies[enemy_index].y;
    
    printf("[DEBUG] Enemy %d trapped at (%d,%d), finding escape route\n", enemy_index, x, y);
    
    // Track visited nodes to find the best escape route with BFS
    #define MAX_ESCAPE_QUEUE 1000
    int queue_x[MAX_ESCAPE_QUEUE];
    int queue_y[MAX_ESCAPE_QUEUE];
    int queue_front = 0;
    int queue_back = 0;
    
    // Track visited cells and their distance from start
    int visited[SCREEN_WIDTH/GRID_SIZE][SCREEN_HEIGHT/GRID_SIZE];
    int distance[SCREEN_WIDTH/GRID_SIZE][SCREEN_HEIGHT/GRID_SIZE];
    for (int i = 0; i < SCREEN_WIDTH/GRID_SIZE; i++) {
        for (int j = 0; j < SCREEN_HEIGHT/GRID_SIZE; j++) {
            visited[i][j] = 0;
            distance[i][j] = 999999;
        }
    }
    
    // Add start position to queue
    queue_x[queue_back] = x;
    queue_y[queue_back] = y;
    queue_back++;
    visited[x/GRID_SIZE][y/GRID_SIZE] = 1;
    distance[x/GRID_SIZE][y/GRID_SIZE] = 0;
    
    // Direction offsets (right, down, left, up)
    int dx[4] = {GRID_SIZE, 0, -GRID_SIZE, 0};
    int dy[4] = {0, GRID_SIZE, 0, -GRID_SIZE};
    
    // Best target position found
    int best_x = -1, best_y = -1;
    int best_score = 999999;
    
    // BFS to find best escape route
    while (queue_front < queue_back) {
        int curr_x = queue_x[queue_front];
        int curr_y = queue_y[queue_front];
        int curr_dist = distance[curr_x/GRID_SIZE][curr_y/GRID_SIZE];
        queue_front++;
        
        // Skip if we've gone too far
        if (curr_dist > 10) {
            continue;
        }
        
        // Check if this position is good for escape
        // We want positions that are:
        // 1. Not too far from current position
        // 2. Have multiple free directions
        // 3. Are closer to the escape point
        
        int free_dirs = 0;
        for (int dir = 0; dir < 4; dir++) {
            int test_x = curr_x + dx[dir];
            int test_y = curr_y + dy[dir];
            
            if (test_x >= 0 && test_x < SCREEN_WIDTH && 
                test_y >= STATUS_BAR_HEIGHT && test_y < SCREEN_HEIGHT && 
                !is_tower_at(test_x, test_y)) {
                free_dirs++;
            }
        }
        
        // If this position has multiple escape routes
        if (free_dirs >= 2 && curr_x != x && curr_y != y) {
            // Calculate score based on:
            // - Distance from current position (lower is better)
            // - Distance to escape point (lower is better)
            // - Number of free directions (higher is better)
            
            int dist_to_escape = (escape_x - curr_x) + abs(escape_y - curr_y);
            int score = curr_dist*3 + dist_to_escape - free_dirs*10;
            
            // Bonus if this gets us closer to escape horizontally
            if (curr_x > x) {
                score -= 30;
            }
            
            if (score < best_score) {
                best_score = score;
                best_x = curr_x;
                best_y = curr_y;
            }
        }
        
        // Try all four directions for BFS expansion
        for (int dir = 0; dir < 4; dir++) {
            int new_x = curr_x + dx[dir];
            int new_y = curr_y + dy[dir];
            
            // Check if position is in bounds
            if (new_x < 0 || new_x >= SCREEN_WIDTH || 
                new_y < STATUS_BAR_HEIGHT || new_y >= SCREEN_HEIGHT) {
                continue;
            }
            
            // Check if position is valid and not visited
            if (!is_tower_at(new_x, new_y) && !visited[new_x/GRID_SIZE][new_y/GRID_SIZE]) {
                // Add to queue
                queue_x[queue_back] = new_x;
                queue_y[queue_back] = new_y;
                queue_back++;
                visited[new_x/GRID_SIZE][new_y/GRID_SIZE] = 1;
                distance[new_x/GRID_SIZE][new_y/GRID_SIZE] = curr_dist + 1;
            }
        }
    }
    
    // If we found a good escape position, teleport there
    if (best_x != -1 && best_y != -1) {
        printf("[DEBUG] Enemy %d escaping trap via BFS to (%d,%d)\n", enemy_index, best_x, best_y);
        enemies[enemy_index].x = best_x;
        enemies[enemy_index].y = best_y;
        trapped_detection[enemy_index] = 0;
        return;
    }
    
    // If BFS failed, try more aggressive approach
    // Jump toward the escape point
    int jump_x = x + ((escape_x - x) / 3);
    int jump_y = y;
    
    // Try various Y positions
    int y_offsets[] = {0, GRID_SIZE, -GRID_SIZE, GRID_SIZE*2, -GRID_SIZE*2};
    for (int i = 0; i < 5; i++) {
        int test_y = y + y_offsets[i];
        
        // Ensure in bounds
        if (test_y >= STATUS_BAR_HEIGHT && test_y < SCREEN_HEIGHT &&
            !is_tower_at(jump_x, test_y)) {
            printf("[DEBUG] Enemy %d using jump escape to (%d,%d)\n", enemy_index, jump_x, test_y);
            enemies[enemy_index].x = jump_x;
            enemies[enemy_index].y = test_y;
            trapped_detection[enemy_index] = 0;
            return;
        }
    }
    
    // Last resort - move to middle of screen near escape
    int safe_x = SCREEN_WIDTH * 2/3;
    int safe_y = SCREEN_HEIGHT / 2;
    
    printf("[DEBUG] Enemy %d using last resort escape to (%d,%d)\n", enemy_index, safe_x, safe_y);
    enemies[enemy_index].x = safe_x;
    enemies[enemy_index].y = safe_y;
    trapped_detection[enemy_index] = 0;
}

void init_trapped_detection() {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        trapped_detection[i] = 0;
        last_x[i] = 0;
        last_y[i] = 0;
    }
}



// Update the init_game function to reset display_lives
void init_game() {
    printf("[DEBUG] Initializing game with fresh state\n");
    
    // FORCE RESET PLAYER LIVES - This is critical!
    player_lives = 20;
    // Reset score
    score = 0;
    // Initialize all entities
    for (int i = 0; i < MAX_TOWERS; i++) {
        towers[i].x = 0;
        towers[i].y = 0;
        towers[i].range = 100;
        towers[i].damage = 10;
        towers[i].cooldown = 30;  // Frames between shots
        towers[i].cooldown_timer = 0;
    }
    
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemies[i].active = 0;
        enemies[i].health = 0;
    }
    
    for (int i = 0; i < MAX_BULLETS; i++) {
        bullets[i].active = 0;
    }
    
    // Set a new escape point for enemies
    set_escape_point();
    init_path_cache();
    // Spawn first enemy
    spawn_enemy();
    init_trapped_detection();
       
 }

void spawn_enemy() {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) {
            // Start on the left side with random Y position
            enemies[i].x = 0;
            enemies[i].y = STATUS_BAR_HEIGHT + (rand() % 7) * GRID_SIZE;
            enemies[i].health = 100;
            enemies[i].speed = 1 + (rand() % 2);  // Speed 1 or 2
            enemies[i].direction = 0;  // Start moving right
            enemies[i].active = 1;
            printf("[DEBUG] Enemy spawned at %d, %d\n", enemies[i].x, enemies[i].y);
            return;
        }
    }
}

int check_path(int x, int y, int direction) {
    // Check cache first
    for (int i = 0; i < PATH_CACHE_SIZE; i++) {
        if (path_cache[i].valid && 
            path_cache[i].x == x && 
            path_cache[i].y == y && 
            path_cache[i].direction == direction) {
            return path_cache[i].result;
        }
    }
    
    // Not in cache, compute the result
    int new_x = x;
    int new_y = y;
    
    // Check multiple points along the path in the given direction
    // This helps catch issues where an enemy might "clip through" a tower
    int steps = 3;  // Check several steps ahead to avoid clipping
    int step_size = GRID_SIZE / 4;  // Smaller steps for better accuracy
    
    for (int step = 1; step <= steps; step++) {
        switch (direction) {
            case 0: // Right
                new_x = x + (step * step_size);
                break;
            case 1: // Down
                new_y = y + (step * step_size);
                break;
            case 2: // Left
                new_x = x - (step * step_size);
                break;
            case 3: // Up
                new_y = y - (step * step_size);
                break;
        }
        
        // Check if this step is out of bounds
        if (new_x < 0 || new_x >= SCREEN_WIDTH || new_y < STATUS_BAR_HEIGHT || new_y >= SCREEN_HEIGHT) {
            // Store in cache
            static int cache_index = 0;
            path_cache[cache_index].x = x;
            path_cache[cache_index].y = y;
            path_cache[cache_index].direction = direction;
            path_cache[cache_index].result = 0;
            path_cache[cache_index].valid = 1;
            cache_index = (cache_index + 1) % PATH_CACHE_SIZE;
            return 0;
        }
        
        // Check for tower collision at this step
        if (is_tower_at(new_x, new_y)) {
            // Store in cache
            static int cache_index = 0;
            path_cache[cache_index].x = x;
            path_cache[cache_index].y = y;
            path_cache[cache_index].direction = direction;
            path_cache[cache_index].result = 0;
            path_cache[cache_index].valid = 1;
            cache_index = (cache_index + 1) % PATH_CACHE_SIZE;
            return 0;
        }
    }
    
    // If we made it through all checks, the path is clear
    int result = 1;
    
    // Store in cache
    static int cache_index = 0;
    path_cache[cache_index].x = x;
    path_cache[cache_index].y = y;
    path_cache[cache_index].direction = direction;
    path_cache[cache_index].result = result;
    path_cache[cache_index].valid = 1;
    cache_index = (cache_index + 1) % PATH_CACHE_SIZE;
    
    return result;
}

void reset_path_cache() {
    for (int i = 0; i < PATH_CACHE_SIZE; i++) {
        path_cache[i].valid = 0;
    }
}

// Define a proper path-finding target for enemies
void set_escape_point() {
    // Random Y position on the right side of the screen
    escape_y = (rand() % ((SCREEN_HEIGHT - STATUS_BAR_HEIGHT) / GRID_SIZE)) * GRID_SIZE + STATUS_BAR_HEIGHT;
    printf("[DEBUG] New escape point set at (%d, %d)\n", escape_x, escape_y);
}

// This is the corrected move_enemies function
void move_enemies() {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (enemies[i].active && enemies[i].health > 0) {
            // Store original position for restoration if needed
            int original_x = enemies[i].x;
            int original_y = enemies[i].y;
            
            // Check if enemy is trapped before trying to move
            if (is_completely_trapped(i)) {
                // Enemy is trapped, find an escape route
                find_escape_route(i);
                continue;  // Skip normal movement logic
            }
            
            // Calculate path toward escape point
            int dx = escape_x - enemies[i].x;
            int dy = escape_y - enemies[i].y;
            
            // Determine primary and secondary movement directions
            int horiz_dir = (dx > 0) ? 0 : 2; // 0=right, 2=left
            int vert_dir = (dy > 0) ? 1 : 3;  // 1=down, 3=up
            
            // Try to make progress - but be smarter about it
            // Always maintain progress toward the goal
            int moved = 0;
            
            // Decide whether to prioritize horizontal or vertical movement
            // based on relative distances and past movement success
            int prefer_horizontal = 1;
            
            // If we're much closer horizontally than vertically, try vertical first
            if (abs(dx) < abs(dy) / 3) {
                prefer_horizontal = 0;
            }
            
            // First attempt: Try preferred direction
            if (prefer_horizontal && abs(dx) > 5) {
                enemies[i].direction = horiz_dir;
                if (check_path(enemies[i].x, enemies[i].y, enemies[i].direction)) {
                    int new_x = enemies[i].x;
                    
                    switch (enemies[i].direction) {
                        case 0: // Right
                            new_x += enemies[i].speed;
                            break;
                        case 2: // Left
                            new_x -= enemies[i].speed;
                            break;
                    }
                    
                    // Validate the new position before applying it
                    if (is_valid_position(new_x, enemies[i].y)) {
                        enemies[i].x = new_x;
                        moved = 1;
                    }
                }
            } else if (!prefer_horizontal && abs(dy) > 5) {
                enemies[i].direction = vert_dir;
                if (check_path(enemies[i].x, enemies[i].y, enemies[i].direction)) {
                    int new_y = enemies[i].y;
                    
                    switch (enemies[i].direction) {
                        case 1: // Down
                            new_y += enemies[i].speed;
                            break;
                        case 3: // Up
                            new_y -= enemies[i].speed;
                            break;
                    }
                    
                    // Validate the new position before applying it
                    if (is_valid_position(enemies[i].x, new_y)) {
                        enemies[i].y = new_y;
                        moved = 1;
                    }
                }
            }
            
            // Second attempt: Try non-preferred direction
            if (!moved) {
                if (prefer_horizontal && abs(dy) > 5) {
                    enemies[i].direction = vert_dir;
                    if (check_path(enemies[i].x, enemies[i].y, enemies[i].direction)) {
                        int new_y = enemies[i].y;
                        
                        switch (enemies[i].direction) {
                            case 1: // Down
                                new_y += enemies[i].speed;
                                break;
                            case 3: // Up
                                new_y -= enemies[i].speed;
                                break;
                        }
                        
                        // Validate the new position before applying it
                        if (is_valid_position(enemies[i].x, new_y)) {
                            enemies[i].y = new_y;
                            moved = 1;
                        }
                    }
                } else if (!prefer_horizontal && abs(dx) > 5) {
                    enemies[i].direction = horiz_dir;
                    if (check_path(enemies[i].x, enemies[i].y, enemies[i].direction)) {
                        int new_x = enemies[i].x;
                        
                        switch (enemies[i].direction) {
                            case 0: // Right
                                new_x += enemies[i].speed;
                                break;
                            case 2: // Left
                                new_x -= enemies[i].speed;
                                break;
                        }
                        
                        // Validate the new position before applying it
                        if (is_valid_position(new_x, enemies[i].y)) {
                            enemies[i].x = new_x;
                            moved = 1;
                        }
                    }
                }
            }
            
            // Third attempt: Try diagonal or adjacent movement to get around obstacles
            if (!moved) {
                // Try all four directions in order of preference based on target
                int dirs[4];
                
                // Arrange directions by preference
                if (abs(dx) > abs(dy)) {
                    // Prioritize horizontal then vertical
                    dirs[0] = horiz_dir;
                    dirs[1] = vert_dir;
                    dirs[2] = (vert_dir + 2) % 4; // Opposite vertical
                    dirs[3] = (horiz_dir + 2) % 4; // Opposite horizontal
                } else {
                    // Prioritize vertical then horizontal
                    dirs[0] = vert_dir;
                    dirs[1] = horiz_dir;
                    dirs[2] = (horiz_dir + 2) % 4; // Opposite horizontal
                    dirs[3] = (vert_dir + 2) % 4; // Opposite vertical
                }
                
                // Try each direction in order of preference
                for (int j = 0; j < 4; j++) {
                    enemies[i].direction = dirs[j];
                    if (check_path(enemies[i].x, enemies[i].y, enemies[i].direction)) {
                        int new_x = enemies[i].x;
                        int new_y = enemies[i].y;
                        
                        switch (enemies[i].direction) {
                            case 0: // Right
                                new_x += enemies[i].speed;
                                break;
                            case 1: // Down
                                new_y += enemies[i].speed;
                                break;
                            case 2: // Left
                                new_x -= enemies[i].speed;
                                break;
                            case 3: // Up
                                new_y -= enemies[i].speed;
                                break;
                        }
                        
                        // Validate the new position before applying it
                        if (is_valid_position(new_x, new_y)) {
                            enemies[i].x = new_x;
                            enemies[i].y = new_y;
                            moved = 1;
                            break;
                        }
                    }
                }
            }
            
            // Add a small random factor to help break symmetrical situations
            if (moved && (rand() % 20 == 0)) {
                int random_adjust = (rand() % 3) - 1; // -1, 0, or 1
                if (enemies[i].direction == 0 || enemies[i].direction == 2) {
                    // Horizontal movement, add vertical adjustment
                    int new_y = enemies[i].y + random_adjust;
                    if (check_path(enemies[i].x, new_y, enemies[i].direction) && 
                        is_valid_position(enemies[i].x, new_y)) {
                        enemies[i].y = new_y;
                    }
                } else {
                    // Vertical movement, add horizontal adjustment
                    int new_x = enemies[i].x + random_adjust;
                    if (check_path(new_x, enemies[i].y, enemies[i].direction) && 
                        is_valid_position(new_x, enemies[i].y)) {
                        enemies[i].x = new_x;
                    }
                }
            }
            
            // Final validation - ensure the enemy isn't on a tower
            if (is_tower_at(enemies[i].x, enemies[i].y)) {
                printf("[DEBUG] Enemy %d somehow on a tower at (%d,%d), resetting position\n", 
                      i, enemies[i].x, enemies[i].y);
                enemies[i].x = original_x;
                enemies[i].y = original_y;
            }
            
            // Check if enemy has reached the escape point
            if (enemies[i].x >= SCREEN_WIDTH - GRID_SIZE/2) {
                // Enemy escaped - reduce player lives
                enemies[i].active = 0;
                player_lives--;
                printf("[DEBUG] Enemy %d escaped! Lives remaining: %d\n", i, player_lives);
            }
            
            // Check if enemy is outside playable area
            if (enemies[i].y < STATUS_BAR_HEIGHT || enemies[i].y >= SCREEN_HEIGHT || enemies[i].x < 0) {
                // Reset to original position
                enemies[i].x = original_x;
                enemies[i].y = original_y;
                
                // Change direction
                enemies[i].direction = (enemies[i].direction + 1) % 4;
            }
        }
    }
}

// Function to check if there is at least one path to escape
int has_path_to_escape(int start_x, int start_y) {
    // Simple breadth-first search to find a path
    #define MAX_QUEUE 1000
    int queue_x[MAX_QUEUE];
    int queue_y[MAX_QUEUE];
    int queue_front = 0;
    int queue_back = 0;
    
    // Track visited positions
    int visited[SCREEN_WIDTH/GRID_SIZE][SCREEN_HEIGHT/GRID_SIZE];
    for (int i = 0; i < SCREEN_WIDTH/GRID_SIZE; i++) {
        for (int j = 0; j < SCREEN_HEIGHT/GRID_SIZE; j++) {
            visited[i][j] = 0;
        }
    }
    
    // Add start position to queue
    queue_x[queue_back] = start_x;
    queue_y[queue_back] = start_y;
    queue_back++;
    visited[start_x/GRID_SIZE][start_y/GRID_SIZE] = 1;
    
    // Direction offsets (right, down, left, up)
    int dx[4] = {GRID_SIZE, 0, -GRID_SIZE, 0};
    int dy[4] = {0, GRID_SIZE, 0, -GRID_SIZE};
    
    // BFS
    while (queue_front < queue_back) {
        int x = queue_x[queue_front];
        int y = queue_y[queue_front];
        queue_front++;
        
        // Check if we reached the escape area (right edge)
        if (x >= SCREEN_WIDTH - GRID_SIZE*2) {
            return 1;  // Found a path to escape
        }
        
        // Try all four directions
        for (int dir = 0; dir < 4; dir++) {
            int new_x = x + dx[dir];
            int new_y = y + dy[dir];
            
            // Check if position is in bounds
            if (new_x < 0 || new_x >= SCREEN_WIDTH || 
                new_y < STATUS_BAR_HEIGHT || new_y >= SCREEN_HEIGHT) {
                continue;
            }
            
            // Check if position is valid and not visited
            if (!is_tower_at(new_x, new_y) && 
                !visited[new_x/GRID_SIZE][new_y/GRID_SIZE]) {
                // Add to queue
                queue_x[queue_back] = new_x;
                queue_y[queue_back] = new_y;
                queue_back++;
                visited[new_x/GRID_SIZE][new_y/GRID_SIZE] = 1;
            }
        }
    }
    
    return 0;  // No path found
}

// Function to check if placing a tower would block critical paths
int would_block_critical_path(int x, int y) {
    // Temporarily place the tower to test
    int original_layout[MAX_TOWERS][2];
    
    // Save original tower layout
    for (int i = 0; i < MAX_TOWERS; i++) {
        original_layout[i][0] = towers[i].x;
        original_layout[i][1] = towers[i].y;
    }
    
    // Find a temporary slot for our test tower
    int temp_slot = -1;
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x == 0 && towers[i].y == 0) {
            temp_slot = i;
            break;
        }
    }
    
    // If no slot available, can't test properly
    if (temp_slot == -1) {
        return 0;  // Assume it's fine, other checks will catch max tower issue
    }
    
    // Place temporary tower
    towers[temp_slot].x = x;
    towers[temp_slot].y = y;
    
    // Test for path blockage
    int path_blocked = 1;  // Assume path is blocked until proven otherwise
    
    // Check multiple starting points along left edge
    for (int test_y = STATUS_BAR_HEIGHT + GRID_SIZE; test_y < SCREEN_HEIGHT - GRID_SIZE; test_y += GRID_SIZE) {
        // Try to find a path from this starting point to the right edge
        if (has_path_to_escape(GRID_SIZE, test_y)) {
            path_blocked = 0;  // Found at least one valid path
            break;
        }
    }
    
    // Restore original tower layout
    for (int i = 0; i < MAX_TOWERS; i++) {
        towers[i].x = original_layout[i][0];
        towers[i].y = original_layout[i][1];
    }
    
    // Reset path cache
    reset_path_cache();
    
    return path_blocked;
}

// Safer place_tower function with bounds checking
// 1. Improved place_tower function to prevent blocking critical paths
void place_tower(int x, int y) {
    // Count existing towers
    int tower_count = 0;
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x > 0 && towers[i].y > 0) {
            tower_count++;
        }
    }
    
    // Define maximum number of towers (can be adjusted)
    const int MAX_ALLOWED_TOWERS = 15;
    
    // Safety checks
    if (x < 0 || x >= SCREEN_WIDTH || y < STATUS_BAR_HEIGHT || y >= SCREEN_HEIGHT) {
        printf("[DEBUG] Cannot place tower, position out of bounds\n");
        return;
    }
    
    // Don't allow towers at the right edge (escape route)
    if (x > SCREEN_WIDTH - GRID_SIZE*2) {
        printf("[DEBUG] Cannot place tower at escape route\n");
        return;
    }
    
    // Don't allow towers at the bottom rows - EXTENDED to 4 rows
    if (y > SCREEN_HEIGHT - GRID_SIZE*4) {
        printf("[DEBUG] Cannot place tower at bottom rows\n");
        return;
    }
    
    // Don't allow towers too close to enemy spawn point (left edge)
    if (x < GRID_SIZE*2) {
        printf("[DEBUG] Cannot place tower too close to spawn point\n");
        return;
    }
    
    // NEW: Check if placing this tower would block critical paths
    if (would_block_critical_path(x, y)) {
        printf("[DEBUG] Cannot place tower, would block critical path\n");
        return;
    }
    
    // Check if max towers reached
    if (tower_count >= MAX_ALLOWED_TOWERS) {
        printf("[DEBUG] Cannot place tower, maximum number reached (%d)\n", MAX_ALLOWED_TOWERS);
        return;
    }
    
    // Check if tower can be placed
    if (is_tower_at(x, y)) {
        printf("[DEBUG] Cannot place tower, space occupied\n");
        return;
    }
    
    // Find an empty slot
    int slot = -1;
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x == 0 && towers[i].y == 0) {
            slot = i;
            break;
        }
    }
    
    // Check if we found a slot
    if (slot == -1) {
        printf("[DEBUG] Cannot place tower, maximum number of towers reached\n");
        return;
    }
    
    // Place the tower in the found slot
    towers[slot].x = x;
    towers[slot].y = y;
    towers[slot].range = 100;
    towers[slot].damage = 10;
    towers[slot].cooldown = 30;
    towers[slot].cooldown_timer = 0;
    printf("[DEBUG] Tower placed at %d, %d (Tower %d of %d)\n", x, y, tower_count+1, MAX_ALLOWED_TOWERS);
    reset_path_cache();
}




int distance(int x1, int y1, int x2, int y2) {
    int dx = x2 - x1;
    int dy = y2 - y1;
    return sqrt(dx*dx + dy*dy);
}

void update_towers() {
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x > 0 && towers[i].y > 0) {
            // Decrease cooldown timer
            if (towers[i].cooldown_timer > 0) {
                towers[i].cooldown_timer--;
            }
            
            // Check if tower can shoot
            if (towers[i].cooldown_timer == 0) {
                shoot_tower(i);
            }
        }
    }
}

void shoot_tower(int tower_index) {
    int tower_x = towers[tower_index].x + (GRID_SIZE / 2);
    int tower_y = towers[tower_index].y + (GRID_SIZE / 2);
    int closest_enemy = -1;
    int closest_distance = towers[tower_index].range + 1;
    
    // Find closest enemy in range
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (enemies[i].active && enemies[i].health > 0) {
            int enemy_x = enemies[i].x + (GRID_SIZE / 4);
            int enemy_y = enemies[i].y + (GRID_SIZE / 4);
            int dist = distance(tower_x, tower_y, enemy_x, enemy_y);
            
            if (dist <= towers[tower_index].range && dist < closest_distance) {
                closest_enemy = i;
                closest_distance = dist;
            }
        }
    }
    
    // If enemy found, create bullet
    if (closest_enemy != -1) {
        for (int i = 0; i < MAX_BULLETS; i++) {
            if (!bullets[i].active) {
                bullets[i].x = tower_x;
                bullets[i].y = tower_y;
                bullets[i].target_enemy = closest_enemy;
                bullets[i].damage = towers[tower_index].damage;
                bullets[i].speed = 5;
                bullets[i].active = 1;
                towers[tower_index].cooldown_timer = towers[tower_index].cooldown;
                printf("[DEBUG] Tower %d shooting at enemy %d\n", tower_index, closest_enemy);
                break;
            }
        }
    }
}

void update_bullets() {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].active) {
            int target = bullets[i].target_enemy;
            
            // Check if target still exists
            if (!enemies[target].active || enemies[target].health <= 0) {
                bullets[i].active = 0;
                continue;
            }
            
            // Move bullet towards enemy
            int enemy_x = enemies[target].x + (GRID_SIZE / 4);
            int enemy_y = enemies[target].y + (GRID_SIZE / 4);
            int dx = enemy_x - bullets[i].x;
            int dy = enemy_y - bullets[i].y;
            float dist = sqrt(dx*dx + dy*dy);
            
            // Normalize and scale by speed
            if (dist > 0) {
                bullets[i].x += (dx / dist) * bullets[i].speed;
                bullets[i].y += (dy / dist) * bullets[i].speed;
            }
            
            // Check for collision with target
            if (distance(bullets[i].x, bullets[i].y, enemy_x, enemy_y) < 5) {
                enemies[target].health -= bullets[i].damage;
                bullets[i].active = 0;
                
                // Check if enemy is killed
                if (enemies[target].health <= 0) {
                    enemies[target].active = 0;
                    score += 4;
                    goldcoin += 10;
                    printf("[DEBUG] Enemy %d killed! Score: %d\n", target, score);
                }
            }
        }
    }
}

// Track current mouse position separately
SHORT current_mouse_x = 0;
SHORT current_mouse_y = 0;

void handle_input() {
    struct IntuiMessage *msg;
    
    // Safety check
    if (!window || !window->UserPort) {
        return;
    }
    
    // Always update hover state based on current mouse position
    hover_tower = -1;
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x > 0 && towers[i].y > 0) {
            if (current_mouse_x >= towers[i].x && current_mouse_x < towers[i].x + GRID_SIZE &&
                current_mouse_y >= towers[i].y && current_mouse_y < towers[i].y + GRID_SIZE) {
                hover_tower = i;
                break;
            }
        }
    }
    
    // Process any pending messages
    while ((msg = (struct IntuiMessage *)GetMsg(window->UserPort))) {
        ULONG class = msg->Class;
        UWORD code = msg->Code;
        
        // Always update current mouse position for any message
        current_mouse_x = msg->MouseX;
        current_mouse_y = msg->MouseY;
        
        if (class == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
            int x = current_mouse_x - (current_mouse_x % GRID_SIZE);
            int y = current_mouse_y - (current_mouse_y % GRID_SIZE);
            
            // Only place tower if y position is below UI area
            if (y >= 16) {
                printf("[DEBUG] Mouse clicked at %d, %d\n", x, y);
                place_tower(x, y);
            }
        }
        
        if (class == IDCMP_CLOSEWINDOW) {
            cleanup();
            exit(0);
        }
        
        ReplyMsg((struct Message *)msg);
    }
}

void update_game() {
    // Increment frame skip counter
    skip_frame = (skip_frame + 1) % 3;
     // Always update bullets regardless of frame skipping
     update_bullets();
    
     // Always move enemies to keep gameplay smooth
     move_enemies();

    // Do heavier processing only on certain frames
     if (skip_frame == 0) {
        // Spawn new enemies over time
        enemy_spawn_timer++;
        if (enemy_spawn_timer >= enemy_spawn_rate) {
            spawn_enemy();
            enemy_spawn_timer = 0;
            
            // Make game harder over time by reducing spawn rate
            if (enemy_spawn_rate > 30) {
                enemy_spawn_rate--;
            }
        }
        
        // Update towers (shooting logic)
        update_towers();
    
    // Game over check
    if (player_lives <= 0) {
        printf("[DEBUG] Game Over! Final Score: %d\n", score);
        
        // Display game over message
        SetAPen(rastport, 2); // Red
        Move(rastport, SCREEN_WIDTH/2 - 50, SCREEN_HEIGHT/2);
        Text(rastport, "GAME OVER", 9);
        
        // Wait for a click to restart
        WaitTOF();
        WaitTOF();
        WaitTOF();
        
        // Reset player lives and start a new game
        player_lives = 20;
        init_game();
        printf("[DEBUG] Player lives reset to %d\n", player_lives);
    }
}
}


// Add function to swap buffers and reduce flickering
void swap_buffers() {
    if (offscreen_bitmap) {
        // Use a delayed rendering approach to improve performance
        frames_since_last_render++;
        
        // Only render every RENDER_FREQUENCY frames
        if (frames_since_last_render >= RENDER_FREQUENCY) {
            // Wait for vertical blank to start
            WaitTOF();
            
            // Use optimal blitting mode
            BltBitMapRastPort(offscreen_bitmap, 0, 0,
                              rastport, 0, 0,
                              SCREEN_WIDTH, SCREEN_HEIGHT,
                              0xC0);
            
            frames_since_last_render = 0;
        }
    }
}

// Window initialization function
void init_window() {
    window = OpenWindowTags(NULL,
        WA_Left, 0,
        WA_Top, 0,
        WA_Width, SCREEN_WIDTH,
        WA_Height, SCREEN_HEIGHT,
        WA_Title, (ULONG)"Miggy Tower Defense",
        WA_Flags, WFLG_SIMPLE_REFRESH | WFLG_ACTIVATE | WFLG_NOCAREREFRESH | WFLG_CLOSEGADGET | WFLG_REPORTMOUSE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE,
        WA_CustomScreen, (ULONG)screen,
        TAG_END);
}

int main() {
    // Reset player lives at the very beginning
    player_lives = 20;
    printf("[DEBUG] Initializing Amiga Tower Defense...\n");
    printf("[DEBUG] Player lives initialized to %d (display: %d)\n", player_lives);
    
    // Use a simple seed for random number generator based on system ticks
    srand(*(volatile ULONG*)0xDFF006); // Use vertical beam position as random seed
    
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37);
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 37);
    if (!IntuitionBase || !GfxBase) {
        printf("[ERROR] Failed to open required libraries.\n");
        return 1;
    }
    
    screen = OpenScreenTags(NULL,
        SA_DisplayID, LORES_KEY,
        SA_Depth, 4,
        SA_Quiet, TRUE,
        SA_ShowTitle, FALSE,
        SA_Interleaved, TRUE,  // Use interleaved bitmap for better performance
        TAG_END);
    if (!screen) {
        printf("[ERROR] Failed to open screen.\n");
        cleanup();
        return 1;
    }
    
    // Use the window init function instead of inline initialization
    init_window();
    if (!window) {
        printf("[ERROR] Failed to open window.\n");
        cleanup();
        return 1;
    }
    
    rastport = window->RPort;
    setup_colors();
    
    // Initialize double buffering to reduce flicker
    init_double_buffer();
    
    // Set background color for main screen too
    SetRast(rastport, BACKGROUND_COLOR);
    
    // Triple check player lives and display_lives
    player_lives = 20;
    printf("[DEBUG] Player lives force set to %d (display: %d) before game init\n", player_lives);
    
    // Initialize game
    init_game();
    
    printf("[DEBUG] Starting game loop with %d lives (display: %d)\n", player_lives);
    
    while (1) {
        handle_input();
        
        update_game();
        
        // Only draw if double buffering is active
        if (offscreen_bitmap) {
            clear_screen();
            
            // Draw status bar first (so it's always consistent)
            draw_lives();
            
            // Draw game elements
            draw_grid();
            draw_towers();
            draw_enemies();
            draw_bullets();
            
            // Swap buffers to reduce flickering
            swap_buffers();
        } else {
            // Fallback to direct drawing if double buffering failed
            SetRast(rastport, BACKGROUND_COLOR);
            draw_lives();
            SetAPen(rastport, 1); // Grid color
            draw_grid();
            draw_towers();
            draw_enemies();
            draw_bullets();
            WaitTOF();
        }
    }
    
    free_double_buffer();
    cleanup();
    return 0;
}