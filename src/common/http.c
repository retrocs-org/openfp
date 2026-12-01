/* SPDX-License-Identifier: MIT */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200112L
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "common/http.h"
#include "common/net.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/time.h>
#include <unistd.h>
#include <pthread.h>
#endif

void http_form(char *body, size_t cap, const char *key, const char *value)
{
    size_t n = strlen(body);
    const char *hex = "0123456789ABCDEF";
    if (n && n + 1 < cap) body[n++] = '&';
    for (; *key && n + 1 < cap; key++) body[n++] = *key;
    if (n + 1 < cap) body[n++] = '=';
    for (; value && *value && n + 4 < cap; value++) {
        unsigned char ch = (unsigned char)*value;
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.')
            body[n++] = (char)ch;
        else { body[n++] = '%'; body[n++] = hex[ch >> 4]; body[n++] = hex[ch & 15]; }
    }
    body[n] = 0;
}

int http_form_grow(char **body, size_t *cap, const char *key, const char *value)
{
    size_t need = (*body ? strlen(*body) : 0) + strlen(key) + 3 * (value ? strlen(value) : 0) + 4;
    if (need > *cap) {
        size_t nc = need * 2 + 1024;
        char *nb = (char *)realloc(*body, nc);
        if (!nb) return -1;
        if (!*body) nb[0] = 0;
        *body = nb;
        *cap = nc;
    }
    http_form(*body, *cap, key, value);
    return 0;
}

static void closesock(int s)
{
#ifdef _WIN32
    closesocket((SOCKET)s);
#else
    close(s);
#endif
}

/* A peer that closes mid-request must not kill the process with SIGPIPE (the dedicated server
 * included): MSG_NOSIGNAL where there is one, SO_NOSIGPIPE on the socket where that's the way (macOS). */
#ifdef MSG_NOSIGNAL
#define OFP_SEND_FLAGS MSG_NOSIGNAL
#else
#define OFP_SEND_FLAGS 0
#endif

typedef struct { void (*idle)(void *); void *idle_ctx; HttpCancel cancel; void *cancel_ctx; const char *type; } HttpControl;
static int cancelled(const HttpControl *c) { return c->cancel && c->cancel(c->cancel_ctx); }
#ifndef OFP_HAVE_CURL
void http_ipv4_first(int on) { (void)on; }
#endif


/* wait for the socket, in short slices, giving the caller its idle time */
static int wait_sock(int s, int for_write, int timeout_ms, uint32_t start, const HttpControl *c)
{
    for (;;) {
        fd_set f;
        struct timeval tv;
        int left = timeout_ms - (int)(net_ms() - start), r;
        if (left <= 0 || cancelled(c)) return 0;
        FD_ZERO(&f); FD_SET((unsigned)s, &f);
        tv.tv_sec = 0; tv.tv_usec = (left < 5 ? left : 5) * 1000;
        r = select(s + 1, for_write ? NULL : &f, for_write ? &f : NULL, NULL, &tv);
        if (r > 0) return 1;
        if (r < 0) return 0;
        if (c->idle) c->idle(c->idle_ctx);
    }
}

int http_request(const char *url, const char *body, char *out, size_t cap, int timeout_ms)
{
    return http_request_idle(url, body, out, cap, timeout_ms, NULL, NULL);
}

#ifndef _WIN32
/* System DNS may block longer than an HTTP deadline. A detached, bounded
 * resolver owns its own data; cancellation never waits for getaddrinfo. */
