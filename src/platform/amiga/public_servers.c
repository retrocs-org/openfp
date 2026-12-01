/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/types.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <workbench/startup.h>
#ifdef __VBCC__
#include "platform/amiga/bsdsocket_vbcc.h"
#else
#include <proto/socket.h>
#include <proto/amissl.h>
#include <proto/amisslmaster.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif
#include "platform/amiga/public_servers.h"
#include "common/amiga_tls.h"
#include "common/map_origin.h"
#include "common/sha256.h"

#ifndef DIRECTORY_HOST
#define DIRECTORY_HOST "openfp.retrocs.org"
#endif
#define REQUEST "GET /api/?format=text HTTP/1.0\r\nHost: " DIRECTORY_HOST "\r\n" \
                "User-Agent: OpenFP-Amiga\r\nConnection: close\r\n\r\n"

#ifdef __VBCC__
/* Minimal AmiSSL 4.x ABI bindings, from the AmiSSL 4.11 SDK.
 * The types are opaque and all library bases are passed explicitly. */
typedef struct ssl_ctx_st SslContext;
typedef struct ssl_st Ssl;
typedef struct ssl_method_st SslMethod;

#define A6 __reg("a6")
#define A0 __reg("a0")
#define A1 __reg("a1")
#define A2 __reg("a2")
#define D0 __reg("d0")
#define D1 __reg("d1")
#define D2 __reg("d2")
LONG tls_master_init(A6 struct Library *, D0 LONG, D1 LONG) = "\tjsr\t-30(a6)";
struct Library *tls_open(A6 struct Library *) = "\tjsr\t-36(a6)";
void tls_close(A6 struct Library *) = "\tjsr\t-42(a6)";
LONG tls_init(A6 struct Library *, A0 struct TagItem *) = "\tjsr\t-36(a6)";
LONG tls_cleanup(A6 struct Library *, A0 struct TagItem *) = "\tjsr\t-42(a6)";
const SslMethod *tls_method(A6 struct Library *) = "\tjsr\t-26934(a6)";
SslContext *tls_context(A6 struct Library *, A0 const SslMethod *) = "\tjsr\t-8208(a6)";
void tls_free_context(A6 struct Library *, A0 SslContext *) = "\tjsr\t-8214(a6)";
int tls_ca(A6 struct Library *, A0 SslContext *, A1 const char *, A2 const char *) = "\tjsr\t-9174(a6)";
void tls_verify(A6 struct Library *, A0 SslContext *, D0 int, A1 APTR) = "\tjsr\t-8700(a6)";
Ssl *tls_session(A6 struct Library *, A0 SslContext *) = "\tjsr\t-8784(a6)";
void tls_free_session(A6 struct Library *, A0 Ssl *) = "\tjsr\t-8820(a6)";
int tls_fd(A6 struct Library *, A0 Ssl *, D0 int) = "\tjsr\t-8358(a6)";
int tls_host(A6 struct Library *, A0 Ssl *, A1 const char *) = "\tjsr\t-26856(a6)";
long tls_control(A6 struct Library *, A0 Ssl *, D0 int, D1 long, A1 const void *) = "\tjsr\t-8856(a6)";
int tls_connect(A6 struct Library *, A0 Ssl *) = "\tjsr\t-8832(a6)";
int tls_write(A6 struct Library *, A0 Ssl *, A1 const void *, D0 int) = "\tjsr\t-8850(a6)";
int tls_read(A6 struct Library *, A0 Ssl *, A1 void *, D0 int) = "\tjsr\t-8838(a6)";
LONG tcp_connect(A6 struct Library *, D0 LONG, A0 struct sockaddr *, D1 LONG) = "\tjsr\t-54(a6)";
LONG tcp_option(A6 struct Library *, D0 LONG, D1 LONG, D2 LONG, A0 const void *, __reg("d3") LONG) = "\tjsr\t-90(a6)";
#undef A6
#undef A0
#undef A1
#undef A2
#undef D0
#undef D1
#undef D2
#else
typedef SSL_CTX SslContext;
typedef SSL Ssl;
struct Library *AmiSSLBase, *AmiSSLMasterBase;
#define tls_master_init(base, api, structs) (AmiSSLMasterBase = (base), InitAmiSSLMaster((api), (structs)))
#define tls_open(base) (AmiSSLBase = OpenAmiSSL())
#define tls_close(base) CloseAmiSSL()
#define tls_init(base, tags) InitAmiSSLA(tags)
#define tls_cleanup(base, tags) CleanupAmiSSLA(tags)
#define tls_method(base) TLS_client_method()
#define tls_context(base, method) SSL_CTX_new(method)
#define tls_free_context(base, ctx) SSL_CTX_free(ctx)
#define tls_ca(base, ctx, file, path) SSL_CTX_load_verify_locations((ctx), (file), (path))
#define tls_verify(base, ctx, mode, callback) SSL_CTX_set_verify((ctx), (mode), (callback))
#define tls_session(base, ctx) SSL_new(ctx)
#define tls_free_session(base, ssl) SSL_free(ssl)
#define tls_fd(base, ssl, fd) SSL_set_fd((ssl), (fd))
#define tls_host(base, ssl, host) SSL_set1_host((ssl), (host))
#define tls_control(base, ssl, cmd, arg, pointer) SSL_ctrl((ssl), (cmd), (arg), (void *)(pointer))
#define tls_connect(base, ssl) SSL_connect(ssl)
#define tls_write(base, ssl, buf, len) SSL_write((ssl), (buf), (len))
#define tls_read(base, ssl, buf, len) SSL_read((ssl), (buf), (len))
#define tcp_connect(base, fd, address, length) connect((fd), (address), (length))
#define tcp_option(base, fd, level, opt, arg, length) setsockopt((fd), (level), (opt), (arg), (length))
#endif

