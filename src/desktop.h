#ifndef ZELL_DESKTOP_H
#define ZELL_DESKTOP_H
#include "scene.h"
#define ZELL_VERSION "0.1.1"
#define ZELL_WORLD_W 1536
#define ZELL_WORLD_H 1024
/* Measured chrome. Vitals bars are y=39 h=38, so the HUD ends at row 77.
 * The status strip is the bottom 30 rows. The room fit reserves both. */
#define ZELL_ROOM_VITALS_Y 39
#define ZELL_ROOM_VITALS_H 38
#define ZELL_ROOM_HUD_BOTTOM (ZELL_ROOM_VITALS_Y + ZELL_ROOM_VITALS_H)
#define ZELL_ROOM_STATUS_STRIP 30
#define ZELL_STATIONS 69
/* The Command Center computer that zooms into a usage browser. */
#define ZELL_MANA_CONSOLE 48
#define ZELL_WORKSHOP_COMPUTER 49
#define ZELL_FLEET_BOARD 50
#define ZELL_FLOOR_PANEL 51
/* Cave hatches, in the two rows leading downstairs. */
#define ZELL_COMMAND_HATCH 13
#define ZELL_LAUNDRY_HATCH 14
#define ZELL_VAULT_HATCH 42
#define ZELL_WORKSHOP_HATCH 43
#define ZELL_GAME_HATCH 52
#define ZELL_THEATER_HATCH 53
#define ZELL_MEDITATION_HATCH 54
#define ZELL_LIBRARY_HATCH 55
#define ZELL_DOWNSTAIRS_ROOMS 8
#define ZELL_HATCH_FOOT_OFFSET 14
/* Shell below the Mana readout in the center of the wall. */
#define ZELL_COMMAND_COMPUTER 56
#define ZELL_PUZZLLM_HATCH 57
/* The Game Room's right stool at the chess table. Landing on it opens Chess Bash. */
#define ZELL_CHESS_STOOL 58
/* The Game Room's three arcade cabinets on its back wall: Terminal Lander
 * on the left, PuzzLLM in the middle and Bashed Earth on the right. */
#define ZELL_PUZZLLM_ARCADE 59
#define ZELL_LANDER_ARCADE 60
#define ZELL_TANKS_ARCADE 61
/* The Meditation room's desk computer in front of its right bench. It opens
 * Bonsai Image Generation. The desk is drawn with its feet on DESK_FOOT;
 * the room's foreground has no paint low enough to reach him there. */
#define ZELL_BONSAI_COMPUTER 62
#define ZELL_BONSAI_DESK_X 1280
#define ZELL_BONSAI_DESK_FOOT 700
/* The Game Room's small wall screen left of the cabinets, between the
 * porthole and the copper pipe, over the top of the bookshelf's ivy and
 * below the HUD band. Its station point is the floor at the bookshelf's
 * east end, clear of the chess pieces and the plant; the screen rect is its
 * click target. */
#define ZELL_ARCADE_SETUP 63
/* The Game Room's pool table, painted in the room: Kilix Billiards. Its point
 * is the open floor south of the front rail; the table top and apron are its
 * click targets (zell_pool_table_hit). */
#define ZELL_POOL_TABLE 64
bool zell_pool_table_hit(int x,int y);
/* The Game Room's potted plant against the first arch's pillar, right of the
 * bookshelf: Plant Grower. Drawn with primitives, its pot's foot on PLANT_FOOT
 * and centred on PLANT_X; its point is the open floor south-west of it. */
#define ZELL_POTTED_PLANT 65
#define ZELL_PLANT_X 420
#define ZELL_PLANT_FOOT 404
bool zell_plant_hit(int x,int y);
/* The Game Room's card table on the open floor right of centre, in front of
 * the pool table: card games, Solitaire first. Centred on CARD_TABLE_X with
 * its foot on CARD_TABLE_FOOT; its point is the floor west of it. */
#define ZELL_CARD_TABLE 66
#define ZELL_CARD_TABLE_X 1060
#define ZELL_CARD_TABLE_FOOT 712
bool zell_card_table_hit(int x,int y);
/* The Game Room's fish tank on its stand, on the open floor between the left
 * cabinet and the stairs path: Kilix Fishtank. Centred on FISH_TANK_X, its
 * stand's foot on FISH_TANK_FOOT; its point is the floor in front of it. */
