#ifndef ZELL_BYTE_H
#define ZELL_BYTE_H
/* Byte, the cave's wandering computer geek. The game side of the brain
 * protocol in .briefs/byte-protocol.md: a child process (kilix-npc-llm
 * ambient) gets one "world" JSON line on stdin when Byte is idle, and
 * answers "act<TAB>place<TAB>speech" lines on stdout. Nothing here blocks. */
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

typedef struct { const char *id; int station; float x, y; } zell_byte_place;
extern const zell_byte_place zell_byte_places[ZELL_BYTE_PLACES];

enum { ZELL_BYTE_LINE_BAD = 0, ZELL_BYTE_LINE_ACT, ZELL_BYTE_LINE_STATUS, ZELL_BYTE_LINE_ERROR };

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
    char speech[ZELL_BYTE_LINE_MAX + 1];
    char last_speech[ZELL_BYTE_LINE_MAX + 1];
    int64_t speech_until_ms;
    int64_t idle_since_ms;
    int64_t last_world_ms;
    int64_t next_wander_ms;
    unsigned rng;
    /* Brain process. */
    bool brain_started, brain_live, brain_error;
    pid_t pid;
    int in_fd, out_fd;
    char rbuf[ZELL_BYTE_LINE_MAX + 2];
    size_t rlen;
    bool discarding;
    int acts;         /* act lines applied, for tests and logs */
} zell_byte;

struct zell_scene;
/* Lowercase slug: letters and digits kept, runs of anything else become '-'. */
void zell_byte_slug(const char *name, char *out, size_t cap);
int zell_byte_place_index(const char *id);
/* Parse one line without its newline. Returns ZELL_BYTE_LINE_*; place and
 * speech are filled for an act line, speech holds the text of status/error. */
int zell_byte_parse_line(const char *line, char *place, size_t place_cap,
                         char *speech, size_t speech_cap);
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
