/* SPDX-License-Identifier: MIT
 * src/platform/amiga/local/replays.c: playing and watching: local matches in the online client, recording, the replay viewer.
 * A part of the Amiga client, its own translation unit: what the parts share is in internal.h. */
#include "platform/amiga/local/internal.h"
#include "platform/amiga/local/pacing.h"
#include <ctype.h>

ReplayMeta replay_metadata[MAX_REPLAYS];
int replay_naming, replay_selected;
static ReplayInfo library_infos[MAX_REPLAYS];
static AmigaPublicList library_job;
int replay_library_loading, replay_library_truncated, replay_filters, replay_searching;
static int library_page, library_total;
static char library_request[160];
typedef struct { char name[64];ReplayMeta meta;ReplayInfo info;ULONG date; } LibraryEntry;
typedef struct { char search[49],map[64],mode[24];int favorites,page,direction;LibraryEntry anchor; } LibraryQuery;
static LibraryQuery library_query;
static ULONG library_dates[MAX_REPLAYS];
static int library_cancelled, library_requested, only_favorites;
static char wanted_replay[64], library_search[49], library_map[64], library_mode[24];
typedef struct { int count,truncated,page,total,map_count,mode_count;
    char names[MAX_REPLAYS][64], maps[64][64], modes[16][24];
    ReplayMeta meta[MAX_REPLAYS]; ReplayInfo info[MAX_REPLAYS]; ULONG dates[MAX_REPLAYS]; } ReplaySnapshot;
static ReplaySnapshot library_snapshot;
static int second_takeover;
static ReplayEvents watch_events;
static int watch_indexing, watch_seeking;
static uint32_t watch_target;
static char watch_path[160], mark_label[49], mark_notice[40];
static ReplayMeta watch_meta;
static int marks_open, marks_selected, marks_action, marks_edit, marks_cursor, marks_previous_pause,
    marks_valid;
