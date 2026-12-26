// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      next_wifi.c
//      Purpose :   The ESP8266 : its AT commands, over the network there is
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From Espressif's "ESP8266 AT Instruction Set", version 1.x's commands and answers. The network is the board's Ethernet,
//      or the PC's, so it is always joined to an access point called "Network", and joining another works whatever it is.
//      TCP only : there is no UDP, SSL, or server.
//

#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "next_module_local.h"
#include "next_devices.h"
#include "network_module.h"

#define LINKS           (5)
#define MOST_LINE       (256)
#define MOST_SEND       (2048)                                                      // In one AT+CIPSEND
#define MOST_READ       (1460)                                                      // In one +IPD
#define OUT             (8192)                                                      // Said, and not yet taken by the UART
#define ESCAPE_FRAMES   (15)                                                        // Quiet, after +++

typedef enum { NONE,OPENING,OPEN,CLOSING } STATE;

static struct {
    STATE state;
    int connection;                                                                 // The network's number
    NETREQUEST *request;                                                            // Opening it, or reading
    char host[128];
    int port;
} links[LINKS];

static uint8_t out[OUT];
static int outFirst = 0,outCount = 0;
static char line[MOST_LINE];
static int length = 0;
static bool echo = true,many = false,through = false,isThrough = false;
static int sending = -1,wanted = 0,sent = 0;                                        // The link that data is for, how much, and so far
static uint8_t data[MOST_SEND];
static int quiet = 0;                                                               // Frames since something was sent
static NETREQUEST *writing = NULL;

// *******************************************************************************************
//
//                                      What it says
//
// *******************************************************************************************

static void _SayBytes(const uint8_t *bytes,int count) {
    for (int i = 0;i < count && outCount < OUT;i++) out[(outFirst + outCount++) % OUT] = bytes[i];
}

static void _Say(const char *format,...) {
    char text[MOST_LINE + 64];
    va_list args;
    va_start(args,format);
    vsnprintf(text,sizeof(text),format,args);
    va_end(args);
    _SayBytes((const uint8_t *)text,strlen(text));
}

static void _SayLink(int n,const char *text) { if (many) _Say("%d,%s\r\n",n,text); else _Say("%s\r\n",text); }
static void _OK(void) { _Say("\r\nOK\r\n"); }
static void _Error(void) { _Say("\r\nERROR\r\n"); }

bool NXWiFiHasMore(void) { return outCount > 0; }

int NXWiFiTake(void) {
    if (outCount == 0) return -1;
    const int byte = out[outFirst];
    outFirst = (outFirst + 1) % OUT;outCount--;
    return byte;
}

// *******************************************************************************************
//
//                                      Connections
//
// *******************************************************************************************

static void _Close(int n) {
    if (links[n].request != NULL) NETForget(links[n].request);                      // (If it was opening, that closes it.)
    if (links[n].state == OPEN) { NETREQUEST *r = NETAsk(NET_CLOSE,links[n].connection,NULL,0);if (r != NULL) NETForget(r); }
    links[n].request = NULL;links[n].state = NONE;
    if (sending == n) { sending = -1;isThrough = false; }
}

void NXWiFiReset(void) {
    for (int i = 0;i < LINKS;i++) _Close(i);
    if (writing != NULL) NETForget(writing);
    writing = NULL;
    outCount = length = 0;echo = true;many = through = isThrough = false;sending = -1;
}

static bool _IsOpening(void) { for (int i = 0;i < LINKS;i++) if (links[i].state == OPENING) return true;return false; }

/**
 * @brief      Take the next of a command's arguments : a number, or text in quotes.
 *
 * @return     false if there isn't one.
 */
