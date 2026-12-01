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

/* One wandering kilix-npc-llm NPC. Byte and d3 are two instances of the
 * same code with their own room, places, brain, offer and art. */
typedef struct zell_npc_def {
    const char *name;        /* "Byte", shown in panels and hints */
    const char *title;       /* panel title, "BYTE / COMPUTER GEEK" */
    const char *greeting;    /* the menu's line under the title */
    const char *ask_hint;    /* the talk panel's empty line */
    const char *menu[3];     /* Talk, his offer, Never mind */
    int room;                /* the only room he lives and walks in */
    const char *room_id;     /* the world line's "room" */
    const zell_byte_place *places;
    int place_count, start_place;
    float corridor_y;        /* an open floor row across his room */
    const char *brain_env;   /* ZELL_BYTE_BRAIN */
    const char *enable_env;  /* ZELL_BYTE (off disables him) */
    const char *doc;         /* byte.json beside the binary */
    const char *offer;       /* the offer kind he answers: "logs" or "games" */
    int art_walk, art_idle;
} zell_npc_def;
extern const zell_npc_def zell_byte_def, zell_d3_def;

/* d3, the Game Room's extreme gamer. Floor points by the room's furniture. */
#define ZELL_D3_PLACES 9
extern const zell_byte_place zell_d3_places[ZELL_D3_PLACES];
/* The d3 models he can bring to Pong, quickest first; 2b is the default. */
#define ZELL_D3_MODELS 8  /* d3's sizes, then the other model players */
extern const char *const zell_d3_models[ZELL_D3_MODELS];
extern const char *const zell_d3_model_titles[ZELL_D3_MODELS];
#define ZELL_D3_HYPE "Let's gooo! Pong's up in a new tab - you're left, I'm right. No mercy!"
#define ZELL_D3_NEEDS_BUILD "I need the new Pong build with d3 in it - set ZELL_PONG to it, bro."
#define ZELL_D3_PONG_FAILED "Pong wouldn't start. Rematch in a sec?"
/* d3-last-match.txt, written by desktop.py after a match: one line
 * "<id>\t<win|loss|quit>\t<d3>-<player>" from d3's side. */
#define ZELL_D3_MATCH_CHECK_MS 5000

enum { ZELL_BYTE_LINE_BAD = 0, ZELL_BYTE_LINE_ACT, ZELL_BYTE_LINE_STATUS, ZELL_BYTE_LINE_ERROR,
       ZELL_BYTE_LINE_SAY, ZELL_BYTE_LINE_OFFER };
/* Conversation screens, each one Escape level above the next. */
enum { ZELL_BYTE_TALK_NONE = 0, ZELL_BYTE_TALK_MENU, ZELL_BYTE_TALK_ASK,
       ZELL_BYTE_TALK_LISTING, ZELL_BYTE_TALK_SOURCES, ZELL_BYTE_TALK_MODELS,
       ZELL_BYTE_TALK_PONG };
#define ZELL_BYTE_MENU_ITEMS 3

typedef struct { char id[ZELL_BYTE_ID_MAX], title[ZELL_BYTE_ID_MAX]; bool available; } zell_byte_log_row;
typedef struct {
    int sources, models;
    zell_byte_log_row source[ZELL_BYTE_LOG_ROWS], model[ZELL_BYTE_LOG_ROWS];
} zell_byte_logs;

typedef struct zell_byte {
    const zell_npc_def *def; /* NULL is Byte */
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
    /* d3's Pong: the helper that opens the tab, and the last match seen. */
    bool pong_request;
    int pong_model;
    pid_t pong_pid;
    int pongs;
    char match_seen[48];
    bool match_ready;
    int64_t match_check_ms;
    int last_room;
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

/* ---- any NPC, and d3 ---- */
/* The NPC whose conversation is open (Byte when none is). */
zell_byte *zell_npc_talker(struct zell_scene *s);
/* zell_byte_parse_reply for an NPC whose offer kind is offer ("logs"/"games"). */
int zell_npc_parse_reply(const char *line, char *reply, size_t cap, const char *offer);
int zell_npc_world_json(const struct zell_scene *s, const zell_byte *b, int64_t now_ms, char *out, size_t cap);
int zell_npc_place_index(const zell_npc_def *def, const char *id);
void zell_npc_walk(struct zell_scene *s, zell_byte *b);
bool zell_d3_in_reach(const struct zell_scene *s);
void zell_d3_open(struct zell_scene *s);
/* Per frame, like zell_byte_update; ZELL_D3=off keeps him away. */
void zell_d3_update(struct zell_scene *s, int64_t now_ms);
/* The helper that opens Pong: $ZELL_D3_PONG_HELPER, else python3
 * <tools>/desktop.py; then --d3-pong MODEL. Returns the count, -1 on a bad model. */
int zell_d3_pong_argv(int model, char *buf, size_t cap, char **argv, int max);
/* One d3-last-match.txt line. False on anything malformed. */
bool zell_d3_parse_match(const char *text, char *id, size_t id_cap, char *result, size_t result_cap,
                         int *d3_score, int *player_score);
/* What d3 says about that match. */
void zell_d3_match_line(const char *result, int d3_score, int player_score, char *out, size_t cap);
const char *zell_d3_match_path(void);

#endif
