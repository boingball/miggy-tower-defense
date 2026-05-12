#include <stdio.h>
#include <stdlib.h>
#include <graphics/gfx.h>
#include <intuition/intuition.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <graphics/gels.h>

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240
#define SPRITE_HEIGHT 16

// Global variables
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Screen *screen;
struct Window *window;
struct RastPort *rastport;
struct VSprite *sprite1 = NULL;
struct VSprite *sprite2 = NULL;
struct GelsInfo *gels_info = NULL;
struct View *view = NULL;
struct ViewPort *viewport = NULL;

// Sprite image data (allocated dynamically in Chip RAM)
WORD *sprite1_data = NULL;
WORD *sprite2_data = NULL;

WORD sprite1_colors[] = {0x0000, 0x0F00, 0x0000}; // Transparent, Green, Transparent
WORD sprite2_colors[] = {0x0000, 0xF000, 0x0000}; // Transparent, Red, Transparent

void cleanup() {
    if (sprite1) {
        RemVSprite(sprite1);
        FreeMem(sprite1, sizeof(struct VSprite));
        sprite1 = NULL;
        printf("[DEBUG] Freed sprite 1\n");
    }
    if (sprite2) {
        RemVSprite(sprite2);
        FreeMem(sprite2, sizeof(struct VSprite));
        sprite2 = NULL;
        printf("[DEBUG] Freed sprite 2\n");
    }
    if (gels_info) {
        FreeMem(gels_info, sizeof(struct GelsInfo));
        gels_info = NULL;
    }
    if (sprite1_data) {
        FreeMem(sprite1_data, 2 * SPRITE_HEIGHT * sizeof(WORD));
        sprite1_data = NULL;
    }
    if (sprite2_data) {
        FreeMem(sprite2_data, 2 * SPRITE_HEIGHT * sizeof(WORD));
        sprite2_data = NULL;
    }
    if (window) {
        CloseWindow(window);
        window = NULL;
    }
    if (screen) {
        CloseScreen(screen);
        screen = NULL;
    }
    if (view) {
        FreeMem(view, sizeof(struct View));
        view = NULL;
    }
    if (IntuitionBase) {
        CloseLibrary((struct Library *)IntuitionBase);
        IntuitionBase = NULL;
    }
    if (GfxBase) {
        CloseLibrary((struct Library *)GfxBase);
        GfxBase = NULL;
    }
    printf("[DEBUG] Cleanup completed\n");
}

void setup_gels(struct RastPort *rp) {
    if (!rp) {
        printf("[ERROR] RastPort is NULL in setup_gels\n");
        cleanup();
        exit(1);
    }

    gels_info = (struct GelsInfo *)AllocMem(sizeof(struct GelsInfo), MEMF_CLEAR | MEMF_PUBLIC);
    if (!gels_info) {
        printf("[ERROR] Failed to allocate GelsInfo\n");
        cleanup();
        exit(1);
    }
    gels_info->sprRsrvd = 0x01; // Reserve sprite 0 for Intuition pointer
    gels_info->leftmost = 0;
    gels_info->rightmost = SCREEN_WIDTH - 1;
    gels_info->topmost = 0;
    gels_info->bottommost = SCREEN_HEIGHT - 1;
    rp->GelsInfo = gels_info;
    printf("[DEBUG] GelsInfo initialized, sprRsrvd=0x%02x\n", gels_info->sprRsrvd);
}