typedef struct { pthread_mutex_t mutex;char host[256],port[8];int done,abandoned,code;struct addrinfo *result; } Resolver;
static pthread_mutex_t resolver_mutex=PTHREAD_MUTEX_INITIALIZER;
static int resolver_count;
static void resolver_free(Resolver *q) {
    if(q->result)freeaddrinfo(q->result);
    pthread_mutex_destroy(&q->mutex);free(q);
}
static void *resolve_worker(void *arg) {
    Resolver *q=arg;struct addrinfo hints;int abandoned;
    memset(&hints,0,sizeof hints);hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
    q->code=getaddrinfo(q->host,q->port,&hints,&q->result);
    pthread_mutex_lock(&q->mutex);q->done=1;abandoned=q->abandoned;pthread_mutex_unlock(&q->mutex);
    pthread_mutex_lock(&resolver_mutex);resolver_count--;pthread_mutex_unlock(&resolver_mutex);
    if(abandoned)resolver_free(q);
    return NULL;
}
static int resolve_host(const char *host,const char *port,struct addrinfo **out,int timeout,uint32_t start,const HttpControl *c) {
    Resolver *q=calloc(1,sizeof *q);pthread_t worker;int code;
    if(!q)return -1;
    snprintf(q->host,sizeof q->host,"%s",host);snprintf(q->port,sizeof q->port,"%s",port);
    if(pthread_mutex_init(&q->mutex,NULL)){free(q);return -1;}
    pthread_mutex_lock(&resolver_mutex);
    if(resolver_count>=4){pthread_mutex_unlock(&resolver_mutex);resolver_free(q);return -1;}
    resolver_count++;pthread_mutex_unlock(&resolver_mutex);
    if(pthread_create(&worker,NULL,resolve_worker,q)) {
        pthread_mutex_lock(&resolver_mutex);resolver_count--;pthread_mutex_unlock(&resolver_mutex);resolver_free(q);return -1;
    }
    pthread_detach(worker);
    for(;;) {
        struct timeval delay={0,5000};pthread_mutex_lock(&q->mutex);
        if(q->done){code=q->code;*out=q->result;q->result=NULL;pthread_mutex_unlock(&q->mutex);resolver_free(q);return code;}
        if(cancelled(c)||net_ms()-start>=(uint32_t)timeout){q->abandoned=1;pthread_mutex_unlock(&q->mutex);return -1;}
        pthread_mutex_unlock(&q->mutex);
        if(c->idle)c->idle(c->idle_ctx);
        select(0,NULL,NULL,NULL,&delay);
    }
}
#endif

/* plain http, our own few lines (for builds without libcurl, and machines without TLS) */
static int plain_request(const char *url, const char *body, char *out, size_t cap, int timeout_ms,
                         const HttpControl *c)
{
    char host[256], port[8] = "80", req[1024];
    const char *p, *path;
    struct addrinfo *res = NULL;
    int s, status = -1, n;
    uint32_t start = net_ms();
    if (cap) out[0] = 0;
    if (strncmp(url, "http://", 7)) return -1;               /* plain http only */
    p = url + 7;
    path = strchr(p, '/');
    n = path ? (int)(path - p) : (int)strlen(p);
    if (!path) path = "/";
    if (n <= 0 || n >= (int)sizeof host) return -1;
    memcpy(host, p, (size_t)n); host[n] = 0;
    if (strchr(host, ':')) { char *colon = strchr(host, ':'); snprintf(port, sizeof port, "%s", colon + 1); *colon = 0; }
    if (cancelled(c)) return HTTP_CANCELLED;
    if (net_init() != 0) return -1;
#ifdef _WIN32
    {struct addrinfo hints;memset(&hints,0,sizeof hints);hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
     if(getaddrinfo(host,port,&hints,&res)!=0||!res)return -1;}
#else
    if(resolve_host(host,port,&res,timeout_ms,start,c)!=0||!res)return -1;
#endif
    s = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) { freeaddrinfo(res); return -1; }
#ifdef SO_NOSIGPIPE
    { int on = 1; setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on); }
#endif
#ifndef _WIN32
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#else
    { u_long on = 1; ioctlsocket((SOCKET)s, FIONBIO, &on); }
