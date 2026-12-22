/* The direct keys remembered on this computer (secrets.h): the Keychain (macOS, Security's C interface), the Credential
 * Manager (Windows, wincred), or memory (a demo). The UI thread's only. */
#include "app/secrets.h"
#include "yremote/base/yrutil.h"
#include "yremote/os/files.h"
#include "yremote/proto/lists.h"

#include <string.h>

#if defined(__APPLE__)
#include <Security/Security.h>
#elif defined(_WIN32)
#include <windows.h>
#include <wincred.h>
#endif

static char SERVICE[1200];   /* "yremote direct key · <data folder>": a test's folder never sees the person's */
static bool MEMORY;

/* (a demo: nothing reaches the system) */
static struct { char target[SECRET_TARGET], secret[SECRET_MAX + 1]; } MEM[SECRET_CACHE];

/* "is there one", by target: the newest SECRET_CACHE asked (the store asked once each, not each frame) */
static struct { char target[SECRET_TARGET]; bool has; } CACHE[SECRET_CACHE];
static int cache_next;

static void cache_set(const char *target, bool has) {
    for (int i = 0; i < SECRET_CACHE; i++)
        if (CACHE[i].target[0] && !strcmp(CACHE[i].target, target)) { CACHE[i].has = has; return; }
    yb_snprintf(CACHE[cache_next].target, sizeof CACHE[cache_next].target, "%s", target);
    CACHE[cache_next].has = has;
    cache_next = (cache_next + 1) % SECRET_CACHE;
}

void app_secrets_init(const char *data_dir, bool memory_only) {
    yb_snprintf(SERVICE, sizeof SERVICE, "yremote direct key \xc2\xb7 %s", data_dir ? data_dir : "");
    MEMORY = memory_only;
    memset(CACHE, 0, sizeof CACHE);
    memset(MEM, 0, sizeof MEM);
}

#if defined(__APPLE__)

static CFStringRef cfs(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }

static CFMutableDictionaryRef query(const char *target) {
    CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
    CFStringRef sv = cfs(SERVICE);
    if (sv) { CFDictionarySetValue(q, kSecAttrService, sv); CFRelease(sv); }
    if (target) {
        CFStringRef a = cfs(target);
        if (a) { CFDictionarySetValue(q, kSecAttrAccount, a); CFRelease(a); }
    }
    return q;
}

static bool sys_get(const char *target, char *out, size_t cap) {
    CFMutableDictionaryRef q = query(target);
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef res = NULL;
    OSStatus st = SecItemCopyMatching(q, &res);
    CFRelease(q);
    bool ok = false;
    if (st == errSecSuccess && res && CFGetTypeID(res) == CFDataGetTypeID()) {
        CFIndex n = CFDataGetLength((CFDataRef)res);
        if (n > 0 && (size_t)n < cap && n <= SECRET_MAX) {
            memcpy(out, CFDataGetBytePtr((CFDataRef)res), (size_t)n);
            out[n] = 0;
            ok = !memchr(out, 0, (size_t)n);
        }
    }
    if (res) CFRelease(res);
    return ok;
}

static bool sys_has(const char *target) {
    CFMutableDictionaryRef q = query(target);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitOne);
    OSStatus st = SecItemCopyMatching(q, NULL);
    CFRelease(q);
    return st == errSecSuccess;
}

static void sys_del(const char *target) {
    CFMutableDictionaryRef q = query(target);
    SecItemDelete(q);
    CFRelease(q);
}

static bool sys_put(const char *target, const char *secret) {
    sys_del(target);
    CFMutableDictionaryRef q = query(target);
    CFDataRef d = CFDataCreate(NULL, (const UInt8 *)secret, (CFIndex)strlen(secret));
    CFDictionarySetValue(q, kSecValueData, d);
    CFDictionarySetValue(q, kSecAttrAccessible, kSecAttrAccessibleWhenUnlockedThisDeviceOnly);   /* (never synced off it) */
    CFStringRef label = cfs("YRemote");
    CFDictionarySetValue(q, kSecAttrLabel, label);
    OSStatus st = SecItemAdd(q, NULL);
    CFRelease(label);
    CFRelease(d);
    CFRelease(q);
    return st == errSecSuccess;
}

