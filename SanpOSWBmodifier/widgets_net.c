/* widgets_net.c - fetches the forecast for the Weather widget (wttr.in over plain HTTP, the same source as SanpOS Weather)
   and writes it to ENVARC:SanpOS/Weather.cache. Runs in its own short-lived process. Compiled with -DWG_NO_NET if the socket headers are missing. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/datetime.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#include "wbmod.h"

#ifdef WG_NO_NET
int Wg_FetchWeather(const char *loc) { (void)loc; return 0; }
#else
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/in.h>
#include <proto/socket.h>

struct Library *SocketBase;
#define NETBUF (160 * 1024)

static void UrlEnc(const char *s, char *o, int max)
{
    int n = 0;
    for (; *s && n < max - 4; s++)
    {
        unsigned char c = (unsigned char)*s;
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.') o[n++] = (char)c;
        else if (c == ' ') o[n++] = '+';
        else n += snprintf(o + n, max - n, "%%%02X", c);
    }
    o[n] = 0;
}

int Wg_FetchWeather(const char *loc)
{
    char enc[240], path[300], req[400], stamp[40], d[16], t[16];
    char *buf, *body; int total = 0, n, ok = 0;
    struct hostent *he; struct sockaddr_in sa; long s; struct timeval tv;
    struct DateStamp ds; struct DateTime dt; BPTR f, l;

    SocketBase = OpenLibrary((CONST_STRPTR)"bsdsocket.library", 3);
    if (!SocketBase) return 0;
    buf = (char *)AllocVec(NETBUF, MEMF_ANY);
    if (!buf) { CloseLibrary(SocketBase); SocketBase = NULL; return 0; }

    UrlEnc(loc ? loc : "", enc, sizeof enc);
    snprintf(path, sizeof path, "/%s?format=j1", enc);
    he = gethostbyname((char *)"wttr.in");
    if (he)
    {
        s = socket(AF_INET, SOCK_STREAM, 0);
        if (s >= 0)
        {
            tv.tv_sec = 8; tv.tv_usec = 0;
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&tv, sizeof tv);
            setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (char *)&tv, sizeof tv);
            memset(&sa, 0, sizeof sa); sa.sin_family = AF_INET; sa.sin_port = htons(80); memcpy(&sa.sin_addr, he->h_addr, he->h_length);
            if (connect(s, (struct sockaddr *)&sa, sizeof sa) >= 0)
            {
                snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: wttr.in\r\nUser-Agent: curl/8.4.0\r\nAccept: */*\r\nConnection: close\r\n\r\n", path);
                send(s, req, (long)strlen(req), 0);
                while (total < NETBUF - 1 && (n = (int)recv(s, buf + total, NETBUF - 1 - total, 0)) > 0) total += n;
            }
            CloseSocket(s);
        }
    }
    buf[total] = 0;
    if (total > 16 && !strncmp(buf, "HTTP/", 5) && strstr(buf, " 200 ") && strstr(buf, " 200 ") < buf + 16 && (body = strstr(buf, "\r\n\r\n")) != NULL)
    {
        body += 4;
        if (strstr(body, "current_condition"))
        {
            DateStamp(&ds); dt.dat_Stamp = ds; dt.dat_Format = FORMAT_DOS; dt.dat_Flags = 0; dt.dat_StrDay = NULL; dt.dat_StrDate = (STRPTR)d; dt.dat_StrTime = (STRPTR)t;
            d[0] = t[0] = 0; DateToStr(&dt);
            snprintf(stamp, sizeof stamp, "%s %.5s", d, t);
            l = CreateDir((CONST_STRPTR)"ENVARC:SanpOS"); if (l) UnLock(l);
            f = Open((CONST_STRPTR)"ENVARC:SanpOS/Weather.cache", MODE_NEWFILE);
            if (f) { FPrintf(f, (CONST_STRPTR)"#%s\n", (IPTR)stamp); Write(f, body, (LONG)strlen(body)); Close(f); ok = 1; }
        }
    }
    FreeVec(buf);
    CloseLibrary(SocketBase); SocketBase = NULL;
    return ok;
}
#endif
