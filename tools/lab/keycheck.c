/* yremote-lab keycheck on Windows (in the console session: a task with /it, docs/lab.md): the injected keys as a
 * low-level hook of this program sees them, and the locks. Every key but the two locks' is swallowed by the hook, so
 * nothing is typed into what is in front; the locks are put back. macOS: keycheck.m. */
#ifdef _WIN32
#include "yremote/base/keys.h"
#include "yremote/os/inject.h"
#include "yremote/os/keygrab.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int lab_keycheck(void);

static struct { DWORD vk, sc, flags; } seen[64];
static int nseen;
static HHOOK hook;

static LRESULT CALLBACK proc(int code, WPARAM wp, LPARAM lp) {
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)lp;
    if (code != HC_ACTION || !(k->flags & LLKHF_INJECTED)) return CallNextHookEx(hook, code, wp, lp);
    if (nseen < 64) { seen[nseen].vk = k->vkCode; seen[nseen].sc = k->scanCode; seen[nseen++].flags = k->flags; }
    return k->vkCode == VK_CAPITAL || k->vkCode == VK_NUMLOCK ? CallNextHookEx(hook, code, wp, lp) : 1;
}

static void pump(DWORD ms) {
    DWORD t = GetTickCount();
    MSG m;
    while (GetTickCount() - t < ms) { while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(1); }
}

/* the injection on its own thread, as a host's is, with no window and no messages of its own */
static yr_inj job[8];
static int njob;
static volatile LONG refused;   /* the system took none: the secure desktop (locked) is in front */
static DWORD WINAPI inject_thread(void *u) {
    (void)u;
    for (int i = 0; i < njob; i++) if (yr_inject(&job[i]) != 0) InterlockedExchange(&refused, 1);
    return 0;
}
static HANDLE worker_go, worker_done;
static DWORD WINAPI worker(void *u) {   /* (one thread for all of them: what it knows of the locks could go stale) */
    while (WaitForSingleObject(worker_go, INFINITE) == WAIT_OBJECT_0 && njob >= 0) { inject_thread(u); SetEvent(worker_done); }
    return 0;
}
static void run(void) {
    nseen = 0;
    SetEvent(worker_go);
    for (int i = 0; i < 400 && WaitForSingleObject(worker_done, 0) != WAIT_OBJECT_0; i++) pump(5);   /* (the hook is called while this pumps) */
    pump(40);
    njob = 0;
}
static void add(uint16_t usage, bool down, int caps, int num) {
    job[njob++] = (yr_inj){ .kind = YR_INJ_KEY, .usage = usage, .down = down, .locked = caps >= 0 || num >= 0, .caps = (int8_t)caps, .num = (int8_t)num };
}
/* the viewer's grab (os/keygrab_win.c) with the same injected keys: what it gives, and what it lets by (this program's own
 * hook, set before it, sees and swallows that) */
static struct { int code, mods; bool down; } gave[64];
static int ngave, nlost;
static bool on_grab(void *u, int code, bool down, int mods) {
    (void)u;
    if (code == YR_KEYGRAB_LOST) { nlost++; return false; }
    if (ngave < 64) { gave[ngave].code = code; gave[ngave].down = down; gave[ngave++].mods = mods; }
    return true;
}

static int said(const char *what, bool ok) { printf("keycheck: %s: %s\n", what, ok ? "ok" : "FAIL"); return !ok; }
static DWORD WINAPI locks_thread(void *u) { (void)u; return (DWORD)((GetKeyState(VK_CAPITAL) & 1) | (GetKeyState(VK_NUMLOCK) & 1) << 1); }
static int locks(void) {   /* (read by a new thread: this one's own view of the keys could be old) */
    DWORD r = 0;
    HANDLE t = CreateThread(NULL, 0, locks_thread, NULL, 0, NULL);
    while (WaitForSingleObject(t, 0) != WAIT_OBJECT_0) pump(1);
    GetExitCodeThread(t, &r);
    CloseHandle(t);
    return (int)r;
}