static bool _Argument(char **from,char *to,int size) {
    char *p = *from;
    int n = 0;
    if (p == NULL || *p == '\0') return false;
    if (*p == '"') {
        for (p++;*p != '\0' && *p != '"';p++) { if (*p == '\\' && p[1] != '\0') p++;if (n < size - 1) to[n++] = *p; }
        if (*p == '"') p++;
    } else while (*p != '\0' && *p != ',') { if (n < size - 1) to[n++] = *p;p++; }
    to[n] = '\0';
    *from = (*p == ',') ? p + 1 : p;
    return true;
}

static int _Link(char **arguments) {                                                // The one it is for, or -1
    char text[8];
    if (!many) return 0;
    if (!_Argument(arguments,text,sizeof(text)) || !isdigit((uint8_t)text[0]) || atoi(text) >= LINKS) return -1;
    return atoi(text);
}

static void _Start(char *arguments) {
    char kind[8],host[128],port[8],name[160];
    const int n = _Link(&arguments);
    if (n < 0 || !_Argument(&arguments,kind,sizeof(kind)) || !_Argument(&arguments,host,sizeof(host)) || !_Argument(&arguments,port,sizeof(port))) { _Error();return; }
    if (links[n].state != NONE) { _Say("ALREADY CONNECTED\r\n");_Error();return; }
    if (strcasecmp(kind,"TCP") != 0 || atoi(port) <= 0 || atoi(port) > 65535) { _Error();return; }
    if (NETGetState() != NET_READY) { _Say("no ip\r\n");_Error();return; }
    snprintf(name,sizeof(name),"tcp://%s:%d",host,atoi(port));
    links[n].request = NETAsk(NET_OPEN,0,name,strlen(name) + 1);
    if (links[n].request == NULL) { _Error();return; }
    snprintf(links[n].host,sizeof(links[n].host),"%s",host);links[n].port = atoi(port);
    links[n].state = OPENING;
}

static void _Send(char *arguments) {
    char text[8];
    if (arguments == NULL) {                                                        // Everything, until +++
        if (!through || many || links[0].state != OPEN) { _Error();return; }
        isThrough = true;sending = 0;sent = 0;quiet = 0;
        _Say("\r\nOK\r\n\r\n>");
        return;
    }
    const int n = _Link(&arguments);
    if (n < 0 || !_Argument(&arguments,text,sizeof(text)) || atoi(text) <= 0 || atoi(text) > MOST_SEND) { _Error();return; }
    if (links[n].state != OPEN) { _Say("link is not valid\r\n");_Error();return; }
    sending = n;wanted = atoi(text);sent = 0;
    _Say("\r\nOK\r\n> ");
}

static void _WriteOut(void) {
    if (sent > 0 && writing == NULL) { writing = NETAsk(NET_WRITE,links[sending].connection,data,sent);sent = 0; }
    if (writing == NULL && !isThrough) { sending = -1;_Say("\r\nSEND FAIL\r\n"); }     // (No memory)
}

// *******************************************************************************************
//
//                                        Commands
//
// *******************************************************************************************

static void _Addresses(char *unused) {
    _Say("+CIFSR:STAIP,\"%s\"\r\n+CIFSR:STAMAC,\"02:00:00:00:00:01\"\r\n",(NETGetState() == NET_READY && NETGetAddress()[0] != '\0') ? NETGetAddress() : "0.0.0.0");
    _OK();
}

static void _Status(char *unused) {
    bool any = false;
    for (int i = 0;i < LINKS;i++) any |= links[i].state == OPEN;
    _Say("STATUS:%d\r\n",any ? 3 : (NETGetState() == NET_READY) ? 2 : 5);
    for (int i = 0;i < LINKS;i++) if (links[i].state == OPEN) _Say("+CIPSTATUS:%d,\"TCP\",\"%s\",%d,%d,0\r\n",i,links[i].host,links[i].port,49152 + i);
    _OK();
}

static void _CloseLink(char *arguments) {
    const int n = _Link(&arguments);
    if (many && arguments != NULL && n < 0) {                                       // 5 is all of them
        for (int i = 0;i < LINKS;i++) if (links[i].state != NONE) { _Close(i);_SayLink(i,"CLOSED"); }
        _OK();
        return;
    }
    if (n < 0 || links[n].state == NONE) { _Error();return; }
    _Close(n);_SayLink(n,"CLOSED");_OK();
}

