#include <exec/types.h>
#include <exec/memory.h>
#include <exec/interrupts.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <graphics/gfxbase.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/input.h>
#include <proto/intuition.h>
#include <proto/dos.h> // For debug output
#include <string.h>    // For strlen

#define MY_CUSTOM ((struct Custom *)0xDFF000) // Renamed to avoid conflict
extern struct GfxBase *GfxBase;

#define RAWKEY_F10 0x59 // Correct raw key code for F10 on Amiga
#define WIDTH 320
#define HEIGHT 256
#define DEPTH 3

#define SPR0PTH (*(volatile UWORD *)0xDFF120)
#define SPR0PTL (*(volatile UWORD *)0xDFF122)
#define SPR0POS (*(volatile UWORD *)0xDFF140)
#define SPR0CTL (*(volatile UWORD *)0xDFF142)
#define COLOR17 (*(volatile UWORD *)0xDFF146)
#define COLOR18 (*(volatile UWORD *)0xDFF148)
#define COLOR19 (*(volatile UWORD *)0xDFF14A)
#define DMACON (*(volatile UWORD *)0xDFF096)

// Simplified sprite data (8x8 square)
UWORD __chip sprite_data[] = {
    0x0000, 0x0000, // Control words (set dynamically)
    0b00111100, 0b00111100, // 8x8 square
    0b00111100, 0b00111100,
    0b00111100, 0b00111100,
    0b00111100, 0b00111100,
    0b00111100, 0b00111100,
    0b00111100, 0b00111100,
    0b00111100, 0b00111100,
    0b00111100, 0b00111100,
    0x0000, 0x0000 // End of sprite
};

// Debug output function
void debug(const char *msg) {
    struct Library *DOSBase = OpenLibrary("dos.library", 0);
    if (DOSBase) {
        BPTR output = Open("CON:0/0/640/200/Debug", MODE_NEWFILE);
        if (output) {
            Write(output, (APTR)msg, strlen(msg));
            Write(output, "\n", 1);
            Close(output);
        }
        CloseLibrary(DOSBase);
    }
}

void waitTOF() {
    WaitTOF();
}

// Input handler for reading raw keys
struct IOStdReq *inputIO = NULL;
struct MsgPort *inputMP = NULL;
struct Interrupt *inputHandler = NULL;
struct Library *MyInputBase = NULL; // Renamed to avoid conflict
volatile BOOL f10Pressed = FALSE;

__interrupt void InputHandler(struct InputEvent *event, APTR data) {
    struct InputEvent *ie = event;
    while (ie) {
        if (ie->ie_Class == IECLASS_RAWKEY) {
            if (ie->ie_Code == RAWKEY_F10) {
                f10Pressed = TRUE;
            }
        }
        ie = ie->ie_NextEvent;
    }
}

BOOL setupInputHandler() {
    debug("Setting up input handler...");
    MyInputBase = OpenLibrary("input.device", 0);
    if (!MyInputBase) {
        debug("Failed to open input.device");
        return FALSE;
    }

    inputMP = CreateMsgPort();
    if (!inputMP) {
        debug("Failed to create message port");
        CloseLibrary(MyInputBase);
        return FALSE;
    }

    inputIO = (struct IOStdReq *)CreateIORequest(inputMP, sizeof(struct IOStdReq));
    if (!inputIO) {
        debug("Failed to create IO request");
        DeleteMsgPort(inputMP);
        CloseLibrary(MyInputBase);
        return FALSE;
    }

    if (OpenDevice("input.device", 0, (struct IORequest *)inputIO, 0) != 0) {
        debug("Failed to open input.device");
        DeleteIORequest((struct IORequest *)inputIO);
        DeleteMsgPort(inputMP);
        CloseLibrary(MyInputBase);
        return FALSE;
    }

    inputHandler = AllocMem(sizeof(struct Interrupt), MEMF_PUBLIC | MEMF_CLEAR);
    if (!inputHandler) {
        debug("Failed to allocate input handler");
        CloseDevice((struct IORequest *)inputIO);
        DeleteIORequest((struct IORequest *)inputIO);
        DeleteMsgPort(inputMP);
        CloseLibrary(MyInputBase);
        return FALSE;
    }

    inputHandler->is_Node.ln_Type = NT_INTERRUPT;
    inputHandler->is_Node.ln_Pri = 50;
    inputHandler->is_Node.ln_Name = "InputHandler";
    inputHandler->is_Data = NULL;
    inputHandler->is_Code = (APTR)InputHandler;

    inputIO->io_Command = IND_ADDHANDLER;
    inputIO->io_Data = (APTR)inputHandler;
    DoIO((struct IORequest *)inputIO);

    debug("Input handler set up successfully");
    return TRUE;
}

void cleanupInputHandler() {
    debug("Cleaning up input handler...");
    if (inputIO) {
        inputIO->io_Command = IND_REMHANDLER;
        inputIO->io_Data = (APTR)inputHandler;
        DoIO((struct IORequest *)inputIO);

        CloseDevice((struct IORequest *)inputIO);
        DeleteIORequest((struct IORequest *)inputIO);
    }
    if (inputMP) DeleteMsgPort(inputMP);
    if (inputHandler) FreeMem(inputHandler, sizeof(struct Interrupt));
    if (MyInputBase) CloseLibrary(MyInputBase);
}