#define ZELL_FISH_TANK 67
#define ZELL_FISH_TANK_X 660
#define ZELL_FISH_TANK_FOOT 600
#define ZELL_FISH_TANK_W 160
#define ZELL_FISH_TANK_H 128
bool zell_fish_tank_hit(int x,int y);
/* The Game Room's painted pinball machine beside the pool table: Kilix
 * Pinball. Its point is the floor in front of its right front leg; its
 * backglass and cabinet are its click targets, below and right of the pool
 * table's. */
#define ZELL_PINBALL_MACHINE 68
bool zell_pinball_hit(int x,int y);
#define ZELL_ARCADE_SETUP_X 296
#define ZELL_ARCADE_SETUP_Y 104
#define ZELL_ARCADE_SETUP_W 60
#define ZELL_ARCADE_SETUP_H 48
/* The Command Center's controller and four worker screens. */
#define ZELL_COMMAND_SCREEN_FIRST 15
#define ZELL_COMMAND_SCREEN_LAST 19
#define ZELL_ZOOM_TICKS 22
#define ZELL_CAVE_STATIONS 15
/* Where the Neuronte lever is drawn, relative to its floor interaction point. */
#define ZELL_SWITCH_WALL_DX 104
#define ZELL_SWITCH_WALL_DY 6
#define ZELL_WALK_SPEED 4.0f
#define ZELL_RUN_SPEED 10.0f
/* Kilix's planted feet, in world pixels around his position. */
#define ZELL_FOOT_RADIUS_X 17
#define ZELL_FOOT_RADIUS_Y 5
#define ZELL_MODE_DESK 6
#define ZELL_MODE_LAUNCHER 7
#define ZELL_MODE_SERVICE 8
/* Talking to Byte: his menu, the ask box, the log menus. */
#define ZELL_MODE_BYTE 9
typedef struct { const char *name, *role; float x,y; int art; } zell_station;
typedef struct { int art, offset_x, offset_y; } zell_actor_pose;
/* actor -1 is Kilix; 0..5 are cave staff, 6/7 Git Wizard/Pilot. */
zell_actor_pose zell_desktop_pose(const zell_scene *s, int actor);
extern const zell_station zell_stations[ZELL_STATIONS];
/* Indexed by destination room (1..8). The closed art is on the station. */
typedef struct { int station, open_art; const char *label; } zell_cave_hatch;
extern const zell_cave_hatch zell_cave_hatches[ZELL_DOWNSTAIRS_ROOMS+1];
int zell_hatch_room(int station);
const zell_cave_hatch *zell_station_hatch(int station);
void zell_desktop_camera(const zell_scene *s, int *x, int *y);
void zell_desktop_init(zell_scene *s);
void zell_desktop_enter_hall(zell_scene *s);
/* How Zell starts the desktop: zell_desktop_init, then the entrance. */
void zell_desktop_start(zell_scene *s);
int zell_desktop_tick(zell_scene *s,const zell_controls *c);
int zell_desktop_near(const zell_scene *s);
bool zell_desktop_station_visible(const zell_scene *s,int station);
/* Walk-on stairs back to the cave, as fractions of the world. */
#define ZELL_STAIRS_LEFT .44f
#define ZELL_STAIRS_RIGHT .56f
/* Where Kilix comes in when Zell starts: on the cave's steps, facing in. */
#define ZELL_HALL_ENTRY_Y .94f
#define ZELL_STAIRS_PAINTED_Y .935f
#define ZELL_STAIRS_CUTOUT_Y .87f
#define ZELL_ROOM_ENTRY_Y .78f
bool zell_desktop_on_stairs(const zell_scene *s);
/* World-unit footprints. The Command Center uses its wall and floor-panel layouts. */
bool zell_desktop_blocked(const zell_scene *s,float x,float y);
/* North edge of the walkable floor. Rooms 1–4 keep the old corridor. */
float zell_desktop_north(int room);
int zell_desktop_block_count(const zell_scene *s);
void zell_desktop_block_rect(const zell_scene *s,int index,float *x0,float *y0,float *x1,float *y1);
int zell_desktop_block_table(int index,int *room,float *x0,float *y0,float *x1,float *y1);
bool zell_desktop_station_in_front(const zell_scene *s,int station);
/* Kilix's walking sprite is drawn this many world pixels tall. */
#define ZELL_KILIX_DRAW_HEIGHT 84
/* True when any of the room's full-canvas foreground is drawn over Kilix. */
bool zell_desktop_foreground_in_front(const zell_scene *s);
/* Rooms whose foreground is ordered pixel by pixel against his feet. */
bool zell_desktop_foreground_by_depth(int room);
/* The floor row a foreground pixel stands on, or -1 where it is clear. */
int zell_desktop_front_depth(int room,int x,int y);
bool zell_desktop_kilix_box(const zell_scene *s,int *x0,int *y0,int *x1,int *y1);
/* A pixel this opaque belongs to a piece of furniture; runs of them bridge
 * gaps this tall, such as between a stool's cushion and its stretchers. */
