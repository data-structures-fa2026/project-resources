/* inhibit.c — "keep the computer awake while music plays".
 *
 * How: start a tiny helper process that holds a sleep/screen-saver lock for as long as ITS STANDARD INPUT stays open.
 * We keep the write end of a pipe; closing it (pause, quit, or even a crash: the kernel closes it for us) ends the helper and
 * the lock is released. Nothing can leak a lock.
 *   WSL     powershell.exe + SetThreadExecutionState   (WSL cannot stop Windows from sleeping by itself)
 *   Linux   systemd-inhibit                            macOS   caffeinate
 *   NAVA_INHIBIT_CMD="..."  runs your own command instead;  NAVA_NO_INHIBIT=1  turns the feature off. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "inhibit.h"

static pid_t child, zombie;
static int wfd = -1;

static int is_wsl(void) {
    if (getenv("WSL_DISTRO_NAME")) return 1;
    FILE *f = fopen("/proc/version", "r");
    if (!f) return 0;
    char b[256] = {0}; size_t n = fread(b, 1, sizeof b - 1, f); fclose(f);
    for (size_t i = 0; i < n; i++) b[i] = (char)tolower((unsigned char)b[i]);
    return strstr(b, "microsoft") != NULL;
}

static const char PS_SCRIPT[] =
    "Add-Type -Namespace N -Name K -MemberDefinition '[DllImport(\"kernel32.dll\")] public static extern uint SetThreadExecutionState(uint f);';"
    "[void][N.K]::SetThreadExecutionState(2147483651);"          /* ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED */
    "[void][Console]::In.ReadToEnd()";                            /* blocks until we close the pipe */

void inhibit_set(int on) {
    if (zombie && waitpid(zombie, NULL, WNOHANG) == zombie) zombie = 0;
    if (on && wfd < 0) {
        if (getenv("NAVA_NO_INHIBIT")) return;
        int p[2];
        if (pipe(p)) return;
        pid_t pid = fork();
        if (pid == 0) {
            dup2(p[0], 0); close(p[0]); close(p[1]);
            if (!freopen("/dev/null", "w", stdout) || !freopen("/dev/null", "w", stderr)) _exit(127);
            const char *custom = getenv("NAVA_INHIBIT_CMD");
            if (custom && *custom) execlp("sh", "sh", "-c", custom, (char *)NULL);
            else if (is_wsl()) execlp("powershell.exe", "powershell.exe", "-NoProfile", "-NonInteractive", "-Command", PS_SCRIPT, (char *)NULL);
#ifdef __APPLE__
            else execlp("caffeinate", "caffeinate", "-di", "sh", "-c", "cat >/dev/null", (char *)NULL);
#else
            else execlp("systemd-inhibit", "systemd-inhibit", "--what=idle:sleep", "--who=Nava", "--why=Playing music", "--mode=block",
                        "sh", "-c", "cat >/dev/null", (char *)NULL);
#endif
            _exit(127);
        }
        close(p[0]);
        if (pid < 0) { close(p[1]); return; }
        child = pid; wfd = p[1];
    } else if (!on && wfd >= 0) {
        close(wfd); wfd = -1;                                    /* EOF on its stdin: the helper exits, the lock is gone */
        zombie = child; child = 0;
    }
}