int lab_keycheck(void) {
    hook = SetWindowsHookExW(WH_KEYBOARD_LL, proc, GetModuleHandleW(NULL), 0);
    if (!hook) { printf("keycheck: no hook: not run\n"); return 2; }
    worker_go = CreateEventW(NULL, FALSE, FALSE, NULL);
    worker_done = CreateEventW(NULL, FALSE, FALSE, NULL);
    HANDLE t = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    pump(50);
    int was = locks(), bad = 0;
    printf("keycheck: the locks were %d (1 Caps, 2 Num)\n", was);
    add(0x48, true, -1, -1); add(0x48, false, -1, -1);
    run();
    bad += said("Pause is Pause", nseen == 2 && seen[0].vk == VK_PAUSE);
    add(0x46, true, -1, -1); add(0x46, false, -1, -1);
    run();
    bad += said("Print Screen", nseen == 2 && seen[0].vk == VK_SNAPSHOT);
    add(0xe5, true, -1, -1); add(0x04, true, -1, -1); add(0x04, false, -1, -1); add(0xe5, false, -1, -1);
    run();
    bad += said("the right Shift and A, in order", nseen == 4 && seen[0].vk == VK_RSHIFT && seen[1].vk == 'A' && seen[3].vk == VK_RSHIFT);
    if (refused) { printf("keycheck: this computer is locked: not run\n"); return 2; }
    SetEnvironmentVariableA("YREMOTE_TEST_GRAB", "1");
    _putenv("YREMOTE_TEST_GRAB=1");
    bad += said("the grab starts", yr_keygrab_start(NULL, on_grab, NULL) && yr_keygrab_ready());
    yr_keygrab_set(true);
    add(0xe5, true, -1, -1); add(0x04, true, -1, -1); add(0x04, false, -1, -1); add(0xe5, false, -1, -1); add(0xe3, true, -1, -1); add(0xe3, false, -1, -1);
    run();
    bad += said("the grab: right Shift, A, the Windows key, in order, none let by",
                ngave == 6 && nseen == 0 && gave[0].code == 0x36 && gave[0].down && gave[1].code == 0x1e && gave[1].mods == YR_MOD_SHIFT &&
                    !gave[3].down && gave[3].mods == 0 && gave[4].code == 0xe05b && !gave[5].down);
    ngave = 0;
    add(0xe0, true, -1, -1);
    run();
    bad += said("the grab: a held Ctrl is known", ngave == 1 && yr_keygrab_mods() == 1);
    yr_keygrab_set(false);   /* (the picture lost the keys with Ctrl down) */
    add(0xe0, false, -1, -1); add(0x04, true, -1, -1); add(0x04, false, -1, -1);
    run();
    bad += said("the grab off: Ctrl's release still swallowed, the next key let by", ngave == 2 && !gave[1].down && nseen == 2 && seen[0].vk == 'A');
    ngave = 0;
    yr_keygrab_set(true);
    yr_keygrab_text(true);
    add(0x04, true, -1, -1); add(0x04, false, -1, -1); add(0x28, true, -1, -1); add(0x28, false, -1, -1);
    run();
    bad += said("typing here: letters and Enter let by", ngave == 0 && nseen == 4);
    add(0xe0, true, -1, -1); add(0x06, true, -1, -1); add(0x06, false, -1, -1); add(0xe0, false, -1, -1);
    run();
    bad += said("typing here: Ctrl+C taken", ngave == 4 && nseen == 0);
    yr_keygrab_text(false);
    ngave = 0;
    for (int want = 0; want < 8; want++) {   /* the viewer's locks, each way and back: a keypad key says both */
        int w = want ^ (want >> 1);
        add(0x5c, true, w & 1, w >> 1 & 1);
        add(0x5c, false, w & 1, w >> 1 & 1);
        run();
        char s[80];
        snprintf(s, sizeof s, "Caps Lock %s, Num Lock %s as the viewer says (here %d, seen %d keys)", w & 1 ? "on" : "off", w & 2 ? "on" : "off", locks(), nseen);
        if (want == 1 && !refused) bad += said("the grab: Caps Lock given and let by, for its light", ngave > 0 && gave[0].code == 0x3a && nseen >= 2);
        if (refused) printf("keycheck: the desktops switched, the grab says %d time(s) to let go\n", nlost);
        if (refused) {
            printf("keycheck: the computer is locked: the locks not checked further (after %d of 8)\n", want);
            yr_keygrab_stop();
            for (int i = 0; i < 12; i++) {   /* (as they were: once the lock screen's curtain is back it takes a key again) */
                InterlockedExchange(&refused, 0);
                add(0x5c, true, was & 1, was >> 1 & 1); add(0x5c, false, was & 1, was >> 1 & 1);
                run();
                if (!refused && locks() == was) break;
                pump(5000);
            }
            printf("keycheck: the locks %s\n", locks() == was ? "put back" : "NOT put back: set them by hand");
            return bad ? 1 : 2;
        }
        bad += said(s, locks() == (w & 3));
    }
    int before = locks();
    add(0x39, true, before & 1 ? 0 : 1, -1); add(0x39, false, before & 1 ? 0 : 1, -1);
    run();
    bad += said("the Caps Lock key itself", locks() == (before ^ 1));
    add(0x5c, true, was & 1, was >> 1 & 1); add(0x5c, false, was & 1, was >> 1 & 1);   /* (as they were) */
    run();
    bad += said("the locks put back", locks() == was);
    yr_keygrab_stop();
    bad += said("the grab stops", !yr_keygrab_ready());
    UnhookWindowsHookEx(hook);
    njob = -1;
    SetEvent(worker_go);
    WaitForSingleObject(t, 1000);
    return bad ? 1 : 0;
}
#elif !defined(__APPLE__)
#include <stdio.h>
int lab_keycheck(void);
int lab_keycheck(void) { printf("keycheck: not on this system\n"); return 2; }
#else
typedef int lab_keycheck_is_in_keycheck_m;
#endif