#define ZELL_FRONT_SOLID 96u
#define ZELL_FRONT_RUN_GAP 40
float zell_desktop_speed_factor(const zell_scene *s);
int zell_desktop_launcher_count(const zell_scene *s);
int zell_desktop_launcher_station(const zell_scene *s,int index);
int zell_desktop_launcher_action(const zell_scene *s,int index);
void zell_desktop_launcher_label(const zell_scene *s,int index,char *text,size_t capacity);
int zell_desktop_actions(int station);
/* Floating terminal window. The same rectangles are drawn and hit-tested. */
typedef struct { int x, y, w, h; } zell_rect;
/* World-space monitor geometry shared by drawing, collision and picking. */
void zell_monitor_layout(int screen,zell_rect *frame,zell_rect *display);
void zell_mana_console_layout(zell_rect *frame,zell_rect *display);
void zell_command_computer_layout(zell_rect *frame,zell_rect *display);
enum { ZELL_COMMAND_TERMS=6, ZELL_COMMAND_SHELL=5, ZELL_FLOOR_PANELS=4, ZELL_MAINT_ACTIONS=5,
       ZELL_ALL_TERMS=ZELL_COMMAND_TERMS+ZELL_MAINT_ACTIONS };
enum { ZELL_MESSAGES_PANEL=1, ZELL_UPDATES_PANEL=2 };
typedef struct {
 zell_rect messages,updates,box,close,older,newer,all,stamina,action[ZELL_MAINT_ACTIONS],body;
} zell_utility_layout;
void zell_utility_rects(const zell_scene *s,zell_utility_layout *layout);
bool zell_utility_hit(const zell_scene *s,int x,int y);
void zell_message_add(zell_scene *s,int64_t stamp,const char *source,const char *text,bool stamina);
void zell_messages_scroll(zell_scene *s,int step);
int zell_input_terminal(const zell_scene *s);
void zell_command_term_layout(int index,zell_rect *frame,zell_rect *body);
zell_rect zell_command_wall_bounds(void);
zell_rect zell_bonsai_desk_rect(void);
void zell_command_focus(zell_scene *s,int index);
/* The Key Master's two lines, shown while Kilix is beside him. He stands in
 * the bottom right corner, with the fleet panel above him and the tunnel to
 * his right, so his lines go in the strip under that panel, ending left of
 * where Kilix can stand beside him. World pixels: the right edge of both
 * boxes and the top of the first. */
#define ZELL_KEY_MASTER_X 1348
#define ZELL_KEY_MASTER_LABEL_RIGHT (ZELL_KEY_MASTER_X-134)
#define ZELL_KEY_MASTER_LABEL_TOP 903
#define ZELL_KEY_MASTER_HINT "Enter: encrypted secret vault"
/* The lower tunnel mouths face each other across the landing. Horizontal
 * distances are measured from the nearer edge of the room, in world pixels. */
#define ZELL_COMMAND_SIDE_WALL 56
#define ZELL_COMMAND_RETURN_X 160
#define ZELL_COMMAND_OPENING_TOP 820
#define ZELL_COMMAND_LANDING_Y 878
#define ZELL_COMMAND_OPENING_BOTTOM 905
#define ZELL_COMMAND_OPENING_DEPTH 108
/* Rooms through the Command Center's openings: a Kilix tab of two panes on
 * the left, of four on the right, side by side, across the whole Zell pane.
 * Along the top is a walkway for Kilix, with buttons over each pane that
 * start a coding agent in it; under it each pane has a title bar, then its
 * cells. Clicking a pane gives it the keys; clicking the walkway gives them
 * back to Kilix. The way back is a thin green line at the walkway's end on
 * the side he came in by. In canvas pixels: */
#define ZELL_ROOM_PANES_LEFT 9
#define ZELL_ROOM_PANES_RIGHT 10
#define ZELL_ROOM_IS_PANES(room) ((room)==ZELL_ROOM_PANES_LEFT||(room)==ZELL_ROOM_PANES_RIGHT)
#define ZELL_PANES_WALK_H 64
#define ZELL_PANES_CHROME_H 20
#define ZELL_PANES_CELLS_Y (ZELL_PANES_WALK_H+ZELL_PANES_CHROME_H)
#define ZELL_PANES_EXIT_H ZELL_PANES_WALK_H
#define ZELL_PANES_EXIT_W 3
#define ZELL_PANES_EXIT_RGB 0x3ee07cu
/* Kilix stands on the walkway, feet at FEET_Y, drawn KILIX_H high, his feet
 * at least SIDE from either end. */