enum { AMISSL_V4_API = 0x10, /* AmiSSL 4.10/4.11, compatible with 4.12 */
       TLS_VERIFY_PEER = 1, TLS_SNI = 55, TCP_STREAM = 1,
       TCP_OPTIONS = 0xffff, TCP_SEND_TIMEOUT = 0x1005, TCP_RECEIVE_TIMEOUT = 0x1006 };

/* Runs in a separate instance of this executable so TLS never blocks the menu. */
int amiga_public_worker(void)
{
    static const char request[] = REQUEST;
    struct Library *master = NULL, *tls = NULL;
    SslContext *ctx = NULL;
    Ssl *ssl = NULL;
    struct sockaddr_in address;
    struct TagItem tags[3];
    struct { LONG seconds, micros; } timeout = { 12, 0 };
    NetAddr peer;
    int socket_fd = -1, initialized = 0, error = 0, result = AT_IO, n;
    size_t total = 0;
    char buffer[2048];

    if (net_init()) { result = AT_STACK; goto done; }
    if (net_resolve(DIRECTORY_HOST, 443, &peer)) { result = AT_DNS; goto done; }
    master = OpenLibrary((CONST_STRPTR)"amisslmaster.library", 4);
    if (!master) { result = AT_MASTER; goto done; }
    if (!tls_master_init(master, AMISSL_V4_API, 0)) { result = AT_API; goto done; }
    tls = tls_open(master);
    if (!tls) { result = AT_LIBRARY; goto done; }
    tags[0].ti_Tag = TAG_USER + 1;
    tags[0].ti_Data = (ULONG)SocketBase;
    tags[1].ti_Tag = TAG_USER + 11;
    tags[1].ti_Data = (ULONG)&error;
    tags[2].ti_Tag = TAG_DONE;
    tags[2].ti_Data = 0;
    if (tls_init(tls, tags)) { result = AT_INIT; goto done; }
    initialized = 1;
    ctx = tls_context(tls, tls_method(tls));
    if (!ctx || !tls_ca(tls, ctx, NULL, "AmiSSL:Certs")) { result = AT_CERTS; goto done; }
    tls_verify(tls, ctx, TLS_VERIFY_PEER, NULL);
    ssl = tls_session(tls, ctx);
    if (!ssl || !tls_host(tls, ssl, DIRECTORY_HOST) ||
        !tls_control(tls, ssl, TLS_SNI, 0, DIRECTORY_HOST)) goto done;

    socket_fd = (int)socket(AF_INET, TCP_STREAM, 0);
    if (socket_fd < 0) goto done;
    tcp_option(SocketBase, socket_fd, TCP_OPTIONS, TCP_SEND_TIMEOUT, &timeout, sizeof timeout);
    tcp_option(SocketBase, socket_fd, TCP_OPTIONS, TCP_RECEIVE_TIMEOUT, &timeout, sizeof timeout);
    memset(&address, 0, sizeof address);
    address.sin_len = sizeof address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(peer.ip);
    address.sin_port = htons(peer.port);
    if (tcp_connect(SocketBase, socket_fd, (struct sockaddr *)&address, sizeof address)) { result = AT_CONNECT; goto done; }
    if (!tls_fd(tls, ssl, socket_fd) || tls_connect(tls, ssl) != 1) { result = AT_VERIFY; goto done; }
    if (
        tls_write(tls, ssl, request, sizeof request - 1) != sizeof request - 1) goto done;
    while ((n = tls_read(tls, ssl, buffer, sizeof buffer)) > 0) {
        total += (unsigned)n;
        if (total > 65536 || fwrite(buffer, 1, (size_t)n, stdout) != (size_t)n) goto done;
    }
    if (n == 0 && total && fflush(stdout) == 0) result = 0;

done:
    if (ssl) tls_free_session(tls, ssl);
    if (socket_fd >= 0) net_close(socket_fd);
    if (ctx) tls_free_context(tls, ctx);
    if (initialized) tls_cleanup(tls, NULL);
    if (tls) tls_close(master);
    if (master) CloseLibrary(master);
    return result;
}

