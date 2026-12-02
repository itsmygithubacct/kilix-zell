#include "draw.h"
#include "desktop.h"
#ifdef ZELL_RENDER_NEURONTE
#include "draw_neuronte.h"
#endif
#include "history.h"
#include "model.h"
#include "router.h"
#include "runtime.h"
#include "scene.h"
#include "voice.h"

#include "kitty_framebuffer.h"
#include "kitty_keyboard_posix.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

static kittyfb_session framebuffer;
static kittykb_terminal keyboard;
static volatile sig_atomic_t stop_requested;

static void on_signal(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

/* Zell stops as it does on SIGTERM when its window closes (SIGHUP) or a
 * quit is asked (SIGQUIT) too, so it gives Kilix back the keys a pane room
 * took. */
static void catch_stop_signals(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof action);
    action.sa_handler = on_signal;
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGHUP, &action, NULL);
    sigaction(SIGQUIT, &action, NULL);
}

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

#include "command_term.h"
#include "desktop_input.inc"

/* Samples the present loop twice a second. The first half second stays 0. */
static void note_frame(zell_scene *scene)
{
    static int64_t window_ms;
    static int frames;
    int64_t now = now_ms();
    int64_t elapsed;
    int rate;

    if (window_ms == 0) {
        window_ms = now;
    }
    frames += 1;
    elapsed = now - window_ms;
    if (elapsed < 500) {
        return;
    }
    rate = (int)((int64_t)frames * 1000 / elapsed);
    if (rate < 1) {
        rate = 1;
    }
    if (rate > 999) {
        rate = 999;
    }
    scene->frame_rate = rate;
    frames = 0;
    window_ms = now;
}

enum { ZELL_PHASE_ASK = 0, ZELL_PHASE_LLM = 1 };

typedef struct zell_proc {
    pid_t pid;
    int out_fd;
    int err_fd;
    int64_t started_ms;
    int limit_ms;
    bool active;
} zell_proc;

typedef struct zell_turn {
    zell_request request;
    char text[6000];
    size_t length;
    int stdout_bytes;
    char err_text[1200];
    size_t err_length;
    int phase;
    int slot;
    int slot_count;
    zell_router_slot slots[ZELL_ROUTER_SLOTS];
    bool pending;
} zell_turn;

static void copy_text(char *destination, size_t capacity, const char *source)
{
    size_t length;

    if (capacity == 0) {
        return;
    }
    if (source == NULL) {
        destination[0] = '\0';
        return;
    }
    length = strlen(source);
    if (length >= capacity) {
        length = capacity - 1;
    }
    memcpy(destination, source, length);
    destination[length] = '\0';
}

static void proc_close(zell_proc *proc)
{
    if (proc->out_fd >= 0) {
        close(proc->out_fd);
    }
    if (proc->err_fd >= 0) {
        close(proc->err_fd);
    }
    proc->out_fd = -1;
    proc->err_fd = -1;
    proc->pid = 0;
    proc->active = false;
}

static void proc_stop(zell_proc *proc)
{
    int spins;

    if (!proc->active) {
        proc_close(proc);
        return;
    }
    kill(-proc->pid, SIGTERM);
    for (spins = 0; spins < 20; spins++) {
        if (waitpid(proc->pid, NULL, WNOHANG) == proc->pid) {
            proc_close(proc);
            return;
        }
        struct timespec pause = { .tv_nsec = 10000000 };
        nanosleep(&pause, NULL);
    }
    kill(-proc->pid, SIGKILL);
    waitpid(proc->pid, NULL, 0);
    proc_close(proc);
}

typedef struct zell_speech {
    pid_t pid;
    bool active;
    char dir[64];
    char text[6000];
} zell_speech;

static void speech_clear_dir(zell_speech *speech)
{
    char wav[80];
    int wrote;

    if (speech->dir[0] == '\0') {
        return;
    }
    wrote = snprintf(wav, sizeof wav, "%s/answer.wav", speech->dir);
    if (wrote > 0 && (size_t)wrote < sizeof wav) {
        unlink(wav);
    }
    rmdir(speech->dir);
    speech->dir[0] = '\0';
}

static void speech_stop(zell_speech *speech)
{
    int spins;

    if (!speech->active) {
        speech_clear_dir(speech);
        return;
    }
    kill(-speech->pid, SIGTERM);
    for (spins = 0; spins < 20; spins++) {
        if (waitpid(speech->pid, NULL, WNOHANG) == speech->pid) {
            speech->pid = 0;
            speech->active = false;
            speech_clear_dir(speech);
            return;
        }
        struct timespec pause = { .tv_nsec = 10000000 };
        nanosleep(&pause, NULL);
    }
    kill(-speech->pid, SIGKILL);
    waitpid(speech->pid, NULL, 0);
    speech->pid = 0;
    speech->active = false;
    speech_clear_dir(speech);
}

static void speech_poll(zell_speech *speech)
{
    int status;
    pid_t got;

    if (!speech->active) {
        return;
    }
    got = waitpid(speech->pid, &status, WNOHANG);
    if (got == 0 || (got < 0 && errno == EINTR)) {
        return;
    }
    speech->pid = 0;
    speech->active = false;
    speech_clear_dir(speech);
}

static int player_is_aplay(const char *player)
{
    size_t length = strlen(player);

    if (length >= 6 && strcmp(player + length - 6, "paplay") == 0) {
        return 0;
    }
    return length >= 5 && strcmp(player + length - 5, "aplay") == 0;
}

static void silence_stdio(void)
{
    int fd = open("/dev/null", O_RDWR);

    if (fd < 0 ||
        dup2(fd, STDIN_FILENO) < 0 ||
        dup2(fd, STDOUT_FILENO) < 0 ||
        dup2(fd, STDERR_FILENO) < 0) {
        _exit(127);
    }
    if (fd > STDERR_FILENO) {
        close(fd);
    }
}

