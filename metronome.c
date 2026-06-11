// Metronome Resource Manager (assignment-compliant, pulse-driven pause/quit, graceful quit, beat-resume)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <errno.h>
#include <ctype.h>
#include <time.h>

#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/iomsg.h>

#define DEVICE_NAME "/dev/local/metronome"
#define HELP_DEVICE "/dev/local/metronome-help"

#ifndef MIN
#define MIN(a,b) ( ((a) < (b)) ? (a) : (b) )
#endif

#ifndef RESMGR_OCB_T
#define RESMGR_OCB_T iofunc_ocb_t
#endif

// Pulse codes
#define PULSE_CODE_QUIT  (_PULSE_CODE_MINAVAIL)
#define PULSE_CODE_PAUSE (_PULSE_CODE_MINAVAIL + 1)

// ---------------- Shared state ----------------
typedef struct {
    int bpm;
    int top;
    int bottom;
    int running;
    int paused;          // seconds [1..9], 0 means not paused
    int quit;
    int pattern_index;   // index into current pattern string (resume point)
    pthread_mutex_t lock;
} metronome_state_t;


static metronome_state_t state;
static pthread_t metronome_thread;

// --------- dispatch / resmgr handles (for graceful quit) ----------
static dispatch_t* g_dpp = NULL;
static int g_attach_io = -1;
static int g_attach_help = -1;
static int g_coid = -1;                               // side-channel to self



// ---------------- Time-signature patterns ----------------
static struct {
    int top;
    int bottom;
    const char* pattern; // one measure; '|' begins measure; digits are beat-heads
} PATTERNS[] = {
    {2,4,  "|1&2&"},
    {3,4,  "|1&2&3&"},
    {4,4,  "|1&2&3&4&"},
    {5,4,  "|1&2&3&4-5-"},
    {3,8,  "|1-2-3-"},
    {6,8,  "|1&a2&a"},
    {9,8,  "|1&a2&a3&a"},
    {12,8, "|1&a2&a3&a4&a"}
};

static int is_valid_signature(int top, int bottom) {
    for (size_t i = 0; i < sizeof(PATTERNS)/sizeof(PATTERNS[0]); ++i) {
        if (PATTERNS[i].top == top && PATTERNS[i].bottom == bottom) return 1;
    }
    return 0;
}

// Helper to find matching pattern (call者应先确保签名有效)
static const char* find_pattern(int top, int bottom) {
    for (size_t i = 0; i < sizeof(PATTERNS)/sizeof(PATTERNS[0]); ++i) {
        if (PATTERNS[i].top == top && PATTERNS[i].bottom == bottom)
            return PATTERNS[i].pattern;
    }
    // 不应到这（调用前已校验），兜底返回 2/4
    return "|1&2&";
}

// Count intervals in a pattern (exclude '|')
static int count_intervals(const char* pat) {
    int n = 0;
    for (; *pat; ++pat) if (*pat != '|') ++n;
    return n;
}

// Sleep for fractional seconds
static void sleep_sec(double sec) {
    if (sec <= 0) return;
    time_t whole = (time_t)sec;
    long nsec = (long)((sec - (double)whole) * 1000000000.0 + 0.5);
    if (nsec >= 1000000000L) { whole += 1; nsec -= 1000000000L; }
    struct timespec ts = { .tv_sec = whole, .tv_nsec = nsec };
    nanosleep(&ts, NULL);
}

//static int is_beat_head_char(char c) {
//    return (c >= '1' && c <= '9');
//}

// ---- pulse handler: pause/quit via pulses, wakes dispatch_block() ----
static int on_pulse(message_context_t* ctp, int code, unsigned flags, void* handle) {
    (void)flags; (void)handle;
    const struct _pulse* p = (const struct _pulse*)ctp->msg;
    int val = p ? p->value.sival_int : 0;

    switch (code) {
    case PULSE_CODE_PAUSE:
        if (val >= 1 && val <= 9) {
            pthread_mutex_lock(&state.lock);
            state.paused = val;
            pthread_mutex_unlock(&state.lock);
        }
        break;
    case PULSE_CODE_QUIT:
        pthread_mutex_lock(&state.lock);
        state.quit    = 1;
        state.running = 0;
        pthread_mutex_unlock(&state.lock);
        break;
    default:
        break;
    }
    return 0;
}