int amiga_cloud_request(const char *body, char *out, size_t cap)
{
    char request[512];
    char *response = NULL, *payload;
    size_t response_cap = 0;
    int status = -1;
    struct Library *master = NULL, *tls = NULL;
    SslContext *ctx = NULL;
    Ssl *ssl = NULL;
    struct sockaddr_in address;
    struct TagItem tags[3];
    struct { LONG seconds, micros; } timeout = { 12, 0 };
    NetAddr peer;
    int socket_fd = -1, initialized = 0, error = 0, failure = AT_IO, n;
    size_t total = 0;
    char buffer[2048];

    if (!cap || cap > 210001 || strlen(body) > 650000)
        return -1;
    response_cap = cap + 8192;
    response = malloc(response_cap);
    if (!response)
        return -AT_IO;
    out[0]=0;
    snprintf(request,sizeof request,"POST /account/api/ HTTP/1.0\r\nHost: " DIRECTORY_HOST "\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",(unsigned)strlen(body));
    if (net_init()) { failure = AT_STACK; goto done; }
    if (net_resolve(DIRECTORY_HOST, 443, &peer)) { failure = AT_DNS; goto done; }
    master = OpenLibrary((CONST_STRPTR)"amisslmaster.library", 4);
    if (!master) { failure = AT_MASTER; goto done; }
    if (!tls_master_init(master, AMISSL_V4_API, 0)) { failure = AT_API; goto done; }
    tls = tls_open(master);
    if (!tls) { failure = AT_LIBRARY; goto done; }
    tags[0].ti_Tag = TAG_USER + 1;
    tags[0].ti_Data = (ULONG)SocketBase;
    tags[1].ti_Tag = TAG_USER + 11;
    tags[1].ti_Data = (ULONG)&error;
    tags[2].ti_Tag = TAG_DONE;
    tags[2].ti_Data = 0;
    if (tls_init(tls, tags)) { failure = AT_INIT; goto done; }
    initialized = 1;
    ctx = tls_context(tls, tls_method(tls));
    if (!ctx || !tls_ca(tls, ctx, NULL, "AmiSSL:Certs")) { failure = AT_CERTS; goto done; }
    tls_verify(tls, ctx, TLS_VERIFY_PEER, NULL);
    ssl = tls_session(tls, ctx);
    if (!ssl || !tls_host(tls, ssl, DIRECTORY_HOST) ||
        !tls_control(tls, ssl, TLS_SNI, 0, DIRECTORY_HOST)) goto done;

    socket_fd = (int)socket(AF_INET, TCP_STREAM, 0);
    if (socket_fd < 0) goto done;
    tcp_option(SocketBase, socket_fd, TCP_OPTIONS, TCP_SEND_TIMEOUT, &timeout, sizeof timeout);
    tcp_option(SocketBase, socket_fd, TCP_OPTIONS, TCP_RECEIVE_TIMEOUT, &timeout, sizeof timeout);
    memset(&address, 0, sizeof address);
    address.sin_len = sizeof address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(peer.ip);
    address.sin_port = htons(peer.port);
    if (tcp_connect(SocketBase, socket_fd, (struct sockaddr *)&address, sizeof address)) { failure = AT_CONNECT; goto done; }
    if (!tls_fd(tls, ssl, socket_fd) || tls_connect(tls, ssl) != 1) { failure = AT_VERIFY; goto done; }
    if (
        tls_write(tls, ssl, request, (int)strlen(request)) != (int)strlen(request)) goto done;
    for(size_t at=0,len=strlen(body);at<len;){size_t chunk=len-at;if(chunk>2048)chunk=2048;int sent=tls_write(tls,ssl,body+at,(int)chunk);if(sent<=0)goto done;at+=(unsigned)sent;}

    while ((n = tls_read(tls, ssl, buffer, sizeof buffer)) > 0) {
        if (total + (unsigned)n >= response_cap)
            goto done;
        memcpy(response+total,buffer,(size_t)n);total+=(unsigned)n;
    }
    response[total]=0;
    payload=strstr(response,"\r\n\r\n");
    if(n==0&&payload&&sscanf(response,"HTTP/%*s %d",&status)==1) {
        payload+=4;
        if(strlen(payload)>=cap) {status=-1;goto done;}
        memcpy(out,payload,strlen(payload)+1);
    } else status=-1;

done:
    if (ssl) tls_free_session(tls, ssl);
    if (socket_fd >= 0) net_close(socket_fd);
    if (ctx) tls_free_context(tls, ctx);
    if (initialized) tls_cleanup(tls, NULL);
    if (tls) tls_close(master);
    if (master) CloseLibrary(master);
    memset(request, 0, sizeof request);
    if (response) {
        memset(response, 0, response_cap);
        free(response);
    }
    return status == -1 ? -failure : status;
}

static void remove_files(const AmigaPublicList *list)
{
    remove(list->reply);
    remove(list->script);
    remove(list->done);
}

static const struct WBArg *worker_program;

void amiga_worker_workbench(const struct WBStartup *startup)
{
    /* Workbench keeps the tool's name and drawer lock valid until we exit. */
    if (startup && startup->sm_NumArgs > 0) worker_program = &startup->sm_ArgList[0];
}

/* the worker: this executable again, with args, in the background (C:Execute of a script in T:), its output
 * into list->reply and a numeric exit status into list->done when finished */
