#include <stdio.h>
#include <stdlib.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/datatypes.h>
#include <datatypes/pictureclass.h>
#include <clib/alib_protos.h>  // ✅ Fix for DoMethod()

struct Screen *scr;
struct Window *win;
Object *dto = NULL;
struct BitMap *bm = NULL;
struct BitMapHeader *bmhd = NULL;

void cleanup() {
    if (dto) {
        DisposeDTObject(dto);
        dto = NULL;
    }
    if (win) {
        CloseWindow(win);
        win = NULL;
    }
    if (scr) {
        UnlockPubScreen(NULL, scr);
        scr = NULL;
    }
}

void load_and_display_image(const char *filename) {
    scr = LockPubScreen(NULL);
    if (!scr) {
        printf("ERROR: Failed to lock public screen.\n");
        return;
    }

    dto = NewDTObject((APTR)filename,
                      DTA_SourceType, DTST_FILE,
                      DTA_GroupID, GID_PICTURE,
                      PDTA_Screen, (ULONG)scr,  // ✅ FIX: Cast scr to ULONG
                      PDTA_Remap, TRUE,
                      PDTA_DestMode, PMODE_V43,  // ✅ Added for compatibility
                      TAG_DONE);

    if (!dto) {
        printf("ERROR: Failed to load image: %s\n", filename);
        cleanup();
        return;
    }

    // ✅ FIX: Corrected DoMethod call (no cast needed)
    DoMethod(dto, DTM_PROCLAYOUT, NULL, TRUE);

    if (!GetDTAttrs(dto, PDTA_BitMapHeader, (ULONG)&bmhd,
                          PDTA_DestBitMap, (ULONG)&bm,
                          TAG_DONE) || !bmhd || !bm) {
        printf("ERROR: Failed to retrieve image attributes.\n");
        cleanup();
        return;
    }

    win = OpenWindowTags(NULL,
                         WA_Title, (ULONG)filename,  // ✅ FIX: Cast filename to ULONG
                         WA_InnerWidth, bmhd->bmh_Width,
                         WA_InnerHeight, bmhd->bmh_Height,
                         WA_Flags, WFLG_CLOSEGADGET | WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_ACTIVATE | WFLG_NOCAREREFRESH,
                         WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_VANILLAKEY,
                         TAG_DONE);

    if (!win) {
        printf("ERROR: Failed to open window.\n");
        cleanup();
        return;
    }

    // ✅ Blit image to window
    BltBitMapRastPort(bm, 0, 0, win->RPort, 
                      win->BorderLeft, win->BorderTop, 
                      win->GZZWidth, win->GZZHeight, 
                      ABC | ABNC);

    // ✅ Window event loop
    BOOL running = TRUE;
    while (running) {
        struct IntuiMessage *msg;
        Wait(1L << win->UserPort->mp_SigBit);
        while ((msg = (struct IntuiMessage *)GetMsg(win->UserPort))) {
            if (msg->Class == IDCMP_CLOSEWINDOW) running = FALSE;
            ReplyMsg((struct Message *)msg);
        }
    }

    cleanup();
}

#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>

int main() {
    struct RDArgs *rdargs;
    char *filename = NULL;

    rdargs = ReadArgs("FILE/A", (LONG *)&filename, NULL);
    if (!rdargs) {
        printf("Usage: testimage <image.iff>\n");
        return 1;
    }

    printf("Loading file: %s\n", filename);  // Debugging output

    load_and_display_image(filename);

    FreeArgs(rdargs);
    return 0;
}

