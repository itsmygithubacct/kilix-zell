#ifndef ZELL_SCENE_H
#define ZELL_SCENE_H

#include "history.h"
#include "byte.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    ZELL_DIR_DOWN = 0,
    ZELL_DIR_UP = 1,
    ZELL_DIR_LEFT = 2,
    ZELL_DIR_RIGHT = 3
};

enum {
    ZELL_MODE_WALK = 0,
    ZELL_MODE_ROUTE = 1,
    ZELL_MODE_QUESTION = 2,
    ZELL_MODE_TYPE = 3,
    ZELL_MODE_WAIT = 4,
    ZELL_MODE_ANSWER = 5
};

enum {
    ZELL_ROUTE_ASK = 0,
    ZELL_ROUTE_LLM = 1
};

enum {
    ZELL_PRESET_COUNT = 5,
    ZELL_QUESTION_CHOICES = ZELL_PRESET_COUNT + 1
};

enum { ZELL_SYSTEM_MESSAGES=112, ZELL_STAMINA_MESSAGES=80, ZELL_MESSAGES=ZELL_SYSTEM_MESSAGES+ZELL_STAMINA_MESSAGES };
typedef struct { int64_t time; char source[32],text[320]; bool stamina; } zell_message;

typedef struct zell_room_view {
    int logical_x, logical_y, logical_w, logical_h;
    int viewport_x, viewport_y, viewport_w, viewport_h;
    float scale;
    int offset_x, offset_y;
} zell_room_view;

#define ZELL_WINDOWS 4
typedef struct zell_window {
    int generation;
    int open_order;
    int z_order;
    bool used;
    bool minimized;
    bool maximized;
    bool private_surface;
    bool close_requested;
    bool cancel_blocked;
    int owner_service;
    char title[96];
} zell_window;

#define ZELL_PROVIDER_ROWS 32
typedef struct zell_provider_row {
    char id[16];
    int percent;
    char state[16];
    char source[16];
    char plan[16];
} zell_provider_row;

#define ZELL_FLEET_ROWS 8
typedef struct zell_fleet_row {
    char fleet_id[64];
    char display_name[96];
    char project_label[96];
    int worker_count;
    int live_count;
} zell_fleet_row;

#define ZELL_DEBUG_BLOCKS 4
typedef struct zell_debug_block {
    bool enabled;
    char label[32];
} zell_debug_block;

typedef struct zell_controls {
    int move_x;
    int move_y;
    bool run;
    bool launcher;
    bool confirm;
    bool cancel;
    /* Printable ASCII and backspaces in the order they were typed. */
    char edits[256];
    /* F11. Letter f stays a typed character for theater fields. */
    bool fullscreen_key;
    /* One press for the focused theater browser. Releases are not forwarded. */
    bool key_press;
    unsigned key_code;
    unsigned key_modifiers;
    unsigned key_text;
} zell_controls;