static int start_job(AmigaPublicList *list, const char *args)
{
    static unsigned long sequence;
    unsigned long id = (unsigned long)FindTask(NULL), serial = ++sequence;
    char command[64], directory[240], program[240];
    const char *name;
    BPTR input, output, program_dir;
    FILE *file;
    int failed;
    size_t n;
    if (list->pending) return 0;
    program_dir = worker_program ? worker_program->wa_Lock : GetProgramDir();
    if (!program_dir || !NameFromLock(program_dir, (STRPTR)directory, sizeof directory)) return -1;
    if (worker_program) name = (const char *)worker_program->wa_Name;
    else {
        if (!GetProgramName((STRPTR)program, sizeof program)) return -1;
        name = (const char *)FilePart((STRPTR)program);
    }
    if (!name || !name[0]) return -1;
    if (strpbrk(directory, "\"*\r\n") || strpbrk(name, "\"*:/\r\n")) return -1;
    n = strlen(directory);
    if (!n) return -1;
    snprintf(list->reply, sizeof list->reply, "T:ofp-%lx-%lx.out", id, serial);
    snprintf(list->script, sizeof list->script, "T:ofp-%lx-%lx.script", id, serial);
    snprintf(list->done, sizeof list->done, "T:ofp-%lx-%lx.done", id, serial);
    remove_files(list);

    file = fopen(list->script, "w");
    if (!file) return -1;
    fprintf(file,
            "FailAt 21\nStack 65536\n"
            "\"%s%s%s\" %s >%s\n"
            "Echo $RC >%s\n",
            directory, directory[n - 1] == ':' || directory[n - 1] == '/' ? "" : "/", name, args,
            list->reply, list->done);
    failed = ferror(file);
    if (fclose(file) || failed) { remove_files(list); return -1; }
    snprintf(command, sizeof command, "C:Execute %s", list->script);
    input = Open((STRPTR)"NIL:", MODE_OLDFILE);
    output = Open((STRPTR)"NIL:", MODE_NEWFILE);
    if (!input || !output ||
        SystemTags(command, SYS_Input, input, SYS_Output, output, SYS_Asynch, TRUE, TAG_DONE) == -1) {
        if (input) Close(input);
        if (output) Close(output);
        remove_files(list);
        return -1;
    }
    list->started = net_ms();
    list->pending = 1;
    return 0;
}

int amiga_public_start(AmigaPublicList *list) { return start_job(list, "--public-fetch"); }

/* ---- the map editor's F8: a map to the web site's gallery (action=map_upload), over plain HTTP ---- */

/* the game's part: the worker started for MY MAP (path) by its author (the profile's name) */
int amiga_share_start(AmigaPublicList *job, const char *path, const char *author)
{
    char args[160], who[16];
    int i, j = 0;
    if (strpbrk(path, "\"*\r\n ")) return -1;
    for (i = 0; author[i] && j < 15; i++)            /* (a name the Shell takes as it is) */
        if ((author[i] >= 'A' && author[i] <= 'Z') || (author[i] >= 'a' && author[i] <= 'z') ||
            (author[i] >= '0' && author[i] <= '9') || author[i] == ' ') who[j++] = author[i];
    who[j] = 0;
    snprintf(args, sizeof args, "--share-map %s \"%s\"", path, who);
    return start_job(job, args);
}

/* 0 while it's on its way; 1 shared, -2 ten maps a day already, -1 it didn't work */
int amiga_share_poll(AmigaPublicList *job)
{
    char result[8], line[128];
    FILE *file;
    int ok, code = 0;
    if (!job->pending) return 0;
    if (!(file = fopen(job->done, "r"))) return 0;
    ok = fgets(result, sizeof result, file) != NULL;
    fclose(file);
    if (!ok) return 0;
    job->pending = 0;
    if ((!strncmp(result, "OK", 2) || result[0] == '0') && (file = fopen(job->reply, "r")) != NULL) {
        if (fgets(line, sizeof line, file)) sscanf(line, "HTTP/%*s %d", &code);
        fclose(file);
    }
    remove_files(job);
    return code == 200 ? 1 : code == 429 ? -2 : -1;
}

static int server_row(char *line, AmigaPublicServer *out)
{
    char *column[7], *end, host[AMIGA_ADDRESS];
    uint16_t port;
    int i;
    column[0] = line;
    for (i = 1; i < 7; i++) {
        end = strchr(column[i - 1], '\t');
        if (!end) return 0;
        *end = 0;
        column[i] = end + 1;
    }
    end = strchr(column[6], '\t');
    out->build = 0;
    if (end) {
        char *field = end + 1;
        *end = 0;
        for (i = 7; i < 10 && field; i++) {
            field = strchr(field, '\t');
            if (field) field++;
        }
        if (field) out->build = (uint32_t)strtoul(field, NULL, 10);
    }
    if (strlen(column[0]) + strlen(column[1]) + 1 >= sizeof out->address) return 0;
    snprintf(out->address, sizeof out->address, "%s:%s", column[0], column[1]);
    if (amiga_server_address(out->address, host, &port)) return 0;
    for (i = 0; column[2][i]; i++)
        if ((unsigned char)column[2][i] < 32 || (unsigned char)column[2][i] >= 127) column[2][i] = '?';
    snprintf(out->name, sizeof out->name, "%.34s", column[2][0] ? column[2] : out->address);
    out->players = (unsigned)atoi(column[3]);
    out->capacity = (unsigned)atoi(column[4]);
    out->locked = atoi(column[5]) != 0;
    out->running = atoi(column[6]) != 0;
    return out->capacity > 0 && out->capacity <= 255 && out->players <= out->capacity;
}