static int sys_clear(void) {
    CFMutableDictionaryRef q = query(NULL);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitAll);
    CFDictionarySetValue(q, kSecReturnAttributes, kCFBooleanTrue);
    CFTypeRef res = NULL;
    int n = 0;
    if (SecItemCopyMatching(q, &res) == errSecSuccess && res && CFGetTypeID(res) == CFArrayGetTypeID()) n = (int)CFArrayGetCount((CFArrayRef)res);
    if (res) CFRelease(res);
    CFRelease(q);
    for (int i = 0; i < n + 1; i++) {   /* (SecItemDelete takes them all at once; again until none is left) */
        CFMutableDictionaryRef d = query(NULL);
        OSStatus st = SecItemDelete(d);
        CFRelease(d);
        if (st != errSecSuccess) break;
    }
    return n;
}

static bool sys_available(void) { return true; }

#elif defined(_WIN32)

#define CRED_NAME_MAX 1400
static bool wname(const char *target, wchar_t *out, int cap) {   /* "<service>|<target>" in UTF-16 */
    char n[CRED_NAME_MAX];
    yb_snprintf(n, sizeof n, "%s|%s", SERVICE, target ? target : "*");
    return MultiByteToWideChar(CP_UTF8, 0, n, -1, out, cap) > 0;
}

static bool sys_get(const char *target, char *out, size_t cap) {
    wchar_t n[CRED_NAME_MAX];
    PCREDENTIALW c = NULL;
    if (!wname(target, n, CRED_NAME_MAX) || !CredReadW(n, CRED_TYPE_GENERIC, 0, &c)) return false;
    bool ok = c->CredentialBlobSize > 0 && c->CredentialBlobSize <= SECRET_MAX && c->CredentialBlobSize < cap;
    if (ok) {
        memcpy(out, c->CredentialBlob, c->CredentialBlobSize);
        out[c->CredentialBlobSize] = 0;
        ok = !memchr(out, 0, c->CredentialBlobSize);
    }
    SecureZeroMemory(c->CredentialBlob, c->CredentialBlobSize);
    CredFree(c);
    return ok;
}

static bool sys_has(const char *target) {
    wchar_t n[CRED_NAME_MAX];
    PCREDENTIALW c = NULL;
    if (!wname(target, n, CRED_NAME_MAX) || !CredReadW(n, CRED_TYPE_GENERIC, 0, &c)) return false;
    CredFree(c);
    return true;
}

static void sys_del(const char *target) {
    wchar_t n[CRED_NAME_MAX];
    if (wname(target, n, CRED_NAME_MAX)) CredDeleteW(n, CRED_TYPE_GENERIC, 0);
}

static bool sys_put(const char *target, const char *secret) {
    wchar_t n[CRED_NAME_MAX];
    if (!wname(target, n, CRED_NAME_MAX)) return false;
    CREDENTIALW c;
    memset(&c, 0, sizeof c);
    c.Type = CRED_TYPE_GENERIC;
    c.TargetName = n;
    c.CredentialBlobSize = (DWORD)strlen(secret);
    c.CredentialBlob = (LPBYTE)secret;
    c.Persist = CRED_PERSIST_LOCAL_MACHINE;   /* (this computer only: not roamed) */
    c.UserName = L"YRemote";
    return CredWriteW(&c, 0) != 0;
}

static int sys_clear(void) {
    wchar_t filter[CRED_NAME_MAX];
    if (!wname(NULL, filter, CRED_NAME_MAX)) return 0;   /* ("<service>|*") */
    DWORD n = 0;
    PCREDENTIALW *all = NULL;
    if (!CredEnumerateW(filter, 0, &n, &all)) return 0;
    for (DWORD i = 0; i < n; i++) CredDeleteW(all[i]->TargetName, CRED_TYPE_GENERIC, 0);
    CredFree(all);
    return (int)n;
}

static bool sys_available(void) { return true; }

#else