typedef struct zell_scene {
    int width;
    int height;
    int scale;
    float x;
    float y;
    float wizard_x;
    float wizard_y;
    int direction;
    int step;
    int step_ticks;
    bool running;
    int flame_tick;
    int mode;
    int menu_index;
    int menu_hold;
    int route;
    char question[240];
    int question_len;
    char answer[6000];
    bool request_ready;
    bool cancel_request;
    bool leave;
    int hp;
    int max_hp;
    int burn;
    int burn_gap;
    int grace;
    char answerer[48];
    bool voice_on;
    bool voice_changed;
    bool history_on;
    bool history_changed;
    int call_count;
    zell_history_call calls[ZELL_HISTORY_CAP];
    unsigned answer_serial;
    int answer_scroll;
    /* Presented frames per second. Zero until a sample exists. The
     * Neuronte build draws it; the other build leaves it unused. */
    int frame_rate;
    bool desktop;
    bool desktop_launch;
    int station;
    int mouse_x, mouse_y;
    bool mouse_valid;
    int room; /* cave, command center, laundry, vault, workshop */
    char launcher_query[64];
    bool restart_needed, music_muted, dj_active;
    bool dictation_on, dictation_changed;
    int notice_count;
    char notice_text[320];
    int stamina, mana, update_age_days, mana_age;
    /* Codex, Claude, Grok: percent left, -1 unknown, -2 waiting on the person. */
    int provider_mana[3];
    bool provider_mana_ready;
    int zoom_ticks;
    int os_health, dirty_files;
    bool disks_ready;
    int disk_count, disk_used[8];
    char disk_labels[8][96];
    bool coding_yolo, coding_yolo_ready, coding_yolo_refresh;
    int weather_state, weather_icon;
    char weather_temperature[24], weather_place[96], weather_condition[64];
    uint32_t *terminal_pixels;
    int terminal_width, terminal_height;
    /* Floating terminal window state. Minimized, its command keeps running
     * and Kilix walks freely; a button on the bottom bar reopens it. */
    bool terminal_maximized, terminal_minimized, terminal_private;
    char terminal_title[96];
    /* A game in the floating terminal: it takes the mouse, and a second
     * Escape within ZELL_TERMINAL_ESC_MS closes it. terminal_mouse holds
     * pointer events for the helper, in band (zell_terminal_pointer). */
    bool terminal_game;
    int64_t terminal_esc_ms;
    char terminal_mouse[512];
    bool mouse_click; /* an unconsumed left press at mouse_x, mouse_y */
    /* Native station dialogue. Helpers exchange bounded frames over pipes. */
    int service_phase; /* 0 working, 1 text, 2 choices, 3 report, 4 finished */
    char service_title[512];
    char service_text[6000];
    char service_input[1024];
    char service_choices[36][320];
    int service_count, service_index, service_scroll;
    bool service_send, service_cancel;
    char service_reply[1026];
    /* L2 calls zell_window_accepts_frame. L3 calls zell_room_view_identity. L5 calls zell_provider_apply. L6 calls zell_fleet_apply. L8 calls zell_notice_show. L9 calls zell_seat_lift. */
    int seat_ticks;
    bool seated;
    zell_room_view room_view;
    int utility_panel,utility_term,message_count,message_scroll;
    bool stamina_messages_only;
    int64_t upgraded_at,bubble_until;
    char bubble[240];
    zell_message messages[ZELL_MESSAGES];
    int command_focus; /* zero for walking, otherwise terminal index + 1 */
    zell_window windows[ZELL_WINDOWS];
    zell_provider_row provider_rows[ZELL_PROVIDER_ROWS];
    int provider_count;
    int provider_generation;
    int provider_check_generation;
    int provider_check_running;
    int fleet_revision;
    int fleet_total;
    int fleet_offset;
    int fleet_count;
    zell_fleet_row fleet_rows[ZELL_FLEET_ROWS];
    bool update_job_active;
    int update_job_generation;
    int update_done;
    int update_total;
    char update_state[16];
    int64_t notice_until_ms;
    char notice_key[64];
    zell_debug_block debug_blocks[ZELL_DEBUG_BLOCKS];
    /* The theater helper asked for the floating terminal. main owns that process. */
    bool theater_install_request;
    bool theater_install_watching;
    bool theater_install_finished;
    int theater_install_code;
    /* Byte, the cave's wandering NPC. Inactive until zell_byte_update. */
    zell_byte byte;
    /* d3, the Game Room's gamer: the same NPC code, inactive until zell_d3_update. */
    zell_byte d3;
} zell_scene;

typedef struct zell_request {
    int route;
    char model[40];
    char question[240];
    char device[32];
} zell_request;

void zell_scene_init(zell_scene *scene, int width, int height);
void zell_scene_resize(zell_scene *scene, int width, int height);
int zell_scale_for(int height);
bool zell_near_wizard(const zell_scene *scene);
void zell_switch_point(int width, int height, float *x, float *y);
bool zell_near_switch(const zell_scene *scene);

/* One simulation step. True when Kilix has walked off the bottom. */
bool zell_edit_text(char *field, size_t capacity, const char *edits);
bool zell_scene_tick(zell_scene *scene, const zell_controls *controls);

bool zell_scene_take_request(zell_scene *scene, zell_request *request);
void zell_scene_finish_request(zell_scene *scene, const char *answer);
void zell_scene_set_answerer(zell_scene *scene, const char *label);

const char *zell_route_label(int route);
const char *zell_question_label(int index);

/* Rows under the Ask field. History off keeps the preset order. History
 * on lists remembered calls, most used first. The next row is the switch. */
int zell_scene_choice_rows(const zell_scene *scene);
const char *zell_scene_choice(const zell_scene *scene, int index);
void zell_history_switch_point(int width, int height, int rows,
                               float *x, float *y);

/* argv is a NULL-terminated list of string literals plus the question.
 * An LLM request with device set also passes --device. Returns the argc,
 * or -1 when the route or question is unusable or argv cannot hold it. */
int zell_request_argv(const zell_request *request, const char **argv, int capacity);

/* Pick one Vulkan device name from `kilix-llm devices` text.
 * A Quadro, GeForce, NVIDIA, or RTX line wins. One listed device is used
 * as-is. Several unmatched devices leave name empty. Returns 1 when set. */
int zell_llm_device_from_list(const char *text, char *name, size_t name_len);

/* Copy the llama-cli reply out of a transcript, after the echoed prompt
 * and without the banner or the timings line. Returns the copied length,
 * 0 when the transcript has no reply text yet, or -1 when text is not
 * that transcript. out may be NULL to measure only. */
int zell_llm_reply(const char *text, char *out, size_t out_len);
int zell_llm_reply_started(const char *text);

#endif