static void _Many(char *arguments) {
    if (arguments == NULL) { _Error();return; }
    for (int i = 0;i < LINKS;i++) if (links[i].state != NONE) { _Say("link is builded\r\n");_Error();return; }     // (Its own words)
    many = arguments[0] == '1';_OK();
}

static void _Through(char *arguments) { if (arguments == NULL || many) _Error(); else { through = arguments[0] == '1';_OK(); } }

static void _Join(char *arguments) {
    if (NETGetState() != NET_READY) { _Say("+CWJAP:3\r\n\r\nFAIL\r\n");return; }
    _Say("WIFI DISCONNECT\r\nWIFI CONNECTED\r\nWIFI GOT IP\r\n");_OK();
}

static void _List(char *unused) { if (NETGetState() == NET_READY) _Say("+CWLAP:(3,\"Network\",-40,\"02:00:00:00:00:02\",1)\r\n");_OK(); }
static void _Leave(char *unused) { _OK();_Say("WIFI DISCONNECT\r\n"); }

static void _Restart(char *unused) {
    NXWiFiReset();
    _OK();_Say("\r\nready\r\n");
    if (NETGetState() == NET_READY) _Say("WIFI CONNECTED\r\nWIFI GOT IP\r\n");
}

static void _Version(char *unused) { _Say("AT version:1.2.0.0(Jul  1 2016 20:04:45)\r\nSDK version:1.5.4.1(39cb9a32)\r\nUART and WiFi emulated\r\n");_OK(); }
static void _Fine(char *unused) { _OK(); }

static const struct {
    const char *name;                                                               // Without AT+, and _CUR and _DEF
    void (*set)(char *arguments);                                                   // As a command, or with = ; NULL if it can't be
    const char *is;                                                                 // What ? says, or NULL
} commands[] = {
    { "RST",_Restart,NULL },{ "GMR",_Version,NULL },
    { "CWMODE",_Fine,"+CWMODE:1" },{ "CWJAP",_Join,NULL },{ "CWLAP",_List,NULL },{ "CWQAP",_Leave,NULL },
    { "CIFSR",_Addresses,NULL },{ "CIPSTATUS",_Status,NULL },
    { "CIPSTART",_Start,NULL },{ "CIPSEND",_Send,NULL },{ "CIPCLOSE",_CloseLink,NULL },
    { "CIPMUX",_Many,NULL },{ "CIPMODE",_Through,NULL },
    { "UART",_Fine,"+UART:115200,8,1,0,0" },                                        // (The prescaler is what counts.)
    { "CWDHCP",_Fine,"+CWDHCP:3" },{ "CWAUTOCONN",_Fine,"+CWAUTOCONN:1" },{ "SLEEP",_Fine,"+SLEEP:0" },{ "CIPSTO",_Fine,"+CIPSTO:180" },
    { "CIPDINFO",_Fine,NULL },{ "CWLAPOPT",_Fine,NULL },{ "RFPOWER",_Fine,NULL },{ "CIPSSLSIZE",_Fine,NULL },{ "CIPDNS",_Fine,NULL }
};

static bool _Asks(const char *name) {                                               // Those whose answers change
    if (strcmp(name,"CWJAP") == 0) {
        if (NETGetState() == NET_READY) _Say("+CWJAP:\"Network\",\"02:00:00:00:00:02\",1,-40\r\n"); else _Say("No AP\r\n");
    }
    else if (strcmp(name,"CIPMUX") == 0) _Say("+CIPMUX:%d\r\n",many);
    else if (strcmp(name,"CIPMODE") == 0) _Say("+CIPMODE:%d\r\n",through);
    else return false;
    return true;
}