void init_sprite_data() {
    // Allocate and initialize sprite1_data in Chip RAM
    sprite1_data = (WORD *)AllocMem(2 * SPRITE_HEIGHT * sizeof(WORD), MEMF_CHIP | MEMF_CLEAR);
    if (!sprite1_data) {
        printf("[ERROR] Failed to allocate sprite1_data\n");
        cleanup();
        exit(1);
    }
    for (int i = 0; i < 2 * SPRITE_HEIGHT; i += 2) {
        sprite1_data[i] = 0xFFFF;     // Color 1 (green)
        sprite1_data[i + 1] = 0x0000; // Transparent
    }

    // Allocate and initialize sprite2_data in Chip RAM
    sprite2_data = (WORD *)AllocMem(2 * SPRITE_HEIGHT * sizeof(WORD), MEMF_CHIP | MEMF_CLEAR);
    if (!sprite2_data) {
        printf("[ERROR] Failed to allocate sprite2_data\n");
        cleanup();
        exit(1);
    }
    for (int i = 0; i < 2 * SPRITE_HEIGHT; i += 2) {
        sprite2_data[i] = 0xFFFF;     // Color 1 (red)
        sprite2_data[i + 1] = 0x0000; // Transparent
    }
    printf("[DEBUG] Sprite data initialized in Chip RAM\n");
}

void init_sprites() {
    init_sprite_data();

    // Sprite 1: Green
    sprite1 = (struct VSprite *)AllocMem(sizeof(struct VSprite), MEMF_CLEAR | MEMF_PUBLIC);
    if (!sprite1) {
        printf("[ERROR] Failed to allocate sprite 1\n");
        cleanup();
        exit(1);
    }
    sprite1->NextVSprite = NULL;
    sprite1->PrevVSprite = NULL;
    sprite1->DrawPath = NULL;
    sprite1->ClearPath = NULL;
    sprite1->OldY = 0;
    sprite1->OldX = 0;
    sprite1->Flags = VSPRITE;
    sprite1->Y = 0;
    sprite1->X = 0;
    sprite1->Height = SPRITE_HEIGHT;
    sprite1->Width = 1;
    sprite1->Depth = 2;
    sprite1->MeMask = 0;
    sprite1->HitMask = 0;
    sprite1->BorderLine = 0;
    sprite1->CollMask = 0;
    sprite1->ImageData = sprite1_data;
    sprite1->SprColors = sprite1_colors;
    sprite1->VSBob = NULL;
    sprite1->PlanePick = 0x3;
    sprite1->PlaneOnOff = 0;
    AddVSprite(sprite1, rastport);
    printf("[DEBUG] Initialized sprite 1 at (%d, %d)\n", sprite1->X, sprite1->Y);

    // Sprite 2: Red
    sprite2 = (struct VSprite *)AllocMem(sizeof(struct VSprite), MEMF_CLEAR | MEMF_PUBLIC);
    if (!sprite2) {
        printf("[ERROR] Failed to allocate sprite 2\n");
        cleanup();
        exit(1);
    }
    sprite2->NextVSprite = NULL;
    sprite2->PrevVSprite = NULL;
    sprite2->DrawPath = NULL;
    sprite2->ClearPath = NULL;
    sprite2->OldY = 0;
    sprite2->OldX = 0;
    sprite2->Flags = VSPRITE;
    sprite2->Y = 50;
    sprite2->X = 50;
    sprite2->Height = SPRITE_HEIGHT;
    sprite2->Width = 1;
    sprite2->Depth = 2;
    sprite2->MeMask = 0;
    sprite2->HitMask = 0;
    sprite2->BorderLine = 0;
    sprite2->CollMask = 0;
    sprite2->ImageData = sprite2_data;
    sprite2->SprColors = sprite2_colors;
    sprite2->VSBob = NULL;
    sprite2->PlanePick = 0x3;
    sprite2->PlaneOnOff = 0;
    AddVSprite(sprite2, rastport);
    printf("[DEBUG] Initialized sprite 2 at (%d, %d)\n", sprite2->X, sprite2->Y);
}