static int read_reply(AmigaPublicList *list)
{
    AmigaPublicServer rows[AMIGA_PUBLIC_SERVERS];
    char line[768];
    int count = 0, code, header_end = 0, chunked = 0, content = 0;
    FILE *file = fopen(list->reply, "r");
    if (!file) return -1;
    if (!fgets(line, sizeof line, file) ||
        sscanf(line, "HTTP/%*s %d", &code) != 1 || code != 200) {
        fclose(file);
        return -1;
    }
    while (fgets(line, sizeof line, file)) {
        if (line[0] == '\r' || line[0] == '\n') { header_end = 1; break; }
        if (strstr(line, "chunked")) chunked = 1;
    }
    if (!header_end || chunked) { fclose(file); return -1; }
    while (count < AMIGA_PUBLIC_SERVERS && fgets(line, sizeof line, file)) {
        if (!strchr(line, '\n') && !feof(file)) {
            int ch;
            do { ch = fgetc(file); } while (ch != '\n' && ch != EOF);
            continue;
        }
        line[strcspn(line, "\r\n")] = 0;
        if (line[0]) content = 1;
        if (server_row(line, &rows[count])) count++;
    }
    if (ferror(file) || (content && !count)) { fclose(file); return -1; }
    fclose(file);
    memcpy(list->server, rows, count * sizeof rows[0]);
    list->count = count;
    return 1;
}

int amiga_public_poll(AmigaPublicList *list)
{
    char result[8];
    FILE *file;
    int ok;
    if (!list->pending) return 0;
    file = fopen(list->done, "r");
    if (!file) return 0;
    ok = fgets(result, sizeof result, file) != NULL;
    fclose(file);
    if (!ok) return 0;
    list->pending = 0;
    ok = (!strncmp(result, "OK", 2) || result[0] == '0') ? read_reply(list) : -1;
    snprintf(list->error, sizeof list->error, "%s", ok < 0 ? amiga_tls_message(atoi(result)) : "");
    remove_files(list);
    return ok;
}

/* Only the worker touches TLS. The request file is consumed before networking;
 * neither the shell command nor its output contains a session credential. */
typedef struct { char session[65], revision[65]; CloudPreferences preferences; } CloudSaveRequest;
int amiga_cloud_worker(const char *path)
{
    CloudSaveRequest request; char error[96], revision[65] = "-"; FILE *file; int result;
    if (strncmp(path, "T:ofp-cloud-", 12)) return 20;
    file = fopen(path, "rb"); if (!file) return 20;
    result = fread(&request, sizeof request, 1, file) == 1;
    fclose(file); remove(path);
    if (!result || request.session[64] || request.revision[64]) return 20;
    result = cloud_profile_save(request.session, &request.preferences, request.revision, revision, error);
    memset(&request, 0, sizeof request);
    printf("%d %s\n", result, result ? "-" : revision);
    return 0;
}
int amiga_cloud_start(AmigaCloudJob *job, const AmigaProfile *profile)
{
    static unsigned long sequence; CloudSaveRequest request; char args[80]; FILE *file; int failed;
    if (job->job.pending) return 0;
    memset(&request, 0, sizeof request);
    snprintf(request.session, sizeof request.session, "%s", profile->session);
    snprintf(request.revision, sizeof request.revision, "%s", profile->cloud_revision);
    request.preferences.tank = profile->tank < 0 ? TANK_MEDIUM : profile->tank;
    request.preferences.avatar = profile->face; request.preferences.steer = profile->steer;
    snprintf(job->input, sizeof job->input, "T:ofp-cloud-%lx-%lx.in", (unsigned long)FindTask(NULL), ++sequence);
    file = fopen(job->input, "wb"); if (!file) return -1;
    failed = fwrite(&request, sizeof request, 1, file) != 1;
    memset(&request, 0, sizeof request);
    if (fclose(file)) failed = 1;
    if (failed) { remove(job->input); return -1; }
    snprintf(args, sizeof args, "--cloud-sync %s", job->input);
    if (start_job(&job->job, args)) { remove(job->input); return -1; }
    return 0;
}
int amiga_cloud_poll(AmigaCloudJob *job, int *result, char revision[65])
{
    FILE *file; char done[8]; int ok;
    if (!job->job.pending) return 0;
    file = fopen(job->job.done, "r");
    if (!file && net_ms() - job->job.started < 90000) return 0;
    *result = CLOUD_ERROR; revision[0] = 0;
    if (file) {
        ok = fgets(done, sizeof done, file) != NULL; fclose(file);
        if (ok && (!strncmp(done, "OK", 2) || done[0] == '0') && (file = fopen(job->job.reply, "r")) != NULL) {
            if (fscanf(file, "%d %64s", result, revision) != 2) *result = CLOUD_ERROR;
            if (!*result && strlen(revision) != 64) *result = CLOUD_ERROR;
            fclose(file);
        }
    }
    job->job.pending = 0; remove(job->input); remove_files(&job->job);
    return 1;
}