static uint32_t mark_tick;
static int watch_save_marks(const ReplayMeta *next) {
    char saved[160];
    const char *name = strrchr(watch_path, '/');
    name = name ? name + 1 : watch_path;
    if (!strcmp(name, "last.ofprep") || !strncmp(name, "daily", 5) || !strncmp(name, "hosted", 6)) {
        if (replay_saved_copy(watch_path, REPLAY_DIR, saved, sizeof saved)) {
            strcpy(mark_notice, "COULD NOT KEEP A REPLAY COPY");
            return 0;
        }
        strcpy(watch_path, saved);
    }
    if (replay_meta_write(watch_path, next)) {
        strcpy(mark_notice, "BOOKMARK NOT SAVED; TRY AGAIN");
        return 0;
    }
    watch_meta = *next;
    strcpy(mark_notice, "BOOKMARKS SAVED");
    return 1;
}
void watch_bookmarks_toggle(void) {
    if (marks_edit) {
        marks_edit = 0;
        return;
    }
    marks_open = !marks_open;
    if (marks_open) {
        marks_previous_pause = watch_paused;
        watch_paused = 1;
        marks_selected = marks_action = 0;
        mark_notice[0] = 0;
    } else
        watch_paused = marks_previous_pause;
}
static void watch_mark_seek(uint32_t tick) {
    if (tick > watch.ticks)
        return;
    watch_target = tick;
    watch_paused = 1;
    watch_seeking = 1;
    marks_open = 0;
    if (watch_target < watch_tick) {
        match_start_recorded(&game, &watch.setup, watch.map, watch.tanks);
        watch_tick = 0;
        reset_match_view();
    }
}
int watch_bookmarks_input(InputBits input, int repeat) {
    if (!marks_open) {
        if (input & IN_MINE) {
            if (!repeat)
                watch_bookmarks_toggle();
            return 1;
        }
        return 0;
    }
    if (input & IN_MINE) {
        if (!repeat)
            watch_bookmarks_toggle();
        return 1;
    }
    if (marks_edit) {
        static const char alphabet[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._";
        if (input & (IN_LEFT | IN_RIGHT)) {
            marks_cursor = (marks_cursor + 48 + ((input & IN_LEFT) ? -1 : 1)) % 48;
        }
        if (input & (IN_UP | IN_DOWN)) {
            const char *c = strchr(alphabet, mark_label[marks_cursor]);
            int at = c ? (int)(c - alphabet) : 0;
            int n = (int)sizeof alphabet - 1;
            mark_label[marks_cursor] = alphabet[(at + n + ((input & IN_UP) ? 1 : -1)) % n];
        }
        if ((input & IN_FIRE) && !repeat) {
            char label[49];
            memcpy(label, mark_label, sizeof label);
            int n = 48;
            while (n && label[n - 1] == ' ')
                label[--n] = 0;
            ReplayMeta next = watch_meta;
            if (replay_mark_set(&next, mark_tick, label) || !watch_save_marks(&next))
                strcpy(mark_notice, "ENTER A NAME; 16 BOOKMARKS MAX");
            else
                marks_edit = 0;
        }
        return 1;
    }
    if (input & (IN_UP | IN_DOWN))
        marks_selected = (marks_selected + (int)watch_meta.marks + 2 + ((input & IN_UP) ? -1 : 1)) %
                         ((int)watch_meta.marks + 2);
    if (input & (IN_LEFT | IN_RIGHT))
        marks_action = (marks_action + ((input & IN_LEFT) ? 2 : 1)) % 3;
    if ((input & IN_FIRE) && !repeat) {
        if (marks_selected == (int)watch_meta.marks + 1) {
            marks_open = 0;
            watch_end();
            return 1;
        }
        if (!marks_valid) {
            strcpy(mark_notice, "REPLAY DETAILS CANNOT BE READ");
            return 1;
        }
        if (marks_selected && marks_action == 0) {
            watch_mark_seek(watch_meta.mark[marks_selected - 1].tick);
            return 1;
        }
        if (marks_selected && marks_action == 2) {
            ReplayMeta next = watch_meta;
            replay_mark_remove(&next, (unsigned)marks_selected - 1);
            if (watch_save_marks(&next) && marks_selected > (int)watch_meta.marks)
                marks_selected = (int)watch_meta.marks;
            return 1;
        }
        mark_tick = marks_selected ? watch_meta.mark[marks_selected - 1].tick : watch_tick;
        if (!marks_selected && watch_meta.marks >= REPLAY_MARKS_MAX) {
            strcpy(mark_notice, "16 BOOKMARKS MAX; REMOVE ONE FIRST");
            return 1;
        }
        char initial[49];
        if (marks_selected)
            snprintf(initial, sizeof initial, "%s", watch_meta.mark[marks_selected - 1].label);
        else
            snprintf(initial, sizeof initial, "Moment %lu:%02lu",
                     (unsigned long)(watch_tick / TICK_RATE / 60),
                     (unsigned long)(watch_tick / TICK_RATE % 60));
        memset(mark_label, ' ', 48);
        mark_label[48] = 0;
        memcpy(mark_label, initial, strlen(initial));
        marks_cursor = (int)strlen(initial);
        if (marks_cursor >= 48)
            marks_cursor = 47;
        marks_edit = 1;
    }
    return 1;
}
int watch_bookmarks_raw(UWORD code, UWORD qualifier, int repeat) {
    if (code == 0x52) {
        if (!repeat)
            watch_bookmarks_toggle();
        return 1;
    }
    if (!marks_edit)
        return 0;
    if (code == 0x45 || code == 0x44 || code == 0x43 || (code >= 0x4c && code <= 0x4f))
        return 0;
    if (code == 0x41 || code == 0x46) {
        if (marks_cursor)
            mark_label[--marks_cursor] = ' ';
        return 1;
    }
    if (KeymapBase) {
        struct InputEvent ev = {0};
        char text[8];
        ev.ie_Class = IECLASS_RAWKEY;
        ev.ie_Code = code;
        ev.ie_Qualifier = qualifier;
        if (MapRawKey(&ev, text, sizeof text, NULL) == 1 && text[0] >= 32 && text[0] <= 126) {
            mark_label[marks_cursor] = text[0];
            if (marks_cursor < 47)
                marks_cursor++;
        }
    }
    return 1;
}
static void watch_bookmarks_draw(void) {
    editor_menu_begin();
    label(18, 30, GOLD, marks_edit ? "NAME BOOKMARK" : "REPLAY BOOKMARKS");
    if (marks_edit) {
        char line[39];
        snprintf(line, sizeof line, "%.36s", mark_label + (marks_cursor >= 36 ? marks_cursor - 35 : 0));
        label(18, 82, WHITE, line);
        label(18, 116, GOLD, "TYPE A NAME OR USE THE JOYSTICK");
        label(18, 143, WHITE, "L/R: CURSOR   U/D: CHARACTER");
        label(18, 174, GOLD, "FIRE: SAVE   MINE: CANCEL");
    } else {
        int top = marks_selected > 7 ? marks_selected - 7 : 0;
        for (int i = top; i < (int)watch_meta.marks + 2 && i < top + 8; i++) {
            char row[48];
            if (!i)
                strcpy(row, "ADD AT CURRENT MOMENT");
            else if (i == (int)watch_meta.marks + 1)
                strcpy(row, "BACK TO REPLAY LIBRARY");
            else
                snprintf(row, sizeof row, "%lu:%02lu %.27s",
                         (unsigned long)(watch_meta.mark[i - 1].tick / TICK_RATE / 60),
                         (unsigned long)(watch_meta.mark[i - 1].tick / TICK_RATE % 60),
                         watch_meta.mark[i - 1].label);
            menu_option_row(i == marks_selected, 16, 303, 56 + (i - top) * 17, row, NULL);
        }
        static const char *actions[] = {"SEEK", "RENAME", "REMOVE"};
        label(18, 205, GOLD, actions[marks_action]);
        label(18, 222, WHITE, "L/R: ACTION  FIRE: SELECT  MINE: BACK");
    }
    label(18, 242, GOLD, mark_notice);
    editor_menu_present();
}

void online_set_playing(int playing)
{
    online_playing = playing;
    chat_edit = 0;
    chat_line[0] = 0;
    chat_until = 0;
    online_clear_lobby_focus();
    memset(keys, 0, sizeof keys);
    ModifyIDCMP(window, RAW_EVENTS | (!playing && online.socket_open ? IDCMP_MOUSEBUTTONS : 0));
    online_dirty = 1;
}

void online_disconnect(const char *reason)
{
    online_retry_since = 0;
    snprintf(online_status, sizeof online_status, "%s", reason);
    netc_close(&online);
    online_set_playing(0);
}

void local_begin(int one_player, int side, int second_cls)
{
    second_takeover = 0;
    solo = one_player;
    new_match(side, second_cls);
    if (quit) {
        quit = 0;
        strcpy(online_status, "Could not start the local map.");
        return;
    }
    local_playing = 1;
    recorded = 0;
    local_tick = local_draw = net_ms();
    memset(keys, 0, sizeof keys);
    ModifyIDCMP(window, RAW_EVENTS);
}

void local_join_second(void)
{
    if (!local_playing || !solo || training_on || game.winner >= 0 ||
        game.time_up || game.num_tanks != 2 || game.tanks[1].out) return;
    solo = 0;
    second_takeover = 1;
    memset(keys, 0, sizeof keys);
    unpause();
}

void local_step(uint32_t now)
{
    enum { MAX_STEPS = 8, MAX_LAG_MS = 400 };
    int steps = 0;
    if (active && game.winner < 0 && !game.time_up) {
        InputBits inputs[MAX_TANKS] = { 0 };
        inputs[0] = player_input(0);
        if (!solo) inputs[1] = player_input(1);
        if ((int32_t)(now - local_tick) > MAX_LAG_MS) local_tick = now - MAX_LAG_MS;
        while ((int32_t)(now - local_tick) >= 0 && steps < MAX_STEPS &&
               game.winner < 0 && !game.time_up) {
            if (second_takeover) inputs[1] |= IN_TAKEOVER;
            if (solo && !training_on && game.num_tanks == 2 && !game.tanks[1].ai)
                inputs[1] = field_bot_input(1);
            if (game.bot_commands) {
                int bot;
                for (bot = 0; bot < game.num_tanks; bot++)
                    if (game.tanks[bot].ai) inputs[bot] = ai_think_local(&game, bot, 512);
            }
            game_tick(&game, inputs);
            if (operation.phase) operation_step(&game, &operation);
#ifdef OFP_AMIGA_ONLINE
            rec_tick(inputs);
#endif
            second_takeover = 0;
            inputs[1] &= (InputBits)~IN_TAKEOVER;
            local_tick += LOCAL_TICK_MS;
            steps++;
            if ((int32_t)(now - local_tick) >= 0 && (int32_t)(net_ms() - local_draw) >= LOCAL_TICK_MS) break;
        }
    } else local_tick = now + LOCAL_TICK_MS;
    now = net_ms();
    if ((int32_t)(now - local_draw) >= 0 &&
        ((int32_t)(now - local_tick) < LOCAL_TICK_MS || (int32_t)(now - local_draw) >= LOCAL_TICK_MS)) {
        draw_frame();
        local_draw = frame_deadline(local_draw, now, net_ms(), ONLINE_DRAW_MS);
    }
}

/* ---- replays: our matches recorded (PROGDIR:replays/), and any .ofprep watched ------------------ */

static void replay_dir(void)                  /* (made, if it isn't there) */
{
    BPTR l = Lock((CONST_STRPTR)REPLAY_DIR, ACCESS_READ);
    if (!l) l = CreateDir((CONST_STRPTR)REPLAY_DIR);
    if (l) UnLock(l);
}

void rec_begin(const MatchSetup *ms, const char *map)
{
    if (recording) replay_free(&rec);
    memset(&rec, 0, sizeof rec);
    replay_begin(&rec, ms, map, game.num_tanks);
    recording = 1;
}

void rec_tick(const InputBits *in) { if (recording) replay_tick(&rec, in, &game); }

/* the match over (or left): last.ofprep; a real match (a minute or more) kept, numbered, too */
void rec_end(void)
{
    char path[64];
    if (!recording) return;
    recording = 0;
    if (rec.ticks > 0) {
        replay_dir();
        replay_save(&rec, REPLAY_DIR "/last.ofprep");
        if (rec.ticks > 60 * TICK_RATE) {
            int tries;
            for (tries = 0; tries < 1000; tries++) {
                settings.replay_n = (settings.replay_n + 1) % 1000;
                snprintf(path, sizeof path, REPLAY_DIR "/match-%03d.ofprep", settings.replay_n);
                if (!replay_is_kept(path)) break;
            }
            if (tries < 1000) replay_save(&rec, path);
            else strcpy(online_status, "REPLAY SLOTS KEPT; LAST SAVED");
            save_menu_settings();
        }
    }
    replay_free(&rec);
}

static int contains_text(const char *s,const char *q);
static int entry_before(const LibraryEntry *a,const LibraryEntry *b) {
    int al=!strcmp(a->name,"last.ofprep"),bl=!strcmp(b->name,"last.ofprep");
    if(al!=bl)return al>bl;
    if(a->meta.favorite!=b->meta.favorite)return a->meta.favorite>b->meta.favorite;
    if(a->date!=b->date)return a->date>b->date;
    return strcmp(a->name,b->name)<0;
}
static void scan_replays(void)
{
    BPTR l;struct FileInfoBlock *fib;LibraryEntry *entries=calloc(MAX_REPLAYS,sizeof *entries);int count=0;
    memset(&library_snapshot,0,sizeof library_snapshot);library_snapshot.page=library_query.page;
    if(!entries)return;
    if (!(l=Lock((CONST_STRPTR)REPLAY_DIR,ACCESS_READ))){free(entries);return;}
    if((fib=AllocDosObject(DOS_FIB,NULL))!=NULL) {
        if(Examine(l,fib))while(ExNext(l,fib)) {
            const char *name=(const char *)fib->fib_FileName;size_t len=strlen(name);char path[160];LibraryEntry e;int i,at,reverse=library_query.direction<0;
            if(fib->fib_DirEntryType>=0||len<=7||len>=sizeof e.name||strcmp(name+len-7,".ofprep"))continue;
            memset(&e,0,sizeof e);strcpy(e.name,name);
            e.date=(ULONG)fib->fib_Date.ds_Days*86400+fib->fib_Date.ds_Minute*60+fib->fib_Date.ds_Tick/50;
            snprintf(path,sizeof path,REPLAY_DIR "/%s",name);replay_meta_read(path,&e.meta);replay_info_cached(path,&e.info);
            if(e.info.map[0]){for(i=0;i<library_snapshot.map_count&&strcmp(library_snapshot.maps[i],e.info.map);i++){}if(i==library_snapshot.map_count&&i<64)strcpy(library_snapshot.maps[library_snapshot.map_count++],e.info.map);}
            if(e.info.mode[0]){for(i=0;i<library_snapshot.mode_count&&strcmp(library_snapshot.modes[i],e.info.mode);i++){}if(i==library_snapshot.mode_count&&i<16)strcpy(library_snapshot.modes[library_snapshot.mode_count++],e.info.mode);}
            if((library_query.favorites&&!e.meta.favorite)||(library_query.map[0]&&strcmp(library_query.map,e.info.map))||(library_query.mode[0]&&strcmp(library_query.mode,e.info.mode)))continue;
            if(library_query.search[0]&&!contains_text(e.meta.title[0]?e.meta.title:e.name,library_query.search)&&!contains_text(e.info.map,library_query.search)&&!contains_text(e.info.mode,library_query.search))continue;
            library_snapshot.total++;
            if(library_query.direction && !(reverse?entry_before(&e,&library_query.anchor):entry_before(&library_query.anchor,&e)))continue;
            for(at=0;at<count;at++)if(reverse?entry_before(&entries[at],&e):entry_before(&e,&entries[at]))break;
            if(at>=MAX_REPLAYS)continue;
            if(count<MAX_REPLAYS)count++;
            for(i=count-1;i>at;i--)entries[i]=entries[i-1];
            entries[at]=e;
        }
        FreeDosObject(DOS_FIB,fib);
    }
    UnLock(l);library_snapshot.count=count;
    for(int i=0;i<count;i++) {
        LibraryEntry *e=&entries[library_query.direction<0?count-1-i:i];
        strcpy(library_snapshot.names[i],e->name);library_snapshot.meta[i]=e->meta;library_snapshot.info[i]=e->info;library_snapshot.dates[i]=e->date;
    }
    free(entries);
}
int replay_library_worker(const char *request)
{
    FILE *f=fopen(request,"rb");if(!f)return 20;
    if(fread(&library_query,sizeof library_query,1,f)!=1){fclose(f);return 20;}fclose(f);
    library_query.search[48]=library_query.map[63]=library_query.mode[23]=library_query.anchor.name[63]=0;
    SetTaskPri(FindTask(NULL),-5);scan_replays();
    return fwrite(&library_snapshot,sizeof library_snapshot,1,stdout)==1?0:20;
}
static int contains_text(const char *s,const char *q)
{
    for(;*s;s++){const char *a=s,*b=q;while(*a&&*b&&tolower((unsigned char)*a)==tolower((unsigned char)*b)){a++;b++;}if(!*b)return 1;}return !*q;
}
static void library_filter(void)
{
    int i,filter_row=menu_row;char selected[64]="";
    if(wanted_replay[0])strcpy(selected,wanted_replay);
    else if(replay_selected<nreplays)strcpy(selected,replay_names[replay_selected]);
    nreplays=0;replay_selected=0;
    for(i=0;i<library_snapshot.count;i++){
        ReplayInfo *info=&library_snapshot.info[i];ReplayMeta *meta=&library_snapshot.meta[i];const char *name=meta->title[0]?meta->title:library_snapshot.names[i];
        if((only_favorites&&!meta->favorite)||(library_map[0]&&strcmp(library_map,info->map))||(library_mode[0]&&strcmp(library_mode,info->mode)))continue;
        if(library_search[0]&&!contains_text(name,library_search)&&!contains_text(info->map,library_search)&&!contains_text(info->mode,library_search))continue;
        strcpy(replay_names[nreplays],library_snapshot.names[i]);replay_metadata[nreplays]=*meta;library_infos[nreplays]=*info;library_dates[nreplays]=library_snapshot.dates[i];
        if(!strcmp(selected,replay_names[nreplays]))replay_selected=nreplays;
        nreplays++;
    }
    wanted_replay[0]=0;menu_row=replay_filters?filter_row:replay_selected;online_dirty=1;
}
static void library_launch(void)
{
    library_requested=1;replay_library_loading=1;
    if(library_job.pending){library_cancelled=1;return;}
    library_requested=0;library_cancelled=0;
    {
        FILE *f;char args[220];
        snprintf(library_query.search,sizeof library_query.search,"%s",library_search);
        snprintf(library_query.map,sizeof library_query.map,"%s",library_map);snprintf(library_query.mode,sizeof library_query.mode,"%s",library_mode);
        library_query.favorites=only_favorites;library_query.page=library_page;
        snprintf(library_request,sizeof library_request,"T:ofp-replays-%lx.query",(unsigned long)FindTask(NULL));
        f=fopen(library_request,"wb");
        if(!f){replay_library_loading=0;strcpy(online_status,"CANNOT WRITE REPLAY QUERY");return;}
        int ok=fwrite(&library_query,sizeof library_query,1,f)==1;if(fclose(f))ok=0;
        snprintf(args,sizeof args,"--replay-library \"%s\"",library_request);
        if(!ok||amiga_job_start(&library_job,args)){remove(library_request);replay_library_loading=0;strcpy(online_status,"CANNOT START REPLAY SCAN");}
    }
}
void replay_library_frame(void)
{
    int ready=amiga_job_ready(&library_job);FILE *f;
    if(library_job.pending&&menu_page!=MENU_REPLAYS){library_cancelled=1;library_requested=0;replay_library_loading=0;}
    if(ready){
        if(ready==1&&!library_cancelled&&(f=fopen(library_job.reply,"rb"))!=NULL){
            ReplaySnapshot *incoming=malloc(sizeof *incoming);
            if(incoming&&fread(incoming,sizeof *incoming,1,f)==1&&incoming->count>=0&&incoming->count<=MAX_REPLAYS&&incoming->map_count>=0&&incoming->map_count<=64&&incoming->mode_count>=0&&incoming->mode_count<=16&&incoming->page>=0&&incoming->total>=incoming->count){library_snapshot=*incoming;replay_library_truncated=incoming->truncated;library_total=incoming->total;library_page=incoming->page;library_filter();}
            else strcpy(online_status,"COULD NOT READ REPLAY LIBRARY");
            free(incoming);fclose(f);
        }else if(!library_cancelled)strcpy(online_status,"REPLAY SCAN FAILED - RETRY");
        amiga_job_cleanup(&library_job);remove(library_request);replay_library_loading=0;online_dirty=1;
        if(library_requested)library_launch();
    }
}
int replay_library_cancel(void)
{
    if(!replay_library_loading)return 0;
    library_cancelled=1;library_requested=0;replay_library_loading=0;strcpy(online_status,"REPLAY SCAN CANCELLED");online_dirty=1;return 1;
}
const ReplayInfo *replay_selected_info(void)
{
    if(!replay_filters&&menu_row<nreplays)replay_selected=menu_row;
    return replay_selected>=0&&replay_selected<nreplays?&library_infos[replay_selected]:NULL;
}
void list_replays(void) {library_page=0;library_query.direction=0;library_launch();}
static void library_query_reset(void) { list_replays(); }
void replay_page_step(int direction) {
    LibraryEntry *anchor=&library_query.anchor;int index=direction>0?nreplays-1:0;
    if(replay_library_loading||!nreplays||library_page+direction<0||(direction>0&&(library_page+1)*MAX_REPLAYS>=library_total))return;
    strcpy(anchor->name,replay_names[index]);anchor->meta=replay_metadata[index];anchor->date=library_dates[index];
    library_query.direction=direction;library_page+=direction;library_launch();
}
const char *replay_page_status(void) {
    static char text[48];snprintf(text,sizeof text,"PAGE %d/%d  F6 PREV  F7 NEXT",library_page+1,library_total?(library_total-1)/MAX_REPLAYS+1:1);return text;
}
void replay_filter_toggle(void){replay_filters=!replay_filters;menu_row=0;online_dirty=1;}
const char *replay_filter_value(int row)
{
    return row==0?(library_search[0]?library_search:"ALL"):row==1?(only_favorites?"ONLY":"ALL"):row==2?(library_map[0]?library_map:"ALL"):row==3?(library_mode[0]?library_mode:"ALL"):"";
}
void replay_filter_step(int direction)
{
    if(menu_row>=5){replay_page_step(menu_row==5?-1:1);return;}
    if(menu_row==0){
        strcpy(edit_text,library_search);replay_searching=menu_edit=1;ModifyIDCMP(window,RAW_EVENTS|IDCMP_VANILLAKEY);
    }else if(menu_row==1){only_favorites=!only_favorites;library_query_reset();}
    else if(menu_row==2||menu_row==3){
        const char *options[MAX_REPLAYS+1]={""};int n=1,i,j,at=0;char *value=menu_row==2?library_map:library_mode;
        for(i=0;i<(menu_row==2?library_snapshot.map_count:library_snapshot.mode_count);i++){
            const char *v=menu_row==2?library_snapshot.maps[i]:library_snapshot.modes[i];
            for(j=0;j<n&&strcmp(v,options[j]);j++){}if(j==n)options[n++]=v;
        }
        for(i=0;i<n;i++)if(!strcmp(value,options[i]))at=i;
        snprintf(value,menu_row==2?sizeof library_map:sizeof library_mode,"%s",options[(at+n+direction)%n]);library_query_reset();
    }else{library_search[0]=library_map[0]=library_mode[0]=0;only_favorites=0;library_query_reset();}
    online_dirty=1;
}
static int library_save(const char *title, int star)
{
    char path[160], saved[160], name[64]; ReplayMeta meta;
    if (replay_library_loading || !nreplays || replay_selected >= nreplays) return 0;
    snprintf(path, sizeof path, REPLAY_DIR "/%s", replay_names[replay_selected]);
    if (!strcmp(replay_names[replay_selected], "last.ofprep")) {
        if (replay_saved_copy(path, REPLAY_DIR, saved, sizeof saved)) goto fail;
        strcpy(path, saved);
    }
    if (replay_meta_read(path, &meta)) goto fail;
    if (title) snprintf(meta.title, sizeof meta.title, "%s", title);
    if (star >= 0) meta.favorite = star;
    if (replay_meta_write(path, &meta)) goto fail;
    snprintf(name, sizeof name, "%s", strrchr(path, '/') + 1);
    strcpy(wanted_replay,name);library_query_reset();
    strcpy(online_status, "REPLAY KEPT"); return 1;
fail:
    strcpy(online_status, "COULD NOT SAVE REPLAY DETAILS"); return 0;
}
void replay_name_begin(void)
{
    if (replay_library_loading || !replay_selected_info()) return;
    snprintf(edit_text, sizeof edit_text, "%s", replay_metadata[replay_selected].title);
    replay_naming = menu_edit = 1; online_dirty = 1;
    ModifyIDCMP(window, RAW_EVENTS | IDCMP_VANILLAKEY);
}
void replay_star(void)
{
    if (replay_selected_info()) library_save(NULL, !replay_metadata[replay_selected].favorite);
    online_dirty = 1;
}
int replay_finish_name(int save)
{
    if(replay_searching){
        if(save){snprintf(library_search,sizeof library_search,"%.48s",edit_text);library_query_reset();}
        replay_searching=menu_edit=0;ModifyIDCMP(window,RAW_EVENTS);online_dirty=1;return 1;
    }
    if (!replay_naming) return 0;
    if (save) library_save(edit_text, -1);
    replay_naming = menu_edit = 0; online_dirty = 1;
    ModifyIDCMP(window, RAW_EVENTS); return 1;
}

static void watch_loading(int stage)
{
    replay_loading = stage;
    online_menu();
    WaitTOF();
}

void watch_start(const char *name)
{
    char path[160];
    int r;
    snprintf(path, sizeof path, REPLAY_DIR "/%s", name);
    online_status[0] = 0;
    watch_loading(1);
    r = replay_load(&watch, path);
    if (r == 0) {
        watch_loading(2);
        r = match_start_recorded(&game, &watch.setup, watch.map, watch.tanks);
        if (r == 0 && game.num_tanks != watch.tanks) r = -1;
        if (r != 0)
            snprintf(online_status, sizeof online_status, r == -2 ? "Map too large for this Amiga." : "That replay won't start here.");
    } else snprintf(online_status, sizeof online_status, "Can't read %.40s.", name);
    if (r != 0) {
        replay_free(&watch);
        replay_loading = 0;
        online_dirty = 1;
        return;
    }
    snprintf(watch_path, sizeof watch_path, "%s", path);
    marks_valid = replay_meta_read(path, &watch_meta) == 0;
    marks_open = marks_edit = 0;
    replay_events_free(&watch_events);
    watch_indexing = replay_events_begin(&watch_events, &watch) == 0; watch_seeking = 0;
    watch_loading(3);
    original_look = game.biome == BIOME_CLASSIC;
    solo = 1;
    reset_match_view();
    replay_loading = 0;
    replay_on = 1; replay_follow = 0; watch_tick = 0; watch_paused = 0; watch_speed = 2;
    local_draw = watch_next = net_ms();
    memset(keys, 0, sizeof keys);
    ModifyIDCMP(window, RAW_EVENTS);
}

void watch_end(void)
{
    marks_open = marks_edit = 0;
    replay_on = 0; watch_indexing = watch_seeking = 0; replay_events_free(&watch_events);
    replay_free(&watch);
    sound_engine(0);
    online_set_playing(0);
    if (!results_replay_lobby) menu_change(MENU_REPLAYS);
    results_replay_lobby = 0;
    online_dirty = 1;
}

int watch_skip_index(void)
{
    if (!watch_indexing) return 0;
    replay_events_finish(&watch_events); watch_indexing = 0;
    match_start_recorded(&game, &watch.setup, watch.map, watch.tanks); watch_tick = 0; reset_match_view(); return 1;
}
void watch_event(int direction)
{
    if (marks_open)
        return;
    int at = replay_event_find(&watch_events, watch_tick, direction);
    if (watch_indexing || at < 0) return;
    watch_target = watch_events.events[at].tick;
    watch_paused = 1; watch_seeking = 1;
    if (watch_target < watch_tick) {
        match_start_recorded(&game, &watch.setup, watch.map, watch.tanks); watch_tick = 0; reset_match_view();
    }
    if (watch_events.events[at].tank < game.num_tanks) replay_follow = watch_events.events[at].tank;
}
/* the strip across the view's top: the replay, its speed, who's followed */
void draw_watch_strip(void)
{
    char text[64];
    const char *who = watch.names[replay_follow % MATCH_PLAYERS][0] ? watch.names[replay_follow % MATCH_PLAYERS] : "THE COMPUTER";
    static const char *const sp[9] = { "", "1/2", "X1", "", "X2", "", "", "", "X4" };
    fill(INK, 0, 0, WIDTH - 1, 11);
    snprintf(text, sizeof text, "%s %s F3/MINE:MARKS %d %.8s",
             watch_tick >= watch.ticks ? "END"
             : watch_paused            ? "PAUSED"
                                       : "REPLAY",
             sp[watch_speed & 15 ? watch_speed : 2], replay_follow + 1, who);
    if (watch_indexing) snprintf(text, sizeof text, "EVENT INDEX %lu%%  FIRE: SKIP", (unsigned long)((uint64_t)watch_events.through * 100 / (watch.ticks ? watch.ticks : 1)));
    else if (watch_seeking) snprintf(text, sizeof text, "SEEKING EVENT...");
    else if (watch_events.failed) snprintf(text, sizeof text, "EVENT INDEX UNAVAILABLE");
    else if (watch_events.truncated) snprintf(text, sizeof text, "PARTIAL EVENTS  F1/F2: EVENTS");
    else if (watch_paused)
        snprintf(text, sizeof text, "PAUSED  F3 / MINE: BOOKMARKS");
    label(4, 9, GOLD, text);
    fill(INK, 0, BOTTOM - 12, WIDTH - 1, BOTTOM - 1);
    fill(TRACK, 4, BOTTOM - 4, WIDTH - 5, BOTTOM - 4);
    if (!watch_indexing && !watch_events.failed) for (unsigned i = 0; i < watch_events.count; i++) {
        const ReplayEvent *e = &watch_events.events[i]; int x = 4 + (int)((uint64_t)(WIDTH - 9) * e->tick / (watch.ticks ? watch.ticks : 1));
        fill(e->team ? TEAM_TWO : TEAM_ONE, x, BOTTOM - (e->kind == RE_FLAG ? 11 : e->kind == RE_DEATH ? 6 : 8), x, BOTTOM - 4);
    }
    { int x = 4 + (int)((uint64_t)(WIDTH - 9) * watch_tick / (watch.ticks ? watch.ticks : 1)); fill(WHITE, x, BOTTOM - 11, x, BOTTOM - 2); }
    BltBitMapRastPort(frame, 0, 0, &presentation, 0, 0, WIDTH, 12, 0xc0);
}

void watch_step(uint32_t now)
{
    int steps = 0, k;
    if (marks_open) {
        watch_bookmarks_draw();
        watch_next = now;
        return;
    }
    if (watch_indexing || watch_seeking) {
        uint32_t began = net_ms(); int budget = 8;
        while (budget-- && net_ms() - began < 5) {
            if (watch_indexing) { if (replay_events_step(&watch_events, 1) != 0) { watch_skip_index(); break; } }
            else if (watch_tick < watch_target) {
                InputBits in[MAX_TANKS] = {0}; memcpy(in, watch.inputs + (size_t)watch_tick * watch.tanks, (size_t)watch.tanks);
                game_tick(&game, in); watch_tick++;
            } else { watch_seeking = 0; watch_paused = 1; break; }
        }
        draw_frame(); watch_next = net_ms(); return;
    }
    uint32_t every = (uint32_t)(LOCAL_TICK_MS * 2 / watch_speed);
    if (watch_paused || watch_tick >= watch.ticks) watch_next = now + every;
    while (!watch_paused && watch_tick < watch.ticks && (int32_t)(now - watch_next) >= 0 && steps < 8) {
        InputBits in[MAX_TANKS] = { 0 };
        for (k = 0; k < watch.tanks && k < MAX_TANKS; k++) in[k] = watch.inputs[watch_tick * (uint32_t)watch.tanks + (uint32_t)k];
        game_tick(&game, in);
        watch_tick++;
        watch_next += every;
        steps++;
    }
    if ((int32_t)(now - watch_next) > 500) watch_next = now;   /* (a slow Amiga: no catching up for ever) */
    if ((int32_t)(now - local_draw) >= 0) {
        draw_frame();                                    /* (the strip: draw_frame's, before it's shown) */
        local_draw = now + ONLINE_DRAW_MS;
    }
}

/* ---- MAP EDITOR: the desktop's idea, on the Amiga. An empty map (sand, the border, both bases; the
 * bases can't be painted over), a cursor, seven brushes; F1 the world, F2 the size, F3 a random
 * battlefield to start from, F4 empty again, F5 save (PROGDIR:maps/my-map.ofpmap: LOCAL GAME's MY MAP),
 * F6 save and play it against the computer. Drawn by the game's own renderer: as it will look. */