// ---------------- Metronome thread ----------------
static void* metronome_func(void* arg) {
    (void)arg;
    setvbuf(stdout, NULL, _IONBF, 0);

    while (1) {
        pthread_mutex_lock(&state.lock);
        int quitting = state.quit;
        int running  = state.running;
        int paused   = state.paused;
        int bpm      = state.bpm;
        int top      = state.top;
        int bottom   = state.bottom;
        int i        = state.pattern_index;
        pthread_mutex_unlock(&state.lock);

        if (quitting) break;

        if (!running) {
            usleep(100000); // idle
            continue;
        }

        const char* pattern = find_pattern(top, bottom);
        int intervals = count_intervals(pattern);
        if (intervals <= 0 || bpm <= 0) { // safety
            usleep(100000);
            continue;
        }
        double interval_sec = (60.0 * top / (double)bpm) / (double)intervals;

        if (paused > 0) {
            sleep_sec((double)paused);
            pthread_mutex_lock(&state.lock);
            state.paused = 0;
            pthread_mutex_unlock(&state.lock);
            continue;
        }

        for (; pattern[i]; ++i) {
            pthread_mutex_lock(&state.lock);
            quitting = state.quit;
            running  = state.running;
            paused   = state.paused;
            pthread_mutex_unlock(&state.lock);

            if (quitting) break;
            if (!running) { putchar('\n'); break; }

            if (paused > 0) {

                pthread_mutex_lock(&state.lock);
                state.pattern_index = i;  // 恢复后仍从 i 这个符号开始输出
                pthread_mutex_unlock(&state.lock);
                break;
            }

            if (pattern[i] == '|') {
                putchar('|');
                continue;
            }
            putchar(pattern[i]);
            sleep_sec(interval_sec);
        }

        if (!pattern[i]) {
            pthread_mutex_lock(&state.lock);
            state.pattern_index = 0; // new measure
            pthread_mutex_unlock(&state.lock);
            putchar('\n');
        }
    }
    return NULL;
}

// -------------- Trim helpers for error printing --------------
static void trim_newline_spaces(char* s) {
    if (!s) return;
    size_t L = strlen(s);
    while (L && (s[L-1]=='\n' || s[L-1]=='\r' || s[L-1]==' ' || s[L-1]=='\t')) s[--L] = '\0';
}

// ---------------- /dev/local/metronome : read ----------------
int io_read_metronome(resmgr_context_t* ctp, io_read_t* msg, RESMGR_OCB_T* ocb) {
    static char buffer[256];

    pthread_mutex_lock(&state.lock);
    const char* pat = find_pattern(state.top, state.bottom);
    int intervals = count_intervals(pat);
    double interval_sec = (60.0 * state.top / (double)state.bpm) / (double)intervals;
    state.pattern_index = 0; // reset output on read

    // split seconds into sec + nsec (for reporting nanoSecs)
    double secs = interval_sec;
    long sec_part = (long)secs;
    double frac = secs - (double)sec_part;
    long nsec = (long)(frac * 1000000000.0 + 0.5);
    if (nsec >= 1000000000L) { sec_part += 1; nsec -= 1000000000L; }

    int len = snprintf(buffer, sizeof(buffer),
        "[metronome: %d beats/min, time signature %d/%d, "
        "secs-per- interval: %.2f, nanoSecs: %09ld]\n",
        state.bpm, state.top, state.bottom, interval_sec, nsec);
    pthread_mutex_unlock(&state.lock);

    if (ocb->offset >= len) return 0;
    int n = MIN(msg->i.nbytes, len - ocb->offset);
    SETIOV(ctp->iov, buffer + ocb->offset, n);
    ocb->offset += n;
    _IO_SET_READ_NBYTES(ctp, n);
    return _RESMGR_NPARTS(1);
}