#endif
    connect(s, res->ai_addr, (int)res->ai_addrlen);
    freeaddrinfo(res);
    if (!wait_sock(s, 1, timeout_ms, start, c)) { closesock(s); return -1; }   /* connected */
    if (body)
        n = snprintf(req, sizeof req, "POST %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: OpenFP\r\n"
                     "Content-Type: %s\r\nContent-Length: %lu\r\n\r\n",
                     path, host, c->type, (unsigned long)strlen(body));
    else
        n = snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: OpenFP\r\n\r\n", path, host);
    if (n <= 0 || n >= (int)sizeof req) { closesock(s); return -1; }
    {   /* the request, then the body, however big: a bit at a time as the socket takes it */
        const char *parts[2];
        size_t lens[2];
        int part;
        parts[0] = req; lens[0] = (size_t)n;
        parts[1] = body; lens[1] = body ? strlen(body) : 0;
        for (part = 0; part < 2; part++) {
            size_t done = 0;
            while (done < lens[part]) {
                int k;
                if (!wait_sock(s, 1, timeout_ms, start, c)) { closesock(s); return -1; }
                k = (int)send(s, parts[part] + done, (int)(lens[part] - done > 16384 ? 16384 : lens[part] - done), OFP_SEND_FLAGS);
                if (k <= 0) { closesock(s); return -1; }
                done += (size_t)k;
            }
        }
    }
    {   /* read it all */
        size_t response_cap=cap+65536;
        char *resp = response_cap>=cap ? (char *)malloc(response_cap):NULL;          /* (per request: two threads may ask at once) */
        size_t rl = 0;int complete=0;
        if (!resp) { closesock(s); return -1; }
        for (;;) {
            int k;
            if (!wait_sock(s, 0, timeout_ms, start, c)) break;
            k = (int)recv(s, resp + rl, (int)(response_cap - 1 - rl), 0);
            if (k <= 0) {complete=k==0;break;}
            rl += (size_t)k;
            if (rl >= response_cap - 1) break;
        }
        resp[rl] = 0;
        closesock(s);
        {const char *body_start=strstr(resp,"\r\n\r\n");
         status=complete&&body_start&&strlen(body_start+4)<cap?http_parse_response(resp,out,cap):-1;}
        free(resp);
    }
    (void)p;
    return status;
}

int http_parse_response(const char *resp, char *out, size_t cap)
{
    const char *p;
    size_t got;
    int status;
    if (cap) out[0] = 0;
    if (sscanf(resp, "HTTP/%*s %d", &status) != 1 || status < 100 || status > 999) return -1;
    p = strstr(resp, "\r\n\r\n");
    if (p && cap) {
        p += 4;
        got = strlen(p);
        if (got >= cap) got = cap - 1;
        memcpy(out, p, got);
        out[got] = 0;
    }
    return status;
}

/* ---- https (and http) through libcurl, where it's there ----------------------------- */
#ifdef OFP_HAVE_CURL
#include <curl/curl.h>

typedef struct { char *out; size_t cap, got; } Sink;

static size_t sink(char *p, size_t size, size_t n, void *ud)
{
    Sink *s = (Sink *)ud;
    size_t len = size * n, room = s->cap > s->got + 1 ? s->cap - s->got - 1 : 0;
    if(len>room)return 0;
    if (len < room) room = len;
    if (room) { memcpy(s->out + s->got, p, room); s->got += room; s->out[s->got] = 0; }
    return len;
}

static int ipv4_first;                               /* (the dedicated server: its listing announcements) */
void http_ipv4_first(int on) { ipv4_first = on; }

static int curl_request_once(const char *url, const char *body, char *out, size_t cap, int timeout_ms,
                             const HttpControl *c, int v4);
static int curl_request(const char *url, const char *body, char *out, size_t cap, int timeout_ms,
                        const HttpControl *c)
{   /* IPv4 first if asked (the listing lists a server by the address its announcement comes from, and IPv4
     * is the one every player can reach); then any way at all */
    int status = curl_request_once(url, body, out, cap, timeout_ms, c, ipv4_first);
    if (status < 0 && !cancelled(c) && ipv4_first) status = curl_request_once(url, body, out, cap, timeout_ms, c, 0);
    return status;
}