static bool sys_get(const char *target, char *out, size_t cap) { (void)target; (void)out; (void)cap; return false; }
static bool sys_has(const char *target) { (void)target; return false; }
static void sys_del(const char *target) { (void)target; }
static bool sys_put(const char *target, const char *secret) { (void)target; (void)secret; return false; }
static int sys_clear(void) { return 0; }
static bool sys_available(void) { return false; }

#endif

bool app_secrets_available(void) { return MEMORY || sys_available(); }

bool app_secret_has(const char *target) {
    if (!target || !target[0]) return false;
    for (int i = 0; i < SECRET_CACHE; i++)
        if (CACHE[i].target[0] && !strcmp(CACHE[i].target, target)) return CACHE[i].has;
    bool has = false;
    if (MEMORY) {
        for (int i = 0; i < SECRET_CACHE && !has; i++) has = MEM[i].target[0] && !strcmp(MEM[i].target, target);
    } else has = sys_has(target);
    cache_set(target, has);
    return has;
}

bool app_secret_get(const char *target, char *out, size_t cap) {
    out[0] = 0;
    if (!target || !target[0] || cap < 2) return false;
    if (MEMORY) {
        for (int i = 0; i < SECRET_CACHE; i++)
            if (MEM[i].target[0] && !strcmp(MEM[i].target, target)) { yb_snprintf(out, cap, "%s", MEM[i].secret); return true; }
        return false;
    }
    return sys_get(target, out, cap);
}

bool app_secret_put(const char *target, const char *secret) {
    if (!target || !target[0] || !secret || !secret[0] || strlen(secret) > SECRET_MAX) return false;
    bool ok = false;
    if (MEMORY) {
        int at = -1;
        for (int i = 0; i < SECRET_CACHE && at < 0; i++) if (!strcmp(MEM[i].target, target)) at = i;
        for (int i = 0; i < SECRET_CACHE && at < 0; i++) if (!MEM[i].target[0]) at = i;
        if (at >= 0) {
            yb_snprintf(MEM[at].target, sizeof MEM[at].target, "%s", target);
            yb_snprintf(MEM[at].secret, sizeof MEM[at].secret, "%s", secret);
            ok = true;
        }
    } else ok = sys_put(target, secret);
    cache_set(target, ok);
    return ok;
}

void app_secret_del(const char *target) {
    if (!target || !target[0]) return;
    if (MEMORY) {
        for (int i = 0; i < SECRET_CACHE; i++)
            if (!strcmp(MEM[i].target, target)) memset(&MEM[i], 0, sizeof MEM[i]);
    } else sys_del(target);
    cache_set(target, false);
}

int app_secrets_clear(void) {
    int n = 0;
    if (MEMORY) {
        for (int i = 0; i < SECRET_CACHE; i++) n += MEM[i].target[0] != 0;
        memset(MEM, 0, sizeof MEM);
    } else n = sys_clear();
    memset(CACHE, 0, sizeof CACHE);
    return n;
}

const char *app_pw_name(const char *target) {
    static char n[SECRET_TARGET];
    yb_snprintf(n, sizeof n, "password|%s", target ? target : "");
    return n;
}

int app_secrets_take_saved(const char *path) {
    static char text[YR_LIST_FILE_MAX + 1];
    static yr_saved l[SECRET_CACHE];
    FILE *f = yr_fopen(path, "rb");
    if (!f) return 0;
    size_t len = fread(text, 1, YR_LIST_FILE_MAX, f);
    fclose(f);
    int n = 0, moved = 0, left = 0;
    yr_saved_parse(text, len, l, SECRET_CACHE, &n);
    for (int i = 0; i < n; i++) {
        /* (one typed since then is newer; no store on this system: not remembered any more) */
        if (!app_secrets_available() || app_secret_has(app_pw_name(l[i].target)) || app_secret_put(app_pw_name(l[i].target), l[i].pw)) moved++;
        else l[left++] = l[i];
    }
    if (!left) yr_remove(path);
    else if (moved && (len = yr_saved_json(l, left, text, sizeof text)) > 0) yr_file_replace(path, text, len);
    memset(text, 0, sizeof text);
    memset(l, 0, sizeof l);
    return moved;
}