#define ZELL_PANES_FEET_Y 58
#define ZELL_PANES_KILIX_H 52
#define ZELL_PANES_SIDE 24
/* The agent buttons on the walkway's back wall. */
#define ZELL_PANES_BUTTON_Y 6
#define ZELL_PANES_BUTTON_H 22
#define ZELL_PANES_AGENTS 6
/* Elsewhere Zell's picture is at most 1600x1000; a pane room is as wide and
 * high as its pane, up to this. */
#define ZELL_PANES_MAX_W 3840
#define ZELL_PANES_MAX_H 2160
/* A pane's scrollbar is the right BAR_W pixels of its cells, while it has
 * rows scrolled out of view; its thumb is at least BAR_MIN high. */
#define ZELL_PANES_BAR_W 10
#define ZELL_PANES_BAR_MIN 16
/* Title-bar buttons, right to left: Restart, Zoom, and End (back to the
 * live rows, only while scrolled back). */
enum { ZELL_PANES_ZOOM, ZELL_PANES_RESTART, ZELL_PANES_END };
void zell_panes_frame_limits(int room,int *max_w,int *max_h);
int zell_panes_count(int room);
/* Side the exit line is on: -1 left, 1 right, 0 not a pane room. */
int zell_panes_exit_side(int room);
void zell_panes_exit_rect(const zell_scene *s,zell_rect *r);
/* Walk in, walk back out. Both place Kilix just inside the room. */
void zell_panes_enter(zell_scene *s,int room);
void zell_panes_leave(zell_scene *s);
int zell_panes_tick(zell_scene *s,const zell_controls *c);
/* The helper process: started by the pump while a pane room is shown. */
void zell_panes_pump(zell_scene *s);
void zell_panes_shutdown(void);
/* Bytes typed in a pane room, for the focused pane. */
void zell_panes_key(const unsigned char *bytes,size_t count);
bool zell_panes_click(zell_scene *s);
/* A pointer report in a pane room: buttons as SGR sends them (low bits the
 * button, +4 Shift, +8 Alt, +16 Ctrl, +32 motion, +64 wheel), x and y in
 * Zell's pixels, release for the report ending in m. Presses, drags and the
 * wheel over a pane's cells go to its program or select text there; the
 * scrollbar moves the rows shown. False if the panes did not take it. */
bool zell_panes_pointer(zell_scene *s,unsigned buttons,int x,int y,bool release);
/* Text pasted into Zell, for the pane with the keys; false if no pane has
 * them. Sent to the helper over the next pumps. */
bool zell_panes_paste(const zell_scene *s,const char *bytes,size_t count);
#define ZELL_PANES_PASTE_MAX (4u<<20)
/* Shift with Page Up, Page Down, Home or End while a pane has the keys
 * scrolls it (or, on its alternate screen, goes to its program). */
bool zell_panes_scroll_key(const zell_scene *s,uint32_t key,uint32_t modifiers);
/* A pane's rows as the helper last said: kept, first shown, shown. False
 * until it has said. */
bool zell_panes_scrollback(int room,int index,uint64_t out[3]);
/* Rows scrolled out of view below the ones shown. */
uint64_t zell_panes_lines_back(int room,int index);
/* Its scrollbar's track and thumb, empty while there is nothing to show. */
void zell_panes_scrollbar_rect(const zell_scene *s,int index,zell_rect *track,zell_rect *thumb);
/* The pane whose scrollbar the pointer is on, or that is being dragged;
 * -1 for none. */
int zell_panes_bar_hover(void);
/* Text selected in a pane, as the escape sequence that puts it on the
 * outer terminal's clipboard (OSC 52), once the helper has sent all of it.
 * main writes it and says so. */
const char *zell_panes_copy_sequence(size_t *length);
void zell_panes_copy_written(void);
/* Who has the keys in a pane room: a pane (after a click on it) or Kilix
 * (on the way in, and after a click on the walkway). */
bool zell_panes_keys_to_pane(void);
/* What a key does there: the pane's, Kilix presses the button he stands
 * on (Enter or Space), or nothing. Kilix walks on the arrows only while
 * he has the keys. */
