/* The only program of the test image: checks as PID 1 what Slopinux needs from its kernel,
 * prints a line for each check and turns the machine off. Freestanding, no C library. */

#define SYS_read 0
#define SYS_write 1
#define SYS_open 2
#define SYS_close 3
#define SYS_nanosleep 35
#define SYS_mount 165
#define SYS_reboot 169
#define SYS_unshare 272
#define SYS_access 21
#define SYS_fork 57
#define SYS_exit 60
#define SYS_wait4 61
#define SYS_prctl 157
#define SYS_landlock_create_ruleset 444

#define CLONE_NEWUSER 0x10000000L
#define CLONE_NEWNET 0x40000000L
#define PR_SET_SECCOMP 22
#define SECCOMP_MODE_FILTER 2
#define LANDLOCK_CREATE_RULESET_VERSION 1
#define EFAULT 14

static long call(long number, long a, long b, long c, long d, long e)
{
    long result;
    register long r10 __asm__("r10") = d;
    register long r8 __asm__("r8") = e;
    __asm__ volatile("syscall" : "=a"(result)
                     : "a"(number), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8)
                     : "rcx", "r11", "memory");
    return result;
}

static unsigned long length(const char *text)
{
    unsigned long n = 0;
    while (text[n])
        n++;
    return n;
}

static void print(const char *text)
{
    call(SYS_write, 1, (long)text, (long)length(text), 0, 0);
}

static int failures;

static void check(const char *name, int good)
{
    print(good ? "kernel-test: ok: " : "kernel-test: FAIL: ");
    print(name);
    print("\n");
    failures += !good;
}

static int mounted(const char *type, const char *where)
{
    return call(SYS_mount, (long)type, (long)where, (long)type, 0, 0) == 0;
}

static int exists(const char *path)
{
    return call(SYS_access, (long)path, 0, 0, 0, 0) == 0;
}

static char text[4096]; /* the file that read_file read last, ended by a 0 */

static unsigned long read_file(const char *path)
{
    unsigned long used = 0;
    long got, fd = call(SYS_open, (long)path, 0, 0, 0, 0);

    if (fd >= 0) {
        while (used < sizeof text - 1 &&
               (got = call(SYS_read, fd, (long)(text + used), (long)(sizeof text - 1 - used), 0, 0)) > 0)
            used += (unsigned long)got;
        call(SYS_close, fd, 0, 0, 0, 0);
    }
    text[used] = 0;
    return used;
}

/* Whether /proc/filesystems has this file system; its name is the end of a line there. */
static int filesystem(const char *name)
{
    unsigned long used = read_file("/proc/filesystems"), n = length(name);

    for (unsigned long i = 0; i + 1 + n < used; i++) {
        unsigned long k = 0;
        while (k < n && text[i + 1 + k] == name[k])
            k++;
        if (text[i] == '\t' && k == n && text[i + 1 + n] == '\n')
            return 1;
    }
    return 0;
}

/* The names of the network interfaces, each followed by a space. */
static void interfaces(char *names, unsigned long size)
{
    unsigned long used = read_file("/proc/self/net/dev"), out = 0;

    /* Two lines of headings, then "  name: numbers" for each interface. */
    unsigned long i = 0;
    for (int line = 0; i < used; line++) {
        unsigned long end = i;
        while (end < used && text[end] != '\n')
            end++;
        if (line >= 2) {
            while (i < end && text[i] == ' ')
                i++;
            while (i < end && text[i] != ':' && out < size - 2)
                names[out++] = text[i++];
            names[out++] = ' ';
            if (out > size - 2)
                break;
        }
        i = end + 1;
    }
    names[out] = 0;
}

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* The kernel looks for USB devices and SCSI disks while /init runs already. */
static int appears(const char *path)
{
    static const long pause[2] = {0, 100000000};

    for (int tries = 0; tries < 100 && !exists(path); tries++)
        call(SYS_nanosleep, (long)pause, 0, 0, 0, 0);
    return exists(path);
}

/* The machine with the cards and controllers of other programs: a driver for each of them. */
static void cards(void)
{
    static const char *const drivers[] = {"vmxnet3", "pcnet32", "8139cp", "ne2k-pci", "tulip", "e1000", "e1000e"};
    static char path[] = "/sys/class/net/eth0";

    for (unsigned long i = 0; i < sizeof drivers / sizeof *drivers; i++) {
        path[sizeof path - 2] = (char)('0' + i);
        check(drivers[i], exists(path));
    }
    check("the USB network card", appears("/sys/class/net/usb0"));
    check("the disks of VMware: pvscsi and mptsas", appears("/sys/block/sda") && appears("/sys/block/sdb"));
}

/* Called by _start with an aligned stack. */
__attribute__((noreturn, used)) static void start(void)
{
    static char names[256];

    check("/dev is a devtmpfs", mounted("devtmpfs", "/dev"));
    check("/proc", mounted("proc", "/proc"));
    check("/sys", mounted("sysfs", "/sys"));
    if (read_file("/proc/cmdline") > 6 && same(text + length(text) - 6, "cards\n")) {
        cards();
        goto end;
    }
    check("the virtio disk", exists("/dev/vda"));
    check("a screen: /dev/fb0 and /dev/dri/card0", exists("/dev/fb0") && exists("/dev/dri/card0"));
    check("keyboard and mouse: /dev/input/event1", exists("/dev/input/event1"));
    check("text consoles: /dev/tty1", exists("/dev/tty1"));
    check("the file systems ext4, vfat, iso9660 and tmpfs",
          filesystem("ext4") && filesystem("vfat") && filesystem("iso9660") && filesystem("tmpfs"));
    check("no file system of another name is found", !filesystem("ext") && !filesystem("xt4"));

    /* slopnet expects no interface beside the loopback and the cards, and SPAM's sandbox
     * only the loopback. Tunnel drivers would add one to each network namespace. */
    interfaces(names, sizeof names);
    check("the interfaces are lo and eth0", same(names, "lo eth0 ") || same(names, "eth0 lo "));
    /* In a child: a process in a new user namespace may not turn the machine off. */
    int status = -1;
    long child = call(SYS_fork, 0, 0, 0, 0, 0);
    if (child == 0) {
        failures = 0;
        check("user and network namespaces",
              call(SYS_unshare, CLONE_NEWUSER | CLONE_NEWNET, 0, 0, 0, 0) == 0);
        interfaces(names, sizeof names);
        check("a new network namespace has only lo", same(names, "lo "));
        call(SYS_exit, failures, 0, 0, 0, 0);
    }
    if (child < 0 || call(SYS_wait4, child, (long)&status, 0, 0, 0) != child || status != 0)
        failures++;
    /* Without a filter the kernel can only fail to read it; without seccomp it says EINVAL. */
    check("seccomp filters",
          call(SYS_prctl, PR_SET_SECCOMP, SECCOMP_MODE_FILTER, 0, 0, 0) == -EFAULT);
    check("Landlock", call(SYS_landlock_create_ruleset, 0, 0, LANDLOCK_CREATE_RULESET_VERSION, 0, 0) > 0);

end:
    print(failures ? "kernel-test: FAIL\n" : "kernel-test: PASS\n");
    call(SYS_reboot, 0xfee1deadL, 672274793L, 0x4321fedcL, 0, 0);
    for (;;)
        ;
}

__asm__(".globl _start\n_start:\n\txorl %ebp, %ebp\n\tandq $-16, %rsp\n\tcall start\n");
