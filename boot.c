/*
 * Magnesium OS - init (PID 1): system setup, disk, login and sessions.
 * Original code by alxa, MIT licensed.
 *
 * This one program is several things, chosen by the name it is started as:
 *   /init            the init system and login prompt
 *   /sbin/passwd     the setuid helper that lets users change their password
 *   /sbin/mg-auth    the setuid helper that verifies administrator credentials
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <grp.h>
#include <dirent.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <sys/wait.h>
#include "cmds.h"
#include "users.h"
#include "shell.h"
#include "gfx.h"
#include "gui.h"
#include "session/supervise.h"
#include "net.h"
#include "version.h"
#include "registry.h"

#ifndef MG_ETC_DIR
#define MG_ETC_DIR "/etc"
#endif
#ifndef MG_HOME_DIR
#define MG_HOME_DIR "/home"
#endif

static int persistent;           /* 1 when the data disk is mounted on /data */

static void copy_font_asset(const char *src, const char *dst) {
    if (access(dst, F_OK) == 0) return;
    int in = open(src, O_RDONLY);
    if (in < 0) return;
    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) { close(in); return; }
    char buf[2048];
    ssize_t n;
    while ((n = read(in, buf, sizeof buf)) > 0) {
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(out, buf + off, (size_t)(n - off));
            if (w <= 0) { close(in); close(out); return; }
            off += w;
        }
    }
    close(in);
    close(out);
}


static void mount_disk(void) {
    mkdir("/data", 0755);
    const char *devs[] = { "/dev/vda", "/dev/nvme0n1", "/dev/sda", "/dev/vdb", NULL };
    int seen = 0, err = 0;
    for (int attempt = 0; attempt < 5 && !persistent; attempt++) {
        for (int i = 0; devs[i] && !persistent; i++) {
            if (access(devs[i], F_OK) != 0) continue;
            seen = 1;
            if (mount(devs[i], "/data", "ext2", MS_NOATIME | MS_NODEV, NULL) == 0 ||
                mount(devs[i], "/data", "vfat", MS_NOATIME | MS_NODEV, NULL) == 0) {
                persistent = 1;
                puts("Disk mounted on /data (your files and accounts are saved).");
            } else err = errno;
        }
        if (seen) break;
        usleep(100000);
    }
    if (seen && !persistent)
        printf("A disk was found but could not be mounted as ext2 (%s). Is it formatted?\n", strerror(err));
    if (persistent) {
        if (chown("/data", 0, 0) < 0) { /* keep going */ }
        chmod("/data", 0755);
        mkdir("/data/etc", 0755);
        mkdir("/data/home", 0755);
        mkdir("/data/bin", 0755);
        mkdir("/data/programs", 0755);
        mkdir("/data/config", 0755);
        mkdir("/data/cache", 0755);
        mkdir("/data/log", 0755);
        mkdir("/data/media", 0755);
        mkdir("/data/fonts", 0755);
        copy_font_asset("/share/fonts/Magnesium-Pixel.bdf", "/data/fonts/Magnesium-Pixel.bdf");
        copy_font_asset("/share/fonts/Magnesium-Pixel-Bold.bdf", "/data/fonts/Magnesium-Pixel-Bold.bdf");
        copy_font_asset("/share/fonts/Magnesium-Pixel-Slim.bdf", "/data/fonts/Magnesium-Pixel-Slim.bdf");
    }
}

static void setup_system(void) {
    mkdir("/dev", 0755);
    mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);   /* may already be mounted */
    if (fcntl(0, F_GETFD) == -1) {
        int fd = open("/dev/console", O_RDWR);
        if (fd >= 0) {
            dup2(fd, 0); dup2(fd, 1); dup2(fd, 2);
            if (fd > 2) close(fd);
        }
    }
    const char *dirs[] = { "/programs", "/bin", "/sbin", "/usr", "/usr/bin", "/usr/local",
                           "/usr/local/bin", "/tmp", "/etc", "/home", "/proc", "/sys",
                           "/dev/pts", "/dev/shm", NULL };
    for (int i = 0; dirs[i]; i++) mkdir(dirs[i], 0755);
    chmod("/tmp", 01777);                            /* everyone can write, only owners can delete */
    chmod("/dev/shm", 01777);
    mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
    mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
    mount("devpts", "/dev/pts", "devpts", MS_NOSUID | MS_NOEXEC, NULL);
    mount("tmpfs", "/dev/shm", "tmpfs", MS_NOSUID | MS_NODEV, NULL);
    chmod("/dev/ptmx", 0666);
    mount_disk();
    setenv("PATH", "/programs:/data/programs:/bin:/usr/bin:/usr/local/bin:/sbin:/data/bin", 1);
    if (!getenv("TERM")) setenv("TERM", "linux", 1);
}

static void chown_dir_devs(const char *dir, uid_t uid, gid_t gid, mode_t mode) {
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *e;
    while ((e = readdir(dp)) != NULL) {
        if (e->d_name[0] == '.') continue;
        char p[320];
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (chown(p, uid, gid) < 0) { /* ignore */ }
        chmod(p, mode);
    }
    closedir(dp);
}