enum { ZELL_PANES_KEY_NONE, ZELL_PANES_KEY_PANE, ZELL_PANES_KEY_PRESS };
int zell_panes_route(bool press_key);
/* Kilix presses what he aims at (zell_panes_aim); false if nothing. */
bool zell_panes_press(zell_scene *s);
/* What Enter presses where Kilix stands: of an agent button (index,
 * agent), the plaque in a pane's middle (index) and a title-bar button
 * below him (index, button), the one whose middle is nearest him; else the
 * pane itself (index), or nothing. Nothing while a pane has the keys. */
enum { ZELL_PANES_AIM_NONE, ZELL_PANES_AIM_AGENT, ZELL_PANES_AIM_PAD, ZELL_PANES_AIM_CHROME, ZELL_PANES_AIM_PANE, ZELL_PANES_AIM_HOTKEYS };
int zell_panes_aim(const zell_scene *s,int *index,int *which);
/* The plaque: ZELL_PANES_PAD_W wide at the pane's middle, on panes at least
 * ZELL_PANES_PAD_MIN wide; w is 0 otherwise. */
#define ZELL_PANES_PAD_W 48
#define ZELL_PANES_PAD_MIN 160
void zell_panes_pad_rect(const zell_scene *s,int index,zell_rect *r);
/* The latest picture of the shown room, or NULL. */
const uint32_t *zell_panes_frame(int room,int *width,int *height);
/* Why there is no picture, or "". */
const char *zell_panes_error(void);
/* Terminal cells under the walkway and title bars: 8x16 pixels, at most
 * 480x135. */
void zell_panes_cells(int width,int height,int *cols,int *rows);
/* Pane index's cells, title bar and walkway part, in canvas pixels; w is 0
 * for a pane hidden by another one's zoom. */
void zell_panes_pane_rect(const zell_scene *s,int index,zell_rect *r);
void zell_panes_chrome_rect(const zell_scene *s,int index,zell_rect *r);
/* Its title bar's buttons: 0 zoom, 1 restart. */
void zell_panes_chrome_button(const zell_scene *s,int index,int button,zell_rect *r);
/* The pane a canvas x is over; a separator belongs to the pane on its left. */
int zell_panes_pane_at(const zell_scene *s,int x);
/* Alt and an arrow: from a pane, Left and Right give the keys to the pane
 * beside it and Up gives them to Kilix, over that pane; from the walkway,
 * Left and Right take Kilix over the pane beside the one he is over, and
 * Down gives the keys to the pane he is over. Not to panes a zoom hides.
 * False outside a pane room. */
bool zell_panes_move(zell_scene *s,int dx,int dy);
/* Ctrl+Tab (step 1) and Ctrl+Shift+Tab (-1); Ctrl+Alt+Z. */
bool zell_panes_cycle(zell_scene *s,int step);
bool zell_panes_zoom_key(zell_scene *s);
/* The Hotkeys button on the walkway (w 0 when the room is too narrow), and
 * the window it opens: what it says, a line each. */
#define ZELL_PANES_HOTKEYS_LABEL "Hotkeys"
void zell_panes_hotkeys_rect(const zell_scene *s,zell_rect *r);
bool zell_panes_hotkeys_open(void);
void zell_panes_hotkeys_show(bool open);
#define ZELL_PANES_HOTKEYS_LINE_H 18
#define ZELL_PANES_HOTKEYS_EDGES 56 /* its title above the lines, a margin below */
int zell_panes_hotkeys_fit(int height);
int zell_panes_hotkeys_top(int height);
void zell_panes_hotkeys_scroll(const zell_scene *s,int lines);
extern const char *const zell_panes_hotkeys_text[];
extern const int zell_panes_hotkeys_lines;
/* Agent button `agent` over pane index; w is 0 when it does not fit. */
void zell_panes_button_rect(const zell_scene *s,int index,int agent,zell_rect *r);
int zell_panes_agent_count(void);
const char *zell_panes_agent_label(int agent);
/* What the helper says a pane runs ("" until it says), a notice it gave
 * for one (NULL once it is 4 seconds old), and whether its restart button
 * waits for the second click (3 seconds). */
const char *zell_panes_title(int room,int index);
const char *zell_panes_notice(int room,int index);
bool zell_panes_confirming(int room,int index);
int zell_panes_focus(int room);
int zell_panes_zoom(int room);
/* Pane-protocol lines, for tests: what the pump would send next, and a
 * line as if the helper had written it. */
