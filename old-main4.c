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
#include <time.h>
#include <hardware/blit.h>
#include <hardware/custom.h>
#include <graphics/sprite.h>
#include <datatypes/pictureclass.h>
#include <proto/datatypes.h>
#include <proto/dos.h>

#define SCREEN_WIDTH 640
#define SCREEN_HEIGHT 512
#define GRID_SIZE 16
#define MAX_TOWERS 50 // Increase to allow more towers with smaller grid
#define TOWER_SIZE GRID_SIZE / 2 // 8x8 pixels for towers
#define MAX_ENEMIES 10
#define MAX_BULLETS 100
#define TOWER_COLOR 2  // Red
#define BULLET_COLOR 3  // Blue
#define ENEMY_COLOR 4   // Green
#define BACKGROUND_COLOR 0
#define LIFE_COLOR 5    // Yellow for lives display
#define STATUS_BAR_HEIGHT 16
#define RENDER_FREQUENCY 4
#define TRAPPED_THRESHOLD 12         // Number of frames with minimal movement to consider trapped
#define PATH_CACHE_SIZE 256
struct BitMap *background_bitmap = NULL; // Add background bitmap
extern struct Custom custom; // Declare the custom chip
struct CopList *cop_list = NULL;           // Copper list for sprite management
struct SimpleSprite *enemy_sprites[MAX_ENEMIES] = { NULL }; // Use SimpleSprite
struct Library *DataTypesBase = NULL;
struct BitMap *load_background_iff(const char *filename, struct Screen *screen);

// Global path planning variables
#define MAX_PATH_LENGTH 100
int global_path_x[MAX_PATH_LENGTH];
int global_path_y[MAX_PATH_LENGTH];
int global_path_length = 0;
int global_path_valid = 0;

struct {
    int x;
    int y;
    int direction;
    int result;
    int valid;
} path_cache[PATH_CACHE_SIZE];

#include <datatypes/pictureclass.h>
#include <proto/datatypes.h>

struct BitMap *load_background_iff(const char *filename, struct Screen *screen) {
    struct BitMap *bitmap = NULL;
    Object *o = NULL;

    // Check file existence
    BPTR file_lock = Lock((STRPTR)filename, ACCESS_READ);
    if (!file_lock) {
        printf("[ERROR] File %s not found or inaccessible\n", filename);
        return NULL;
    }
    UnLock(file_lock);

    // Open library with fallback to any version
    DataTypesBase = OpenLibrary("datatypes.library", 0);
    if (!DataTypesBase) {
        printf("[ERROR] Could not open datatypes.library\n");
        return NULL;
    }
    printf("[DEBUG] Opened datatypes.library version %ld\n", DataTypesBase->lib_Version);

    // Load IFF file
    o = NewDTObject((APTR)filename,
                    DTA_SourceType, DTST_FILE,
                    DTA_GroupID, GID_PICTURE,
                    PDTA_Remap, FALSE,
                    TAG_DONE);
    if (!o) {
        printf("[ERROR] Failed to load %s - check if it's a valid ILBM IFF file\n", filename);
        CloseLibrary(DataTypesBase);
        return NULL;
    }

    // Get bitmap header and data
    struct BitMapHeader *bmhd = NULL;
    struct BitMap *temp_bitmap = NULL;
    GetDTAttrs(o, PDTA_BitMapHeader, (ULONG)&bmhd, TAG_DONE);
    if (!bmhd) {
        printf("[ERROR] Failed to get BitMapHeader\n");
        DisposeDTObject(o);
        CloseLibrary(DataTypesBase);
        return NULL;
    }

    GetDTAttrs(o, PDTA_DestBitMap, (ULONG)&temp_bitmap, TAG_DONE);
    if (!temp_bitmap) {
        printf("[ERROR] Failed to get DestBitMap\n");
        DisposeDTObject(o);
        CloseLibrary(DataTypesBase);
        return NULL;
    }

    // Check size and depth compatibility
    printf("[DEBUG] IFF size: %dx%d, depth: %d; Screen size: %dx%d, depth: %d\n",
           bmhd->bmh_Width, bmhd->bmh_Height, bmhd->bmh_Depth,
           SCREEN_WIDTH, SCREEN_HEIGHT, screen->BitMap.Depth);
    if (bmhd->bmh_Width != SCREEN_WIDTH || bmhd->bmh_Height != SCREEN_HEIGHT) {
        printf("[WARNING] IFF size mismatch with screen\n");
    }
    if (bmhd->bmh_Depth > screen->BitMap.Depth) {
        printf("[WARNING] IFF depth exceeds screen depth\n");
    }

    // Allocate bitmap
    bitmap = AllocBitMap(bmhd->bmh_Width, bmhd->bmh_Height, screen->BitMap.Depth,
                         BMF_CLEAR, &screen->BitMap);
    if (!bitmap) {
        printf("[ERROR] Failed to allocate bitmap\n");
        DisposeDTObject(o);
        CloseLibrary(DataTypesBase);
        return NULL;
    }

    // Copy bitmap data
    BltBitMap(temp_bitmap, 0, 0, bitmap, 0, 0, bmhd->bmh_Width, bmhd->bmh_Height,
              0xC0, 0xFF, NULL);
    if (!bitmap->Planes[0]) {
        printf("[ERROR] Bitmap copy failed\n");
        FreeBitMap(bitmap);
        bitmap = NULL;
    } else {
        printf("[DEBUG] Successfully loaded %s: %dx%d, depth %d\n",
               filename, bmhd->bmh_Width, bmhd->bmh_Height, bitmap->Depth);
    }

    // Cleanup
    DisposeDTObject(o);
    CloseLibrary(DataTypesBase);

    // Fallback gradient if loading failed
    if (!bitmap) {
        printf("[DEBUG] Creating fallback gradient background\n");
        bitmap = AllocBitMap(SCREEN_WIDTH, SCREEN_HEIGHT, screen->BitMap.Depth,
                             BMF_CLEAR, &screen->BitMap);
        if (bitmap) {
            struct RastPort temp_rp;
            InitRastPort(&temp_rp);
            temp_rp.BitMap = bitmap;
            for (int y = STATUS_BAR_HEIGHT; y < SCREEN_HEIGHT; y++) {
                UBYTE color = 1 + ((y - STATUS_BAR_HEIGHT) * 2 / SCREEN_HEIGHT);
                SetAPen(&temp_rp, color);
                Move(&temp_rp, 0, y);
                Draw(&temp_rp, SCREEN_WIDTH - 1, y);
            }
            SetAPen(&temp_rp, 2);
            for (int x = 0; x < SCREEN_WIDTH; x += GRID_SIZE) {
                Move(&temp_rp, x, STATUS_BAR_HEIGHT);
                Draw(&temp_rp, x, SCREEN_HEIGHT - 1);
            }
            for (int y = STATUS_BAR_HEIGHT; y < SCREEN_HEIGHT; y += GRID_SIZE) {
                Move(&temp_rp, 0, y);
                Draw(&temp_rp, SCREEN_WIDTH - 1, y);
            }
        }
    }

