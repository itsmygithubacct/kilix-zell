#ifndef ZELL_BYTE_H
#define ZELL_BYTE_H
/* Byte, the cave's wandering computer geek. The game side of the brain
 * protocol in .briefs/byte-protocol.md: a child process (kilix-npc-llm
 * ambient) gets one "world" JSON line on stdin when Byte is idle, and
 * answers "act<TAB>place<TAB>speech" lines on stdout. Talking to him and log
 * summaries follow .briefs/byte-talk-protocol.md: "ask" lines answered by
 * "say"/"offer" lines, and a "<logs command> list" child. Nothing here blocks. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define ZELL_BYTE_PLACES 11
#define ZELL_BYTE_LINE_MAX 240
#define ZELL_BYTE_SPEED_FACTOR .6f
/* Kilix is "near" within this many world units. */
#define ZELL_BYTE_NEAR 220.f
#define ZELL_BYTE_WORLD_GAP_MS 6000
/* Give up on a target after this many walking ticks (about 15 s). */
#define ZELL_BYTE_WALK_TIMEOUT 900
/* An open floor row across the cave. A blocked straight walk detours along it. */
#define ZELL_BYTE_CORRIDOR_Y 600.f
/* Talking: Enter opens his menu within this distance of Kilix. */
#define ZELL_BYTE_TALK_NEAR 90.f
#define ZELL_BYTE_ASK_MAX 500     /* bytes the player may type */
#define ZELL_BYTE_SAY_MAX 480     /* bytes of one reply */
#define ZELL_BYTE_READ_MAX 1024   /* longest brain line read; longer ones are dropped */
#define ZELL_BYTE_ASK_TIMEOUT_MS 60000
#define ZELL_BYTE_LIST_TIMEOUT_MS 5000
#define ZELL_BYTE_LIST_BYTES 16384
#define ZELL_BYTE_LOG_ROWS 16
#define ZELL_BYTE_ID_MAX 96
#define ZELL_BYTE_OFFLINE "My brain's offline right now - try again in a bit."
#define ZELL_BYTE_ON_IT "On it! Watch my panel."
#define ZELL_BYTE_SUMMARY_READY "Your summary is ready - it's in my panel."
#define ZELL_BYTE_SUMMARY_FAILED "That summary didn't work out - the details are in my panel."
#define ZELL_BYTE_PANEL_MAX 8192  /* bytes of his panel: an answer or a summary */

typedef struct { const char *id; int station; float x, y; } zell_byte_place;
extern const zell_byte_place zell_byte_places[ZELL_BYTE_PLACES];

enum { ZELL_BYTE_LINE_BAD = 0, ZELL_BYTE_LINE_ACT, ZELL_BYTE_LINE_STATUS, ZELL_BYTE_LINE_ERROR,
       ZELL_BYTE_LINE_SAY, ZELL_BYTE_LINE_OFFER };
/* Conversation screens, each one Escape level above the next. */
enum { ZELL_BYTE_TALK_NONE = 0, ZELL_BYTE_TALK_MENU, ZELL_BYTE_TALK_ASK,
       ZELL_BYTE_TALK_LISTING, ZELL_BYTE_TALK_SOURCES, ZELL_BYTE_TALK_MODELS };
#define ZELL_BYTE_MENU_ITEMS 3

typedef struct { char id[ZELL_BYTE_ID_MAX], title[ZELL_BYTE_ID_MAX]; bool available; } zell_byte_log_row;
typedef struct {
    int sources, models;
    zell_byte_log_row source[ZELL_BYTE_LOG_ROWS], model[ZELL_BYTE_LOG_ROWS];
} zell_byte_logs;

typedef struct zell_byte {
    bool active;      /* set by the first update; ZELL_BYTE=off keeps it false */
    bool disabled;
    float x, y;
    int direction;    /* ZELL_DIR_* */
    int step_ticks;   /* walking animation; 0 when standing */
    int place;        /* index into zell_byte_places, -1 between places */
    int target;       /* -1 when not walking */
    int walk_ticks;
    bool corridor;    /* detouring through the open middle row */
    char speech[ZELL_BYTE_SAY_MAX + 1];
    char last_speech[ZELL_BYTE_SAY_MAX + 1];
    int64_t speech_until_ms;
    int64_t idle_since_ms;
    int64_t last_world_ms;
    int64_t next_wander_ms;
    unsigned rng;
    /* Brain process. */
    bool brain_started, brain_live, brain_error;
    pid_t pid;
    int in_fd, out_fd;
    char rbuf[ZELL_BYTE_READ_MAX + 2];
    size_t rlen;
    bool discarding;
    int acts;         /* act lines applied, for tests and logs */
    /* Conversation. The tick only sets the *_request flags; the update, which
     * has the clock, does the pipes and children. */
    int talk;         /* ZELL_BYTE_TALK_* */
    int talk_back;    /* where Escape from the log menus returns */
    int menu_index, menu_hold, scroll;
    char ask[ZELL_BYTE_ASK_MAX + 1];
    char reply[ZELL_BYTE_PANEL_MAX + 1];  /* last answer or summary, for the dialogue panel */
    bool ask_request, list_request, summarize_request, close_request;
    bool ask_pending, offer_pending;
    int64_t ask_sent_ms;
    int answers;      /* say/offer lines applied */
    /* "<logs> list" child, then the menus it fills. */
    pid_t list_pid;
    int list_fd;
    char list_buf[ZELL_BYTE_LIST_BYTES];
    size_t list_len;
    int64_t list_started_ms;
    zell_byte_logs logs;
    int source_pick, model_pick;
    pid_t list_reap[4];  /* finished or killed list children, reaped without waiting */
    pid_t summarize_pid; /* "<logs> summarize", its output read into reply */
    int summarize_fd;
    int summaries;
} zell_byte;