const char *zell_panes_pending(void);
int zell_panes_room_line(int room,int cols,int rows,char *out,size_t capacity);
void zell_panes_test_line(const char *line);
void zell_panes_test_room(zell_scene *s);
int zell_panes_test_grow_pipe(int fd);
void zell_panes_test_read(int fd);
/* Paste lines still to go to the helper; tests drain them as a pump would. */
size_t zell_panes_paste_left(void);
void zell_panes_test_drain(void);
void zell_panes_test_reset(void);
void zell_panes_test_copy(void *map);
void zell_panes_test_fail(const char *text);
size_t zell_panes_map_bytes(void);
void zell_command_switch_layout(int index,zell_rect *frame);
/* World frame and glass for floor panel 0 (YOLO), 1 (agents), or 2 (spare).
 * Panels 0 and 1 use the command-switch rectangles. glass may be NULL. */
void zell_floor_panel_layout(int index,zell_rect *frame,zell_rect *glass);
bool zell_desktop_click(zell_scene *s);
/* Left edge of the bottom row of minimized-window buttons. */
#define ZELL_WINDOW_ROW_X 12
/* The DJ task that opens a text browser in the floating window. */
#define ZELL_DJ_STATION 4
#define ZELL_DJ_BROWSER_ACTION 9
typedef struct { zell_rect frame, image, minimize, maximize, close, tab; } zell_terminal_layout;
void zell_terminal_layout_for(const zell_scene *s,int width,int height,zell_terminal_layout *out);
void zell_terminal_cells(const zell_scene *s,int *cols,int *rows);
bool zell_terminal_click(zell_scene *s);
/* A game window's pointer event at screen x, y (buttons as the outer
 * terminal reported them): queued for the helper as ESC _ zm;b;col;row;M|m
 * ESC \ in window cells from 1. False when it is not over the picture. */
bool zell_terminal_pointer(zell_scene *s,unsigned buttons,int x,int y,bool release);
/* An Escape pressed at ms in the floating terminal: true when it closes a
 * game window (the second within ZELL_TERMINAL_ESC_MS), false when the
 * program should get it. */
#define ZELL_TERMINAL_ESC_MS 450
bool zell_terminal_escape(zell_scene *s,int64_t ms);
void zell_terminal_restore(zell_scene *s);
const char *zell_desktop_action(int station,int index);
/* L3 replaces zell_room_view_identity with the fit in src/desktop_command.inc. */
void zell_room_view_identity(zell_scene *s);
void zell_world_to_screen(const zell_scene *s,float world_x,float world_y,float *screen_x,float *screen_y);
void zell_screen_to_world(const zell_scene *s,float screen_x,float screen_y,float *world_x,float *world_y);
bool zell_window_accepts_frame(const zell_scene *s,int slot,int generation);
/* Sixteen ticks from the floor in front of the stool to the seat. */
#define ZELL_SEAT_HOP_TICKS 16
#define ZELL_SEAT_LIFT_PEAK 22
#define ZELL_SEAT_SIT_DROP 10
int zell_seat_lift(int tick);
int zell_seat_draw_dy(const zell_scene *s);
void zell_workshop_floor_point(float *x,float *y);
void zell_workshop_seat_point(float *x,float *y);
void zell_chess_floor_point(float *x,float *y);
/* An arcade cabinet's game name, or NULL for any other station. */
const char *zell_arcade_game(int station);
/* Dialogue portraits (assets/v0.1.2/portraits), compiled at
 * ZELL_ART_PORTRAIT + id in this order. */
enum { ZELL_PORTRAIT_NONE=-1, ZELL_PORTRAIT_WIZARD, ZELL_PORTRAIT_ARCHIVIST, ZELL_PORTRAIT_ADMINISTRATOR,
       ZELL_PORTRAIT_HOUSEKEEPER, ZELL_PORTRAIT_DJ, ZELL_PORTRAIT_LIBRARIAN, ZELL_PORTRAIT_GIT_WIZARD,
       ZELL_PORTRAIT_PILOT, ZELL_PORTRAIT_KEY_MASTER, ZELL_PORTRAIT_GATEKEEPER, ZELL_PORTRAIT_SIGNALMAN,
       ZELL_PORTRAIT_MERCHANT, ZELL_PORTRAIT_HERALD, ZELL_PORTRAIT_SENTINEL, ZELL_PORTRAIT_PORTER,
       ZELL_PORTRAIT_LAUNDRESS, ZELL_PORTRAIT_TIMEKEEPER, ZELL_PORTRAIT_VAULT_KEEPER, ZELL_PORTRAIT_TINKERER,
       ZELL_PORTRAIT_BYTE, ZELL_PORTRAIT_D3, ZELL_PORTRAIT_KILIX, ZELL_PORTRAITS };