static void _Command(void) {
    if (_IsOpening() || writing != NULL) { _Say("busy p...\r\n");return; }
    if (strcasecmp(line,"AT") == 0) { _OK();return; }
    if (strcasecmp(line,"ATE0") == 0 || strcasecmp(line,"ATE1") == 0) { echo = line[3] == '1';_OK();return; }
    if (strncasecmp(line,"AT+",3) != 0) { _Error();return; }
    char name[16];
    int n = 0;
    char *p = line + 3;
    while (isalpha((uint8_t)*p) && n < (int)sizeof(name) - 1) name[n++] = toupper((uint8_t)*p++);
    name[n] = '\0';
    if (strncasecmp(p,"_CUR",4) == 0 || strncasecmp(p,"_DEF",4) == 0) p += 4;
    for (int i = 0;i < (int)(sizeof(commands) / sizeof(commands[0]));i++) {
        if (strcmp(name,commands[i].name) != 0) continue;
        if (*p == '?') {
            if (commands[i].is != NULL) _Say("%s\r\n",commands[i].is); else if (!_Asks(name)) break;
            _OK();return;
        }
        if (*p != '=' && *p != '\0') break;
        (*commands[i].set)((*p == '=') ? p + 1 : NULL);
        return;
    }
    _Error();
}

/**
 * @brief      A byte has been sent to it.
 */
void NXWiFiGive(uint8_t byte) {
    quiet = 0;
    if (sending >= 0) {
        if (writing != NULL && !isThrough) return;                                  // It isn't ready for more yet.
        if (sent < MOST_SEND) data[sent++] = byte;
        if (!isThrough && sent == wanted) { _Say("\r\nRecv %d bytes\r\n",sent);_WriteOut(); }
        return;
    }
    if (echo) _SayBytes(&byte,1);
    if (byte == '\n') {
        while (length > 0 && line[length - 1] == '\r') length--;
        line[length] = '\0';
        if (length > 0) _Command();
        length = 0;
    } else if (length < MOST_LINE - 1) line[length++] = byte;
}

// *******************************************************************************************
//
//                                       Each frame
//
// *******************************************************************************************

static void _UpdateLink(int n) {
    NETREQUEST *r = links[n].request;
    if (links[n].state == OPENING && NETIsDone(r)) {
        const int result = r->result;
        NETForget(r);links[n].request = NULL;
        if (result >= 0) { links[n].state = OPEN;links[n].connection = result;_SayLink(n,"CONNECT");_OK(); }
        else { links[n].state = NONE;if (result == NETERR_NOTFOUND) _Say("DNS Fail\r\n");_Error();_SayLink(n,"CLOSED"); }
    } else if (links[n].state == OPEN) {
        if (r != NULL && NETIsDone(r)) {
            const int count = r->result;
            links[n].request = NULL;
            if (count > 0) {
                if (many) _Say("\r\n+IPD,%d,%d:",n,count); else if (!isThrough) _Say("\r\n+IPD,%d:",count);
                _SayBytes(r->data,count);
            }
            NETForget(r);
            if (count < 0) { _Close(n);_SayLink(n,"CLOSED"); }
        } else if (r == NULL && outCount < OUT / 2 && (sending < 0 || isThrough)) links[n].request = NETAsk(NET_READ,links[n].connection,NULL,MOST_READ);
    }
}

void NXWiFiUpdate(void) {
    if (writing != NULL && NETIsDone(writing)) {
        const bool ok = writing->result >= 0;
        NETForget(writing);writing = NULL;
        if (!isThrough) { sending = -1;_Say(ok ? "\r\nSEND OK\r\n" : "\r\nSEND FAIL\r\n"); }
    }
    for (int i = 0;i < LINKS;i++) if (links[i].state != NONE) _UpdateLink(i);
    if (!isThrough) return;
    quiet++;
    if (sent == 3 && memcmp(data,"+++",3) == 0) { if (quiet >= ESCAPE_FRAMES) { isThrough = false;sending = -1;sent = 0; } }
    else _WriteOut();
}