static int curl_request_once(const char *url, const char *body, char *out, size_t cap, int timeout_ms,
                             const HttpControl *c, int v4)
{
    CURL *h;
    Sink sk;
    struct curl_slist *hdrs = NULL;
    long code = -1;
    int status = -1;
    if (http_init() != 0) return -1;
    if (!(h = curl_easy_init())) return -1;
    sk.out = out; sk.cap = cap; sk.got = 0;
    if (cap) out[0] = 0;
    curl_easy_setopt(h, CURLOPT_URL, url);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, sink);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, &sk);
    curl_easy_setopt(h, CURLOPT_TIMEOUT_MS, (long)timeout_ms);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT_MS, (long)(timeout_ms < 5000 ? timeout_ms : 5000));
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_USERAGENT, "OpenFP/" OFP_VERSION);
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, body ? 0L : 1L);   /* (a GET may follow http -> https) */
    curl_easy_setopt(h, CURLOPT_MAXREDIRS, 3L);
    if (v4) curl_easy_setopt(h, CURLOPT_IPRESOLVE, (long)CURL_IPRESOLVE_V4);
    if (getenv("OFP_CA_FILE")) curl_easy_setopt(h, CURLOPT_CAINFO, getenv("OFP_CA_FILE"));   /* a private CA */
    if (body) {
        char ct[96];
        snprintf(ct, sizeof ct, "Content-Type: %s", c->type);
        hdrs = curl_slist_append(NULL, ct);
        curl_easy_setopt(h, CURLOPT_HTTPHEADER, hdrs);
        curl_easy_setopt(h, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(h, CURLOPT_POSTFIELDSIZE, (long)strlen(body));
    }
    if (!c->idle && !c->cancel) {
        if (curl_easy_perform(h) == CURLE_OK) status = 0;
    } else {                                            /* keep the caller going while we wait */
        CURLM *m = curl_multi_init();
        int running = 1;
        if (m && curl_multi_add_handle(m, h) == CURLM_OK) {
            while (running && !cancelled(c)) {
                int nfds = 0;
                if (curl_multi_perform(m, &running) != CURLM_OK) break;
                if (!running) break;
                curl_multi_wait(m, NULL, 0, 10, &nfds);
                if(c->idle)c->idle(c->idle_ctx);
            }
            {
                CURLMsg *msg;
                int left;
                while ((msg = curl_multi_info_read(m, &left)) != NULL)
                    if (msg->msg == CURLMSG_DONE && msg->data.result == CURLE_OK) status = 0;
            }
            curl_multi_remove_handle(m, h);
        }
        if (m) curl_multi_cleanup(m);
    }
    if (status == 0 && curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &code) == CURLE_OK) status = (int)code;
    curl_easy_cleanup(h);
    if (hdrs) curl_slist_free_all(hdrs);
    return status;
}
#endif

/* ---- Windows: https through WinHTTP, part of Windows (no libcurl to ship) -------------- */
#if defined(_WIN32) && !defined(OFP_HAVE_CURL)
#define OFP_HAVE_WINHTTP 1
#include <winhttp.h>