/* Grant/revoke local display & input seat access for the active console user. */
static void set_seat_owner(uid_t uid, gid_t gid, mode_t mode) {
    if (geteuid() != 0) return;
    chown_dir_devs("/dev/dri", uid, gid, mode);
    chown_dir_devs("/dev/input", uid, gid, mode);
    const char *devs[] = { "/dev/fb0", "/dev/fb1", "/dev/tty0", "/dev/tty1", NULL };
    for (int i = 0; devs[i]; i++) {
        if (access(devs[i], F_OK) == 0) {
            if (chown(devs[i], uid, gid) < 0) { /* ignore */ }
            chmod(devs[i], mode);
        }
    }
    chmod("/dev/ptmx", 0666);
}

static void reset_console(void) {
    struct termios t;
    if (tcgetattr(0, &t) < 0) return;
    t.c_iflag |= ICRNL;
    t.c_oflag |= OPOST | ONLCR;
    t.c_lflag |= ECHO | ICANON | ISIG | IEXTEN;
    tcsetattr(0, TCSAFLUSH, &t);
}

/* ---------- first start ---------- */

static void first_start(void) {
    char name[64], home[96];
    puts("\nFirst start: no accounts exist yet.");
    puts("Create the administrator account (called 'root'). Passwords need 8+ characters.\n");
    char pw[128];
    if (ask_new_password(pw, sizeof pw) < 0) { sleep(2); return; }
    snprintf(home, sizeof home, "%s/root", users_homebase());
    if (user_add("root", pw, 0, 0, home) < 0) { puts("Could not create the account."); sleep(2); return; }
    user_make_home(home, 0, 0);
    memset(pw, 0, sizeof pw);

    puts("\nRecommended: also create a regular user for everyday work.");
    if (read_line("Username (press Enter to skip): ", name, sizeof name, 1) > 0) {
        if (!user_valid_name(name)) puts("Invalid name (use lowercase letters, digits, - or _); skipped.");
        else if (ask_new_password(pw, sizeof pw) == 0) {
            uid_t uid = users_next_uid();
            snprintf(home, sizeof home, "%s/%s", users_homebase(), name);
            if (user_add(name, pw, uid, uid, home) == 0) user_make_home(home, uid, uid);
        }
        memset(pw, 0, sizeof pw);
    }
    if (users_save() < 0) {
        /* The accounts only exist in memory now, so the next login cycle will
           run setup again. Say so clearly instead of looping silently. */
        puts("\nError: the accounts could not be saved to the data disk.");
        puts("The disk may be damaged or full. Setup will start again.");
        sleep(3);
    }
    else if (!persistent) puts("\nNote: no disk is attached, so accounts are lost when you reboot (see README).");
    puts("");
}

/* ---------- login and sessions ---------- */

static void session_body(void) { shell_session(); }   /* one worker: shell or desktop */

static void run_session(const struct user *u, int graphical) {
    struct user me = *u;                  /* copy: the table may be reloaded */
    if (graphical) set_seat_owner(me.uid, me.gid, 0660);
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0) { if (graphical) set_seat_owner(0, 0, 0600); puts("fork failed"); return; }
    if (pid == 0) {
        setsid();
        ioctl(0, TIOCSCTTY, 1);           /* make the console this session's terminal */
        if (setgroups(0, NULL) < 0 && geteuid() == 0) _exit(1);
        if (setgid(me.gid) < 0 || setuid(me.uid) < 0) _exit(1);
        if (getuid() != me.uid || geteuid() != me.uid) _exit(1);   /* never keep privileges by mistake */
        const char *term = getenv("TERM");
        char termcopy[64] = "linux";
        if (term) snprintf(termcopy, sizeof termcopy, "%s", term);
        clearenv();
        setenv("PATH", "/programs:/data/programs:/bin:/usr/bin:/usr/local/bin:/sbin:/data/bin", 1);
        setenv("HOME", me.home, 1);
        setenv("USER", me.name, 1);
        setenv("LOGNAME", me.name, 1);
        setenv("TERM", termcopy, 1);
        if (graphical) setenv("MG_GRAPHICAL_LOGIN", "1", 1);
        { char up[200]; snprintf(up, sizeof up, "%s/.mg-registry", me.home); reg_set_paths(NULL, up); }
        mg_conf_load_all();
        reg_apply_env();
        umask(022);
        if (chdir(me.home) < 0 && chdir("/") < 0) _exit(1);
        if (!graphical) printf("\nWelcome, %s. Type 'help' for commands.\n\n", me.name);
        /* A crashed shell or desktop is restarted here, without a new login. */
        _exit(session_supervise(session_body, me.name) < 0 ? 1 : 0);
    }
    int st;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) ;
    if (graphical) set_seat_owner(0, 0, 0600);
    reset_console();
}