struct zell_scene;
/* Lowercase slug: letters and digits kept, runs of anything else become '-'. */
void zell_byte_slug(const char *name, char *out, size_t cap);
int zell_byte_place_index(const char *id);
/* Parse one line without its newline. Returns ZELL_BYTE_LINE_*; place and
 * speech are filled for an act line, speech holds the text of status/error. */
int zell_byte_parse_line(const char *line, char *place, size_t place_cap,
                         char *speech, size_t speech_cap);
/* A brain answer to an ask: "say<TAB>reply" or "offer<TAB>logs<TAB>reply".
 * Returns ZELL_BYTE_LINE_SAY, _OFFER or _BAD. A reply over ZELL_BYTE_SAY_MAX
 * bytes is cut at a character boundary. */
int zell_byte_parse_reply(const char *line, char *reply, size_t cap);
/* {"type":"ask","text":...}\n with the text cut to ZELL_BYTE_ASK_MAX bytes. */
int zell_byte_ask_json(const char *text, char *out, size_t cap);
/* The `logs list` JSON. False when it is not that object. Rows with a bad id
 * (empty, leading '-', control bytes, too long) are skipped. */
bool zell_byte_parse_logs(const char *json, zell_byte_logs *out);
/* The logs command words (ZELL_BYTE_LOGS, else from ZELL_BYTE_BRAIN, else
 * "kilix-npc-llm logs") into argv, NULL-terminated. Returns the count. */
int zell_byte_logs_argv(char *buf, size_t cap, char **argv, int max);
/* <logs command...> summarize --source SOURCE --model MODEL, as argv entries.
 * Returns the count, -1 when an id is unusable or it does not fit. */
int zell_byte_summarize_argv(const char *source, const char *model,
                             char *buf, size_t cap, char **argv, int max);
/* What his panel keeps of a finished summary's output: the summary itself,
 * without the "Byte: ..." progress lines, except the ones that say how it
 * ended (failed, empty, saved to). In place; out is the same buffer. */
void zell_byte_tidy_summary(char *text);
bool zell_byte_valid_id(const char *id);
/* Byte is the one Enter talks to: in the cave, within ZELL_BYTE_TALK_NEAR,
 * and nearer than the nearest station. */
bool zell_byte_in_reach(const struct zell_scene *s);
/* Open his menu: he stops and faces Kilix until the conversation ends. */
void zell_byte_open(struct zell_scene *s);
/* One tick of input while the conversation is open (scene mode ZELL_MODE_BYTE). */
struct zell_controls;
void zell_byte_controls(struct zell_scene *s, const struct zell_controls *c);
/* Speech display time: 3 s + 0.3 s per word, at most 12 s. */
int zell_byte_speech_ms(const char *text);
int zell_byte_world_json(const struct zell_scene *s, int64_t now_ms, char *out, size_t cap);
/* Put Byte on the cave floor and reset his state. No process is started. */
void zell_byte_reset(zell_byte *b, int64_t now_ms);
void zell_byte_go(zell_byte *b, int place);
void zell_byte_say(zell_byte *b, const char *text, int64_t now_ms);
/* Apply one brain line. Unknown places and lines are ignored. */
void zell_byte_apply_line(zell_byte *b, const char *line, int64_t now_ms);
/* One walking step (no brain I/O). */
void zell_byte_walk(struct zell_scene *s);
/* Byte's body for Kilix: true when moving Kilix from (fromx,fromy) to (x,y)
 * would bring him inside Byte's radius and nearer than he was. Stepping
 * away is always allowed, so the two can never lock together. */
#define ZELL_BYTE_BODY 28.f
bool zell_byte_blocks_kilix(const struct zell_scene *s, float fromx, float fromy, float x, float y);
bool zell_byte_idle(const zell_byte *b, int64_t now_ms);
/* Per frame: lazily starts the brain, pumps pipes, walks, talks. */
void zell_byte_update(struct zell_scene *s, int64_t now_ms);
/* Sheet frame for this tick: walk rows by direction, row 4 idle/talk. */
int zell_byte_art(const zell_byte *b, int tick);
/* Close pipes, kill and reap the brain. */
void zell_byte_shutdown(zell_byte *b);
#endif