/* Credentials go through an ephemeral input file, never through Shell arguments. */
typedef struct { char username[16],email[255],password[73],session[65],cancel[56],result[56]; int create; } AccountRequest;
typedef struct { int result; CloudAccount account; char error[96]; } AccountReply;
int amiga_account_worker(const char *path)
{
    AccountRequest request;AccountReply reply;FILE *f;int ok;char expected[56];
    if(strncmp(path,"T:ofp-account-",14))return 20;
    f=fopen(path,"rb");if(!f)return 20;memset(&request,0,sizeof request);memset(&reply,0,sizeof reply);
    ok=fread(&request,sizeof request,1,f)==1;fclose(f);remove(path);
    if(!ok||request.username[15]||request.email[254]||request.password[72]||request.session[64]||request.cancel[55]||request.result[55]){memset(&request,0,sizeof request);return 20;}
    snprintf(expected,sizeof expected,"%s.cancel",path);
    if(strcmp(expected,request.cancel)){memset(&request,0,sizeof request);return 20;}
    snprintf(expected,sizeof expected,"%s.result",path);
    if(strcmp(expected,request.result)){memset(&request,0,sizeof request);return 20;}
    reply.result=request.session[0]?cloud_profile_load(request.session,&reply.account,reply.error):
        cloud_login(&reply.account,request.username,request.email,request.password,request.create,reply.error);
    memset(request.password,0,sizeof request.password);
    f=fopen(request.cancel,"rb");
    if(f){fclose(f);remove(request.cancel);remove(request.result);ok=1;}
    else {
        f=fopen(request.result,"wb");ok=0;
        if(f){ok=fwrite(&reply,sizeof reply,1,f)==1;if(fclose(f))ok=0;}
        /* Check after closing too: cancellation may race with the write. */
        f=fopen(request.cancel,"rb");if(f){fclose(f);remove(request.result);remove(request.cancel);ok=1;}
    }
    memset(&request,0,sizeof request);memset(&reply,0,sizeof reply);return ok?0:20;
}
int amiga_account_start(AmigaAccountJob *job,const char *username,const char *email,const char *password,int create,const char *session)
{
    static unsigned long sequence;AccountRequest request;char args[80];FILE *f;int ok;
    if(job->job.pending)return -1;memset(&request,0,sizeof request);job->cancelled=0;
    snprintf(request.username,sizeof request.username,"%s",username?username:"");snprintf(request.email,sizeof request.email,"%s",email?email:"");
    snprintf(request.password,sizeof request.password,"%s",password?password:"");snprintf(request.session,sizeof request.session,"%s",session?session:"");request.create=create;
    snprintf(job->input,sizeof job->input,"T:ofp-account-%lx-%lx.in",(unsigned long)FindTask(NULL),++sequence);
    snprintf(job->cancel,sizeof job->cancel,"%s.cancel",job->input);snprintf(request.cancel,sizeof request.cancel,"%s",job->cancel);remove(job->cancel);
    snprintf(job->result,sizeof job->result,"%s.result",job->input);snprintf(request.result,sizeof request.result,"%s",job->result);remove(job->result);
    f=fopen(job->input,"wb");if(!f){memset(&request,0,sizeof request);return -1;}
    ok=fwrite(&request,sizeof request,1,f)==1;if(fclose(f))ok=0;memset(&request,0,sizeof request);
    if(!ok){remove(job->input);return -1;}
    snprintf(args,sizeof args,"--account-job %s",job->input);
    if(start_job(&job->job,args)){remove(job->input);return -1;}return 0;
}
int amiga_job_start(AmigaPublicList *job,const char *args){return start_job(job,args);}
int amiga_job_ready(AmigaPublicList *job)
{
    FILE *f;char line[16];int ok;if(!job->pending)return 0;
    f=fopen(job->done,"r");if(!f)return net_ms()-job->started>=90000?-1:0;
    ok=fgets(line,sizeof line,f)!=NULL;fclose(f);if(!ok)return 0;
    return (!strncmp(line,"OK",2)||line[0]=='0')?1:-1;
}
void amiga_job_cleanup(AmigaPublicList *job){job->pending=0;remove_files(job);}
int amiga_account_poll(AmigaAccountJob *job,int *result,CloudAccount *account,char error[96])
{
    AccountReply reply;FILE *f;int ready=amiga_job_ready(&job->job),ok=0;
    if(!ready)return 0;
    memset(&reply,0,sizeof reply);reply.result=CLOUD_ERROR;snprintf(reply.error,sizeof reply.error,"Account request failed. Retry.");
    if(ready==1&&(f=fopen(job->result,"rb"))!=NULL){ok=fread(&reply,sizeof reply,1,f)==1;fclose(f);}
    if(ok&&!job->cancelled){*result=reply.result;*account=reply.account;snprintf(error,96,"%.95s",reply.error);}
    else {*result=CLOUD_ERROR;memset(account,0,sizeof *account);snprintf(error,96,job->cancelled?"Account request cancelled.":"Account request timed out or failed. Retry.");}
    memset(&reply,0,sizeof reply);remove(job->input);remove(job->cancel);remove(job->result);amiga_job_cleanup(&job->job);return 1;
}
void amiga_account_cancel(AmigaAccountJob *job)
{
    if(job->job.pending){FILE *f=fopen(job->cancel,"wb");if(f)fclose(f);job->cancelled=1;remove(job->input);remove(job->result);}
}