enum { WIN_SENT=1,WIN_HEADERS,WIN_READ };
typedef struct { HANDLE event,closed;volatile LONG phase;DWORD bytes; } WinAsync;
static void CALLBACK win_status(HINTERNET request,DWORD_PTR context,DWORD status,LPVOID info,DWORD length) {
    WinAsync *w=(WinAsync *)context;LONG phase=0;(void)request;(void)info;
    if(!w)return;
    if(status==WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING){SetEvent(w->closed);return;}
    if(status==WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE)phase=WIN_SENT;
    else if(status==WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE)phase=WIN_HEADERS;
    else if(status==WINHTTP_CALLBACK_STATUS_READ_COMPLETE){w->bytes=length;phase=WIN_READ;}
    else if(status==WINHTTP_CALLBACK_STATUS_REQUEST_ERROR)phase=-1;
    if(phase){InterlockedExchange(&w->phase,phase);SetEvent(w->event);}
}
static int win_wait(WinAsync *w,LONG wanted,uint32_t start,int timeout,const HttpControl *c) {
    for(;;) {
        if(cancelled(c)||net_ms()-start>=(uint32_t)timeout)return -1;
        if(WaitForSingleObject(w->event,10)==WAIT_OBJECT_0)return InterlockedCompareExchange(&w->phase,0,0)==wanted?0:-1;
        if(c->idle)c->idle(c->idle_ctx);
    }
}
static int winhttp_request(const char *url,const char *body,char *out,size_t cap,int timeout_ms,const HttpControl *c)
{
    wchar_t wurl[1100],host[256],path[1100],headers[96],agent[48];URL_COMPONENTSW uc;
    HINTERNET session=NULL,connection=NULL,request=NULL;WinAsync w={0};DWORD status=0,length=sizeof status;
    DWORD_PTR context=(DWORD_PTR)&w;uint32_t start=net_ms();size_t n=0;int result=-1,callback=0;char extra;
    out[0]=0;
    if(!MultiByteToWideChar(CP_UTF8,0,url,-1,wurl,1100))return -1;
    memset(&uc,0,sizeof uc);uc.dwStructSize=sizeof uc;uc.lpszHostName=host;uc.dwHostNameLength=256;
    uc.lpszUrlPath=path;uc.dwUrlPathLength=1100;uc.dwSchemeLength=(DWORD)-1;uc.dwExtraInfoLength=(DWORD)-1;
    if(!WinHttpCrackUrl(wurl,0,0,&uc))return -1;
    if(uc.dwExtraInfoLength&&uc.lpszExtraInfo)wcsncat(path,uc.lpszExtraInfo,1099-wcslen(path));
    w.event=CreateEvent(NULL,FALSE,FALSE,NULL);w.closed=CreateEvent(NULL,TRUE,FALSE,NULL);
    if(!w.event||!w.closed)goto done;
    MultiByteToWideChar(CP_UTF8,0,"OpenFP/" OFP_VERSION,-1,agent,48);
    session=WinHttpOpen(agent,WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,WINHTTP_FLAG_ASYNC);
    if(!session)goto done;
    WinHttpSetTimeouts(session,timeout_ms,timeout_ms,timeout_ms,timeout_ms);
    connection=WinHttpConnect(session,host,uc.nPort,0);if(!connection)goto done;
    request=WinHttpOpenRequest(connection,body?L"POST":L"GET",path,NULL,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,uc.nScheme==INTERNET_SCHEME_HTTPS?WINHTTP_FLAG_SECURE:0);
    if(!request||!WinHttpSetOption(request,WINHTTP_OPTION_CONTEXT_VALUE,&context,sizeof context))goto done;
    if(WinHttpSetStatusCallback(request,win_status,WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS|WINHTTP_CALLBACK_FLAG_HANDLES,0)==WINHTTP_INVALID_STATUS_CALLBACK)goto done;
    callback=1;
    if(body){DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;WinHttpSetOption(request,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof policy);}
    memcpy(headers,L"Content-Type: ",14*sizeof(wchar_t));MultiByteToWideChar(CP_UTF8,0,c->type,-1,headers+14,80);
    if(!WinHttpSendRequest(request,body?headers:WINHTTP_NO_ADDITIONAL_HEADERS,body?(DWORD)-1L:0,(LPVOID)body,body?(DWORD)strlen(body):0,body?(DWORD)strlen(body):0,context))goto done;
    if(win_wait(&w,WIN_SENT,start,timeout_ms,c))goto done;
    InterlockedExchange(&w.phase,0);
    if(!WinHttpReceiveResponse(request,NULL)||win_wait(&w,WIN_HEADERS,start,timeout_ms,c))goto done;
    if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&length,WINHTTP_NO_HEADER_INDEX))goto done;
    for(;;) {
        size_t room=n+1<cap?cap-1-n:0;
        InterlockedExchange(&w.phase,0);
        if(!WinHttpReadData(request,room?out+n:&extra,room?(DWORD)room:1,NULL)||win_wait(&w,WIN_READ,start,timeout_ms,c))goto done;
        if(!w.bytes)break;
        if(!room)goto done;
        n+=w.bytes;
    }
    out[n]=0;result=(int)status;