// -------------- /dev/local/metronome-help : read --------------
int io_read_help(resmgr_context_t* ctp, io_read_t* msg, RESMGR_OCB_T* ocb) {
    static const char* text =
        "Metronome Resource Manager (ResMgr)\n"
        "Usage: metronome <bpm> <ts-top> <ts-bottom>\n\n"
        "API:\n"
        "pause [1-9]   - pause the metronome for 1-9 seconds\n"
        "quit          - quit the metronome\n"
        "set <bpm> <ts-top> <ts-bottom> - change metronome settings\n"
        "start         - start from stopped state\n"
        "stop          - stop metronome (resume with 'start')\n";
    int len = (int)strlen(text);
    if (ocb->offset >= len) return 0;
    int n = MIN(msg->i.nbytes, len - ocb->offset);
    SETIOV(ctp->iov, text + ocb->offset, n);
    ocb->offset += n;
    _IO_SET_READ_NBYTES(ctp, n);
    return _RESMGR_NPARTS(1);
}

// -------------- /dev/local/metronome-help : write (reject) --------------
int io_write_help(resmgr_context_t* ctp, io_write_t* msg, RESMGR_OCB_T* ocb) {
    char buffer[256];
    int len = msg->i.nbytes;
    if (len >= (int)sizeof(buffer)) len = (int)sizeof(buffer) - 1;
    resmgr_msgread(ctp, buffer, len, sizeof(io_write_t));
    buffer[len] = '\0';
    trim_newline_spaces(buffer);

    // 按作业风格输出一条格式化错误（stderr），程序继续运行
    fprintf(stderr, "Error – %s is not a valid command\n", " Writes-Not-Allowed ");
    return EPERM;  // Operation not permitted
}

// ---------------- /dev/local/metronome : write ----------------
int io_write_metronome(resmgr_context_t* ctp, io_write_t* msg, RESMGR_OCB_T* ocb) {
    char buffer[256];
    int len = msg->i.nbytes;
    if (len >= (int)sizeof(buffer)) len = (int)sizeof(buffer) - 1;
    resmgr_msgread(ctp, buffer, len, sizeof(io_write_t));
    buffer[len] = '\0';
    trim_newline_spaces(buffer);

    char cmd[64] = {0};
    sscanf(buffer, "%63s", cmd);

    int ok = 1; // assume valid

    if (strcmp(cmd, "pause") == 0) {
        int val = 0;
        // 支持 "pause 3"；无数字会被视为 0 → invalid
        sscanf(buffer + 5, "%d", &val);
        if (val >= 1 && val <= 9) {
            if (g_coid != -1) {
                MsgSendPulse(g_coid, 10, PULSE_CODE_PAUSE, val);
            } else {
                // 兜底
                pthread_mutex_lock(&state.lock);
                state.paused = val;
                pthread_mutex_unlock(&state.lock);
            }
        } else {
            ok = 0;
        }

    } else if (strcmp(cmd, "set") == 0) {
        int bpm, top, bottom;
        if (sscanf(buffer + 3, "%d %d %d", &bpm, &top, &bottom) == 3 &&
            bpm > 0 && top > 0 && bottom > 0 && is_valid_signature(top, bottom)) {
            pthread_mutex_lock(&state.lock);
            state.bpm = bpm;
            state.top = top;
            state.bottom = bottom;
            state.pattern_index = 0; // reset on set
            pthread_mutex_unlock(&state.lock);
        } else {
            ok = 0; // ignore & keep last valid settings
        }

    } else if (strcmp(cmd, "start") == 0) {
    	pthread_mutex_lock(&state.lock);
    	state.pattern_index = 0;   // 强制从 |1 开始
    	state.paused = 0;          // 保险起见
    	state.running = 1;
    	pthread_mutex_unlock(&state.lock);

    } else if (strcmp(cmd, "stop") == 0) {
    	pthread_mutex_lock(&state.lock);
    	state.running = 0;
    	state.paused = 0;          // 清掉任何尚未执行的 pause
    	state.pattern_index = 0;   // 不记当前位置，下一次一定从 |1 开始
    	pthread_mutex_unlock(&state.lock);

    } else if (strcmp(cmd, "quit") == 0) {
        if (g_coid != -1) {
            MsgSendPulse(g_coid, 10, PULSE_CODE_QUIT, 0);
        } else {
            // 兜底
            pthread_mutex_lock(&state.lock);
            state.quit = 1;
            state.running = 0;
            pthread_mutex_unlock(&state.lock);
        }

    } else {
        ok = 0;
    }

    if (!ok) {
        fprintf(stderr, "Error – %s is not a valid command\n", buffer);
    }

    _IO_SET_WRITE_NBYTES(ctp, len);
    return _RESMGR_NPARTS(0);
}