typedef struct {SocialRequest request;char session[65],cancel[56],result[56];} SocialFile;
typedef struct {int result;CloudSocial social;char error[96];} SocialReply;
int amiga_social_worker(const char *path) {
    SocialFile input;SocialReply output;FILE *f;char expected[56];int ok;
    if(strncmp(path,"T:ofp-social-",13))return 20;
    f=fopen(path,"rb");if(!f)return 20;ok=fread(&input,sizeof input,1,f)==1;fclose(f);remove(path);memset(&output,0,sizeof output);
    if(!ok||input.session[64]||input.cancel[55]||input.result[55]||input.request.action[23]||input.request.username[15]||input.request.server[95]||input.request.kind[7]||input.request.invite[32])return 20;
    snprintf(expected,sizeof expected,"%s.cancel",path);if(strcmp(input.cancel,expected))return 20;
    snprintf(expected,sizeof expected,"%s.result",path);if(strcmp(input.result,expected))return 20;
    cloud_register(input.request.key,input.session);
    output.result=cloud_social_request(input.request.key,input.request.action,input.request.username,input.request.server,input.request.kind,input.request.invite,&output.social,output.error,NULL,NULL);
    f=fopen(input.cancel,"rb");if(f){fclose(f);remove(input.cancel);ok=1;}
    else {f=fopen(input.result,"wb");ok=f&&fwrite(&output,sizeof output,1,f)==1;if(f&&fclose(f))ok=0;}
    memset(&input,0,sizeof input);memset(&output,0,sizeof output);return ok?0:20;
}
int amiga_social_start(AmigaSocialJob *job,const AmigaProfile *profile,const SocialRequest *request) {
    static unsigned long sequence;SocialFile input;char args[80];FILE *f;int ok;if(job->job.pending)return -1;
    memset(&input,0,sizeof input);input.request=*request;snprintf(input.session,sizeof input.session,"%s",profile->session);job->cancelled=0;
    snprintf(job->input,sizeof job->input,"T:ofp-social-%lx-%lx.in",(unsigned long)FindTask(NULL),++sequence);
    snprintf(job->cancel,sizeof job->cancel,"%s.cancel",job->input);snprintf(input.cancel,sizeof input.cancel,"%s",job->cancel);remove(job->cancel);
    snprintf(job->result,sizeof job->result,"%s.result",job->input);snprintf(input.result,sizeof input.result,"%s",job->result);remove(job->result);
    f=fopen(job->input,"wb");if(!f)return -1;ok=fwrite(&input,sizeof input,1,f)==1;if(fclose(f))ok=0;memset(&input,0,sizeof input);
    if(!ok){remove(job->input);return -1;}snprintf(args,sizeof args,"--social-job %s",job->input);
    if(start_job(&job->job,args)){remove(job->input);return -1;}return 0;
}
int amiga_social_poll(AmigaSocialJob *job,int *result,CloudSocial *social,char error[96]) {
    int ready=amiga_job_ready(&job->job),ok=0;SocialReply reply;FILE *f;if(!ready)return 0;memset(&reply,0,sizeof reply);
    if(ready==1&&(f=fopen(job->result,"rb"))!=NULL){ok=fread(&reply,sizeof reply,1,f)==1;fclose(f);}
    *result=ok&&!job->cancelled?reply.result:CLOUD_ERROR;
    if(!*result)*social=reply.social;
    snprintf(error,96,"%s",ok?reply.error:"Cloud friends request failed. Retry.");
    remove(job->input);remove(job->cancel);remove(job->result);amiga_job_cleanup(&job->job);memset(&reply,0,sizeof reply);return 1;
}