    return bitmap;
}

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
int escape_y = SCREEN_HEIGHT; // Default value that will be changed
ULONG frames_since_last_render = 0;
int fps = 0; // Add FPS counter
clock_t last_time = 0; // Add time tracking
int frame_count = 0; // Count frames for FPS calculation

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
int is_completely_trapped(int enemy_index);
void find_escape_route(int enemy_index);
void init_trapped_detection();
int would_block_critical_path(int x, int y);
int has_path_to_escape(int start_x, int start_y);
void calculate_global_path();
int find_closest_path_point(int x, int y);
int find_path_ahead(int x, int y, int ahead_distance, int *out_x, int *out_y);
void init_path_planning();

void init_double_buffer() {
    if (screen) {
        offscreen_bitmap = AllocBitMap(SCREEN_WIDTH, SCREEN_HEIGHT, 
                                      screen->BitMap.Depth, 
                                      BMF_CLEAR, 
                                      &screen->BitMap);
        if (offscreen_bitmap) {
            InitRastPort(&offscreen_rastport);
            offscreen_rastport.BitMap = offscreen_bitmap;
            SetRast(&offscreen_rastport, BACKGROUND_COLOR);
            printf("[DEBUG] Double buffering initialized, depth: %d, bytesperrow: %d\n",
                   offscreen_bitmap->Depth, offscreen_bitmap->BytesPerRow);

            // Load background bitmap - pass screen as parameter
            background_bitmap = load_background_iff("tower_bg.iff", screen);
            
            if (!background_bitmap) {
                printf("[DEBUG] Couldn't load background, creating simple one\n");
                // Fall back is handled in the load function
            }
        } else {
            printf("[ERROR] Failed to allocate bitmap for double buffering\n");
        }
    }
}

void free_double_buffer() {
    if (background_bitmap) {
        FreeBitMap(background_bitmap);
        background_bitmap = NULL;
        printf("[DEBUG] Freed background bitmap\n");
    }
    
    if (offscreen_bitmap) {
        FreeBitMap(offscreen_bitmap);
        offscreen_bitmap = NULL;
        printf("[DEBUG] Freed offscreen bitmap\n");
    }
    
    // No need to free sprites here - do it in cleanup only
}

// Add this to the beginning of main() after opening screen
void setup_sprite_colors() {
    // Set sprite colors - sprites use separate color registers
    SetRGB4(&screen->ViewPort, 16, 0, 0, 0);    // Color 0 - Transparent
    SetRGB4(&screen->ViewPort, 17, 0, 15, 0);   // Color 1 - Green
    SetRGB4(&screen->ViewPort, 18, 15, 0, 0);   // Color 2 - Red
    SetRGB4(&screen->ViewPort, 19, 15, 15, 0);  // Color 3 - Yellow
    
    printf("[DEBUG] Sprite colors initialized\n");
}

void cleanup() {
    printf("[DEBUG] Cleaning up...\n");

    // Free OS sprite resources - more carefully
    for (int i = 0; i < 7; i++) {
        if (enemy_sprites[i]) {
            printf("[DEBUG] Freeing sprite %d at %p\n", i + 1, enemy_sprites[i]);
            // First free the sprite from the system
            FreeSprite(i + 1);
            // Then free our memory for it
            FreeMem(enemy_sprites[i], sizeof(struct SimpleSprite) + (2 + 2 * 16) * sizeof(UWORD));
            enemy_sprites[i] = NULL;
        }
    }

    // Important: Call free_double_buffer() only ONCE
    if (offscreen_bitmap || background_bitmap) {
        free_double_buffer();
    }

    free_double_buffer(); // Ensure no double-free

    // Close window if open
    if (window) {
        printf("[DEBUG] Closing window\n");
        CloseWindow(window);
        window = NULL;
    }

    // Close screen if open
    if (screen) {
        printf("[DEBUG] Closing screen\n");
        CloseScreen(screen);
        screen = NULL;
    }

    // Close libraries
    if (IntuitionBase) {
        printf("[DEBUG] Closing intuition.library\n");
        CloseLibrary((struct Library *)IntuitionBase);
        IntuitionBase = NULL;
    }
    if (GfxBase) {
        printf("[DEBUG] Closing graphics.library\n");
        CloseLibrary((struct Library *)GfxBase);
        GfxBase = NULL;
    }

    printf("[DEBUG] Cleanup completed\n");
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
        
        // Set sprite colors - sprites share the same palette
        SetRGB4(&screen->ViewPort, 16, 0, 0, 0);    // Transparent
        SetRGB4(&screen->ViewPort, 17, 0, 15, 0);   // Green
        SetRGB4(&screen->ViewPort, 18, 15, 15, 0);  // Yellow
        SetRGB4(&screen->ViewPort, 19, 15, 0, 0);   // Red
        
        MakeScreen(screen);
        RethinkDisplay();
    }
}

void clear_screen() {
    struct RastPort *rp = offscreen_bitmap ? &offscreen_rastport : rastport;
    if (background_bitmap) {
        printf("[DEBUG] Clearing screen with background, offscreen depth: %d, background depth: %d\n",
               offscreen_bitmap->Depth, background_bitmap->Depth);
        for (int plane = 0; plane < screen->BitMap.Depth; plane++) {
            if (plane < background_bitmap->Depth && plane < offscreen_bitmap->Depth) {
                custom.bltcon0 = 0x09F0; // A into D
                custom.bltcon1 = 0x0000;
                custom.bltafwm = 0xFFFF;
                custom.bltalwm = 0xFFFF;
                custom.bltamod = 0;
                custom.bltdmod = 0;
                custom.bltapt = (UBYTE *)background_bitmap->Planes[plane];
                custom.bltdpt = (UBYTE *)offscreen_bitmap->Planes[plane];
                int width_in_words = (SCREEN_WIDTH + 15) / 16; // 40 words
                int height = rastport->Layer->bounds.MaxY + 1; // 492
                custom.bltsize = ((height << 6) | width_in_words);
                while (custom.dmaconr & 0x4000);
                printf("[DEBUG] Blitted background plane %d at %p to %p\n", plane,
                       background_bitmap->Planes[plane], offscreen_bitmap->Planes[plane]);
            }
        }
        printf("[DEBUG] Background blit completed\n");
    } else {
        // Fallback if no background
        SetRast(rp, BACKGROUND_COLOR);
        SetAPen(rp, BACKGROUND_COLOR);
        RectFill(rp, 0, STATUS_BAR_HEIGHT, SCREEN_WIDTH-1, SCREEN_HEIGHT-1);
        printf("[DEBUG] Fallback clear screen used\n");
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

// Draw the global path (for debugging)
void draw_global_path(struct RastPort *rp) {
    if (!global_path_valid || global_path_length == 0) {
        return;
    }
    
    // Draw path points as small dots
    SetAPen(rp, 1); // White color
    
    for (int i = 0; i < global_path_length; i++) {
        int x = global_path_x[i];
        int y = global_path_y[i];
        
        // Draw a small dot
        WritePixel(rp, x, y);
        WritePixel(rp, x+1, y);
        WritePixel(rp, x, y+1);
        WritePixel(rp, x+1, y+1);
    }
}

void draw_towers() {
    struct RastPort *rp = offscreen_bitmap ? &offscreen_rastport : rastport;
    
    // Draw the range indicator for the hovered tower
    if (hover_tower >= 0 && hover_tower < MAX_TOWERS) {
        if (towers[hover_tower].x > 0 && towers[hover_tower].y > 0) {
            int cx = towers[hover_tower].x + (TOWER_SIZE / 2);
            int cy = towers[hover_tower].y + (TOWER_SIZE / 2);
            draw_tower_range(rp, cx, cy, towers[hover_tower].range);
        }
    }
    
    // Draw all towers (8x8 size)
    SetAPen(rp, TOWER_COLOR);
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x > 0 && towers[i].y > 0) {
            RectFill(rp, towers[i].x, towers[i].y, 
                     towers[i].x + TOWER_SIZE - 1, 
                     towers[i].y + TOWER_SIZE - 1);
        }
    }
    
    // Uncomment to debug the global path
    draw_global_path(rp);
}