static void speech_child(const zell_speech *speech, const zell_voice_runtime *runtime)
{
    char wav[80];
    const char *argv[14];
    const char *play[4];
    pid_t synth;
    int status;
    int wrote;

    if (setpgid(0, 0) != 0) {
        _exit(127);
    }
    silence_stdio();
    wrote = snprintf(wav, sizeof wav, "%s/answer.wav", speech->dir);
    if (wrote < 0 || (size_t)wrote >= sizeof wav) {
        _exit(127);
    }
    if (zell_voice_synth_argv(runtime, speech->text, wav, argv, 14) < 0) {
        _exit(127);
    }
    synth = fork();
    if (synth < 0) {
        _exit(127);
    }
    if (synth == 0) {
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    if (waitpid(synth, &status, 0) != synth ||
        !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        unlink(wav);
        _exit(127);
    }
    play[0] = runtime->player;
    if (player_is_aplay(runtime->player)) {
        play[1] = "-q";
        play[2] = wav;
        play[3] = NULL;
    } else {
        play[1] = wav;
        play[2] = NULL;
    }
    execvp(play[0], (char *const *)play);
    unlink(wav);
    _exit(127);
}

static int speech_start(zell_speech *speech, const char *text)
{
    zell_voice_runtime runtime;
    char template[] = "/tmp/zell-voice-XXXXXX";
    char *dir;
    pid_t pid;

    if (!zell_voice_prepare(&runtime)) {
        return 0;
    }
    speech_stop(speech);
    copy_text(speech->text, sizeof speech->text, text);
    dir = mkdtemp(template);
    if (dir == NULL) {
        return 0;
    }
    copy_text(speech->dir, sizeof speech->dir, dir);
    pid = fork();
    if (pid < 0) {
        speech_clear_dir(speech);
        return 0;
    }
    if (pid == 0) {
        zell_voice_runtime owned = runtime;
        speech_child(speech, &owned);
        _exit(127);
    }
    setpgid(pid, pid);
    speech->pid = pid;
    speech->active = true;
    return 1;
}

static void sync_voice(zell_scene *scene, zell_speech *speech, unsigned *spoken)
{
    if (scene->voice_changed) {
        zell_voice_save(zell_voice_state_path(), scene->voice_on ? 1 : 0);
        scene->voice_changed = false;
        if (!scene->voice_on) {
            speech_stop(speech);
        }
    }
    if (scene->answer_serial != *spoken) {
        *spoken = scene->answer_serial;
        speech_stop(speech);
        if (zell_voice_should_speak(scene->voice_on ? 1 : 0, scene->answer)) {
            speech_start(speech, scene->answer);
        }
    }
    speech_poll(speech);
}

static void sync_history(zell_scene *scene)
{
    static unsigned saved_answer;
    if(scene->answer_serial!=saved_answer){
        saved_answer=scene->answer_serial;
        if(scene->answer[0])zell_conversation_save(scene->question,scene->answer);
    }
    if (!scene->history_changed) {
        return;
    }
    zell_history_save(zell_history_state_path(), scene->history_on ? 1 : 0,
                      scene->calls, scene->call_count);
    scene->history_changed = false;
}

static void load_history(zell_scene *scene)
{
    zell_history_call loaded[ZELL_HISTORY_CAP];
    int enabled = 0;
    int count = 0;
    int status = zell_history_load(zell_history_state_path(), &enabled,
                                   loaded, ZELL_HISTORY_CAP, &count);
    int index;

    if (status == 1) {
        scene->history_on = enabled != 0;
        scene->call_count = 0;
        for (index = 0; index < count; index++) {
            zell_history_remember(scene->calls, &scene->call_count,
                                  ZELL_HISTORY_CAP, loaded[index].text,
                                  loaded[index].count);
        }
        for (index = 0; index < ZELL_PRESET_COUNT; index++) {
            zell_history_remember(scene->calls, &scene->call_count,
                                  ZELL_HISTORY_CAP,
                                  zell_question_label(index), 0);
        }
    }
    scene->history_changed = false;
    if (status == 0) {
        zell_history_save(zell_history_state_path(), 0,
                          scene->calls, scene->call_count);
    }
}

static void load_voice(zell_scene *scene)
{
    int enabled = 1;
    int loaded = zell_voice_load(zell_voice_state_path(), &enabled);

    scene->voice_on = enabled != 0;
    scene->voice_changed = false;
    if (loaded == 0) {
        zell_voice_save(zell_voice_state_path(), scene->voice_on ? 1 : 0);
    }
}

static bool set_nonblock(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

static void append_out(zell_turn *turn, const char *bytes, size_t count)
{
    size_t room;

    if (count == 0) {
        return;
    }
    room = sizeof turn->text - turn->length - 1;
    if (count > room) {
        count = room;
    }
    if (count == 0) {
        return;
    }
    memcpy(turn->text + turn->length, bytes, count);
    turn->length += count;
    turn->text[turn->length] = '\0';
    /* The llama-cli banner and "Loading model" spinner are not an answer.
     * The 10 second clock waits until the reply text itself appears. */
    if (turn->phase == ZELL_PHASE_ASK || zell_llm_reply_started(turn->text)) {
        turn->stdout_bytes = 1;
    }
}

static void append_err(zell_turn *turn, const char *bytes, size_t count)
{
    size_t room = sizeof turn->err_text - 1;
    size_t drop;

    if (count > 512) {
        count = 512;
    }
    if (count == 0 || count > room) {
        return;
    }
    if (turn->err_length + count > room) {
        drop = turn->err_length + count - room;
        memmove(turn->err_text, turn->err_text + drop, turn->err_length - drop);
        turn->err_length -= drop;
    }
    memcpy(turn->err_text + turn->err_length, bytes, count);
    turn->err_length += count;
    turn->err_text[turn->err_length] = '\0';
}

static void drain(zell_proc *proc, zell_turn *turn)
{
    char buffer[512];

    if (proc->out_fd >= 0) {
        for (;;) {
            ssize_t count = read(proc->out_fd, buffer, sizeof buffer);
            if (count <= 0) {
                break;
            }
            append_out(turn, buffer, (size_t)count);
        }
    }
    if (proc->err_fd >= 0) {
        for (;;) {
            ssize_t count = read(proc->err_fd, buffer, sizeof buffer);
            if (count <= 0) {
                break;
            }
            append_err(turn, buffer, (size_t)count);
        }
    }
}

static void read_device_list(char *buf, size_t buf_len)
{
    int fds[2];
    pid_t pid;
    size_t got = 0;
    ssize_t count;
    int devnull;

    if (buf_len < 2 || pipe(fds) != 0) {
        if (buf_len > 0) {
            buf[0] = '\0';
        }
        return;
    }
    pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        buf[0] = '\0';
        return;
    }
    if (pid == 0) {
        devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            if (dup2(devnull, STDIN_FILENO) < 0 || dup2(devnull, STDERR_FILENO) < 0) {
                _exit(127);
            }
            if (devnull > STDERR_FILENO) {
                close(devnull);
            }
        }
        if (dup2(fds[1], STDOUT_FILENO) < 0) {
            _exit(127);
        }
        close(fds[0]);
        close(fds[1]);
        execlp("kilix-llm", "kilix-llm", "devices", (char *)NULL);
        _exit(127);
    }
    close(fds[1]);
    while (got + 1 < buf_len) {
        count = read(fds[0], buf + got, buf_len - 1 - got);
        if (count <= 0) {
            break;
        }
        got += (size_t)count;
    }
    buf[got] = '\0';
    close(fds[0]);
    waitpid(pid, NULL, 0);
}