#define ZELL_PORTRAIT_SIZE 96      /* panels */
#define ZELL_PORTRAIT_BUBBLE 44    /* speech bubbles and beside the ask box */
#define ZELL_PORTRAIT_GAP 14       /* between the frame and the text column */
#define ZELL_PORTRAIT_MIN_WIDTH 360 /* narrower text areas show no portrait */
/* The portrait's file id ("git-wizard"), NULL when out of range. */
const char *zell_portrait_id(int portrait);
/* The staff member who speaks for a station, or ZELL_PORTRAIT_NONE for
 * objects (computers, hatches, cabinets, switches, screens, drives). */
int zell_station_portrait(int station);
/* How far a text column of this width moves right for a portrait of size
 * (ZELL_PORTRAIT_SIZE or _BUBBLE): size+GAP, or 0 when the column is under
 * ZELL_PORTRAIT_MIN_WIDTH or there is no portrait. */
int zell_portrait_indent(int text_width,int portrait,int size);
/* Cabinet configuration from arcade-cabinets.txt (written by desktop.py):
 * lines "left|middle|right<TAB>game-id<TAB>Title". A missing, unknown or
 * malformed line keeps that cabinet's default. */
#define ZELL_ARCADES 3
#define ZELL_ARCADE_TITLE_MAX 32
void zell_arcade_config_parse(const char *text);
/* The catalog id a cabinet plays ("terminal-lander"), NULL for other stations. */
const char *zell_arcade_game_id(int station);
/* A cabinet's monitor glass and painted body in world pixels; empty otherwise. */
zell_rect zell_arcade_screen(int station);
zell_rect zell_arcade_body(int station);
/* The water the fish swim in, in world pixels. */
zell_rect zell_fish_water(void);
/* Fish i (0..ZELL_FISH_COUNT-1) at a scene tick: its top-left in world
 * pixels, facing right or left, and its tail frame. A pure function of the
 * tick, so the tank needs no state and is still while it is not drawn. */
#define ZELL_FISH_COUNT 6
#define ZELL_FISH_W 15
#define ZELL_FISH_H 10
typedef struct { float x,y; bool right; int frame; } zell_fish;
zell_fish zell_fish_at(int i,unsigned tick);
/* Attract-screen art for a game id: ZELL_ART_ARCADE+n, or -1 (a generic
 * screen is drawn instead). */
#define ZELL_ARCADE_ARTS 20
int zell_arcade_art(const char *id);
const char *zell_arcade_art_id(int index);
/* The bottom band's blink: 0 off, 1 PRESS START, 2 INSERT COIN. Lit for the
 * first BLINK_ON_MS of each second; the message alternates every MESSAGE_MS. */
#define ZELL_ARCADE_BLINK_ON_MS 600
#define ZELL_ARCADE_MESSAGE_MS 4000
int zell_arcade_blink(int64_t ms);
/* The title in capitals, cut to max_px of 8 px cells (at a word break when
 * that keeps most of it). Returns its width in pixels. */
