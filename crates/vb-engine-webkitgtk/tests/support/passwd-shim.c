/*
 * Test-environment shim (dev container only): `cargo xtask devenv run` runs as a uid that has no
 * /etc/passwd entry, and dbus-daemon refuses to start without one ("Could not get password
 * database information for UID"). devenv-l3.sh preloads this into dbus-daemon only (and the
 * services it activates); it is never loaded into the test processes or the engine, and has
 * nothing to do with the browser's sandbox. Copied from spikes/linux-webkitgtk-host/harness.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pwd.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fill(struct passwd *pw, char *buf, size_t len) {
    const char *home = getenv("HOME");
    if (!home) home = "/tmp";
    const char *name = "vbtest";
    const char *shell = "/bin/sh";
    size_t need = strlen(name) + 1 + 2 + strlen(home) + 1 + strlen(shell) + 1;
    if (len < need) return ERANGE;
    char *p = buf;
    pw->pw_name = p; strcpy(p, name); p += strlen(name) + 1;
    pw->pw_passwd = p; strcpy(p, "x"); p += 2;
    pw->pw_dir = p; strcpy(p, home); p += strlen(home) + 1;
    pw->pw_shell = p; strcpy(p, shell);
    pw->pw_gecos = pw->pw_name;
    pw->pw_uid = getuid();
    pw->pw_gid = getgid();
    return 0;
}

int getpwuid_r(uid_t uid, struct passwd *pw, char *buf, size_t len, struct passwd **res) {
    static int (*real)(uid_t, struct passwd *, char *, size_t, struct passwd **);
    if (!real) real = dlsym(RTLD_NEXT, "getpwuid_r");
    int r = real(uid, pw, buf, len, res);
    if ((r != 0 || *res == NULL) && uid == getuid()) {
        r = fill(pw, buf, len);
        *res = r == 0 ? pw : NULL;
    }
    return r;
}

int getpwnam_r(const char *name, struct passwd *pw, char *buf, size_t len, struct passwd **res) {
    static int (*real)(const char *, struct passwd *, char *, size_t, struct passwd **);
    if (!real) real = dlsym(RTLD_NEXT, "getpwnam_r");
    int r = real(name, pw, buf, len, res);
    if ((r != 0 || *res == NULL) && name && strcmp(name, "vbtest") == 0) {
        r = fill(pw, buf, len);
        *res = r == 0 ? pw : NULL;
    }
    return r;
}

struct passwd *getpwuid(uid_t uid) {
    static struct passwd pw;
    static char buf[4096];
    struct passwd *res = NULL;
    getpwuid_r(uid, &pw, buf, sizeof buf, &res);
    return res;
}

struct passwd *getpwnam(const char *name) {
    static struct passwd pw;
    static char buf[4096];
    struct passwd *res = NULL;
    getpwnam_r(name, &pw, buf, sizeof buf, &res);
    return res;
}