/* Owned map publishing uses the same private background-job convention as login. */
typedef struct {char session[65],path[160],cancel[56],result[56];int series,expected;} MapPublishRequest;
typedef struct {int status;MapOrigin origin;uint8_t digest[32];char error[96];} MapPublishReply;
int amiga_map_worker(const char *path){
    MapPublishRequest r;MapPublishReply out;char expected[64],reply[512];FILE *f;int ok;
    if(strncmp(path,"T:ofp-map-",10))return 20;
    memset(&r,0,sizeof r);memset(&out,0,sizeof out);f=fopen(path,"rb");if(!f)return 20;ok=fread(&r,sizeof r,1,f)==1;fclose(f);remove(path);
    if(!ok||r.session[64]||r.path[159]||r.cancel[55]||r.result[55])return 20;
    snprintf(expected,sizeof expected,"%s.cancel",path);if(strcmp(expected,r.cancel))return 20;
    snprintf(expected,sizeof expected,"%s.result",path);if(strcmp(expected,r.result))return 20;
    f=fopen(r.path,"rb");char *map=calloc(1,200001),*body=malloc(601000);if(!f||!map||!body){if(f)fclose(f);free(map);free(body);return 20;}
    size_t count=fread(map,1,200000,f);ok=!ferror(f)&&(count<200000||fgetc(f)==EOF);fclose(f);
    if(!ok){free(map);free(body);return 20;}
    sha256(map,count,out.digest);
    int used=snprintf(body,601000,"action=map_publish&session=%s&series=%d&expected=%d&map=",r.session,r.series,r.expected);const char hex[]="0123456789ABCDEF";
    for(size_t i=0;i<count;i++){unsigned char c=(unsigned char)map[i];if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9'))body[used++]=(char)c;else{body[used++]='%';body[used++]=hex[c>>4];body[used++]=hex[c&15];}}body[used]=0;free(map);
    out.status=amiga_cloud_request(body,reply,sizeof reply);memset(body,0,(size_t)used);free(body);
    if(out.status==200){char value[24];if(cloud_field(reply,"id",value,sizeof value))out.origin.id=atoi(value);if(cloud_field(reply,"series",value,sizeof value))out.origin.series=atoi(value);if(cloud_field(reply,"revision",value,sizeof value))out.origin.revision=atoi(value);strcpy(out.origin.service,"https://openfp.retrocs.org/api/");}
    else if(!cloud_field(reply,"error",out.error,sizeof out.error))strcpy(out.error,"PUBLICATION NOT CONFIRMED; CHECK WEB");
    f=fopen(r.cancel,"rb");if(f){fclose(f);remove(r.cancel);remove(r.result);ok=1;}
    else{f=fopen(r.result,"wb");ok=f&&fwrite(&out,sizeof out,1,f)==1;if(f&&fclose(f))ok=0;f=fopen(r.cancel,"rb");if(f){fclose(f);remove(r.cancel);remove(r.result);ok=1;}}
    memset(&r,0,sizeof r);return ok?0:20;
}
int amiga_map_start(AmigaMapJob *job,const char *path,const AmigaProfile *profile){
    static unsigned long sequence;MapPublishRequest r;MapOrigin origin;char args[80];FILE *f;int ok;
    if(job->job.job.pending||strlen(profile->session)!=64||strlen(path)>159)return -1;
    memset(&r,0,sizeof r);memset(job,0,sizeof *job);strcpy(r.session,profile->session);strcpy(r.path,path);strcpy(job->session,profile->session);strcpy(job->path,path);
    if(map_origin_read(path,&origin)&&!strcmp(origin.service,"https://openfp.retrocs.org/api/")){r.series=origin.series;r.expected=origin.id;}
    snprintf(job->job.input,sizeof job->job.input,"T:ofp-map-%lx-%lx.in",(unsigned long)FindTask(NULL),++sequence);
    snprintf(job->job.cancel,sizeof job->job.cancel,"%s.cancel",job->job.input);snprintf(job->job.result,sizeof job->job.result,"%s.result",job->job.input);strcpy(r.cancel,job->job.cancel);strcpy(r.result,job->job.result);
    f=fopen(job->job.input,"wb");if(!f)return -1;ok=fwrite(&r,sizeof r,1,f)==1;if(fclose(f))ok=0;memset(&r,0,sizeof r);
    if(!ok){remove(job->job.input);return -1;}snprintf(args,sizeof args,"--map-publish %s",job->job.input);
    if(start_job(&job->job.job,args)){remove(job->job.input);return -1;}return 0;
}
int amiga_map_poll(AmigaMapJob *job,const AmigaProfile *profile,char error[96]){
    MapPublishReply out;int ready=amiga_job_ready(&job->job.job),ok=0;if(!ready)return 0;memset(&out,0,sizeof out);
    FILE *f;if(ready==1&&(f=fopen(job->job.result,"rb"))!=NULL){ok=fread(&out,sizeof out,1,f)==1;fclose(f);}
    if(!ok||job->job.cancelled||strcmp(job->session,profile->session))strcpy(error,"PUBLICATION CANCELLED OR UNCONFIRMED");
    else if(out.status!=200)snprintf(error,96,"%.95s",out.error);
    else {
        char *text=calloc(1,200001);uint8_t digest[32]={0};size_t count=0;f=fopen(job->path,"rb");if(f&&text)count=fread(text,1,200000,f);if(f)fclose(f);if(text)sha256(text,count,digest);free(text);
        if(!count||memcmp(digest,out.digest,32)||out.origin.id<1||out.origin.series<1||out.origin.revision<1||map_origin_write(job->path,&out.origin))strcpy(error,"PUBLISHED; TRACKING FAILED; CHECK WEB");
        else snprintf(error,96,"PUBLISHED REVISION %d",out.origin.revision);
    }
    remove(job->job.input);remove(job->job.result);remove(job->job.cancel);amiga_job_cleanup(&job->job.job);memset(job->session,0,sizeof job->session);return 1;
}