int zell_arcade_title_fit(const char *title,int max_px,char *out,size_t cap);
/* Whether the monitors' text is readable at this room view scale. */
#define ZELL_ARCADE_TEXT_MIN_PX 12.f
bool zell_arcade_text_visible(float view_scale);
/* Re-reads the file under the Zell state directory; no file means defaults. */
void zell_arcade_config_load(void);
const char *zell_arcade_config_path(void);
void zell_chess_seat_point(float *x,float *y);
/* World row where the chess stool's front starts covering him once seated. */
#define ZELL_CHESS_FRONT_TOP 528
bool zell_provider_apply(zell_scene *s,const char *text);
bool zell_provider_check_apply(zell_scene *s,const char *text);
bool zell_fleet_apply(zell_scene *s,const char *text);
/* Display-only board beside worker screen 4. Station 50 stays non-interactive. */
void zell_fleet_board_layout(zell_rect *board);
bool zell_fleet_board_line(const zell_scene *s,int index,char *text,size_t capacity);
bool zell_update_apply(zell_scene *s,const char *text);
/* Monotonic milliseconds. zell_notice_set_clock pins this for tests. */
int64_t zell_notice_clock_ms(void);
void zell_notice_set_clock(int64_t ms);
/* Empty text clears the deadline. The same text again does not move it. */
void zell_notice_apply(zell_scene *s,const char *text);
/* Theater helper, separate from the station service. Draw is screen-space. */
struct sr_canvas;
void zell_theater_draw(const zell_scene *s,struct sr_canvas *canvas);
int zell_theater_input(zell_scene *s,const zell_controls *c);
bool zell_theater_click(zell_scene *s);
bool zell_theater_typing(const zell_scene *s);
void zell_theater_shutdown(void);
bool zell_theater_install_json(char *dst,size_t cap);
bool zell_theater_install_action_ok(const char *browser,const char *action,const char *deb);
bool zell_theater_wants_keys(const zell_scene *s);
void zell_theater_fullscreen_layout(int width,int height,zell_rect *picture,zell_rect *caption,zell_rect *help,zell_rect *drop);
int zell_theater_listing_count(void);
const char *zell_theater_listing_path(int index);
const char *zell_theater_picture(void);
const char *zell_theater_queue_label(int index);
bool zell_theater_playing(void);
bool zell_theater_help_open(void);
bool zell_theater_queue_nav(int width,int height,int dir,zell_rect *out);
void zell_ui_fill(struct sr_canvas *canvas,int x,int y,int w,int h,uint32_t color,float alpha);
void zell_ui_stroke(struct sr_canvas *canvas,int x,int y,int w,int h,float thickness,uint32_t color,float alpha);
void zell_ui_text(struct sr_canvas *canvas,int x,int y,const char *text,uint32_t color,int width);
void zell_ui_blit(struct sr_canvas *canvas,int dx,int dy,int dw,int dh,const uint32_t *pixels,int src_w,int src_h);
int zell_theater_copy_frame(const void *map,size_t map_bytes,uint32_t want_generation,uint32_t *last_seq,uint32_t *dst,size_t dst_pixels,int *out_w,int *out_h);
void zell_theater_contain(int src_w,int src_h,int dest_w,int dest_h,int *x,int *y,int *w,int *h);
void zell_theater_video_rect(zell_rect *r);
void zell_theater_caption_rect(zell_rect *r);
/* Screen bar and the one or two glyph rows drawn inside it. An unused row has h 0. */
void zell_theater_caption_screen(const zell_scene *s,int width,int height,zell_rect *bar,zell_rect *line0,zell_rect *line1);
void zell_theater_remote_rect(zell_rect *r);
void zell_theater_queue_rect(int index,int width,int height,zell_rect *r);
int zell_theater_format_open_file(char *dst,size_t cap,const char *id,const char *path);
void zell_theater_test_reset(void);
int zell_theater_apply_line(zell_scene *s,const char *line);
bool zell_theater_submit(zell_scene *s,const char *json);
bool zell_theater_menu_open(void);
bool zell_theater_fullscreen(void);
int zell_theater_queue_count(void);
const char *zell_theater_error(void);
const char *zell_theater_caption(void);
const char *zell_theater_last_command(void);
void zell_theater_menu_layout(const zell_scene *s,zell_rect *panel,zell_rect *rows,int row_cap,int *row_count);
int zell_theater_present(const void *map,size_t map_bytes);
/* The outer terminal's input, split into keys, pointer reports and pastes
 * (see desktop_input_scan.inc). */
#define ZELL_INPUT_PASTE_MAX (4u<<20)
/* An escape held this long with nothing after it goes on as keys. */
#define ZELL_INPUT_ESCAPE_MS 30
/* A paste with no byte for this long has lost its end: it is dropped. */
#define ZELL_INPUT_PASTE_IDLE_MS 5000
/* The count given with no bytes for a paste whose end never came. */
#define ZELL_INPUT_PASTE_UNENDED ((size_t)-1)
/* Lines a paste would make: 0 with no line break in it (CR, LF or CR LF),
 * else the breaks, and one more for text after the last. */
size_t zell_paste_lines(const char *bytes,size_t count);
/* How long a paste of more than one line waits to be let through. */
#define ZELL_PASTE_ASK_MS 8000
/* A notice on the pane with the keys in the room shown, for ms. */
void zell_panes_tell(const zell_scene *s,const char *text,int64_t ms);
typedef struct {
    void (*keys)(void *user,const char *bytes,size_t count);
    void (*pointer)(void *user,unsigned buttons,int x,int y,bool release);
    void (*paste)(void *user,const char *bytes,size_t count);
    void *user;
} zell_input_sinks;
typedef struct {
    char pending[96];
    size_t used;
    int64_t changed;
    bool pasting,paste_over;
    char *paste;
    size_t paste_n,paste_cap,end_match;
} zell_input;
void zell_input_feed(zell_input *in,const zell_input_sinks *sinks,const char *bytes,size_t count,int64_t now);
void zell_input_idle(zell_input *in,const zell_input_sinks *sinks,int64_t now);
bool zell_input_pasting(const zell_input *in);
void zell_input_free(zell_input *in);

#endif