void draw_enemies() {
    struct RastPort *rp = offscreen_bitmap ? &offscreen_rastport : rastport;
    
    for (int i = 0; i < MAX_ENEMIES && i < 7; i++) { // Limit to 7 sprites (0 is mouse)
        if (enemies[i].active && enemies[i].health > 0) {
            int scaled_x = enemies[i].x;
            int scaled_y = enemies[i].y;
            int max_x = rastport->Layer->bounds.MaxX;
            int max_y = rastport->Layer->bounds.MaxY;

            // Clip to drawable area
            if (scaled_x + 16 > max_x) scaled_x = max_x - 16;
            if (scaled_y + 16 > max_y) scaled_y = max_y - 16;
            if (scaled_x < 0) scaled_x = 0;
            if (scaled_y < STATUS_BAR_HEIGHT) scaled_y = STATUS_BAR_HEIGHT;

            // Update OS sprite position and refresh control
            if (enemy_sprites[i]) {
                enemy_sprites[i]->x = scaled_x;
                enemy_sprites[i]->y = scaled_y;
               // enemy_sprites[i]->posctldata[0] = (scaled_y << 8) | scaled_x; // Update position in control
                MoveSprite(NULL, enemy_sprites[i], scaled_x, scaled_y);
               // ChangeSprite(NULL, enemy_sprites[i], enemy_sprites[i]->posctldata); // Refresh sprite
                printf("[DEBUG] Updated OS sprite for enemy %d at (%d, %d), pos: 0x%04x\n", i, scaled_x, scaled_y, (scaled_y << 8) | scaled_x);
            }
            
            // Debug dot (remove after confirmation)
            SetAPen(rp, ENEMY_COLOR); // Green
            WritePixel(rp, enemies[i].x, enemies[i].y);
            WritePixel(rp, enemies[i].x + 1, enemies[i].y);
            WritePixel(rp, enemies[i].x, enemies[i].y + 1);
            WritePixel(rp, enemies[i].x + 1, enemies[i].y + 1);
        } else if (enemy_sprites[i]) {
            MoveSprite(NULL, enemy_sprites[i], -32, -32); // Hide inactive sprites
            printf("[DEBUG] Disabled OS sprite for enemy %d\n", i);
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

void draw_portal(struct RastPort *rp) {
    SetAPen(rp, LIFE_COLOR); // Yellow for visibility
    int portal_x = escape_x; // Use escape_x (312) instead of fixed right edge
    int portal_y = escape_y;
    if (portal_y < STATUS_BAR_HEIGHT + GRID_SIZE) portal_y = STATUS_BAR_HEIGHT + GRID_SIZE;
    if (portal_y >= SCREEN_HEIGHT - GRID_SIZE*5) portal_y = SCREEN_HEIGHT - GRID_SIZE*6;

    // Debug output to verify coordinates
    int max_x = rastport->Layer->bounds.MaxX;
    int max_y = rastport->Layer->bounds.MaxY;
    printf("[DEBUG] Drawing portal at (%d, %d), window width: %d, max x: %d, max y: %d\n", 
           portal_x, portal_y, SCREEN_WIDTH, max_x, max_y);

    // Adjust portal_x to fit within drawable area
    int radius = GRID_SIZE; // 16 pixels
    if (portal_x + radius > max_x) {
        portal_x = max_x - radius;
    }
    if (portal_x < radius) {
        portal_x = radius;
    }
    if (portal_y + radius > max_y) {
        portal_y = max_y - radius;
    }

    // Draw a filled circle with border
    for (int i = 0; i < 16; i++) {
        int angle = i * 22.5;
        int px = portal_x + (radius * cos(angle * 3.14159 / 180));
        int py = portal_y + (radius * sin(angle * 3.14159 / 180));
        if (i == 0) Move(rp, px, py);
        else Draw(rp, px, py);
    }
    SetAPen(rp, LIFE_COLOR);
    for (int y = portal_y - radius; y <= portal_y + radius; y++) {
        for (int x = portal_x - radius; x <= portal_x + radius; x++) {
            if ((x - portal_x) * (x - portal_x) + (y - portal_y) * (y - portal_y) <= radius * radius) {
                if (x >= 0 && x <= max_x && y >= STATUS_BAR_HEIGHT && y <= max_y) {
                    WritePixel(rp, x, y);
                }
            }
        }
    }
    SetAPen(rp, 1); // White border
    for (int i = 0; i < 16; i++) {
        int angle = i * 22.5;
        int px = portal_x + (radius * cos(angle * 3.14159 / 180));
        int py = portal_y + (radius * sin(angle * 3.14159 / 180));
        if (i == 0) Move(rp, px, py);
        else Draw(rp, px, py);
    }
}

// Fix to ensure lives are properly displayed
void draw_lives() {
    struct RastPort *rp = offscreen_bitmap ? &offscreen_rastport : rastport;
    
    // Draw background for status bar area
    SetAPen(rp, BACKGROUND_COLOR);
    RectFill(rp, 0, 0, SCREEN_WIDTH-1, STATUS_BAR_HEIGHT-1);
    
    // Set yellow color for UI text
    SetAPen(rp, LIFE_COLOR);
    
    // Draw text for lives
    char lives_text[40];
    sprintf(lives_text, "LIVES: %ld", (long)player_lives);
    Move(rp, 10, 10);
    Text(rp, lives_text, strlen(lives_text));
    
    // Draw score
    char score_text[20];
    sprintf(score_text, "SCORE: %ld", (long)score);
    Move(rp, 120, 10);
    Text(rp, score_text, strlen(score_text));

    // Draw Gold Coins
    char gold_text[20];
    sprintf(gold_text, "Coins: %ld", (long)goldcoin);
    Move(rp, 250, 10);
    Text(rp, gold_text, strlen(gold_text));
    
    // Draw FPS
    char fps_text[20];
    sprintf(fps_text, "FPS: %ld", (long)fps);
    Move(rp, 160, 10);
    Text(rp, fps_text, strlen(fps_text));
    
    // Draw portal
    draw_portal(rp);
}

void init_path_cache() {
    for (int i = 0; i < PATH_CACHE_SIZE; i++) {
        path_cache[i].valid = 0;
    }
}

int is_tower_at(int x, int y) {
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x > 0 && towers[i].y > 0) {
            // Allow adjacent placement, but not overlap
            if ((x >= towers[i].x - GRID_SIZE / 2 && x < towers[i].x + GRID_SIZE) &&
                (y >= towers[i].y - GRID_SIZE / 2 && y < towers[i].y + GRID_SIZE)) {
                return 1;
            }
        }
    }
    return 0;
}

// Calculate a global path from spawn to escape
void calculate_global_path() {
    if (global_path_valid) return;

    global_path_length = 0;
    global_path_valid = 0;
    
    #define MAX_SEARCH_QUEUE 2000
    int queue_x[MAX_SEARCH_QUEUE];
    int queue_y[MAX_SEARCH_QUEUE];
    int parent_x[MAX_SEARCH_QUEUE];
    int parent_y[MAX_SEARCH_QUEUE];
    int cost[MAX_SEARCH_QUEUE];
    int est_total[MAX_SEARCH_QUEUE];
    int queue_size = 0;
    
    int start_x = GRID_SIZE;
    int start_y = escape_y;
    if (start_y < STATUS_BAR_HEIGHT) start_y = STATUS_BAR_HEIGHT;
    if (start_y >= SCREEN_HEIGHT) start_y = SCREEN_HEIGHT - GRID_SIZE;
    
    int target_x = escape_x; // Use escape_x (312) instead of right edge
    int target_y = escape_y;
    
    int visited[SCREEN_WIDTH/GRID_SIZE][SCREEN_HEIGHT/GRID_SIZE];
    int dist[SCREEN_WIDTH/GRID_SIZE][SCREEN_HEIGHT/GRID_SIZE];
    for (int i = 0; i < SCREEN_WIDTH/GRID_SIZE; i++) {
        for (int j = 0; j < SCREEN_HEIGHT/GRID_SIZE; j++) {
            visited[i][j] = 0;
            dist[i][j] = 99999;
        }
    }
    
    queue_x[0] = start_x;
    queue_y[0] = start_y;
    parent_x[0] = -1;
    parent_y[0] = -1;
    cost[0] = 0;
    int h = abs(target_x - start_x) * 6 + abs(target_y - start_y);
    est_total[0] = cost[0] + h;
    queue_size = 1;
    visited[start_x/GRID_SIZE][start_y/GRID_SIZE] = 1;
    dist[start_x/GRID_SIZE][start_y/GRID_SIZE] = 0;
    
    int dx[4] = {GRID_SIZE, 0, -GRID_SIZE, 0};
    int dy[4] = {0, GRID_SIZE, 0, -GRID_SIZE};
    
    int target_found = 0;
    int target_index = -1;
    
    while (queue_size > 0 && !target_found) {
        int current = 0;
        for (int i = 1; i < queue_size; i++) {
            if (est_total[i] < est_total[current]) current = i;
        }
        
        int x = queue_x[current];
        int y = queue_y[current];
        int current_cost = cost[current];
        
        queue_x[current] = queue_x[queue_size-1];
        queue_y[current] = queue_y[queue_size-1];
        parent_x[current] = parent_x[queue_size-1];
        parent_y[current] = parent_y[queue_size-1];
        cost[current] = cost[queue_size-1];
        est_total[current] = est_total[queue_size-1];
        queue_size--;
        
        if (abs(x - target_x) < GRID_SIZE && abs(y - target_y) < GRID_SIZE) {
            target_found = 1;
            target_index = current;
            break;
        }
        
        int available_dirs = 0;
        int min_dist_to_tower = 9999;
        for (int dir = 0; dir < 4; dir++) {
            int new_x = x + dx[dir];
            int new_y = y + dy[dir];
            if (new_x >= 0 && new_x < SCREEN_WIDTH && 
                new_y >= STATUS_BAR_HEIGHT && new_y < SCREEN_HEIGHT) {
                if (!is_tower_at(new_x, new_y)) available_dirs++;
                for (int t = 0; t < MAX_TOWERS; t++) {
                    if (towers[t].x > 0 && towers[t].y > 0) {
                        int dist = abs(new_x - towers[t].x) + abs(new_y - towers[t].y);
                        if (dist < min_dist_to_tower) min_dist_to_tower = dist;
                    }
                }
            }
        }
        if (available_dirs < 2 && x < target_x - GRID_SIZE * 8) continue;
        if (min_dist_to_tower < GRID_SIZE * 2) current_cost += 10;
        
        for (int dir = 0; dir < 4; dir++) {
            int new_x = x + dx[dir];
            int new_y = y + dy[dir];
            if (new_x < 0 || new_x >= SCREEN_WIDTH || 
                new_y < STATUS_BAR_HEIGHT || new_y >= SCREEN_HEIGHT) continue;
            if (is_tower_at(new_x, new_y)) continue;
            int new_cost = current_cost + (dir == 0 ? 1 : 4);
            if (new_cost < dist[new_x/GRID_SIZE][new_y/GRID_SIZE]) {
                dist[new_x/GRID_SIZE][new_y/GRID_SIZE] = new_cost;
                int h = abs(target_x - new_x) * 6 + abs(target_y - new_y);
                queue_x[queue_size] = new_x;
                queue_y[queue_size] = new_y;
                parent_x[queue_size] = current;
                parent_y[queue_size] = current;
                cost[queue_size] = new_cost;
                est_total[queue_size] = new_cost + h;
                queue_size++;
                visited[new_x/GRID_SIZE][new_y/GRID_SIZE] = 1;
                if (queue_size >= MAX_SEARCH_QUEUE) {
                    printf("[DEBUG] Path search queue overflow\n");
                    break;
                }
            }
        }
    }
    
    if (target_found) {
        int temp_path_x[MAX_PATH_LENGTH];
        int temp_path_y[MAX_PATH_LENGTH];
        int temp_length = 0;
        int current_x = queue_x[target_index];
        int current_y = queue_y[target_index];
        int current_parent = parent_x[target_index];
        
        while (current_parent != -1 && temp_length < MAX_PATH_LENGTH) {
            temp_path_x[temp_length] = current_x;
            temp_path_y[temp_length] = current_y;
            temp_length++;
            int temp = current_parent;
            current_x = queue_x[current_parent];
            current_y = queue_y[current_parent];
            current_parent = parent_x[current_parent];
        }
        
        if (temp_length < MAX_PATH_LENGTH) {
            temp_path_x[temp_length] = start_x;
            temp_path_y[temp_length] = start_y;
            temp_length++;
        }
        
        global_path_length = temp_length;
        for (int i = 0; i < temp_length; i++) {
            global_path_x[i] = temp_path_x[temp_length - 1 - i];
            global_path_y[i] = temp_path_y[temp_length - 1 - i];
        }
        
        global_path_valid = 1;
        printf("[DEBUG] Global path calculated, length = %d\n", global_path_length);
    } else {
        global_path_valid = 0;
        printf("[DEBUG] No valid path found from spawn to escape\n");
    }
}

// Find closest point on the global path
// Returns the index of the closest point
int find_closest_path_point(int x, int y) {
    if (!global_path_valid || global_path_length == 0) {
        return -1;
    }
    
    int closest_index = -1;
    int closest_distance = 999999;
    
    for (int i = 0; i < global_path_length; i++) {
        int path_x = global_path_x[i];
        int path_y = global_path_y[i];
        
        int dist = abs(x - path_x) + abs(y - path_y);
        if (dist < closest_distance) {
            closest_distance = dist;
            closest_index = i;
        }
    }
    
    return closest_index;
}

// Find a point on the path ahead of the current position
// Returns 1 if found, 0 if not
int find_path_ahead(int x, int y, int ahead_distance, int *out_x, int *out_y) {
    if (!global_path_valid || global_path_length == 0) {
        return 0;
    }
    
    // Find the closest point on the path
    int closest_index = find_closest_path_point(x, y);
    if (closest_index == -1) {
        return 0;
    }
    
    // Get a point ahead on the path
    int target_index = closest_index + ahead_distance;
    if (target_index >= global_path_length) {
        target_index = global_path_length - 1;
    }
    
    // Return the coordinates
    *out_x = global_path_x[target_index];
    *out_y = global_path_y[target_index];
    
    return 1;
}

// FIX 1: Improve the trapped enemy detection in is_completely_trapped() function
// Current issue: The function is too aggressive in marking enemies as trapped

int is_completely_trapped(int enemy_index) {
    int x = enemies[enemy_index].x;
    int y = enemies[enemy_index].y;
    int distance_moved = abs(x - last_x[enemy_index]) + abs(y - last_y[enemy_index]);
    
    last_x[enemy_index] = x;
    last_y[enemy_index] = y;

    int can_move_right = check_path(x, y, 0);
    int can_move_down = check_path(x, y, 1);
    int can_move_left = check_path(x, y, 2);
    int can_move_up = check_path(x, y, 3);
    int available_dirs = can_move_right + can_move_down + can_move_left + can_move_up;

    // Immediate trap if no significant movement or no valid directions
    if (distance_moved < enemies[enemy_index].speed / 2 || available_dirs == 0) {
        printf("[DEBUG] Enemy %d trapped: movement %d < %d/2 or no directions (%d) available\n", 
               enemy_index, distance_moved, enemies[enemy_index].speed, available_dirs);
        return 1;
    }

    // Check corner/zigzag traps
    if (available_dirs <= 2) {
        if ((can_move_right && can_move_down && !can_move_left && !can_move_up) ||
            (can_move_down && can_move_left && !can_move_right && !can_move_up) ||
            (can_move_left && can_move_up && !can_move_right && !can_move_down) ||
            (can_move_up && can_move_right && !can_move_left && !can_move_down) ||
            (can_move_right && can_move_left && !can_move_up && !can_move_down) ||
            (can_move_up && can_move_down && !can_move_left && !can_move_right)) {
            trapped_detection[enemy_index]++;
            if (trapped_detection[enemy_index] > 1) {
                printf("[DEBUG] Enemy %d in trap configuration after %d frames\n", enemy_index, trapped_detection[enemy_index]);
                return 1;
            }
        }
    }

    // Reset if moving well
    if (distance_moved >= enemies[enemy_index].speed) {
        trapped_detection[enemy_index] = 0;
    }

    return 0;
}


// FIX 2: Improve find_escape_route() to ensure enemies stay in bounds and player lives are reduced if they escape
void find_escape_route(int enemy_index) {
    int x = enemies[enemy_index].x;
    int y = enemies[enemy_index].y;

    // Try to teleport to a point on the global path further ahead
    if (global_path_valid) {
        int closest_index = find_closest_path_point(x, y);
        if (closest_index != -1) {
            int target_index = closest_index + 15; // Jump even further ahead
            if (target_index >= global_path_length) target_index = global_path_length - 1;

            int jump_x = global_path_x[target_index];
            int jump_y = global_path_y[target_index];

            // Try the exact path point first
            if (jump_x < SCREEN_WIDTH - GRID_SIZE && jump_y >= STATUS_BAR_HEIGHT && jump_y < SCREEN_HEIGHT) {
                if (!is_tower_at(jump_x, jump_y)) {
                    enemies[enemy_index].x = jump_x;
                    enemies[enemy_index].y = jump_y;
                    trapped_detection[enemy_index] = 0;
                    // Refresh sprite position
                    if (enemy_sprites[enemy_index]) {
                        MoveSprite(NULL, enemy_sprites[enemy_index], jump_x, jump_y);
                        ChangeSprite(NULL, enemy_sprites[enemy_index], enemy_sprites[enemy_index]->posctldata);
                    }
                    printf("[DEBUG] Enemy %d teleported to path point (%d,%d)\n", enemy_index, jump_x, jump_y);
                    return;
                }
            }

            // Broader spiral search around path point
            for (int dx = -GRID_SIZE * 3; dx <= GRID_SIZE * 3; dx += GRID_SIZE) {
                for (int dy = -GRID_SIZE * 3; dy <= GRID_SIZE * 3; dy += GRID_SIZE) {
                    if (dx == 0 && dy == 0) continue;
                    int new_x = jump_x + dx;
                    int new_y = jump_y + dy;
                    if (new_x >= 0 && new_x < SCREEN_WIDTH - GRID_SIZE &&
                        new_y >= STATUS_BAR_HEIGHT && new_y < SCREEN_HEIGHT &&
                        !is_tower_at(new_x, new_y)) {
                        enemies[enemy_index].x = new_x;
                        enemies[enemy_index].y = new_y;
                        trapped_detection[enemy_index] = 0;
                        if (enemy_sprites[enemy_index]) {
                            MoveSprite(NULL, enemy_sprites[enemy_index], new_x, new_y);
                            ChangeSprite(NULL, enemy_sprites[enemy_index], enemy_sprites[enemy_index]->posctldata);
                        }
                        printf("[DEBUG] Enemy %d teleported to nearby (%d,%d)\n", enemy_index, new_x, new_y);
                        return;
                    }
                }
            }
        }
    }

    // Final fallback: Move toward escape point with offset
    int jump_x = (x + escape_x * 4 / 5) / 2; // Stronger bias toward escape
    int jump_y = (y + escape_y) / 2;
    if (jump_x >= SCREEN_WIDTH - GRID_SIZE) {
        enemies[enemy_index].active = 0;
        player_lives--;
        printf("[DEBUG] Enemy %d reached escape via teleport! Lives: %d\n", enemy_index, player_lives);
    } else if (!is_tower_at(jump_x, jump_y)) {
        enemies[enemy_index].x = jump_x;
        enemies[enemy_index].y = jump_y;
        trapped_detection[enemy_index] = 0;
        if (enemy_sprites[enemy_index]) {
            MoveSprite(NULL, enemy_sprites[enemy_index], jump_x, jump_y);
            ChangeSprite(NULL, enemy_sprites[enemy_index], enemy_sprites[enemy_index]->posctldata);
        }
        printf("[DEBUG] Enemy %d teleported to (%d,%d)\n", enemy_index, jump_x, jump_y);
    } else {
        // Wider local search
        for (int dx = -GRID_SIZE * 2; dx <= GRID_SIZE * 2; dx += GRID_SIZE) {
            for (int dy = -GRID_SIZE * 2; dy <= GRID_SIZE * 2; dy += GRID_SIZE) {
                int new_x = x + dx;
                int new_y = y + dy;
                if (new_x >= 0 && new_x < SCREEN_WIDTH - GRID_SIZE &&
                    new_y >= STATUS_BAR_HEIGHT && new_y < SCREEN_HEIGHT &&
                    !is_tower_at(new_x, new_y)) {
                    enemies[enemy_index].x = new_x;
                    enemies[enemy_index].y = new_y;
                    trapped_detection[enemy_index] = 0;
                    if (enemy_sprites[enemy_index]) {
                        MoveSprite(NULL, enemy_sprites[enemy_index], new_x, new_y);
                        ChangeSprite(NULL, enemy_sprites[enemy_index], enemy_sprites[enemy_index]->posctldata);
                    }
                    printf("[DEBUG] Enemy %d teleported to fallback (%d,%d)\n", enemy_index, new_x, new_y);
                    return;
                }
            }
        }
        // If all else fails, count as escaped
        enemies[enemy_index].active = 0;
        player_lives--;
        printf("[DEBUG] Enemy %d couldn't teleport, counted as escaped\n", enemy_index);
    }
}
        
void init_trapped_detection() {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        trapped_detection[i] = 0;
        // Initialize to center of screen to avoid false positives on first check
        last_x[i] = SCREEN_WIDTH / 2;
        last_y[i] = SCREEN_HEIGHT / 2;
    }
}
        
        // Initialize path planning
        void init_path_planning() {
            global_path_valid = 0;
            global_path_length = 0;
            
            // Calculate initial global path
            calculate_global_path();
        }
        
        // Update the init_game function to include path planning
        void init_game() {
            printf("[DEBUG] Initializing game with fresh state\n");
            
            // FORCE RESET PLAYER LIVES - This is critical!
            player_lives = 20;
            // Reset score
            score = 0;
            goldcoin = 0;
            
            // Initialize all entities
            for (int i = 0; i < MAX_TOWERS; i++) {
                towers[i].x = 0;
                towers[i].y = 0;
                towers[i].range = 100;
                towers[i].damage = 10;
                towers[i].cooldown = 30;
                towers[i].cooldown_timer = 0;
            }
            
            // Free any existing OS sprite resources first
            for (int i = 0; i < 7; i++) { // Only 7 hardware sprites available (0 is mouse)
                if (enemy_sprites[i] != NULL) {
                    FreeSprite(i + 1); // Release sprite number i+1
                    enemy_sprites[i] = NULL;
                }
            }
            
            // Initialize enemy entities
            for (int i = 0; i < MAX_ENEMIES; i++) {
                enemies[i].active = 0;
                enemies[i].health = 0;
            }
            
            // Initialize hardware sprites using OS functions
            for (int i = 0; i < 7; i++) { // Max 7 hardware sprites (0 is mouse)
                int sprite_num = i + 1; // Sprite numbers are 1-8 (0 is mouse)
                // Allocate structure plus data (2 control words + 32 data words for 16x16)
                enemy_sprites[i] = AllocMem(sizeof(struct SimpleSprite) + (2 + 2 * 16) * sizeof(UWORD), MEMF_CHIP | MEMF_CLEAR);
                if (enemy_sprites[i]) {
                    // Pointer to data section (after 2 control words)
                    UWORD *sprite_data = (UWORD *)(enemy_sprites[i] + 1);
                    // Set up control words in posctldata
                    enemy_sprites[i]->posctldata = sprite_data - 2; // Point to control words
                    enemy_sprites[i]->posctldata[0] = 0;           // Initial position/control (to be updated)
                    enemy_sprites[i]->posctldata[1] = (16 << 8) | 0x00; // Height 16, NOT attached
                    // Fill with a solid green pattern (using color 1)
                    for (int j = 0; j < 16; j++) {
                        sprite_data[j * 2] = 0x0FF0;    // Shape data (all pixels on)
                        sprite_data[j * 2 + 1] = 0x0000; // Color data (alternate color 1)
                    }
                    // Set up the sprite
                    enemy_sprites[i]->height = 16;
                    enemy_sprites[i]->x = 0;
                    enemy_sprites[i]->y = 0;
                    enemy_sprites[i]->num = sprite_num;
                    // Update sprite data
                    ChangeSprite(NULL, enemy_sprites[i], enemy_sprites[i]->posctldata);
                    MoveSprite(NULL, enemy_sprites[i], 0, 0); // Hide initially
                    printf("[DEBUG] Initialized OS sprite for enemy %d, data: 0x%08lx\n", i, (ULONG)sprite_data);
                } else {
                    printf("[ERROR] Failed to allocate sprite for enemy %d\n", i);
                }
            }
            
            for (int i = 0; i < MAX_BULLETS; i++) {
                bullets[i].active = 0;
            }
            
            // Set a new escape point for enemies
            set_escape_point();
            init_path_cache();
            init_trapped_detection();
            
            // Initialize path planning
            init_path_planning();
            
            // Spawn first enemy
            spawn_enemy();
        }
   
        void spawn_enemy() {
            for (int i = 0; i < MAX_ENEMIES; i++) {
                if (!enemies[i].active) {
                    int window_width = rastport->Layer->bounds.MaxX + 1;
                    int window_height = rastport->Layer->bounds.MaxY + 1;
                    // Start on the left side with y closer to the middle
                    enemies[i].x = 0;
                    int playable_height = (SCREEN_HEIGHT - STATUS_BAR_HEIGHT - GRID_SIZE*6) * window_height / SCREEN_HEIGHT;
                    int center_y = (STATUS_BAR_HEIGHT + GRID_SIZE + playable_height / 2) * window_height / SCREEN_HEIGHT;
                    int y_offset = (rand() % 5 - 2) * (GRID_SIZE * window_height / SCREEN_HEIGHT);
                    enemies[i].y = center_y + y_offset;
                    // Clamp to playable area
                    if (enemies[i].y < (STATUS_BAR_HEIGHT + GRID_SIZE) * window_height / SCREEN_HEIGHT) 
                        enemies[i].y = (STATUS_BAR_HEIGHT + GRID_SIZE) * window_height / SCREEN_HEIGHT;
                    if (enemies[i].y >= (SCREEN_HEIGHT - GRID_SIZE*6) * window_height / SCREEN_HEIGHT) 
                        enemies[i].y = (SCREEN_HEIGHT - GRID_SIZE*7) * window_height / SCREEN_HEIGHT;
                    enemies[i].health = 100;
                    enemies[i].speed = 1 + (rand() % 2); // Speed 1 or 2
                    enemies[i].direction = 0; // Start moving right
                    enemies[i].active = 1;
                    printf("[DEBUG] Enemy spawned at (%d, %d) near center_y %d, escape_y %d, window: (%d, %d)\n", 
                           enemies[i].x, enemies[i].y, center_y, escape_y, window_width, window_height);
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
            escape_x = (SCREEN_WIDTH - GRID_SIZE) / 2; // Revert to center (312)
            escape_y = STATUS_BAR_HEIGHT - GRID_SIZE + (rand() % ((SCREEN_HEIGHT - STATUS_BAR_HEIGHT - GRID_SIZE*3) / GRID_SIZE)) * GRID_SIZE;
            if (escape_y > 240) { escape_y = 240; }
            printf("[DEBUG] New escape point set at (%d, %d), screen width: %d, max x: %d\n", 
                   escape_x, escape_y, SCREEN_WIDTH, rastport->Layer->bounds.MaxX);
        }

        // Function to help enemies follow the global path
        int move_toward_path(int enemy_index, int *out_x, int *out_y) {
            int x = enemies[enemy_index].x;
            int y = enemies[enemy_index].y;
            
            if (!global_path_valid) {
                return 0;  // No path to follow
            }
            
            // Find closest point on path
            int closest_index = find_closest_path_point(x, y);
            if (closest_index == -1) {
                return 0;
            }
            
            // Get a point slightly ahead on the path
            int target_x, target_y;
            if (find_path_ahead(x, y, 1, &target_x, &target_y)) {
                // Calculate direction to move toward this point
                int dx = target_x - x;
                int dy = target_y - y;
                
                // Determine best direction to move
                if (abs(dx) > abs(dy)) {
                    // Move horizontally
                    *out_x = (dx > 0) ? 0 : 2;  // 0=right, 2=left
                    return 1;
                } else {
                    // Move vertically
                    *out_y = (dy > 0) ? 1 : 3;  // 1=down, 3=up
                    return 1;
                }
            }
            
            return 0;
        }
        
        // This is the corrected move_enemies function
        void move_enemies() {
            for (int i = 0; i < MAX_ENEMIES; i++) {
                if (enemies[i].active && enemies[i].health > 0) {
                    int original_x = enemies[i].x;
                    int original_y = enemies[i].y;
        
                    printf("[DEBUG] Enemy %d at (%d, %d)\n", i, enemies[i].x, enemies[i].y);
        
                    // Check escape condition with adjusted range
                    if (enemies[i].x >= escape_x - GRID_SIZE * 2 && 
                        enemies[i].y >= STATUS_BAR_HEIGHT && 
                        enemies[i].y < SCREEN_HEIGHT - GRID_SIZE * 4) {
                        enemies[i].active = 0;
                        player_lives--;
                        printf("[DEBUG] Enemy %d escaped at (%d, %d)! Lives: %d, escape_x: %d, escape_y: %d\n", 
                               i, enemies[i].x, enemies[i].y, player_lives, escape_x, escape_y);
                        continue;
                    }
        
                    // Handle boundary cases with bottom gap
                    if (enemies[i].y < STATUS_BAR_HEIGHT || enemies[i].y >= SCREEN_HEIGHT - GRID_SIZE * 5) {
                        if (enemies[i].y >= SCREEN_HEIGHT - GRID_SIZE * 5) {
                            enemies[i].y = SCREEN_HEIGHT - GRID_SIZE * 6; // Move into gap
                        } else {
                            enemies[i].y = STATUS_BAR_HEIGHT;
                        }
                        enemies[i].direction = 0; // Reset to right
                    }
                    if (enemies[i].x < 0) enemies[i].x = 0;
        
                    // Check for traps immediately
                    if (is_completely_trapped(i)) {
                        find_escape_route(i);
                        continue;
                    }
        
                    int moved = 0;
        
                    // Follow global path with forced rerouting
                    if (global_path_valid && global_path_length > 0) {
                        int closest_index = find_closest_path_point(enemies[i].x, enemies[i].y);
                        if (closest_index != -1 && closest_index < global_path_length - 1) {
                            int next_x = global_path_x[closest_index + 1];
                            int next_y = global_path_y[closest_index + 1];
                            int dx = next_x - enemies[i].x;
                            int dy = next_y - enemies[i].y;
        
                            int dir = 0;
                            if (dx > 0 && abs(dx) > abs(dy) / 2) {
                                dir = 0; // Right
                            } else if (dy != 0) {
                                dir = (dy > 0) ? 1 : 3; // Down or Up
                            }
        
                            if (check_path(enemies[i].x, enemies[i].y, dir)) {
                                int new_x = enemies[i].x;
                                int new_y = enemies[i].y;
                                switch (dir) {
                                    case 0: new_x += enemies[i].speed; break;
                                    case 1: new_y += enemies[i].speed; break;
                                    case 3: new_y -= enemies[i].speed; break;
                                }
                                if (is_valid_position(new_x, new_y)) {
                                    enemies[i].x = new_x;
                                    enemies[i].y = new_y;
                                    enemies[i].direction = dir;
                                    moved = 1;
                                }
                            } else {
                                printf("[DEBUG] Path blocked for enemy %d, recalculating\n", i);
                                calculate_global_path();
                                closest_index = find_closest_path_point(enemies[i].x, enemies[i].y);
                                if (closest_index != -1 && closest_index < global_path_length - 1) {
                                    next_x = global_path_x[closest_index + 1];
                                    next_y = global_path_y[closest_index + 1];
                                    dx = next_x - enemies[i].x;
                                    dy = next_y - enemies[i].y;
                                    dir = (dx > 0 && abs(dx) > abs(dy) / 2) ? 0 : ((dy > 0) ? 1 : 3);
                                    if (check_path(enemies[i].x, enemies[i].y, dir)) {
                                        int new_x = enemies[i].x;
                                        int new_y = enemies[i].y;
                                        switch (dir) {
                                            case 0: new_x += enemies[i].speed; break;
                                            case 1: new_y += enemies[i].speed; break;
                                            case 3: new_y -= enemies[i].speed; break;
                                        }
                                        if (is_valid_position(new_x, new_y)) {
                                            enemies[i].x = new_x;
                                            enemies[i].y = new_y;
                                            enemies[i].direction = dir;
                                            moved = 1;
                                        }
                                    }
                                }
                            }
                        }
                    }
        
                    // Force right with vertical fallback
                    if (!moved) {
                        if (check_path(enemies[i].x, enemies[i].y, 0)) {
                            int new_x = enemies[i].x + enemies[i].speed;
                            int new_y = enemies[i].y;
                            if (is_valid_position(new_x, new_y)) {
                                enemies[i].x = new_x;
                                enemies[i].y = new_y;
                                enemies[i].direction = 0;
                                moved = 1;
                            }
                        } else {
                            int vertical_dirs[2] = {1, 3};
                            for (int j = 0; j < 2 && !moved; j++) {
                                int dir = vertical_dirs[j];
                                if (check_path(enemies[i].x, enemies[i].y, dir)) {
                                    int new_x = enemies[i].x;
                                    int new_y = enemies[i].y;
                                    if (dir == 1) new_y += enemies[i].speed;
                                    else new_y -= enemies[i].speed;
                                    if (is_valid_position(new_x, new_y)) {
                                        enemies[i].x = new_x;
                                        enemies[i].y = new_y;
                                        enemies[i].direction = dir;
                                        moved = 1;
                                    }
                                }
                            }
                        }
                    }
        
                    // Guaranteed teleport if stuck (more aggressive)
                    if (!moved) {
                        trapped_detection[i]++;
                        if (trapped_detection[i] > 3) { // Lower threshold for quicker response
                            printf("[DEBUG] Enemy %d stuck after %d frames, forcing teleport\n", i, trapped_detection[i]);
                            find_escape_route(i);
                            trapped_detection[i] = 0; // Reset after teleport
                        }
                    }
        
                    // Validate final position
                    if (is_tower_at(enemies[i].x, enemies[i].y)) {
                        enemies[i].x = original_x;
                        enemies[i].y = original_y;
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
    // Check if tower would block bottom edge paths
    if (y > SCREEN_HEIGHT - GRID_SIZE * 4) {
        printf("[DEBUG] Cannot place tower, would block critical bottom path\n");
        return 1;
    }
    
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

// Improved place_tower function to prevent blocking critical paths
void place_tower(int x, int y) {
    // Count existing towers
    int tower_count = 0;
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x > 0 && towers[i].y > 0) {
            tower_count++;
        }
    }
    
    // Define maximum number of towers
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
    
    // Don't allow towers at the top (status bar) or bottom (gap)
    if (y < STATUS_BAR_HEIGHT + GRID_SIZE || y > SCREEN_HEIGHT - GRID_SIZE*5) {
        printf("[DEBUG] Cannot place tower, blocked by top or bottom gap\n");
        return;
    }
    
    // Don't allow towers too close to enemy spawn point (left edge)
    if (x < GRID_SIZE*2) {
        printf("[DEBUG] Cannot place tower too close to spawn point\n");
        return;
    }
    
    // Check if placing this tower would block critical paths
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
    
    // Place the tower in the found slot (smaller size)
    towers[slot].x = x;
    towers[slot].y = y;
    towers[slot].range = 50; // Reduced range for smaller towers
    towers[slot].damage = 10;
    towers[slot].cooldown = 30;
    towers[slot].cooldown_timer = 0;
    printf("[DEBUG] Tower placed at %d, %d (Tower %d of %d)\n", x, y, tower_count+1, MAX_ALLOWED_TOWERS);
    
    // Reset path cache and recalculate the global path
    reset_path_cache();
    calculate_global_path();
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
    
    if (!window || !window->UserPort) {
        return;
    }
    
    // Always update hover state based on current mouse position
    hover_tower = -1;
    for (int i = 0; i < MAX_TOWERS; i++) {
        if (towers[i].x > 0 && towers[i].y > 0) {
            if (current_mouse_x >= towers[i].x && current_mouse_x < towers[i].x + GRID_SIZE / 2 &&
                current_mouse_y >= towers[i].y && current_mouse_y < towers[i].y + GRID_SIZE / 2) {
                hover_tower = i;
                break;
            }
        }
    }
    
    while ((msg = (struct IntuiMessage *)GetMsg(window->UserPort))) {
        ULONG class = msg->Class;
        UWORD code = msg->Code;
        
        current_mouse_x = msg->MouseX;
        current_mouse_y = msg->MouseY;
        
        if (class == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
            int x = current_mouse_x - (current_mouse_x % (GRID_SIZE / 2)); // Snap to 16-pixel grid
            int y = current_mouse_y - (current_mouse_y % (GRID_SIZE / 2)); // Snap to 16-pixel grid
            
            // Only place tower if y position is within playable area
            if (y >= STATUS_BAR_HEIGHT && y < SCREEN_HEIGHT - GRID_SIZE*5) {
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
        frames_since_last_render++;
        frame_count++;
        clock_t current_time = clock();
        double elapsed_time = (double)(current_time - last_time) / CLOCKS_PER_SEC;
        if (elapsed_time >= 1.0) {
            fps = frame_count / elapsed_time;
            frame_count = 0;
            last_time = current_time;
            printf("[DEBUG] FPS: %d\n", fps);
        }
        if (frames_since_last_render >= RENDER_FREQUENCY) { // Now 4 frames
            WaitTOF();
            int width_in_words = (SCREEN_WIDTH + 15) / 16; // 640 / 16 = 40 words
            int height = rastport->Layer->bounds.MaxY + 1; // Use actual height (e.g., 492)
            int bytes_per_row = offscreen_bitmap->BytesPerRow; // 80 bytes for 640 pixels
            printf("[DEBUG] Blitter setup: width=%d words, height=%d, depth=%d, bytesperrow=%d\n", 
                   width_in_words, height, screen->BitMap.Depth, bytes_per_row);

            // Calculate modulo
            int modulo = bytes_per_row - (width_in_words * 2); // 80 - (40 * 2) = 0

            // Blit each bitplane
            for (int plane = 0; plane < screen->BitMap.Depth; plane++) {
                if (plane < offscreen_bitmap->Depth) {
                    custom.bltcon0 = 0x09F0; // A into D, no shift
                    custom.bltcon1 = 0x0000; // No additional control
                    custom.bltafwm = 0xFFFF;  // First word mask
                    custom.bltalwm = 0xFFFF;  // Last word mask
                    custom.bltamod = modulo;  // Source modulo
                    custom.bltdmod = modulo;  // Destination modulo
                    custom.bltapt = (UBYTE *)offscreen_bitmap->Planes[plane]; // Source
                    custom.bltdpt = (UBYTE *)screen->BitMap.Planes[plane];    // Destination
                    custom.bltsize = ((height << 6) | width_in_words); // Height and width
                    while (custom.dmaconr & 0x4000); // Wait for Blitter
                    printf("[DEBUG] Blitted plane %d at %p to %p\n", plane, 
                           offscreen_bitmap->Planes[plane], screen->BitMap.Planes[plane]);
                }
            }
            frames_since_last_render = 0;
            printf("[DEBUG] Buffer swapped with Blitter\n");
        }
    }
}

// Window initialization function
void init_window() {
    // Match the screen size, accounting for potential borders
    int adjusted_width = screen->Width;
    int adjusted_height = screen->Height;
    window = OpenWindowTags(NULL,
        WA_Left, 0,
        WA_Top, 0,
        WA_Width, adjusted_width,
        WA_Height, adjusted_height,
        WA_Title, (ULONG)"Miggy Tower Defense",
        WA_Flags, WFLG_SIMPLE_REFRESH | WFLG_ACTIVATE | WFLG_NOCAREREFRESH | WFLG_CLOSEGADGET | WFLG_REPORTMOUSE,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE,
        WA_CustomScreen, (ULONG)screen,
        TAG_END);
    if (!window) {
        printf("[ERROR] Failed to open window.\n");
        cleanup();
        return;
    }
    rastport = window->RPort;
    printf("[DEBUG] Window opened, width: %d, height: %d, rastport max: (%d, %d), screen: (%d, %d)\n", 
           window->Width, window->Height, rastport->Layer->bounds.MaxX, rastport->Layer->bounds.MaxY, 
           SCREEN_WIDTH, SCREEN_HEIGHT);
}

int main() {
    // Reset player lives at the very beginning
    player_lives = 20;
    printf("[DEBUG] Initializing Amiga Tower Defense...\n");
    printf("[DEBUG] Player lives initialized to %d (display: %d)\n", player_lives);

    // Use a simple seed for random generator based on system ticks
    srand(*(volatile ULONG*)0xDFF006);
    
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
        SA_Interleaved, TRUE,
        SA_Width, SCREEN_WIDTH,
        SA_Height, SCREEN_HEIGHT,
        TAG_END);
    if (!screen) {
        printf("[ERROR] Failed to open screen, trying default resolution.\n");
        screen = OpenScreenTags(NULL,
            SA_Depth, 4,
            SA_Quiet, TRUE,
            SA_ShowTitle, FALSE,
            SA_Interleaved, TRUE,
            TAG_END);
        if (!screen) {
            printf("[ERROR] Failed to open screen with default settings.\n");
            cleanup();
            return 1;
        }
    }
    printf("[DEBUG] Screen opened, width: %d, height: %d\n", screen->Width, screen->Height);
    setup_sprite_colors();
    init_window();
    if (!window) {
        printf("[ERROR] Failed to open window.\n");
        cleanup();
        return 1;
    }
    rastport = window->RPort;
    last_time = clock(); // Initialize timer
    printf("[DEBUG] Rastport initialized, bounds: (%d, %d) to (%d, %d)\n", 
           rastport->Layer->bounds.MinX, rastport->Layer->bounds.MinY, 
           rastport->Layer->bounds.MaxX, rastport->Layer->bounds.MaxY);
    
    setup_colors();
    init_double_buffer();
    SetRast(rastport, BACKGROUND_COLOR);
    
    // Enable Copper and sprites
    custom.dmacon = 0x8000 | 0x0020; // Set master and sprite DMA

    player_lives = 20;
    printf("[DEBUG] Player lives force set to %d (display: %d) before game init\n", player_lives);
    init_game();
    
    printf("[DEBUG] Starting game loop with %d lives (display: %d)\n", player_lives);
    
    while (1) {
        handle_input();
        update_game();
        
        if (offscreen_bitmap) {
            clear_screen();
            draw_lives();
            draw_towers();
            draw_enemies();
            draw_bullets();
            swap_buffers();
        } else {
            SetRast(rastport, BACKGROUND_COLOR);
            draw_lives();
            SetAPen(rastport, 1);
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


