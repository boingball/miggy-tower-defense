#include <exec/types.h>
#include <exec/exec.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <stdio.h>

#define RAWKEY_F10 0x09

struct Screen *screen = NULL;
struct Window *window = NULL;

void openScreen() {
    struct NewScreen ns = {
        .LeftEdge = 0,
        .TopEdge = 0,
        .Width = 320,
        .Height = 256,
        .Depth = 3, // 8 colours
        .DetailPen = 0,
        .BlockPen = 1,
        .ViewModes = HIRES,
        .Type = CUSTOMSCREEN,
        .Font = NULL,
        .DefaultTitle = (UBYTE *)"TD Engine Test",
        .Gadgets = NULL,
        .CustomBitMap = NULL
    };

    screen = OpenScreen(&ns);
}

void openWindow() {
    struct NewWindow nw = {
        .LeftEdge = 0,
        .TopEdge = 0,
        .Width = 320,
        .Height = 256,
        .DetailPen = 0,
        .BlockPen = 1,
        .IDCMPFlags = IDCMP_RAWKEY,
        .Flags = BORDERLESS | BACKDROP | ACTIVATE | SMART_REFRESH,
        .FirstGadget = NULL,
        .CheckMark = NULL,
        .Title = NULL,
        .Screen = screen,
        .BitMap = NULL,
        .MinWidth = 320,
        .MinHeight = 256,
        .MaxWidth = 320,
        .MaxHeight = 256,
        .Type = CUSTOMSCREEN
    };

    window = OpenWindow(&nw);
}

void waitForF10() {
    if (!window) return;

    struct IntuiMessage *msg;
    BOOL running = TRUE;

    while (running) {
        Wait(1L << window->UserPort->mp_SigBit);

        while ((msg = (struct IntuiMessage *)GetMsg(window->UserPort))) {
            if (msg->Class == IDCMP_RAWKEY) {
                if (msg->Code == RAWKEY_F10) {
                    running = FALSE;
                }
            }
            ReplyMsg((struct Message *)msg);
        }
    }
}

void closeDown() {
    if (window) CloseWindow(window);
    if (screen) CloseScreen(screen);
}

int main() {
    openScreen();
    openWindow();

    if (!screen || !window) {
        printf("Failed to open screen or window\n");
        closeDown();
        return 1;
    }

    waitForF10();
    closeDown();

    return 0;
}