void animate_sprites() {
    static int frame = 0;
    frame++;

    // Move sprite 1 right
    sprite1->X = (frame * 2) % SCREEN_WIDTH;
    SortGList(rastport);
    printf("[DEBUG] Moved sprite 1 to (%d, %d)\n", sprite1->X, sprite1->Y);

    // Move sprite 2 down
    sprite2->Y = (frame * 2) % (SCREEN_HEIGHT - SPRITE_HEIGHT);
    SortGList(rastport);
    printf("[DEBUG] Moved sprite 2 to (%d, %d)\n", sprite2->X, sprite2->Y);

    // Fallback: Draw sprites as software pixels for debugging
    SetAPen(rastport, 2); // Green
    for (int y = 0; y < SPRITE_HEIGHT; y++) {
        WritePixel(rastport, sprite1->X, sprite1->Y + y);
    }
    SetAPen(rastport, 1); // Red
    for (int y = 0; y < SPRITE_HEIGHT; y++) {
        WritePixel(rastport, sprite2->X, sprite2->Y + y);
    }

    DrawGList(rastport, viewport);
    MakeVPort(view, viewport);
    MrgCop(view);
    LoadView(view);
    WaitTOF();
}

void init_window() {
    window = OpenWindowTags(NULL,
        WA_Left, 0,
        WA_Top, 0,
        WA_Width, SCREEN_WIDTH,
        WA_Height, SCREEN_HEIGHT,
        WA_Title, (ULONG)"Simple Sprite Demo",
        WA_Flags, WFLG_SIMPLE_REFRESH | WFLG_ACTIVATE | WFLG_CLOSEGADGET,
        WA_IDCMP, IDCMP_CLOSEWINDOW,
        WA_CustomScreen, (ULONG)screen,
        TAG_END);
    if (!window) {
        printf("[ERROR] Failed to open window\n");
        cleanup();
        exit(1);
    }
    rastport = window->RPort;
    printf("[DEBUG] Window opened, rastport bounds: (%d, %d) to (%d, %d)\n",
           rastport->Layer->bounds.MinX, rastport->Layer->bounds.MinY,
           rastport->Layer->bounds.MaxX, rastport->Layer->bounds.MaxY);
}

int main() {
    printf("[DEBUG] Starting Simple Sprite Demo...\n");

    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 37);
    if (!IntuitionBase) {
        printf("[ERROR] Failed to open intuition.library\n");
        return 1;
    }
    printf("[DEBUG] intuition.library opened\n");

    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 37);
    if (!GfxBase) {
        printf("[ERROR] Failed to open graphics.library\n");
        CloseLibrary((struct Library *)IntuitionBase);
        return 1;
    }
    printf("[DEBUG] graphics.library opened\n");

    screen = OpenScreenTags(NULL,
        SA_DisplayID, LORES_KEY,
        SA_Depth, 3, // 3-bitplanes = 8 colors
        SA_Width, SCREEN_WIDTH,
        SA_Height, SCREEN_HEIGHT,
        SA_Quiet, TRUE,
        SA_ShowTitle, FALSE,
        TAG_END);
    if (!screen) {
        printf("[ERROR] Failed to open screen\n");
        cleanup();
        return 1;
    }
    printf("[DEBUG] Screen opened: %dx%d, depth %d\n", screen->Width, screen->Height, screen->BitMap.Depth);

    // Initialize the View and ViewPort
    view = (struct View *)AllocMem(sizeof(struct View), MEMF_CLEAR | MEMF_PUBLIC);
    if (!view) {
        printf("[ERROR] Failed to allocate View\n");
        cleanup();
        return 1;
    }
    InitVPort(view);
    viewport = &screen->ViewPort;
    view->ViewPort = viewport;
    MakeVPort(view, viewport);
    MrgCop(view);
    LoadView(view);

    init_window();
    setup_gels(rastport);
    init_sprites();

    printf("[DEBUG] Entering main loop\n");
    while (1) {
        struct IntuiMessage *msg;
        while ((msg = (struct IntuiMessage *)GetMsg(window->UserPort))) {
            if (msg->Class == IDCMP_CLOSEWINDOW) {
                cleanup();
                exit(0);
            }
            ReplyMsg((struct Message *)msg);
        }

        animate_sprites();
    }

    cleanup();
    return 0;
}