done:
    /* Close only asynchronous requests. Keep context AND caller buffers alive
     * until HANDLE_CLOSING, the last callback, including after cancellation. */
    if(request){WinHttpCloseHandle(request);if(callback)WaitForSingleObject(w.closed,INFINITE);}
    if(connection)WinHttpCloseHandle(connection);
    if(session)WinHttpCloseHandle(session);
    if(w.event)CloseHandle(w.event);
    if(w.closed)CloseHandle(w.closed);
    return result;
}
#endif

/* curl_global_init isn't thread-safe: http_init() runs it once, on the main thread, before any
 * thread makes a request (the game's update check runs on one); later calls just say how it went */
int http_init(void)
{
#ifdef OFP_HAVE_CURL
    static int state;                                   /* 0 not yet, 1 ready, -1 failed */
    if (!state) state = curl_global_init(CURL_GLOBAL_DEFAULT) == 0 ? 1 : -1;
    return state > 0 ? 0 : -1;
#else
    return 0;
#endif
}

int http_has_tls(void)
{
#if defined(OFP_HAVE_CURL) || defined(OFP_HAVE_WINHTTP) || defined(OFP_TVOS)
    return 1;
#else
    return 0;
#endif
}

static int request_control(const char *url,const char *body,char *out,size_t cap,int timeout_ms,const HttpControl *c)
{
    int status;
    if(!url||!out||!cap||timeout_ms<=0)return -1;
    out[0]=0;
    if(cancelled(c))return HTTP_CANCELLED;
#ifdef OFP_TVOS
    extern int ofp_apple_http(const char *,const char *,const char *,char *,size_t,int,void (*)(void *),void *,HttpCancel,void *);
    (void)plain_request;
    status=ofp_apple_http(url,body,c->type,out,cap,timeout_ms,c->idle,c->idle_ctx,c->cancel,c->cancel_ctx);
#elif defined(OFP_HAVE_CURL)
    (void)plain_request;
    status=curl_request(url,body,out,cap,timeout_ms,c);
#elif defined(OFP_HAVE_WINHTTP)
    (void)plain_request;
    status=winhttp_request(url,body,out,cap,timeout_ms,c);
#else
    if(!strncmp(url,"https://",8)) {
        char plain[1024];snprintf(plain,sizeof plain,"http://%.1000s",url+8);
        status=plain_request(plain,body,out,cap,timeout_ms,c);
    } else status=plain_request(url,body,out,cap,timeout_ms,c);
#endif
    if(cancelled(c))status=HTTP_CANCELLED;
    if(status<0 && cap)out[0]=0;
    return status;
}
int http_request_cancel(const char *url,const char *body,char *out,size_t cap,int timeout_ms,HttpCancel cancel,void *ctx) {
    HttpControl c={NULL,NULL,cancel,ctx,"application/x-www-form-urlencoded"};
    return request_control(url,body,out,cap,timeout_ms,&c);
}
int http_request_idle(const char *url,const char *body,char *out,size_t cap,int timeout_ms,void (*idle)(void *),void *ctx) {
    HttpControl c={idle,ctx,NULL,NULL,"application/x-www-form-urlencoded"};
    return request_control(url,body,out,cap,timeout_ms,&c);
}
int http_post_json(const char *url,const char *json,char *out,size_t cap,int timeout_ms,void (*idle)(void *),void *ctx) {
    HttpControl c={idle,ctx,NULL,NULL,"application/json"};
    return request_control(url,json,out,cap,timeout_ms,&c);
}

void http_json_str(char *out, size_t cap, const char *s)
{
    size_t n = 0;
    if (cap < 3) return;
    out[n++] = '"';
    for (; *s && n + 7 < cap; s++) {
        unsigned char ch = (unsigned char)*s;
        if (ch == '"' || ch == '\\') { out[n++] = '\\'; out[n++] = (char)ch; }
        else if (ch == '\n') { out[n++] = '\\'; out[n++] = 'n'; }
        else if (ch < 32) { n += (size_t)snprintf(out + n, cap - n, "\\u%04x", ch); }
        else out[n++] = (char)ch;
    }
    out[n++] = '"';
    out[n] = 0;
}