// ------------------------------ main ------------------------------
int main(int argc, char* argv[]) {
    if (argc != 4) {
        fprintf(stderr, "Usage: %s <bpm> <top> <bottom>\n", argv[0]);
        return EXIT_FAILURE;
    }

    // Initialize state from argv (作业主要在 set 时要求校验；启动参数不强校验)
    state.bpm = atoi(argv[1]);
    state.top = atoi(argv[2]);
    state.bottom = atoi(argv[3]);
    state.running = 1;
    state.paused = 0;
    state.quit = 0;
    state.pattern_index = 0;
    pthread_mutex_init(&state.lock, NULL);

    // ---------- dispatcher / resmgr setup ----------
    g_dpp = dispatch_create();
    if (!g_dpp) {
        perror("dispatch_create");
        return EXIT_FAILURE;
    }
    dispatch_t* dpp = g_dpp;

    resmgr_attr_t attr;
    memset(&attr, 0, sizeof(attr));
    attr.nparts_max = 1;
    attr.msg_max_size = 2048;

    iofunc_attr_t io_attr, help_attr;
    iofunc_attr_init(&io_attr,  S_IFCHR | 0666, NULL, NULL);
    iofunc_attr_init(&help_attr, S_IFCHR | 0444, NULL, NULL);

    resmgr_connect_funcs_t cfunc;
    resmgr_io_funcs_t io_func;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cfunc, _RESMGR_IO_NFUNCS, &io_func);
    io_func.read  = io_read_metronome;
    io_func.write = io_write_metronome;

    g_attach_io = resmgr_attach(dpp, &attr, DEVICE_NAME, _FTYPE_ANY, 0,
                                &cfunc, &io_func, &io_attr);
    if (g_attach_io == -1) {
        fprintf(stderr, "metronome: device %s is busy (already running?) — %s\n",
                DEVICE_NAME, strerror(errno));
        goto fail;
    }

    resmgr_connect_funcs_t hcfunc;
    resmgr_io_funcs_t hfunc;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &hcfunc, _RESMGR_IO_NFUNCS, &hfunc);
    hfunc.read  = io_read_help;
    hfunc.write = io_write_help;

    g_attach_help = resmgr_attach(dpp, &attr, HELP_DEVICE, _FTYPE_ANY, 0,
                                  &hcfunc, &hfunc, &help_attr);
    if (g_attach_help == -1) {
        fprintf(stderr, "metronome: device %s is busy (already running?) — %s\n",
                HELP_DEVICE, strerror(errno));
        goto fail;
    }

    // side-channel: connect to our own dispatcher channel & attach pulse handlers
    g_coid = message_connect(dpp, _NTO_SIDE_CHANNEL);
    if (g_coid == -1) {
        perror("message_connect");
        goto fail;
    }
    pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, PULSE_CODE_PAUSE, on_pulse, NULL);
    pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, PULSE_CODE_QUIT,  on_pulse, NULL);

    // 最后再启动 metronome 线程（确保 attach 成功，便于失败时清理）
    if (pthread_create(&metronome_thread, NULL, metronome_func, NULL) != 0) {
        perror("pthread_create");
        goto fail;
    }

    dispatch_context_t* ctp = dispatch_context_alloc(dpp);
    while (!state.quit) {
        ctp = dispatch_block(ctp);
        dispatch_handler(ctp);
    }

    // ---------- graceful cleanup ----------
    pthread_join(metronome_thread, NULL);
    pthread_mutex_destroy(&state.lock);

    if (g_attach_io   != -1) resmgr_detach(dpp, g_attach_io,   _RESMGR_DETACH_ALL);
    if (g_attach_help != -1) resmgr_detach(dpp, g_attach_help, _RESMGR_DETACH_ALL);

    if (g_coid != -1) ConnectDetach(g_coid);
    if (dpp) dispatch_destroy(dpp);

    return 0;

fail:
    if (g_attach_io   != -1) resmgr_detach(dpp, g_attach_io,   _RESMGR_DETACH_ALL);
    if (g_attach_help != -1) resmgr_detach(dpp, g_attach_help, _RESMGR_DETACH_ALL);
    if (g_coid != -1) ConnectDetach(g_coid);
    if (dpp) dispatch_destroy(dpp);
    pthread_mutex_destroy(&state.lock);
    return EXIT_FAILURE;
}