static void login_cycle(void) {
    static int failures;
    while (waitpid(-1, NULL, WNOHANG) > 0) ;         /* reap orphans (PID 1 duty) */
    users_load();
    reg_refresh();                                   /* settings may have changed in a session */

    int graphical = gfx_is_local_vt() && gfx_probe(NULL) != GFX_NONE;
    if (!users_exist()) {
        if (graphical && gui_first_start() == 0) return;
        first_start();
        return;
    }

    char name[64], pw[128];
    if (graphical) {
        if (gui_login(name, sizeof name) == 0) {
            users_load();
            const struct user *u = user_find(name);
            if (u) { failures = 0; run_session(u, 1); }
            return;
        }
    }

    if (read_line(OS_SHORT " login: ", name, sizeof name, 1) < 0) { sleep(1); return; }
    if (!name[0]) return;
    if (read_password("Password: ", pw, sizeof pw) < 0) { sleep(1); return; }
    const struct user *u = user_find(name);
    int ok = user_verify(u, pw);
    memset(pw, 0, sizeof pw);
    if (!ok) {
        failures++;
        int base = atoi(reg_get(HIVE_SYSTEM, "Security/LoginDelay", "2"));
        if (base < 0) base = 0;
        if (base > 30) base = 30;
        sleep((unsigned)(failures < 3 ? base : base * 2 + 1));
        puts("Login incorrect\n");
        return;
    }
    failures = 0;
    run_session(u, 0);
}

static void log_kmsg(const char *fmt, ...) {
    int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    if (fd < 0) fd = open("/dev/ttyS0", O_WRONLY | O_NOCTTY | O_CLOEXEC);
    if (fd < 0) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) {
        size_t len = (size_t)(n < (int)sizeof buf ? n : (int)sizeof buf - 1);
        ssize_t w = write(fd, buf, len);
        (void)w;
    }
    close(fd);
}

static void init_loop(void) {
    users_set_dir(persistent ? "/data/etc" : MG_ETC_DIR);
    users_set_homebase(persistent ? "/data/home" : MG_HOME_DIR);
    {
        char rp[200];
        snprintf(rp, sizeof rp, "%s/registry", persistent ? "/data/etc" : MG_ETC_DIR);
        reg_set_paths(rp, "");               /* system settings and variables */
    }
    mg_conf_ensure_template();
    mg_conf_load_all();

    /* Bring up loopback synchronously and auto-configure NIC (DHCP/static) in background */
    sethostname(OS_SHORT, strlen(OS_SHORT));
    {
        int pfd = open("/proc/sys/net/ipv4/ping_group_range", O_WRONLY | O_CLOEXEC);
        if (pfd >= 0) { ssize_t w = write(pfd, "0 2147483647\n", 13); (void)w; close(pfd); }
        pid_t npid = fork();
        if (npid == 0) {
            net_boot_init();
            struct net_iface ifs[8];
            int cnt = net_list_ifaces(ifs, 8);
            for (int i = 0; i < cnt; i++) {
                if (!ifs[i].loopback) {
                    log_kmsg("<6>%s %s: network ready [%s] driver=%s ip=%s\n",
                             OS_NAME, OS_VERSION, ifs[i].name, ifs[i].driver, ifs[i].ip);
                    break;
                }
            }
            _exit(0);
        }
    }

    puts("");
    puts("  " OS_NAME " " OS_VERSION_LONG);
    puts("  Made by " OS_AUTHOR " - Linux kernel + Magnesium shell");
    puts("");
    struct gfx_info gi;
    if (gfx_probe(&gi) != GFX_NONE)
        log_kmsg("<6>%s %s: graphics ready [%s] driver=%s %dx%d\n",
                 OS_NAME, OS_VERSION,
                 gi.backend == GFX_GPU_DRIVER ? "GPU-KMS" : "Basic-Display",
                 gi.driver, gi.width, gi.height);
    else
        log_kmsg("<6>%s %s: serial console ready\n", OS_NAME, OS_VERSION);
    for (;;) login_cycle();
}

int main(int argc, char **argv) {
    const char *prog = base_name(argv[0]);
    if (geteuid() != getuid()) {                     /* only these two restricted setuid entry points */
        if (!strcmp(prog, "passwd")) return passwd_main(argc, argv);
        if (!strcmp(prog, "mg-auth")) return regauth_main(argc, argv);
        fputs("not permitted\n", stderr); return 1;
    }
    if (!strcmp(prog, "passwd")) return passwd_main(argc, argv);
    if (!strcmp(prog, "mg-auth")) return regauth_main(argc, argv);

    int pid1 = getpid() == 1;
    if (pid1) setup_system();
    if (pid1 || (argc > 1 && !strcmp(argv[1], "--init"))) {
        init_loop();
        return 0;
    }
    {
        char up[200] = "/tmp/.mg-user-registry";
        const char *hm = getenv("HOME");
        if (hm && hm[0]) snprintf(up, sizeof up, "%.170s/.mg-registry", hm);
        reg_set_paths("/tmp/.mg-sys-registry", up);
        mg_conf_load_all();
    }
    shell_session();                                 /* development mode: no login */
    return 0;
}