BOOL checkF10Pressed() {
    if (f10Pressed) {
        f10Pressed = FALSE; // Reset the flag
        return TRUE;
    }
    return FALSE;
}

// Modified function to fill bitplanes with a color gradient
void fillBitplane(PLANEPTR plane, ULONG width, ULONG height, int planeNum) {
    ULONG bytesPerRow = width / 8;
    for (ULONG row = 0; row < height; row++) {
        PLANEPTR rowPtr = plane + (row * bytesPerRow);
        for (ULONG col = 0; col < bytesPerRow; col++) {
            if (planeNum == 0 && row > height / 2) {
                rowPtr[col] = 0xFF;
            } else if (planeNum == 1 && row > height / 3 && row < 2 * height / 3) {
                rowPtr[col] = 0xFF;
            } else if (planeNum == 2 && row < height / 3) {
                rowPtr[col] = 0xFF;
            } else {
                rowPtr[col] = 0x00;
            }
        }
    }
}

int main() {
    debug("Starting program...");

    // Set up input handler for F10
    if (!setupInputHandler()) {
        debug("Failed to set up input handler");
        return 1;
    }

    // Open a screen using Intuition
    debug("Opening screen...");
    struct Screen *screen = OpenScreenTags(NULL,
        SA_Width, WIDTH,
        SA_Height, HEIGHT,
        SA_Depth, DEPTH,
        SA_DisplayID, LORES_KEY,
        SA_ShowTitle, FALSE,
        SA_Quiet, TRUE,
        TAG_DONE);
    if (!screen) {
        debug("Failed to open screen");
        cleanupInputHandler();
        return 1;
    }

    // Fill the bitplanes with the gradient
    debug("Filling bitplanes...");
    struct BitMap *bm = &screen->BitMap;
    for (int i = 0; i < DEPTH; i++) {
        fillBitplane(bm->Planes[i], WIDTH, HEIGHT, i);
    }

    // Set palette
    debug("Setting palette...");
    SetRGB4(&screen->ViewPort, 0, 0, 0, 0);   // Black background
    SetRGB4(&screen->ViewPort, 1, 15, 0, 0);  // Red
    SetRGB4(&screen->ViewPort, 2, 0, 15, 0);  // Green
    SetRGB4(&screen->ViewPort, 3, 0, 0, 15);  // Blue
    SetRGB4(&screen->ViewPort, 4, 15, 15, 0); // Yellow
    SetRGB4(&screen->ViewPort, 5, 0, 15, 15); // Cyan
    SetRGB4(&screen->ViewPort, 6, 15, 0, 15); // Magenta
    SetRGB4(&screen->ViewPort, 7, 15, 15, 15); // White

    // Enable DMA for sprites
    debug("Enabling sprite DMA...");
    MY_CUSTOM->dmacon = DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER | DMAF_SPRITE;

    // Set sprite colors
    debug("Setting sprite colors...");
    MY_CUSTOM->color[17] = 0xFFF; // White (max brightness)
    MY_CUSTOM->color[18] = 0xF00; // Red
    MY_CUSTOM->color[19] = 0x0F0; // Green

    // Set sprite pointer
    debug("Setting sprite pointer...");
    MY_CUSTOM->sprpt[0] = (UWORD *)(((ULONG)sprite_data >> 16) & 0xFFFF);
    MY_CUSTOM->sprpt[0] = (UWORD *)((ULONG)sprite_data & 0xFFFF);

    // Sprite movement
    debug("Starting main loop...");
    WORD x = 0, y = HEIGHT / 2 - 4; // Start in the middle of the screen (8x8 sprite)
    BOOL running = TRUE;
    ULONG frameCount = 0;

    while (running) {
        // Amiga sprite positioning
        UBYTE hstart = (x >> 1) + 0x81; // Horizontal start (0x81 is the left edge in low-res NTSC)
        UBYTE vstart = y + 0x2C;        // Vertical start (0x2C is the top edge in NTSC)
        UBYTE vstop = vstart + 8;       // Sprite height is 8 lines

        // Set the control words in the sprite data
        sprite_data[0] = (vstart << 8) | (hstart >> 1);
        sprite_data[1] = (vstop << 8) | ((hstart & 1) << 2);

        waitTOF();
        x++;
        if (x > WIDTH - 8) x = 0; // Reset to left (sprite width is 8 pixels)

        frameCount++;
        if (frameCount > 500) { // Exit after 500 frames (~10 seconds at 50 fps)
            debug("Exiting due to timeout");
            running = FALSE;
        }

        if (checkF10Pressed()) {
            debug("Exiting due to F10 press");
            running = FALSE;
        }
    }

    // Cleanup
    debug("Cleaning up...");
    MY_CUSTOM->dmacon = DMAF_ALL; // Disable all DMA
    if (screen) CloseScreen(screen);
    cleanupInputHandler();

    debug("Program ended");
    return 0;
}