static void choose_llm_device(char *out, size_t out_len)
{
    static int probed;
    static char automatic[32];
    const char *env;
    char configured[32];
    char list[2048];

    env = getenv("KILIX_ZELL_LLM_DEVICE");
    if (env != NULL && env[0] != '\0') {
        copy_text(out, out_len, env);
        return;
    }
    if (zell_model_device(configured, sizeof configured)) {
        copy_text(out, out_len, configured);
        return;
    }
    if (!probed) {
        automatic[0] = '\0';
        read_device_list(list, sizeof list);
        zell_llm_device_from_list(list, automatic, sizeof automatic);
        probed = 1;
    }
    copy_text(out, out_len, automatic);
}

static bool proc_start(zell_proc *proc, const zell_request *request, int limit_ms)
{
    int out_pipe[2];
    int err_pipe[2];
    const char *argv[10];
    pid_t pid;
    int devnull;

    if (zell_request_argv(request, argv, 10) < 0) {
        return false;
    }
    if (pipe(out_pipe) != 0) {
        return false;
    }
    if (pipe(err_pipe) != 0) {
        close(out_pipe[0]);
        close(out_pipe[1]);
        return false;
    }
    pid = fork();
    if (pid < 0) {
        close(out_pipe[0]);
        close(out_pipe[1]);
        close(err_pipe[0]);
        close(err_pipe[1]);
        return false;
    }
    if (pid == 0) {
        /* llama-cli opens /dev/tty even when stdout is piped. A new
         * session keeps all question output in our pipes and gives cancellation
         * its own process group. Do not setpgid in the parent: that would
         * make the child a group leader before setsid can run. */
        if (setsid() < 0) {
            _exit(127);
        }
        devnull = open("/dev/null", O_RDONLY);
        if (devnull < 0 ||
            dup2(devnull, STDIN_FILENO) < 0 ||
            dup2(out_pipe[1], STDOUT_FILENO) < 0 ||
            dup2(err_pipe[1], STDERR_FILENO) < 0) {
            _exit(127);
        }
        if (devnull > STDERR_FILENO) {
            close(devnull);
        }
        close(out_pipe[0]);
        close(out_pipe[1]);
        close(err_pipe[0]);
        close(err_pipe[1]);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(out_pipe[1]);
    close(err_pipe[1]);
    if (!set_nonblock(out_pipe[0]) || !set_nonblock(err_pipe[0])) {
        close(out_pipe[0]);
        close(err_pipe[0]);
        kill(-pid, SIGKILL);
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        return false;
    }
    proc->pid = pid;
    proc->out_fd = out_pipe[0];
    proc->err_fd = err_pipe[0];
    proc->started_ms = now_ms();
    proc->limit_ms = limit_ms;
    proc->active = true;
    return true;
}

static void turn_clear_text(zell_turn *turn)
{
    turn->length = 0;
    turn->text[0] = '\0';
    turn->stdout_bytes = 0;
    turn->err_length = 0;
    turn->err_text[0] = '\0';
}

static long elapsed_ms(const zell_proc *proc)
{
    int64_t delta = now_ms() - proc->started_ms;

    if (delta < 0) {
        return 0;
    }
    if (delta > 86400000) {
        return 86400000;
    }
    return (long)delta;
}

static int more_slots(const zell_turn *turn)
{
    return turn->slot + 1 < turn->slot_count;
}

static bool start_llm(zell_proc *proc, zell_turn *turn, zell_scene *scene)
{
    const char *model_id;

    if (turn->slot < 0 || turn->slot >= turn->slot_count) {
        return false;
    }
    model_id = turn->slots[turn->slot].id;
    turn->phase = ZELL_PHASE_LLM;
    turn->request.route = ZELL_ROUTE_LLM;
    copy_text(turn->request.model, sizeof turn->request.model, model_id);
    choose_llm_device(turn->request.device, sizeof turn->request.device);
    scene->route = ZELL_ROUTE_LLM;
    zell_scene_set_answerer(scene, zell_model_label(model_id));
    return proc_start(proc, &turn->request, 180000);
}

static void fail_start(zell_turn *turn, zell_scene *scene)
{
    zell_scene_finish_request(scene, "Could not start the question.");
    turn->pending = false;
}

static void fall_through(zell_proc *proc, zell_turn *turn, zell_scene *scene)
{
    char chosen[40];

    turn->slot_count = zell_router_prepare(zell_models_dir(), turn->slots,
                                           ZELL_ROUTER_SLOTS);
    zell_model_id(chosen, sizeof chosen);
    turn->slot_count = zell_router_pin(turn->slots, turn->slot_count, chosen);
    turn->slot = 0;
    turn_clear_text(turn);
    if (!start_llm(proc, turn, scene)) {
        fail_start(turn, scene);
    }
}

static void begin_next_model(zell_proc *proc, zell_turn *turn, zell_scene *scene)
{
    turn->slot += 1;
    turn_clear_text(turn);
    if (!start_llm(proc, turn, scene)) {
        fail_start(turn, scene);
    }
}

static void finish_output(zell_turn *turn, zell_scene *scene, int status)
{
    char line[80];
    char reply[6000];
    int extracted = zell_llm_reply(turn->text, reply, sizeof reply);

    if (extracted > 0) {
        zell_scene_finish_request(scene, reply);
    } else if (extracted < 0 && turn->length > 0) {
        zell_scene_finish_request(scene, turn->text);
    } else if (zell_ask_succeeded(0, turn->err_text)) {
        zell_scene_finish_request(scene, turn->err_text);
    } else if (status == 0) {
        zell_scene_finish_request(scene, "No answer.");
    } else {
        snprintf(line, sizeof line, "The question failed (status %d).", status);
        zell_scene_finish_request(scene, line);
    }
    turn->pending = false;
}

static void pump(zell_proc *proc, zell_turn *turn, zell_scene *scene)
{
    int status = 0;
    pid_t got;

    if (!proc->active) {
        return;
    }
    drain(proc, turn);
    if (turn->phase == ZELL_PHASE_LLM &&
        zell_router_should_switch(turn->slots[turn->slot].superior,
                                  turn->stdout_bytes, elapsed_ms(proc),
                                  more_slots(turn))) {
        proc_stop(proc);
        begin_next_model(proc, turn, scene);
        return;
    }
    if (now_ms() - proc->started_ms > proc->limit_ms) {
        proc_stop(proc);
        zell_scene_finish_request(scene, "The question took too long.");
        turn->pending = false;
        return;
    }
    got = waitpid(proc->pid, &status, WNOHANG);
    if (got == 0 || (got < 0 && errno == EINTR)) {
        return;
    }
    if (got == proc->pid) {
        drain(proc, turn);
        if (WIFEXITED(status)) {
            status = WEXITSTATUS(status);
        } else {
            status = 1;
        }
    } else {
        status = 1;
    }
    proc_close(proc);
    if (turn->phase == ZELL_PHASE_ASK) {
        if (zell_ask_succeeded(status, turn->text)) {
            zell_scene_finish_request(scene, turn->text);
            turn->pending = false;
            return;
        }
        fall_through(proc, turn, scene);
        return;
    }
    if (turn->stdout_bytes == 0 && turn->slots[turn->slot].superior &&
        more_slots(turn)) {
        begin_next_model(proc, turn, scene);
        return;
    }
    finish_output(turn, scene, status);
}

static size_t typed_text(const kittykb_event *event, char *out)
{
    size_t count = 0;
    if (event->text_length > 0) {
        for (size_t i = 0; i < event->text_length; i++) {
            if (event->text[i] >= 32 && event->text[i] <= 126)
                out[count++] = (char)event->text[i];
        }
        return count;
    }
    if ((event->modifiers & KITTYKB_MOD_SHIFT) != 0 &&
        event->shifted_key >= 32 && event->shifted_key <= 126) {
        out[0] = (char)event->shifted_key;
        return 1;
    }
    if (event->key >= 32 && event->key <= 126) {
        out[0] = (char)event->key;
        return 1;
    }
    return 0;
}

/* UTF-8 and explicit lengths preserve non-ASCII passwords and NUL controls. */
static size_t terminal_utf8(uint32_t cp,unsigned char *out){
    if(cp<=0x7f){out[0]=(unsigned char)cp;return 1;}
    if(cp<=0x7ff){out[0]=(unsigned char)(0xc0|(cp>>6));out[1]=(unsigned char)(0x80|(cp&63));return 2;}
    if(cp>=0xd800&&cp<=0xdfff)return 0;
    if(cp<=0xffff){out[0]=(unsigned char)(0xe0|(cp>>12));out[1]=(unsigned char)(0x80|((cp>>6)&63));out[2]=(unsigned char)(0x80|(cp&63));return 3;}
    if(cp<=0x10ffff){out[0]=(unsigned char)(0xf0|(cp>>18));out[1]=(unsigned char)(0x80|((cp>>12)&63));out[2]=(unsigned char)(0x80|((cp>>6)&63));out[3]=(unsigned char)(0x80|(cp&63));return 4;}
    return 0;
}
#define TERMINAL_KEY_BYTES (KITTYKB_MAX_TEXT_CODEPOINTS*4u+32u)
static size_t terminal_key_bytes(const kittykb_event *event,unsigned char *out){
    if(event->action==KITTYKB_ACTION_RELEASE)return 0;
    const char *bytes=NULL;size_t n=0;
    unsigned key=event->key;
    if(key==KITTYKB_KEY_ENTER)bytes="\r";
    else if(key==KITTYKB_KEY_BACKSPACE)bytes="\177";
    else if(key==KITTYKB_KEY_TAB)bytes=(event->modifiers&KITTYKB_MOD_SHIFT)?"\033[Z":"\t";
    else if(key==KITTYKB_KEY_ESCAPE)bytes="\033";
    else if(key==KITTYKB_KEY_UP)bytes="\033[A";
    else if(key==KITTYKB_KEY_DOWN)bytes="\033[B";
    else if(key==KITTYKB_KEY_RIGHT)bytes="\033[C";
    else if(key==KITTYKB_KEY_LEFT)bytes="\033[D";
    else if(key==KITTYKB_KEY_HOME)bytes="\033[H";
    else if(key==KITTYKB_KEY_END)bytes="\033[F";
    else if(key==KITTYKB_KEY_INSERT)bytes="\033[2~";
    else if(key==KITTYKB_KEY_DELETE)bytes="\033[3~";
    else if(key==KITTYKB_KEY_PAGE_UP)bytes="\033[5~";
    else if(key==KITTYKB_KEY_PAGE_DOWN)bytes="\033[6~";
    else if(key>=KITTYKB_KEY_F1&&key<=KITTYKB_KEY_F12){
        static const char *functions[]={"\033OP","\033OQ","\033OR","\033OS","\033[15~","\033[17~","\033[18~","\033[19~","\033[20~","\033[21~","\033[23~","\033[24~"};
        bytes=functions[key-KITTYKB_KEY_F1];
    }
    if(event->modifiers&KITTYKB_MOD_ALT)out[n++]=27;
    if(bytes){size_t length=strlen(bytes);memcpy(out+n,bytes,length);return n+length;}
    if((event->modifiers&KITTYKB_MOD_CTRL)&&
       (key==32||key==63||(key>=64&&key<=127))){
        out[n++]=(unsigned char)(key==63?127:key&31u);return n;
    }
    if(event->text_length){
        for(size_t i=0;i<event->text_length&&i<KITTYKB_MAX_TEXT_CODEPOINTS;i++)n+=terminal_utf8(event->text[i],out+n);
    }else if(key&&!(key>=KITTYKB_KEY_ESCAPE&&key<=KITTYKB_KEY_ISO_LEVEL5_SHIFT)){
        if((event->modifiers&KITTYKB_MOD_SHIFT)&&event->shifted_key)key=event->shifted_key;
        n+=terminal_utf8(key,out+n);
    }else return 0; /* Modifier-only events must not generate an Alt escape. */
    return n;
}

/* Let the VT encode cursor and function keys in its current application mode. */
static void command_key(int index,const kittykb_event *event){
    static const struct {uint32_t input;VTermKey vt;} keys[]={
        {KITTYKB_KEY_ENTER,VTERM_KEY_ENTER},{KITTYKB_KEY_KP_ENTER,VTERM_KEY_ENTER},
        {KITTYKB_KEY_BACKSPACE,VTERM_KEY_BACKSPACE},{KITTYKB_KEY_TAB,VTERM_KEY_TAB},
        {KITTYKB_KEY_ESCAPE,VTERM_KEY_ESCAPE},{KITTYKB_KEY_UP,VTERM_KEY_UP},
        {KITTYKB_KEY_DOWN,VTERM_KEY_DOWN},{KITTYKB_KEY_LEFT,VTERM_KEY_LEFT},
        {KITTYKB_KEY_RIGHT,VTERM_KEY_RIGHT},{KITTYKB_KEY_INSERT,VTERM_KEY_INS},
        {KITTYKB_KEY_DELETE,VTERM_KEY_DEL},{KITTYKB_KEY_HOME,VTERM_KEY_HOME},
        {KITTYKB_KEY_END,VTERM_KEY_END},{KITTYKB_KEY_PAGE_UP,VTERM_KEY_PAGEUP},
        {KITTYKB_KEY_PAGE_DOWN,VTERM_KEY_PAGEDOWN}
    };
    VTermModifier mods=(VTermModifier)((event->modifiers&KITTYKB_MOD_SHIFT?VTERM_MOD_SHIFT:0)|
        (event->modifiers&KITTYKB_MOD_CTRL?VTERM_MOD_CTRL:0)|(event->modifiers&KITTYKB_MOD_ALT?VTERM_MOD_ALT:0));
    for(size_t i=0;i<sizeof keys/sizeof keys[0];i++){
        if(event->key==keys[i].input){zell_command_term_key(index,keys[i].vt,mods);return;}
    }
    if(event->key>=KITTYKB_KEY_F1&&event->key<=KITTYKB_KEY_F12){
        zell_command_term_key(index,(VTermKey)VTERM_KEY_FUNCTION(event->key-KITTYKB_KEY_F1+1),mods);
        return;
    }
    unsigned char bytes[TERMINAL_KEY_BYTES];size_t length=terminal_key_bytes(event,bytes);
    if(length)zell_command_term_write(index,bytes,length);
}

static bool command_cycle(zell_scene *s,const kittykb_event *event){
    if(event->key!=KITTYKB_KEY_F6||(event->modifiers&(KITTYKB_MOD_CTRL|KITTYKB_MOD_ALT|KITTYKB_MOD_SUPER)))return false;
    if(event->action==KITTYKB_ACTION_PRESS){
        /* Reading order across both rows. */
        static const int order[]={1,0,2,3,ZELL_COMMAND_SHELL,4};
        int step=(event->modifiers&KITTYKB_MOD_SHIFT)?-1:1;
        int pos=step>0?-1:0;
        for(int i=0;i<ZELL_COMMAND_TERMS;i++)if(s->command_focus==order[i]+1){pos=i;break;}
        zell_command_focus(s,order[(pos+step+ZELL_COMMAND_TERMS)%ZELL_COMMAND_TERMS]);
    }
    return true;
}

typedef struct { bool left,right,up,down,shifted_tap; } walk_keys;

/* A press and its release can both arrive between frames. */
static void walk_press(walk_keys *move,const kittykb_event *event,bool wasd)
{
    if(event->action!=KITTYKB_ACTION_PRESS||
       (event->modifiers&(KITTYKB_MOD_CTRL|KITTYKB_MOD_ALT|KITTYKB_MOD_SUPER)))return;
    uint32_t key=event->key;
    if(key==KITTYKB_KEY_LEFT||(wasd&&(key=='a'||key=='A')))move->left=true;
    else if(key==KITTYKB_KEY_RIGHT||(wasd&&(key=='d'||key=='D')))move->right=true;
    else if(key==KITTYKB_KEY_UP||(wasd&&(key=='w'||key=='W')))move->up=true;
    else if(key==KITTYKB_KEY_DOWN||(wasd&&(key=='s'||key=='S')))move->down=true;
    else return;
    if(event->modifiers&KITTYKB_MOD_SHIFT)move->shifted_tap=true;
}

static void read_controls(zell_scene *scene, zell_controls *controls)
{
    kittykb_event event;

    memset(controls, 0, sizeof *controls);
    /* A paste of more than one line waits for its answer: nothing else
     * moves meanwhile. */
    if(paste_answer(scene))return;
    if(scene->desktop&&scene->utility_panel){
        int term=zell_input_terminal(scene);
        while(next_key(&event)){
            if(event.action==KITTYKB_ACTION_RELEASE)continue;
            if(event.key==KITTYKB_KEY_ESCAPE&&(term<0||(event.modifiers&KITTYKB_MOD_ALT))){
                scene->utility_term=scene->utility_panel=0;return;
            }
            if(term>=0){command_key(term,&event);continue;}
            if(scene->utility_panel==ZELL_MESSAGES_PANEL){
                int step=event.key==KITTYKB_KEY_DOWN?1:event.key==KITTYKB_KEY_UP?-1:
                    event.key==KITTYKB_KEY_PAGE_DOWN?5:event.key==KITTYKB_KEY_PAGE_UP?-5:0;
                zell_messages_scroll(scene,step);
            }
        }
        return;
    }
    if(scene->desktop&&scene->room==1&&scene->mode==ZELL_MODE_WALK&&scene->command_focus){
        while(next_key(&event)){
            if(event.action==KITTYKB_ACTION_RELEASE||command_cycle(scene,&event))continue;
            if(event.key==KITTYKB_KEY_ESCAPE&&(event.modifiers&KITTYKB_MOD_ALT)){
                zell_command_focus(scene,-1);return;
            }
            command_key(scene->command_focus-1,&event);
        }
        return;
    }
    bool page_keys = zell_theater_wants_keys(scene);
    bool typing = scene->mode == ZELL_MODE_QUESTION || scene->mode == ZELL_MODE_TYPE || scene->mode==ZELL_MODE_LAUNCHER ||
                  (scene->mode == ZELL_MODE_SERVICE && scene->service_phase == 1) ||
                  (scene->mode == ZELL_MODE_BYTE && zell_npc_talker(scene)->talk == ZELL_BYTE_TALK_ASK) ||
                  zell_theater_typing(scene) || page_keys;

    controls->run = !typing &&
        (kittykb_input_key_down(&keyboard.input, KITTYKB_KEY_LEFT_SHIFT) ||
         kittykb_input_key_down(&keyboard.input, KITTYKB_KEY_RIGHT_SHIFT));
    bool pane_room=scene->desktop&&ZELL_ROOM_IS_PANES(scene->room);
    bool wasd=!typing&&!pane_room;
    walk_keys move={
        .left=kittykb_input_key_down(&keyboard.input,KITTYKB_KEY_LEFT) ||
            (wasd && (kittykb_input_key_down(&keyboard.input,'a') || kittykb_input_key_down(&keyboard.input,'A'))),
        .right=kittykb_input_key_down(&keyboard.input,KITTYKB_KEY_RIGHT) ||
            (wasd && (kittykb_input_key_down(&keyboard.input,'d') || kittykb_input_key_down(&keyboard.input,'D'))),
        .up=kittykb_input_key_down(&keyboard.input,KITTYKB_KEY_UP) ||
            (wasd && (kittykb_input_key_down(&keyboard.input,'w') || kittykb_input_key_down(&keyboard.input,'W'))),
        .down=kittykb_input_key_down(&keyboard.input,KITTYKB_KEY_DOWN) ||
            (wasd && (kittykb_input_key_down(&keyboard.input,'s') || kittykb_input_key_down(&keyboard.input,'S')))
    };

    /* In a pane room the keys are a pane's after a click on it, every key
     * of them; after a click on the walkway they are Kilix's: the arrows
     * walk him, with Shift run him, and Enter or Space presses the button
     * he stands on. */
    if(pane_room){
        controls->run=controls->run&&!zell_panes_keys_to_pane();
        /* Alt with the arrows moves between the panes and the walkway: he
         * does not walk then. */
        bool alt_held=kittykb_input_key_down(&keyboard.input,KITTYKB_KEY_LEFT_ALT)||kittykb_input_key_down(&keyboard.input,KITTYKB_KEY_RIGHT_ALT);
        if(zell_panes_hotkeys_open()||zell_panes_keys_to_pane()||alt_held)move=(walk_keys){0};
        /* The key that pressed a button is not the pane's until it is let go:
         * its repeats would follow the agent's command in. */
        static uint32_t pressed_with;
        while(next_key(&event)){
            if(pressed_with&&event.key==pressed_with&&event.action!=KITTYKB_ACTION_PRESS){
                if(event.action==KITTYKB_ACTION_RELEASE)pressed_with=0;
                continue;
            }
            uint32_t mods=event.modifiers&(KITTYKB_MOD_ALT|KITTYKB_MOD_CTRL|KITTYKB_MOD_SHIFT|KITTYKB_MOD_SUPER);
            bool pressed=event.action==KITTYKB_ACTION_PRESS;
            /* The Hotkeys window: F1 opens it; while it is open, Esc, Enter,
             * Space, q or F1 closes it and no key goes anywhere else. */
            if(zell_panes_hotkeys_open()){
                int fit=zell_panes_hotkeys_fit(scene->height);
                int by=event.key==KITTYKB_KEY_UP||event.key=='k'?-1:event.key==KITTYKB_KEY_DOWN||event.key=='j'?1:
                       event.key==KITTYKB_KEY_PAGE_UP?1-fit:event.key==KITTYKB_KEY_PAGE_DOWN?fit-1:
                       event.key==KITTYKB_KEY_HOME?-zell_panes_hotkeys_lines:event.key==KITTYKB_KEY_END?zell_panes_hotkeys_lines:0;
                if(by&&!mods&&event.action!=KITTYKB_ACTION_RELEASE)zell_panes_hotkeys_scroll(scene,by);
                else if(pressed&&!mods&&(event.key==KITTYKB_KEY_ESCAPE||event.key==KITTYKB_KEY_ENTER||event.key==KITTYKB_KEY_KP_ENTER||
                                    event.key==' '||event.key=='q'||event.key==KITTYKB_KEY_F1)){
                    zell_panes_hotkeys_show(false);
                    pressed_with=event.key;
                }
                continue;
            }
            /* From a pane, F1 is the program's (help, in many). */
            if(event.key==KITTYKB_KEY_F1&&!mods&&!zell_panes_keys_to_pane()){
                if(pressed){zell_panes_hotkeys_show(true);pressed_with=event.key;}
                continue;
            }
            /* Kilix's window keys, which it hands to Zell here: Ctrl+Tab and
             * Ctrl+Shift+Tab go round the panes, Ctrl+Alt+Z zooms. */
            if(event.key==KITTYKB_KEY_TAB&&(mods==KITTYKB_MOD_CTRL||mods==(KITTYKB_MOD_CTRL|KITTYKB_MOD_SHIFT))){
                if(pressed){(void)zell_panes_cycle(scene,mods&KITTYKB_MOD_SHIFT?-1:1);pressed_with=event.key;}
                continue;
            }
            if((event.key=='z'||event.key=='Z')&&mods==(KITTYKB_MOD_CTRL|KITTYKB_MOD_ALT)){
                if(pressed){(void)zell_panes_zoom_key(scene);pressed_with=event.key;}
                continue;
            }
            /* Alt and an arrow, nothing else held: never the pane's. */
            if((event.modifiers&(KITTYKB_MOD_ALT|KITTYKB_MOD_CTRL|KITTYKB_MOD_SHIFT|KITTYKB_MOD_SUPER))==KITTYKB_MOD_ALT&&
               (event.key==KITTYKB_KEY_LEFT||event.key==KITTYKB_KEY_RIGHT||event.key==KITTYKB_KEY_UP||event.key==KITTYKB_KEY_DOWN)){
                /* Its repeats and release are not the pane's, Alt let go
                 * first or not. */
                if(event.action==KITTYKB_ACTION_PRESS){
                    (void)zell_panes_move(scene,event.key==KITTYKB_KEY_LEFT?-1:event.key==KITTYKB_KEY_RIGHT?1:0,
                                          event.key==KITTYKB_KEY_UP?-1:event.key==KITTYKB_KEY_DOWN?1:0);
                    pressed_with=event.key;
                }
                continue;
            }
            bool press=event.action==KITTYKB_ACTION_PRESS&&(event.key==KITTYKB_KEY_ENTER||event.key==KITTYKB_KEY_KP_ENTER||event.key==' ');
            int route=zell_panes_route(press);
            if(route==ZELL_PANES_KEY_PRESS){pressed_with=zell_panes_press(scene)?event.key:0;continue;}
            if(route==ZELL_PANES_KEY_NONE)walk_press(&move,&event,false);
            if(route!=ZELL_PANES_KEY_PANE)continue;
            /* Shift with Page Up, Page Down, Home or End scrolls the pane. */
            if(event.action!=KITTYKB_ACTION_RELEASE&&zell_panes_scroll_key(scene,event.key,event.modifiers))continue;
            unsigned char bytes[TERMINAL_KEY_BYTES];size_t length=terminal_key_bytes(&event,bytes);
            if(length)zell_panes_key(bytes,length);
        }
        if(!zell_panes_hotkeys_open()&&!zell_panes_keys_to_pane()&&!alt_held){
            controls->move_x=(int)move.right-(int)move.left;
            controls->move_y=(int)move.down-(int)move.up;
            controls->run=controls->run||move.shifted_tap;
        }else controls->run=false;
        return;
    }
    if(scene->mode==ZELL_MODE_SERVICE&&scene->service_phase==5){
        size_t at=scene->service_send?strlen(scene->service_reply):0;
        if(at&&scene->service_reply[at-1]=='\n')at--;
        if(!at)scene->service_reply[at++]='K';
        controls->run=false;
        /* Leave queued events untouched until the previous pipe batch can drain. */
        /* A game window's clicks, queued by the pointer, go first. */
        size_t mouse=strlen(scene->terminal_mouse);
        if(mouse&&at+2u*mouse+2u<=sizeof scene->service_reply){
            static const char hex[]="0123456789abcdef";
            for(size_t i=0;i<mouse;i++){
                unsigned ch=(unsigned char)scene->terminal_mouse[i];
                scene->service_reply[at++]=hex[ch>>4];scene->service_reply[at++]=hex[ch&15];
            }
            scene->terminal_mouse[0]=0;
        }
        while(at+2u*TERMINAL_KEY_BYTES+2u<=sizeof scene->service_reply&&
              next_key(&event)){
            /* A game window: a second quick Escape closes it, not the game. */
            if(event.key==KITTYKB_KEY_ESCAPE&&event.action==KITTYKB_ACTION_PRESS&&!event.modifiers&&
               zell_terminal_escape(scene,zell_notice_clock_ms()))continue;
            unsigned char bytes[TERMINAL_KEY_BYTES];size_t length=terminal_key_bytes(&event,bytes);
            for(size_t i=0;i<length;i++){
                unsigned ch=bytes[i];static const char hex[]="0123456789abcdef";
                scene->service_reply[at++]=hex[ch>>4];scene->service_reply[at++]=hex[ch&15];
            }
        }
        if(at>1){scene->service_reply[at++]='\n';scene->service_reply[at]=0;scene->service_send=true;}
        return;
    }
    /* A text field may take many edits per frame. Stop at a command so
     * later keys are interpreted in the screen that the command opens. */
    size_t edits = 0;
    while (sizeof controls->edits - edits > KITTYKB_MAX_TEXT_CODEPOINTS && next_key(&event)) {
        if (event.action == KITTYKB_ACTION_RELEASE) {
            continue;
        }
        if(scene->desktop&&scene->room==1&&scene->mode==ZELL_MODE_WALK&&command_cycle(scene,&event)){
            memset(controls,0,sizeof *controls);return;
        }
        if(scene->desktop&&scene->mode==ZELL_MODE_WALK&&!typing)walk_press(&move,&event,true);
        if (page_keys) {
            controls->key_press = true;
            controls->key_code = event.key;
            controls->key_modifiers = event.modifiers;
            controls->key_text = 0;
            if (event.text_length > 0 && event.text[0] >= 32) {
                controls->key_text = event.text[0];
            } else if (event.key >= 32 && event.key < KITTYKB_KEY_ESCAPE) {
                controls->key_text = event.key;
            }
        }
        if (event.key == KITTYKB_KEY_TAB && event.action == KITTYKB_ACTION_PRESS) {
            controls->launcher = true;
        } else if (event.key == KITTYKB_KEY_ESCAPE && event.action == KITTYKB_ACTION_PRESS) {
            controls->cancel = true;
        } else if (event.key == KITTYKB_KEY_ENTER &&
                   event.action == KITTYKB_ACTION_PRESS) {
            controls->confirm = true;
        } else if (event.key == KITTYKB_KEY_F11 &&
                   event.action == KITTYKB_ACTION_PRESS) {
            controls->fullscreen_key = true;
        } else if (typing && !page_keys) {
            if (event.key == KITTYKB_KEY_BACKSPACE) controls->edits[edits++] = '\b';
            else edits += typed_text(&event, controls->edits + edits);
        }
        if (page_keys || controls->launcher || controls->cancel || controls->confirm || controls->fullscreen_key)
            break;
    }
    controls->move_x=(int)move.right-(int)move.left;
    controls->move_y=(int)move.down-(int)move.up;
    controls->run=controls->run||move.shifted_tap;
}

static bool present_scene(zell_scene *scene, sr_canvas *canvas, uint8_t **rgba,
                          size_t *rgba_bytes)
{
    int width = kittyfb_width(&framebuffer);
    int height = kittyfb_height(&framebuffer);
    size_t bytes;
    int resized_w = 0;
    int resized_h = 0;

    /* A pane room is as big as the pane; elsewhere the picture keeps its
     * cap. The session measures against these on every check. */
    if (scene->desktop)
        zell_panes_frame_limits(scene->room, &framebuffer.options.max_width,
                                &framebuffer.options.max_height);
    if (kittyfb_check_resize(&framebuffer, &resized_w, &resized_h)) {
        width = resized_w;
        height = resized_h;
    }
    if (width < 1 || height < 1) {
        return false;
    }
    if (scene->width != width || scene->height != height) {
        /* L3 calls zell_room_view_identity. */
        zell_scene_resize(scene, width, height);
    }
    if (canvas->w != width || canvas->h != height) {
        sr_canvas_free(canvas);
        if (!sr_canvas_init(canvas, width, height)) {
            return false;
        }
    }
    bytes = (size_t)width * (size_t)height * 4u;
    if (*rgba_bytes != bytes) {
        uint8_t *grown = realloc(*rgba, bytes);
        if (grown == NULL) {
            return false;
        }
        *rgba = grown;
        *rgba_bytes = bytes;
    }
    if(scene->desktop)zell_room_view_identity(scene);
    zell_draw(scene, canvas);
    if (!sr_pack_rgba(canvas, *rgba, bytes)) {
        return false;
    }
    return kittyfb_present(&framebuffer, *rgba, width, height);
}

#include "desktop_service.inc"
#include "desktop_dictation.inc"

static int run_scene(void)
{
    kittyfb_options fb_options;
    kittykb_terminal_options key_options;
    zell_scene scene;
    zell_proc proc;
    zell_turn turn;
    zell_speech speech;
    desktop_service service={.in_fd=-1,.out_fd=-1,.frame_fd=-1};
    desktop_service vitals={.in_fd=-1,.out_fd=-1,.frame_fd=-1};
    desktop_dictation dictation={.fd=-1};
    unsigned spoken = 0;
    sr_canvas canvas;
    uint8_t *rgba = NULL;
    size_t rgba_bytes = 0;

    memset(&canvas, 0, sizeof canvas);
    memset(&proc, 0, sizeof proc);
    memset(&turn, 0, sizeof turn);
    memset(&speech, 0, sizeof speech);
    proc.out_fd = -1;
    proc.err_fd = -1;
    kittyfb_session_init(&framebuffer);
    kittyfb_options_init(&fb_options);
    fb_options.min_width = 160;
    fb_options.min_height = 120;
    fb_options.max_width = 1600;
    fb_options.max_height = 1000;
    if (kittyfb_start(&framebuffer, STDIN_FILENO, STDOUT_FILENO, &fb_options) != 0) {
        fprintf(stderr, "zell: this pane has no Kitty graphics (%s)\n",
                strerror(errno));
        return 1;
    }
    kittykb_terminal_init(&keyboard);
    kittykb_terminal_options_init(&key_options);
    key_options.flags = KITTYKB_FLAGS_KEY_STATE | KITTYKB_FLAG_REPORT_TEXT;
    key_options.make_raw = false;
    key_options.make_nonblocking = true;
    if (kittykb_terminal_start(&keyboard, STDIN_FILENO, STDOUT_FILENO,
                               &key_options) != 0) {
        kittyfb_stop(&framebuffer);
        fprintf(stderr, "zell: keyboard setup failed (%s)\n", strerror(errno));
        return 1;
    }
    catch_stop_signals();
    signal(SIGPIPE,SIG_IGN);
    zell_scene_init(&scene, kittyfb_width(&framebuffer),
                    kittyfb_height(&framebuffer));
#ifdef ZELL_RENDER_NEURONTE
    zell_desktop_start(&scene);
#endif
    if(scene.desktop)service_start_mode(&vitals,&scene,true);
    if(scene.desktop)desktop_mouse_mode(true);
    load_voice(&scene);
    load_history(&scene);

    while (!stop_requested && !scene.leave) {
        struct pollfd poll_fd = { .fd = STDIN_FILENO, .events = POLLIN };
        zell_controls controls;

        poll(&poll_fd, 1, 16);
        if ((scene.desktop?desktop_input_read(&scene):kittykb_terminal_read(&keyboard)) < 0 && errno != EINTR) {
            break;
        }
        if(!zell_desktop_click(&scene))zell_terminal_click(&scene);
        read_controls(&scene, &controls);
        int quit = zell_scene_tick(&scene, &controls);
        if (scene.terminal_minimized &&
            (quit || scene.leave || scene.desktop_launch)) {
            /* A minimized terminal still runs its command. Leaving the cave or
             * starting another station would end it unseen: reopen it instead. */
            if (scene.leave) scene.y = ZELL_WORLD_H * .95f;
            quit = 0;
            scene.leave = false;
            scene.desktop_launch = false;
            zell_terminal_restore(&scene);
        }
        if (quit) {
            break;
        }
        if (scene.desktop_launch) {
            speech_stop(&speech);proc_stop(&proc);
            service_start(&service,&scene);
        }
        if(scene.theater_install_request&&!scene.theater_install_watching){
            /* A live station terminal is left running. The install is refused. */
            if(service.pid>0){
                scene.theater_install_request=false;
                scene.theater_install_finished=true;
                scene.theater_install_code=-2;
            }else if(!service_start_install(&service,&scene)){
                scene.theater_install_request=false;
                scene.theater_install_finished=true;
                scene.theater_install_code=-1;
            }
        }
        if(scene.desktop){zell_command_term_pump(&scene);zell_panes_pump(&scene);desktop_copy();desktop_app_keys(&scene,false);}
        /* service_frame ignores a job frame whose window generation does not match. */
        service_pump(&vitals,&scene);
        service_pump(&service,&scene);
        if (scene.mode != ZELL_MODE_WAIT) {
            if (proc.active) {
                proc_stop(&proc);
            }
            turn.pending = false;
        } else if (!proc.active && !turn.pending) {
            if (zell_scene_take_request(&scene, &turn.request)) {
                turn_clear_text(&turn);
                turn.phase = ZELL_PHASE_ASK;
                turn.slot = 0;
                turn.slot_count = 0;
                turn.pending = true;
                turn.request.route = ZELL_ROUTE_ASK;
                zell_scene_set_answerer(&scene, "Kilix Ask");
                if (!proc_start(&proc, &turn.request, 45000)) {
                    fail_start(&turn, &scene);
                }
            } else {
                zell_scene_finish_request(&scene, "No question.");
            }
        } else if (!proc.active && turn.pending) {
            fail_start(&turn, &scene);
        }
        if (proc.active) {
            pump(&proc, &turn, &scene);
        }
        if(scene.desktop){zell_byte_update(&scene,now_ms());zell_d3_update(&scene,now_ms());}
        sync_voice(&scene, &speech, &spoken);
        dictation_sync(&dictation,&scene);
        sync_history(&scene);
        if (!present_scene(&scene, &canvas, &rgba, &rgba_bytes)) {
            break;
        }
        note_frame(&scene);
    }

    dictation_stop(&dictation);
    zell_byte_shutdown(&scene.byte);
    zell_byte_shutdown(&scene.d3);
    zell_theater_shutdown();
    zell_command_term_shutdown();
    zell_panes_shutdown();
    service_stop(&vitals);
    service_stop(&service);
    free(scene.terminal_pixels);
    if(scene.desktop){desktop_app_keys(&scene,true);desktop_mouse_mode(false);}
    speech_stop(&speech);
    proc_stop(&proc);
    free(rgba);
    sr_canvas_free(&canvas);
    kittykb_terminal_stop(&keyboard);
    kittyfb_stop(&framebuffer);
    return stop_requested ? 130 : 0;
}

#ifdef ZELL_RENDER_NEURONTE
/* Pass the same files to the helpers, which can run from another directory.
 * A packaged runtime carries its own files beside the executable. */
static bool renderer_file(const char *variable, const char *directory,
                          const char *packaged, const char *source)
{
    const char *value = getenv(variable);
    char path[PATH_MAX];
    if (value && *value) return true;
    if (directory) {
        int n = snprintf(path, sizeof path, "%s/%s", directory, packaged);
        if (n > 0 && (size_t)n < sizeof path && access(path, R_OK) == 0)
            return setenv(variable, path, 1) == 0;
    }
    if (source && access(source, R_OK) == 0) return setenv(variable, source, 1) == 0;
    return true;
}

static bool configure_renderer(void)
{
    const char *directory = zell_runtime_directory();
    /* Keep the helpers' explicit checkout override for a source run. */
    const char *home = getenv("NEURONTE_HOME");
    bool use_build = !home || !*home;
    bool ok = renderer_file("ZELL_NEURONTE_WEIGHTS", directory, "weights/neuronte-split-v9.nrt",
                            use_build ? ZELL_NEURONTE_WEIGHTS : NULL) &&
              renderer_file("ZELL_NEURONTE_LIBRARY", directory, "lib/libneuronte.so",
                            use_build ? ZELL_NEURONTE_LIBRARY : NULL) &&
              renderer_file("KILIX_ZELL_NEURONTE_DISPLAY", directory,
                            "libexec/neuronte-display/neuronte_display.py", ZELL_NEURONTE_DISPLAY);
    return ok;
}
#endif

int main(int argc, char **argv)
{
    /* Recovery codes may be visible in a private vault surface. */
    const struct rlimit no_core={0,0};
    if(setrlimit(RLIMIT_CORE,&no_core)!=0){perror("disable core dumps");return 1;}
    if (argc == 2 && strcmp(argv[1], "--version") == 0) { puts("zell-neuronte " ZELL_VERSION); return 0; }
    if (argc == 2 && strcmp(argv[1], "--selftest") == 0) {
        fputs("zell: run make test\n", stdout);
        return 0;
    }
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        fputs("zell: run it inside a Kilix pane\n", stderr);
        return 1;
    }
    if (!zell_runtime_directory()) {
        fputs("zell: could not locate the runtime directory\n", stderr);
        return 1;
    }
#ifdef ZELL_RENDER_NEURONTE
    if (!configure_renderer()) {
        perror("zell: could not set renderer paths");
        return 1;
    }
    if (!zell_neuronte_open()) {
        fprintf(stderr, "zell: cannot load the Neuronte weights at %s\n"
                        "set ZELL_NEURONTE_WEIGHTS to a neuronte-split file\n",
                zell_neuronte_weights());
        return 1;
    }
#endif
    return run_scene();
}
