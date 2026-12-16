#include <exec/types.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include "wbmod.h"

BOOL WbTimer_Open(struct WbTimer *t, ULONG secs)
{
    t->port = CreateMsgPort(); t->req = NULL; t->mask = 0;
    if (!t->port) return FALSE;
    t->req = (struct timerequest *)CreateIORequest(t->port, sizeof(struct timerequest));
    if (!t->req || OpenDevice((STRPTR)"timer.device", UNIT_VBLANK, (struct IORequest *)t->req, 0) != 0)
    {
        if (t->req) DeleteIORequest((struct IORequest *)t->req);
        t->req = NULL; DeleteMsgPort(t->port); t->port = NULL;
        return FALSE;
    }
    t->req->tr_node.io_Command = TR_ADDREQUEST;
    t->req->tr_time.tv_secs = secs; t->req->tr_time.tv_micro = 0;
    SendIO((struct IORequest *)t->req);
    t->mask = 1UL << t->port->mp_SigBit;
    return TRUE;
}

BOOL WbTimer_Fired(struct WbTimer *t, ULONG secs)
{
    BOOL f = FALSE;
    if (!t->port) return FALSE;
    while (GetMsg(t->port)) f = TRUE;
    if (f) { t->req->tr_time.tv_secs = secs; t->req->tr_time.tv_micro = 0; SendIO((struct IORequest *)t->req); }
    return f;
}

void WbTimer_Close(struct WbTimer *t)
{
    if (t->req) { AbortIO((struct IORequest *)t->req); WaitIO((struct IORequest *)t->req); CloseDevice((struct IORequest *)t->req); DeleteIORequest((struct IORequest *)t->req); }
    if (t->port) DeleteMsgPort(t->port);
    t->req = NULL; t->port = NULL; t->mask = 0;
}

LONG WbRun(const char *cmd, const char *outfile)
{
    char b[512];
    snprintf(b, sizeof(b), "%s >%s 2>%s", cmd, outfile, outfile);
    return SystemTags((STRPTR)b, TAG_DONE);
}
