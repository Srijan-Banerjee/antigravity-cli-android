#define _GNU_SOURCE
#include <android/dlext.h>
#include <dlfcn.h>
#include <dirent.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <fts.h>
#include <ftw.h>
#include <glob.h>
#include <limits.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/vfs.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <utime.h>

#ifndef AT_EMPTY_PATH
#define AT_EMPTY_PATH 0x1000
#endif

#ifdef __NR_newfstatat
#define RAW_FSTATAT_SYSCALL __NR_newfstatat
#else
#define RAW_FSTATAT_SYSCALL __NR_fstatat64
#endif

extern char **environ;

static const char OLD_PREFIX_DATA[] = "/data/data/com.termux";
static const size_t OLD_PREFIX_DATA_LEN = sizeof(OLD_PREFIX_DATA) - 1;
static const char OLD_PREFIX_USER0[] = "/data/user/0/com.termux";
static const size_t OLD_PREFIX_USER0_LEN = sizeof(OLD_PREFIX_USER0) - 1;

static char g_target_pkg[256] = "com.antigravity.cli";
static char g_target_data_dir[PATH_MAX] = "/data/data/com.antigravity.cli";
static size_t g_target_data_dir_len = sizeof("/data/data/com.antigravity.cli") - 1;
static char g_alt_data_dir[PATH_MAX] = "/data/user/0/com.antigravity.cli";
static size_t g_alt_data_dir_len = sizeof("/data/user/0/com.antigravity.cli") - 1;
static char g_target_prefix[PATH_MAX] = "/data/data/com.antigravity.cli/files/usr";
static char g_target_lib[PATH_MAX] = "/data/data/com.antigravity.cli/files/usr/lib";
static char g_target_tmp[PATH_MAX] = "/data/data/com.antigravity.cli/files/usr/tmp";
static char g_proot_loader[PATH_MAX] = "/data/data/com.antigravity.cli/files/usr/libexec/proot/loader";
static char g_proot_loader32[PATH_MAX] = "/data/data/com.antigravity.cli/files/usr/libexec/proot/loader32";
static char g_proot_deps_dir[PATH_MAX] = "/data/data/com.antigravity.cli/files/usr/libexec/proot-deps";
static char g_self_so_path[PATH_MAX] = "/data/data/com.antigravity.cli/files/usr/lib/libantigravity-exec.so";

/*
 * g_ready:
 *   0 = pre-constructor (linker64 / early libc bootstrap; MUST NOT touch dlsym or __thread!)
 *   1 = constructor active (single-threaded symbol resolution in progress)
 *   2 = initialized and ready for path/exec remapping
 */
static volatile int g_ready = 0;
static volatile int g_is_proot_guest = -1;

static int (*real_execve_fn)(const char *, char *const [], char *const []) = NULL;
static int (*real_open_fn)(const char *, int, ...) = NULL;
static int (*real_open64_fn)(const char *, int, ...) = NULL;
static int (*real_open2_fn)(const char *, int) = NULL;
static int (*real_openat_fn)(int, const char *, int, ...) = NULL;
static int (*real_openat64_fn)(int, const char *, int, ...) = NULL;
static int (*real_openat2_fn)(int, const char *, int) = NULL;
static FILE *(*real_fopen_fn)(const char *, const char *) = NULL;
static FILE *(*real_fopen64_fn)(const char *, const char *) = NULL;
static FILE *(*real_freopen_fn)(const char *, const char *, FILE *) = NULL;
static FILE *(*real_freopen64_fn)(const char *, const char *, FILE *) = NULL;
static int (*real_stat_fn)(const char *, struct stat *) = NULL;
static int (*real_stat64_fn)(const char *, struct stat64 *) = NULL;
static int (*real_lstat_fn)(const char *, struct stat *) = NULL;
static int (*real_lstat64_fn)(const char *, struct stat64 *) = NULL;
static int (*real_fstatat_fn)(int, const char *, struct stat *, int) = NULL;
static int (*real_fstatat64_fn)(int, const char *, struct stat64 *, int) = NULL;
static int (*real_access_fn)(const char *, int) = NULL;
static int (*real_faccessat_fn)(int, const char *, int, int) = NULL;
static int (*real_mkdir_fn)(const char *, mode_t) = NULL;
static int (*real_mkdirat_fn)(int, const char *, mode_t) = NULL;
static int (*real_rmdir_fn)(const char *) = NULL;
static int (*real_unlink_fn)(const char *) = NULL;
static int (*real_unlinkat_fn)(int, const char *, int) = NULL;
static int (*real_remove_fn)(const char *) = NULL;
static int (*real_rename_fn)(const char *, const char *) = NULL;
static int (*real_renameat_fn)(int, const char *, int, const char *) = NULL;
static int (*real_renameat2_fn)(int, const char *, int, const char *, unsigned int) = NULL;
static int (*real_symlink_fn)(const char *, const char *) = NULL;
static int (*real_symlinkat_fn)(const char *, int, const char *) = NULL;
static int (*real_link_fn)(const char *, const char *) = NULL;
static int (*real_linkat_fn)(int, const char *, int, const char *, int) = NULL;
static ssize_t (*real_readlink_fn)(const char *, char *, size_t) = NULL;
static ssize_t (*real_readlink_chk_fn)(const char *, char *, size_t, size_t) = NULL;
static ssize_t (*real_readlinkat_fn)(int, const char *, char *, size_t) = NULL;
static ssize_t (*real_readlinkat_chk_fn)(int, const char *, char *, size_t, size_t) = NULL;
static char *(*real_realpath_fn)(const char *, char *) = NULL;
static int (*real_chdir_fn)(const char *) = NULL;
static DIR *(*real_opendir_fn)(const char *) = NULL;
static int (*real_scandir_fn)(const char *, struct dirent ***, int (*)(const struct dirent *), int (*)(const struct dirent **, const struct dirent **)) = NULL;
static int (*real_scandir64_fn)(const char *, struct dirent64 ***, int (*)(const struct dirent64 *), int (*)(const struct dirent64 **, const struct dirent64 **)) = NULL;
static int (*real_scandirat_fn)(int, const char *, struct dirent ***, int (*)(const struct dirent *), int (*)(const struct dirent **, const struct dirent **)) = NULL;
static int (*real_scandirat64_fn)(int, const char *, struct dirent64 ***, int (*)(const struct dirent64 *), int (*)(const struct dirent64 **, const struct dirent64 **)) = NULL;
static int (*real_glob_fn)(const char *, int, int (*)(const char *, int), glob_t *) = NULL;
static FTS *(*real_fts_open_fn)(char *const *, int, int (*)(const FTSENT **, const FTSENT **)) = NULL;
static int (*real_chroot_fn)(const char *) = NULL;
static int (*real_chmod_fn)(const char *, mode_t) = NULL;
static int (*real_fchmodat_fn)(int, const char *, mode_t, int) = NULL;
static int (*real_chown_fn)(const char *, uid_t, gid_t) = NULL;
static int (*real_lchown_fn)(const char *, uid_t, gid_t) = NULL;
static int (*real_fchownat_fn)(int, const char *, uid_t, gid_t, int) = NULL;
static int (*real_utime_fn)(const char *, const struct utimbuf *) = NULL;
static int (*real_utimes_fn)(const char *, const struct timeval[2]) = NULL;
static int (*real_futimesat_fn)(int, const char *, const struct timeval[2]) = NULL;
static int (*real_utimensat_fn)(int, const char *, const struct timespec[2], int) = NULL;
static int (*real_truncate_fn)(const char *, off_t) = NULL;
static int (*real_truncate64_fn)(const char *, off64_t) = NULL;
static int (*real_statfs_fn)(const char *, struct statfs *) = NULL;
static int (*real_statfs64_fn)(const char *, struct statfs64 *) = NULL;
static int (*real_statvfs_fn)(const char *, struct statvfs *) = NULL;
static int (*real_statvfs64_fn)(const char *, struct statvfs64 *) = NULL;
static int (*real_mkstemp_fn)(char *) = NULL;
static int (*real_mkstemp64_fn)(char *) = NULL;
static int (*real_mkostemp_fn)(char *, int) = NULL;
static int (*real_mkostemp64_fn)(char *, int) = NULL;
static int (*real_mkstemps_fn)(char *, int) = NULL;
static char *(*real_mkdtemp_fn)(char *) = NULL;
static char *(*real_mktemp_fn)(char *) = NULL;
static int (*real_mkfifo_fn)(const char *, mode_t) = NULL;
static int (*real_mkfifoat_fn)(int, const char *, mode_t) = NULL;
static int (*real_mknod_fn)(const char *, mode_t, dev_t) = NULL;
static int (*real_mknodat_fn)(int, const char *, mode_t, dev_t) = NULL;
static long (*real_pathconf_fn)(const char *, int) = NULL;
static int (*real_ftw_fn)(const char *, int (*)(const char *, const struct stat *, int), int) = NULL;
static int (*real_nftw_fn)(const char *, int (*)(const char *, const struct stat *, int, struct FTW *), int, int) = NULL;
static ssize_t (*real_getxattr_fn)(const char *, const char *, void *, size_t) = NULL;
static ssize_t (*real_lgetxattr_fn)(const char *, const char *, void *, size_t) = NULL;
static int (*real_setxattr_fn)(const char *, const char *, const void *, size_t, int) = NULL;
static int (*real_lsetxattr_fn)(const char *, const char *, const void *, size_t, int) = NULL;
static ssize_t (*real_listxattr_fn)(const char *, char *, size_t) = NULL;
static ssize_t (*real_llistxattr_fn)(const char *, char *, size_t) = NULL;
static int (*real_removexattr_fn)(const char *, const char *) = NULL;
static int (*real_lremovexattr_fn)(const char *, const char *) = NULL;
static void *(*real_dlopen_fn)(const char *, int) = NULL;
static void *(*real_android_dlopen_ext_fn)(const char *, int, const android_dlextinfo *) = NULL;
static int (*real_fexecve_fn)(int, char *const [], char *const []) = NULL;
static int (*real_execveat_fn)(int, const char *, char *const [], char *const [], int) = NULL;
static int (*real_posix_spawn_fn)(pid_t *, const char *, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const [], char *const []) = NULL;
static int (*real_posix_spawnp_fn)(pid_t *, const char *, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const [], char *const []) = NULL;
static int (*real_posix_spawn_file_actions_addopen_fn)(posix_spawn_file_actions_t *, int, const char *, int, mode_t) = NULL;
static int (*real_connect_fn)(int, const struct sockaddr *, socklen_t) = NULL;
static int (*real_bind_fn)(int, const struct sockaddr *, socklen_t) = NULL;
static int (*real_statx_fn)(int, const char *, int, unsigned int, struct statx *) = NULL;
static int (*real_faccessat2_fn)(int, const char *, int, int) = NULL;

/* Async/ctor-safe environ lookup avoiding bash's custom getenv() override */
static const char *my_getenv(const char *name) {
    if (!environ || !name) return NULL;
    size_t nlen = strlen(name);
    for (char **ep = environ; *ep; ep++) {
        const char *entry = *ep;
        if (strncmp(entry, name, nlen) == 0 && entry[nlen] == '=') {
            return entry + nlen + 1;
        }
    }
    return NULL;
}

static void antigravity_exec_ctor(void);

static void init_config_paths(void) {
    const char *env_target = my_getenv("ANTIGRAVITY_DATA_DIR");
    if (env_target && env_target[0] == '/') {
        size_t len = strlen(env_target);
        while (len > 1 && env_target[len - 1] == '/') len--;
        if (len < sizeof(g_target_data_dir)) {
            memcpy(g_target_data_dir, env_target, len);
            g_target_data_dir[len] = '\0';
            g_target_data_dir_len = len;
        }
    } else {
        const char *pkg = my_getenv("TERMUX_APP__PACKAGE_NAME");
        if (pkg && pkg[0] != '\0') {
            int n = snprintf(g_target_data_dir, sizeof(g_target_data_dir), "/data/data/%s", pkg);
            if (n > 0 && (size_t)n < sizeof(g_target_data_dir)) {
                g_target_data_dir_len = (size_t)n;
            }
        } else {
            const char *files_dir = my_getenv("TERMUX_APP__FILES_DIR");
            if (files_dir && files_dir[0] == '/') {
                size_t flen = strlen(files_dir);
                if (flen > 6 && strcmp(files_dir + flen - 6, "/files") == 0) {
                    size_t len = flen - 6;
                    if (len < sizeof(g_target_data_dir)) {
                        memcpy(g_target_data_dir, files_dir, len);
                        g_target_data_dir[len] = '\0';
                        g_target_data_dir_len = len;
                    }
                }
            }
        }
    }

    const char *prefix_env = my_getenv("PREFIX");
    if (prefix_env && prefix_env[0] == '/') {
        snprintf(g_target_prefix, sizeof(g_target_prefix), "%s", prefix_env);
    } else {
        snprintf(g_target_prefix, sizeof(g_target_prefix), "%s/files/usr", g_target_data_dir);
    }
    snprintf(g_target_lib, sizeof(g_target_lib), "%s/lib", g_target_prefix);
    snprintf(g_target_tmp, sizeof(g_target_tmp), "%s/tmp", g_target_prefix);
    snprintf(g_proot_loader, sizeof(g_proot_loader), "%s/libexec/proot/loader", g_target_prefix);
    snprintf(g_proot_loader32, sizeof(g_proot_loader32), "%s/libexec/proot/loader32", g_target_prefix);
    snprintf(g_proot_deps_dir, sizeof(g_proot_deps_dir), "%s/libexec/proot-deps", g_target_prefix);

    const char *pkg_env = my_getenv("TERMUX_APP__PACKAGE_NAME");
    if (pkg_env && pkg_env[0] != '\0') {
        snprintf(g_target_pkg, sizeof(g_target_pkg), "%s", pkg_env);
    } else if (strncmp(g_target_data_dir, "/data/data/", 11) == 0 && g_target_data_dir[11] != '\0') {
        snprintf(g_target_pkg, sizeof(g_target_pkg), "%s", g_target_data_dir + 11);
    } else if (strncmp(g_target_data_dir, "/data/user/0/", 13) == 0 && g_target_data_dir[13] != '\0') {
        snprintf(g_target_pkg, sizeof(g_target_pkg), "%s", g_target_data_dir + 13);
    }
    char *slash = strchr(g_target_pkg, '/');
    if (slash) *slash = '\0';

    if (strncmp(g_target_data_dir, "/data/user/0/", 13) == 0) {
        snprintf(g_alt_data_dir, sizeof(g_alt_data_dir), "/data/data/%s", g_target_pkg);
    } else {
        snprintf(g_alt_data_dir, sizeof(g_alt_data_dir), "/data/user/0/%s", g_target_pkg);
    }
    g_alt_data_dir_len = strlen(g_alt_data_dir);

    Dl_info dli;
    if (dladdr((void *)&antigravity_exec_ctor, &dli) != 0 && dli.dli_fname && dli.dli_fname[0] == '/') {
        snprintf(g_self_so_path, sizeof(g_self_so_path), "%s", dli.dli_fname);
    } else {
        const char *exec_env = my_getenv("ANTIGRAVITY_EXEC_LIB");
        if (exec_env && exec_env[0] == '/') {
            snprintf(g_self_so_path, sizeof(g_self_so_path), "%s", exec_env);
        } else {
            snprintf(g_self_so_path, sizeof(g_self_so_path), "%s/libantigravity-exec.so", g_target_lib);
        }
    }
}

static bool compute_is_proot_guest(void) {
    if (my_getenv("ANTIGRAVITY_DISABLE_EXEC_REDIR")) {
        return true;
    }

    char exe[PATH_MAX];
    long elen = syscall(__NR_readlinkat, AT_FDCWD, "/proc/self/exe", exe, sizeof(exe) - 1);
    if (elen > 0) {
        exe[elen] = '\0';
        if (strstr(exe, "/proot-distro/containers/") != NULL ||
            strstr(exe, "/proot-distro/installed-rootfs/") != NULL) {
            return true;
        }
        if ((strncmp(exe, g_target_data_dir, g_target_data_dir_len) == 0 && (exe[g_target_data_dir_len] == '/' || exe[g_target_data_dir_len] == '\0')) ||
            (g_alt_data_dir_len > 0 && strncmp(exe, g_alt_data_dir, g_alt_data_dir_len) == 0 && (exe[g_alt_data_dir_len] == '/' || exe[g_alt_data_dir_len] == '\0')) ||
            (strncmp(exe, OLD_PREFIX_DATA, OLD_PREFIX_DATA_LEN) == 0 && (exe[OLD_PREFIX_DATA_LEN] == '/' || exe[OLD_PREFIX_DATA_LEN] == '\0')) ||
            (strncmp(exe, OLD_PREFIX_USER0, sizeof(OLD_PREFIX_USER0) - 1) == 0 && (exe[sizeof(OLD_PREFIX_USER0) - 1] == '/' || exe[sizeof(OLD_PREFIX_USER0) - 1] == '\0')) ||
            strncmp(exe, "/system/", 8) == 0 ||
            strncmp(exe, "/apex/", 6) == 0 ||
            strncmp(exe, "/vendor/", 8) == 0 ||
            strncmp(exe, "/product/", 9) == 0 ||
            strncmp(exe, "/system_ext/", 12) == 0 ||
            strncmp(exe, "/odm/", 5) == 0) {
            return false;
        }
    }

    int fd = (int)syscall(__NR_openat, AT_FDCWD, "/proc/self/status", O_RDONLY | O_CLOEXEC, 0);
    if (fd < 0) return false;

    char buf[1024];
    long n = syscall(__NR_read, fd, buf, sizeof(buf) - 1);
    syscall(__NR_close, fd);
    if (n <= 0) return false;
    buf[n] = '\0';

    const char *p = strstr(buf, "TracerPid:");
    if (p) {
        p += 10;
        while (*p == ' ' || *p == '\t') p++;
        if (atoi(p) != 0) return true;
    }
    return false;
}

__attribute__((constructor))
static void antigravity_exec_ctor(void) {
    __atomic_store_n(&g_ready, 1, __ATOMIC_RELEASE);
    init_config_paths();

    real_openat_fn = (int (*)(int, const char *, int, ...))dlsym(RTLD_NEXT, "openat");
    real_open_fn = (int (*)(const char *, int, ...))dlsym(RTLD_NEXT, "open");
    real_open64_fn = (int (*)(const char *, int, ...))dlsym(RTLD_NEXT, "open64");
    real_open2_fn = (int (*)(const char *, int))dlsym(RTLD_NEXT, "__open_2");
    real_openat64_fn = (int (*)(int, const char *, int, ...))dlsym(RTLD_NEXT, "openat64");
    real_openat2_fn = (int (*)(int, const char *, int))dlsym(RTLD_NEXT, "__openat_2");
    real_fopen_fn = (FILE *(*)(const char *, const char *))dlsym(RTLD_NEXT, "fopen");
    real_fopen64_fn = (FILE *(*)(const char *, const char *))dlsym(RTLD_NEXT, "fopen64");
    real_freopen_fn = (FILE *(*)(const char *, const char *, FILE *))dlsym(RTLD_NEXT, "freopen");
    real_freopen64_fn = (FILE *(*)(const char *, const char *, FILE *))dlsym(RTLD_NEXT, "freopen64");
    real_stat_fn = (int (*)(const char *, struct stat *))dlsym(RTLD_NEXT, "stat");
    real_stat64_fn = (int (*)(const char *, struct stat64 *))dlsym(RTLD_NEXT, "stat64");
    real_lstat_fn = (int (*)(const char *, struct stat *))dlsym(RTLD_NEXT, "lstat");
    real_lstat64_fn = (int (*)(const char *, struct stat64 *))dlsym(RTLD_NEXT, "lstat64");
    real_fstatat_fn = (int (*)(int, const char *, struct stat *, int))dlsym(RTLD_NEXT, "fstatat");
    real_fstatat64_fn = (int (*)(int, const char *, struct stat64 *, int))dlsym(RTLD_NEXT, "fstatat64");
    real_access_fn = (int (*)(const char *, int))dlsym(RTLD_NEXT, "access");
    real_faccessat_fn = (int (*)(int, const char *, int, int))dlsym(RTLD_NEXT, "faccessat");
    real_mkdir_fn = (int (*)(const char *, mode_t))dlsym(RTLD_NEXT, "mkdir");
    real_mkdirat_fn = (int (*)(int, const char *, mode_t))dlsym(RTLD_NEXT, "mkdirat");
    real_rmdir_fn = (int (*)(const char *))dlsym(RTLD_NEXT, "rmdir");
    real_unlink_fn = (int (*)(const char *))dlsym(RTLD_NEXT, "unlink");
    real_unlinkat_fn = (int (*)(int, const char *, int))dlsym(RTLD_NEXT, "unlinkat");
    real_remove_fn = (int (*)(const char *))dlsym(RTLD_NEXT, "remove");
    real_rename_fn = (int (*)(const char *, const char *))dlsym(RTLD_NEXT, "rename");
    real_renameat_fn = (int (*)(int, const char *, int, const char *))dlsym(RTLD_NEXT, "renameat");
    real_renameat2_fn = (int (*)(int, const char *, int, const char *, unsigned int))dlsym(RTLD_NEXT, "renameat2");
    real_symlink_fn = (int (*)(const char *, const char *))dlsym(RTLD_NEXT, "symlink");
    real_symlinkat_fn = (int (*)(const char *, int, const char *))dlsym(RTLD_NEXT, "symlinkat");
    real_link_fn = (int (*)(const char *, const char *))dlsym(RTLD_NEXT, "link");
    real_linkat_fn = (int (*)(int, const char *, int, const char *, int))dlsym(RTLD_NEXT, "linkat");
    real_readlink_fn = (ssize_t (*)(const char *, char *, size_t))dlsym(RTLD_NEXT, "readlink");
    real_readlink_chk_fn = (ssize_t (*)(const char *, char *, size_t, size_t))dlsym(RTLD_NEXT, "__readlink_chk");
    real_readlinkat_fn = (ssize_t (*)(int, const char *, char *, size_t))dlsym(RTLD_NEXT, "readlinkat");
    real_readlinkat_chk_fn = (ssize_t (*)(int, const char *, char *, size_t, size_t))dlsym(RTLD_NEXT, "__readlinkat_chk");
    real_realpath_fn = (char *(*)(const char *, char *))dlsym(RTLD_NEXT, "realpath");
    real_chdir_fn = (int (*)(const char *))dlsym(RTLD_NEXT, "chdir");
    real_opendir_fn = (DIR *(*)(const char *))dlsym(RTLD_NEXT, "opendir");
    real_scandir_fn = (int (*)(const char *, struct dirent ***, int (*)(const struct dirent *), int (*)(const struct dirent **, const struct dirent **)))dlsym(RTLD_NEXT, "scandir");
    real_scandir64_fn = (int (*)(const char *, struct dirent64 ***, int (*)(const struct dirent64 *), int (*)(const struct dirent64 **, const struct dirent64 **)))dlsym(RTLD_NEXT, "scandir64");
    real_scandirat_fn = (int (*)(int, const char *, struct dirent ***, int (*)(const struct dirent *), int (*)(const struct dirent **, const struct dirent **)))dlsym(RTLD_NEXT, "scandirat");
    real_scandirat64_fn = (int (*)(int, const char *, struct dirent64 ***, int (*)(const struct dirent64 *), int (*)(const struct dirent64 **, const struct dirent64 **)))dlsym(RTLD_NEXT, "scandirat64");
    real_glob_fn = (int (*)(const char *, int, int (*)(const char *, int), glob_t *))dlsym(RTLD_NEXT, "glob");
    real_fts_open_fn = (FTS *(*)(char *const *, int, int (*)(const FTSENT **, const FTSENT **)))dlsym(RTLD_NEXT, "fts_open");
    real_chroot_fn = (int (*)(const char *))dlsym(RTLD_NEXT, "chroot");
    real_chmod_fn = (int (*)(const char *, mode_t))dlsym(RTLD_NEXT, "chmod");
    real_fchmodat_fn = (int (*)(int, const char *, mode_t, int))dlsym(RTLD_NEXT, "fchmodat");
    real_chown_fn = (int (*)(const char *, uid_t, gid_t))dlsym(RTLD_NEXT, "chown");
    real_lchown_fn = (int (*)(const char *, uid_t, gid_t))dlsym(RTLD_NEXT, "lchown");
    real_fchownat_fn = (int (*)(int, const char *, uid_t, gid_t, int))dlsym(RTLD_NEXT, "fchownat");
    real_utime_fn = (int (*)(const char *, const struct utimbuf *))dlsym(RTLD_NEXT, "utime");
    real_utimes_fn = (int (*)(const char *, const struct timeval[2]))dlsym(RTLD_NEXT, "utimes");
    real_futimesat_fn = (int (*)(int, const char *, const struct timeval[2]))dlsym(RTLD_NEXT, "futimesat");
    real_utimensat_fn = (int (*)(int, const char *, const struct timespec[2], int))dlsym(RTLD_NEXT, "utimensat");
    real_truncate_fn = (int (*)(const char *, off_t))dlsym(RTLD_NEXT, "truncate");
    real_truncate64_fn = (int (*)(const char *, off64_t))dlsym(RTLD_NEXT, "truncate64");
    real_statfs_fn = (int (*)(const char *, struct statfs *))dlsym(RTLD_NEXT, "statfs");
    real_statfs64_fn = (int (*)(const char *, struct statfs64 *))dlsym(RTLD_NEXT, "statfs64");
    real_statvfs_fn = (int (*)(const char *, struct statvfs *))dlsym(RTLD_NEXT, "statvfs");
    real_statvfs64_fn = (int (*)(const char *, struct statvfs64 *))dlsym(RTLD_NEXT, "statvfs64");
    real_mkstemp_fn = (int (*)(char *))dlsym(RTLD_NEXT, "mkstemp");
    real_mkstemp64_fn = (int (*)(char *))dlsym(RTLD_NEXT, "mkstemp64");
    real_mkostemp_fn = (int (*)(char *, int))dlsym(RTLD_NEXT, "mkostemp");
    real_mkostemp64_fn = (int (*)(char *, int))dlsym(RTLD_NEXT, "mkostemp64");
    real_mkstemps_fn = (int (*)(char *, int))dlsym(RTLD_NEXT, "mkstemps");
    real_mkdtemp_fn = (char *(*)(char *))dlsym(RTLD_NEXT, "mkdtemp");
    real_mktemp_fn = (char *(*)(char *))dlsym(RTLD_NEXT, "mktemp");
    real_mkfifo_fn = (int (*)(const char *, mode_t))dlsym(RTLD_NEXT, "mkfifo");
    real_mkfifoat_fn = (int (*)(int, const char *, mode_t))dlsym(RTLD_NEXT, "mkfifoat");
    real_mknod_fn = (int (*)(const char *, mode_t, dev_t))dlsym(RTLD_NEXT, "mknod");
    real_mknodat_fn = (int (*)(int, const char *, mode_t, dev_t))dlsym(RTLD_NEXT, "mknodat");
    real_pathconf_fn = (long (*)(const char *, int))dlsym(RTLD_NEXT, "pathconf");
    real_ftw_fn = (int (*)(const char *, int (*)(const char *, const struct stat *, int), int))dlsym(RTLD_NEXT, "ftw");
    real_nftw_fn = (int (*)(const char *, int (*)(const char *, const struct stat *, int, struct FTW *), int, int))dlsym(RTLD_NEXT, "nftw");
    real_getxattr_fn = (ssize_t (*)(const char *, const char *, void *, size_t))dlsym(RTLD_NEXT, "getxattr");
    real_lgetxattr_fn = (ssize_t (*)(const char *, const char *, void *, size_t))dlsym(RTLD_NEXT, "lgetxattr");
    real_setxattr_fn = (int (*)(const char *, const char *, const void *, size_t, int))dlsym(RTLD_NEXT, "setxattr");
    real_lsetxattr_fn = (int (*)(const char *, const char *, const void *, size_t, int))dlsym(RTLD_NEXT, "lsetxattr");
    real_listxattr_fn = (ssize_t (*)(const char *, char *, size_t))dlsym(RTLD_NEXT, "listxattr");
    real_llistxattr_fn = (ssize_t (*)(const char *, char *, size_t))dlsym(RTLD_NEXT, "llistxattr");
    real_removexattr_fn = (int (*)(const char *, const char *))dlsym(RTLD_NEXT, "removexattr");
    real_lremovexattr_fn = (int (*)(const char *, const char *))dlsym(RTLD_NEXT, "lremovexattr");
    real_dlopen_fn = (void *(*)(const char *, int))dlsym(RTLD_NEXT, "dlopen");
    real_android_dlopen_ext_fn = (void *(*)(const char *, int, const android_dlextinfo *))dlsym(RTLD_NEXT, "android_dlopen_ext");
    real_execve_fn = (int (*)(const char *, char *const [], char *const []))dlsym(RTLD_NEXT, "execve");
    real_fexecve_fn = (int (*)(int, char *const [], char *const []))dlsym(RTLD_NEXT, "fexecve");
    real_execveat_fn = (int (*)(int, const char *, char *const [], char *const [], int))dlsym(RTLD_NEXT, "execveat");
    real_posix_spawn_fn = (int (*)(pid_t *, const char *, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const [], char *const []))dlsym(RTLD_NEXT, "posix_spawn");
    real_posix_spawnp_fn = (int (*)(pid_t *, const char *, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const [], char *const []))dlsym(RTLD_NEXT, "posix_spawnp");
    real_posix_spawn_file_actions_addopen_fn = (int (*)(posix_spawn_file_actions_t *, int, const char *, int, mode_t))dlsym(RTLD_NEXT, "posix_spawn_file_actions_addopen");
    real_connect_fn = (int (*)(int, const struct sockaddr *, socklen_t))dlsym(RTLD_NEXT, "connect");
    real_bind_fn = (int (*)(int, const struct sockaddr *, socklen_t))dlsym(RTLD_NEXT, "bind");
    real_statx_fn = (int (*)(int, const char *, int, unsigned int, struct statx *))dlsym(RTLD_NEXT, "statx");
    real_faccessat2_fn = (int (*)(int, const char *, int, int))dlsym(RTLD_NEXT, "faccessat2");

    __atomic_store_n(&g_is_proot_guest, compute_is_proot_guest() ? 1 : 0, __ATOMIC_RELEASE);
    __atomic_store_n(&g_ready, 2, __ATOMIC_RELEASE);
}

static inline bool hooks_ready(void) {
    return __atomic_load_n(&g_ready, __ATOMIC_ACQUIRE) == 2;
}

static bool is_proot_guest(void) {
    int val = __atomic_load_n(&g_is_proot_guest, __ATOMIC_ACQUIRE);
    if (val != -1) return val == 1;
    return compute_is_proot_guest();
}

static bool is_old_prefix_path(const char *path) {
    if (!path) return false;
    if (strncmp(path, OLD_PREFIX_DATA, OLD_PREFIX_DATA_LEN) == 0 &&
        (path[OLD_PREFIX_DATA_LEN] == '/' || path[OLD_PREFIX_DATA_LEN] == '\0')) {
        return true;
    }
    if (strncmp(path, OLD_PREFIX_USER0, OLD_PREFIX_USER0_LEN) == 0 &&
        (path[OLD_PREFIX_USER0_LEN] == '/' || path[OLD_PREFIX_USER0_LEN] == '\0')) {
        return true;
    }
    return false;
}

static const char *normalize_abs_dots(const char *abs_path, char *norm_buf, size_t norm_sz) {
    if (!abs_path || abs_path[0] != '/' || norm_sz < 2) return abs_path;
    if (strstr(abs_path, "/.") == NULL && strstr(abs_path, "//") == NULL) {
        return abs_path;
    }

    size_t out = 0;
    norm_buf[out++] = '/';
    const char *p = abs_path;
    while (*p) {
        while (*p == '/') p++;
        if (*p == '\0') break;
        const char *seg = p;
        while (*p && *p != '/') p++;
        size_t slen = (size_t)(p - seg);
        if (slen == 1 && seg[0] == '.') {
            continue;
        }
        if (slen == 2 && seg[0] == '.' && seg[1] == '.') {
            if (out > 1) {
                while (out > 1 && norm_buf[out - 1] != '/') out--;
                if (out > 1) out--;
            }
            continue;
        }
        if (out > 1) {
            if (out + 1 >= norm_sz) return abs_path;
            norm_buf[out++] = '/';
        }
        if (out + slen >= norm_sz) return abs_path;
        memcpy(norm_buf + out, seg, slen);
        out += slen;
    }
    norm_buf[out] = '\0';
    return norm_buf;
}

static bool path_has_prefix(const char *path, const char *prefix, size_t prefix_len) {
    return path && prefix && prefix_len > 0 &&
           strncmp(path, prefix, prefix_len) == 0 &&
           (path[prefix_len] == '/' || path[prefix_len] == '\0');
}

static const char *remap_path(const char *path, char *buf, size_t bufsz) {
    if (!path || !hooks_ready() || is_proot_guest()) return path;

    char norm_tmp[PATH_MAX];
    const char *candidate = path;
    if (candidate[0] == '/' && strstr(candidate, "/..") != NULL) {
        candidate = normalize_abs_dots(candidate, norm_tmp, sizeof(norm_tmp));
    }

    const char *apps_old = "/files/apps/com.termux";
    const size_t apps_old_len = 22;

    if (path_has_prefix(candidate, g_target_data_dir, g_target_data_dir_len)) {
        const char *rest = candidate + g_target_data_dir_len;
        if (strcmp(g_target_pkg, "com.termux") != 0 &&
            strncmp(rest, apps_old, apps_old_len) == 0 &&
            (rest[apps_old_len] == '/' || rest[apps_old_len] == '\0')) {
            int n = snprintf(buf, bufsz, "%s/files/apps/%s%s", g_target_data_dir, g_target_pkg, rest + apps_old_len);
            if (n > 0 && (size_t)n < bufsz) return buf;
        }
        return path;
    }

    if (path_has_prefix(candidate, g_alt_data_dir, g_alt_data_dir_len)) {
        const char *rest = candidate + g_alt_data_dir_len;
        if (strcmp(g_target_pkg, "com.termux") != 0 &&
            strncmp(rest, apps_old, apps_old_len) == 0 &&
            (rest[apps_old_len] == '/' || rest[apps_old_len] == '\0')) {
            int n = snprintf(buf, bufsz, "%s/files/apps/%s%s", g_target_data_dir, g_target_pkg, rest + apps_old_len);
            if (n > 0 && (size_t)n < bufsz) return buf;
        }
        return path;
    }

    const char *rest = NULL;
    if (path_has_prefix(candidate, OLD_PREFIX_DATA, OLD_PREFIX_DATA_LEN)) {
        rest = candidate + OLD_PREFIX_DATA_LEN;
    } else if (path_has_prefix(candidate, OLD_PREFIX_USER0, OLD_PREFIX_USER0_LEN)) {
        rest = candidate + OLD_PREFIX_USER0_LEN;
    }

    if (!rest) return path;

    int n;
    if (strncmp(rest, apps_old, apps_old_len) == 0 &&
        (rest[apps_old_len] == '/' || rest[apps_old_len] == '\0')) {
        n = snprintf(buf, bufsz, "%s/files/apps/%s%s", g_target_data_dir, g_target_pkg, rest + apps_old_len);
    } else {
        n = snprintf(buf, bufsz, "%s%s", g_target_data_dir, rest);
    }
    if (n < 0 || (size_t)n >= bufsz) return path;
    return buf;
}

static const char *remap_path_at(int dirfd, const char *path, char *buf, size_t bufsz) {
    if (!path || !hooks_ready() || is_proot_guest()) return path;
    if (path[0] == '/') {
        return remap_path(path, buf, bufsz);
    }
    if (path[0] == '\0') return path;

    char base[PATH_MAX];
    long blen = -1;
    if (dirfd == AT_FDCWD) {
        long rc = syscall(__NR_getcwd, base, sizeof(base));
        if (rc > 0) {
            base[sizeof(base) - 1] = '\0';
            blen = (long)strlen(base);
        }
    } else if (dirfd >= 0) {
        char fdproc[64];
        snprintf(fdproc, sizeof(fdproc), "/proc/self/fd/%d", dirfd);
        blen = syscall(__NR_readlinkat, AT_FDCWD, fdproc, base, sizeof(base) - 1);
        if (blen > 0) {
            base[blen] = '\0';
        }
    }

    if (blen <= 0 || base[0] != '/') return path;

    // Fast path: ignore anything outside /data unless it climbs up from root/subdir with '..'
    bool has_dotdot = (strstr(path, "..") != NULL);
    bool base_under_data = (strncmp(base, "/data", 5) == 0 && (base[5] == '/' || base[5] == '\0'));
    bool base_is_root = (base[0] == '/' && base[1] == '\0');
    const char *rel_tail = path;
    while (rel_tail[0] == '.' && rel_tail[1] == '/') {
        rel_tail += 2;
        while (rel_tail[0] == '/') rel_tail++;
    }
    if (!has_dotdot && !base_under_data && !(base_is_root && strncmp(rel_tail, "data", 4) == 0 && (rel_tail[4] == '/' || rel_tail[4] == '\0'))) {
        return path;
    }
    if (!has_dotdot && strncmp(base, g_target_data_dir, g_target_data_dir_len) == 0 &&
        (base[g_target_data_dir_len] == '/' || base[g_target_data_dir_len] == '\0')) {
        return path;
    }

    char combined[PATH_MAX];
    int cn;
    if (base_is_root) {
        cn = snprintf(combined, sizeof(combined), "/%s", path);
    } else {
        cn = snprintf(combined, sizeof(combined), "%s/%s", base, path);
    }
    if (cn <= 0 || (size_t)cn >= sizeof(combined)) return path;

    char norm_buf[PATH_MAX];
    const char *norm = normalize_abs_dots(combined, norm_buf, sizeof(norm_buf));
    const char *mapped = remap_path(norm, buf, bufsz);
    return (mapped != norm) ? mapped : path;
}

static const char *remap_exec_path(const char *path, char *buf, size_t bufsz) {
    if (!path || !hooks_ready() || is_proot_guest()) return path;

    char tmp[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, path, tmp, sizeof(tmp));

    const char *bin_rel = NULL;
    if (strncmp(p, "/bin/", 5) == 0) {
        bin_rel = p + 5;
    } else if (strncmp(p, "/usr/bin/", 9) == 0) {
        bin_rel = p + 9;
    }

    if (bin_rel && strchr(bin_rel, '/') == NULL) {
        char candidate[PATH_MAX];
        int n = snprintf(candidate, sizeof(candidate), "%s/bin/%s", g_target_prefix, bin_rel);
        if (n > 0 && (size_t)n < sizeof(candidate) &&
            syscall(__NR_faccessat, AT_FDCWD, candidate, X_OK, 0) == 0) {
            snprintf(buf, bufsz, "%s", candidate);
            return buf;
        }
        if (syscall(__NR_faccessat, AT_FDCWD, p, X_OK, 0) != 0) {
            char syscand[PATH_MAX];
            n = snprintf(syscand, sizeof(syscand), "/system/bin/%s", bin_rel);
            if (n > 0 && (size_t)n < sizeof(syscand) &&
                syscall(__NR_faccessat, AT_FDCWD, syscand, X_OK, 0) == 0) {
                snprintf(buf, bufsz, "%s", syscand);
                return buf;
            }
        }
    }

    if (p != path) {
        snprintf(buf, bufsz, "%s", p);
        return buf;
    }
    return path;
}

static bool is_guest_rootfs_path(const char *path) {
    return path && (strstr(path, "/proot-distro/containers/") != NULL ||
                    strstr(path, "/proot-distro/installed-rootfs/") != NULL);
}

static bool is_system_binary(const char *path) {
    return path && (strncmp(path, "/system/", 8) == 0 ||
                    strncmp(path, "/vendor/", 8) == 0 ||
                    strncmp(path, "/apex/", 6) == 0 ||
                    strncmp(path, "/product/", 9) == 0 ||
                    strncmp(path, "/system_ext/", 12) == 0 ||
                    strncmp(path, "/odm/", 5) == 0);
}

static bool is_system_shell(const char *path) {
    if (!is_system_binary(path)) return false;
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    return strcmp(base, "sh") == 0;
}

static bool is_app_process_binary(const char *path) {
    if (!is_system_binary(path)) return false;
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    return strcmp(base, "app_process") == 0 ||
           strcmp(base, "app_process64") == 0 ||
           strcmp(base, "app_process32") == 0;
}

static bool is_prefix_binary(const char *path) {
    if (!path || is_guest_rootfs_path(path)) return false;
    return path_has_prefix(path, g_target_data_dir, g_target_data_dir_len) ||
           path_has_prefix(path, g_alt_data_dir, g_alt_data_dir_len);
}

static bool is_proot_binary(const char *path) {
    if (!is_prefix_binary(path)) return false;
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    return strcmp(base, "proot") == 0;
}

static bool pread_exact(int fd, void *buf, size_t sz, off_t off) {
    uint8_t *p = (uint8_t *)buf;
    size_t done = 0;
    while (done < sz) {
        long r = syscall(__NR_pread64, fd, p + done, sz - done, off + (off_t)done);
        if (r <= 0) return false;
        done += (size_t)r;
    }
    return true;
}

static bool queue_soname(char queue[][128], size_t *qcount, size_t max_q, const char *name) {
    if (!name || name[0] == '\0' || strlen(name) >= 128) return false;
    if (strcmp(name, "libc.so") == 0 || strcmp(name, "libm.so") == 0 ||
        strcmp(name, "libdl.so") == 0 || strcmp(name, "liblog.so") == 0) {
        return false;
    }
    for (size_t i = 0; i < *qcount; i++) {
        if (strcmp(queue[i], name) == 0) return false;
    }
    if (*qcount >= max_q) return false;
    snprintf(queue[*qcount], 128, "%s", name);
    (*qcount)++;
    return true;
}

static void collect_elf_dt_needed(const char *elf_path, char queue[][128], size_t *qcount, size_t max_q) {
    int fd = (int)syscall(__NR_openat, AT_FDCWD, elf_path, O_RDONLY | O_CLOEXEC, 0);
    if (fd < 0) return;

    uint8_t ident[EI_NIDENT];
    if (!pread_exact(fd, ident, sizeof(ident), 0) ||
        memcmp(ident, ELFMAG, SELFMAG) != 0) {
        syscall(__NR_close, fd);
        return;
    }

    uint64_t dyn_off = 0, dyn_sz = 0, strtab_vaddr = 0, strtab_sz = 0;
    uint64_t loads_vaddr[16], loads_off[16], loads_filesz[16];
    size_t nloads = 0;
    uint64_t needed_offsets[32];
    size_t nneeded = 0;

    if (ident[EI_CLASS] == ELFCLASS64) {
        Elf64_Ehdr eh;
        if (!pread_exact(fd, &eh, sizeof(eh), 0) || eh.e_phnum > 64) {
            syscall(__NR_close, fd);
            return;
        }
        for (uint16_t i = 0; i < eh.e_phnum; i++) {
            Elf64_Phdr ph;
            if (!pread_exact(fd, &ph, sizeof(ph), (off_t)(eh.e_phoff + (uint64_t)i * eh.e_phentsize))) break;
            if (ph.p_type == PT_LOAD && nloads < 16) {
                loads_vaddr[nloads] = ph.p_vaddr;
                loads_off[nloads] = ph.p_offset;
                loads_filesz[nloads] = ph.p_filesz;
                nloads++;
            } else if (ph.p_type == PT_DYNAMIC) {
                dyn_off = ph.p_offset;
                dyn_sz = ph.p_filesz;
            }
        }
        if (dyn_off > 0 && dyn_sz >= sizeof(Elf64_Dyn)) {
            size_t count = (size_t)(dyn_sz / sizeof(Elf64_Dyn));
            if (count > 512) count = 512;
            for (size_t i = 0; i < count; i++) {
                Elf64_Dyn dyn;
                if (!pread_exact(fd, &dyn, sizeof(dyn), (off_t)(dyn_off + i * sizeof(Elf64_Dyn)))) break;
                if (dyn.d_tag == DT_NULL) break;
                if (dyn.d_tag == DT_STRTAB) strtab_vaddr = dyn.d_un.d_ptr;
                else if (dyn.d_tag == DT_STRSZ) strtab_sz = dyn.d_un.d_val;
                else if (dyn.d_tag == DT_NEEDED && nneeded < 32) needed_offsets[nneeded++] = dyn.d_un.d_val;
            }
        }
    } else if (ident[EI_CLASS] == ELFCLASS32) {
        Elf32_Ehdr eh;
        if (!pread_exact(fd, &eh, sizeof(eh), 0) || eh.e_phnum > 64) {
            syscall(__NR_close, fd);
            return;
        }
        for (uint16_t i = 0; i < eh.e_phnum; i++) {
            Elf32_Phdr ph;
            if (!pread_exact(fd, &ph, sizeof(ph), (off_t)(eh.e_phoff + (uint32_t)i * eh.e_phentsize))) break;
            if (ph.p_type == PT_LOAD && nloads < 16) {
                loads_vaddr[nloads] = ph.p_vaddr;
                loads_off[nloads] = ph.p_offset;
                loads_filesz[nloads] = ph.p_filesz;
                nloads++;
            } else if (ph.p_type == PT_DYNAMIC) {
                dyn_off = ph.p_offset;
                dyn_sz = ph.p_filesz;
            }
        }
        if (dyn_off > 0 && dyn_sz >= sizeof(Elf32_Dyn)) {
            size_t count = (size_t)(dyn_sz / sizeof(Elf32_Dyn));
            if (count > 512) count = 512;
            for (size_t i = 0; i < count; i++) {
                Elf32_Dyn dyn;
                if (!pread_exact(fd, &dyn, sizeof(dyn), (off_t)(dyn_off + i * sizeof(Elf32_Dyn)))) break;
                if (dyn.d_tag == DT_NULL) break;
                if (dyn.d_tag == DT_STRTAB) strtab_vaddr = dyn.d_un.d_ptr;
                else if (dyn.d_tag == DT_STRSZ) strtab_sz = dyn.d_un.d_val;
                else if (dyn.d_tag == DT_NEEDED && nneeded < 32) needed_offsets[nneeded++] = dyn.d_un.d_val;
            }
        }
    }

    uint64_t strtab_file_off = 0;
    bool found_strtab = false;
    for (size_t i = 0; i < nloads; i++) {
        if (strtab_vaddr >= loads_vaddr[i] && strtab_vaddr < loads_vaddr[i] + loads_filesz[i]) {
            strtab_file_off = loads_off[i] + (strtab_vaddr - loads_vaddr[i]);
            found_strtab = true;
            break;
        }
    }

    if (found_strtab) {
        for (size_t i = 0; i < nneeded; i++) {
            if (strtab_sz > 0 && needed_offsets[i] >= strtab_sz) continue;
            char name[128];
            long r = syscall(__NR_pread64, fd, name, sizeof(name) - 1, (off_t)(strtab_file_off + needed_offsets[i]));
            if (r > 0) {
                name[r] = '\0';
                queue_soname(queue, qcount, max_q, name);
            }
        }
    }

    syscall(__NR_close, fd);
}

static bool copy_file_syscall(const char *src, const char *dst) {
    int in_fd = (int)syscall(__NR_openat, AT_FDCWD, src, O_RDONLY | O_CLOEXEC, 0);
    if (in_fd < 0) return false;
    int out_fd = (int)syscall(__NR_openat, AT_FDCWD, dst, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0755);
    if (out_fd < 0) {
        syscall(__NR_close, in_fd);
        return false;
    }
    char buf[8192];
    bool ok = true;
    while (1) {
        long r = syscall(__NR_read, in_fd, buf, sizeof(buf));
        if (r == 0) break;
        if (r < 0) { ok = false; break; }
        size_t off = 0;
        while (off < (size_t)r) {
            long w = syscall(__NR_write, out_fd, buf + off, (size_t)r - off);
            if (w <= 0) { ok = false; break; }
            off += (size_t)w;
        }
        if (!ok) break;
    }
    syscall(__NR_close, out_fd);
    syscall(__NR_close, in_fd);
    if (!ok) syscall(__NR_unlinkat, AT_FDCWD, dst, 0);
    return ok;
}

static bool ensure_proot_deps_dir(const char *proot_path) {
    char libexec_dir[PATH_MAX];
    snprintf(libexec_dir, sizeof(libexec_dir), "%s/libexec", g_target_prefix);
    syscall(__NR_mkdirat, AT_FDCWD, libexec_dir, 0755);
    syscall(__NR_mkdirat, AT_FDCWD, g_proot_deps_dir, 0755);
    if (syscall(__NR_faccessat, AT_FDCWD, g_proot_deps_dir, F_OK, 0) != 0) {
        return false;
    }

    char queue[16][128];
    size_t qcount = 0;
    collect_elf_dt_needed(proot_path, queue, &qcount, 16);
    queue_soname(queue, &qcount, 16, "libtalloc.so.2");
    queue_soname(queue, &qcount, 16, "libandroid-shmem.so");

    for (size_t i = 0; i < qcount; i++) {
        char src[PATH_MAX], dst[PATH_MAX];
        int sn = snprintf(src, sizeof(src), "%s/%s", g_target_lib, queue[i]);
        int dn = snprintf(dst, sizeof(dst), "%s/%s", g_proot_deps_dir, queue[i]);
        if (sn <= 0 || (size_t)sn >= sizeof(src) || dn <= 0 || (size_t)dn >= sizeof(dst)) continue;

        struct stat src_st, dst_st;
        if (syscall(RAW_FSTATAT_SYSCALL, AT_FDCWD, src, &src_st, 0) != 0 || !S_ISREG(src_st.st_mode)) {
            continue;
        }

        collect_elf_dt_needed(src, queue, &qcount, 16);

        if (syscall(RAW_FSTATAT_SYSCALL, AT_FDCWD, dst, &dst_st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(dst_st.st_mode)) {
            if (dst_st.st_dev == src_st.st_dev && dst_st.st_ino == src_st.st_ino) {
                continue;
            }
            if (dst_st.st_size == src_st.st_size && dst_st.st_mtime >= src_st.st_mtime) {
                continue;
            }
        }

        syscall(__NR_unlinkat, AT_FDCWD, dst, 0);
        if (syscall(__NR_linkat, AT_FDCWD, src, AT_FDCWD, dst, AT_SYMLINK_FOLLOW) == 0) {
            continue;
        }
        if (!copy_file_syscall(src, dst)) {
            syscall(__NR_symlinkat, src, AT_FDCWD, dst);
        }
    }
    return true;
}

#define MAX_STACK_ENV 1024
#define MAX_STACK_ARG 1024

static const char *lookup_env_in(char *const envp[], const char *name) {
    if (!envp || !name) return NULL;
    size_t nlen = strlen(name);
    for (size_t i = 0; envp[i]; i++) {
        if (strncmp(envp[i], name, nlen) == 0 && envp[i][nlen] == '=') {
            return envp[i] + nlen + 1;
        }
    }
    return NULL;
}

static bool remap_colon_paths(const char *val, char *out, size_t outsz) {
    if (!val || !out || outsz == 0) return false;
    char copy[PATH_MAX * 2];
    size_t vlen = strlen(val);
    if (vlen >= sizeof(copy)) vlen = sizeof(copy) - 1;
    memcpy(copy, val, vlen);
    copy[vlen] = '\0';

    size_t pos = 0;
    bool changed = false;
    const char *cur = copy;
    while (1) {
        const char *sep = strchr(cur, ':');
        size_t seglen = sep ? (size_t)(sep - cur) : strlen(cur);
        char elem[PATH_MAX];
        if (seglen < sizeof(elem)) {
            memcpy(elem, cur, seglen);
            elem[seglen] = '\0';
        } else {
            elem[0] = '\0';
        }
        char mbuf[PATH_MAX];
        const char *mapped = elem[0] ? remap_path(elem, mbuf, sizeof(mbuf)) : elem;
        if (mapped != elem) changed = true;
        int n = snprintf(out + pos, outsz - pos, "%s%s", (pos > 0 || cur != copy) ? ":" : "", mapped);
        if (n < 0 || (size_t)n >= outsz - pos) return false;
        pos += (size_t)n;
        if (!sep) break;
        cur = sep + 1;
    }
    return changed;
}

typedef struct {
    char ld_lib[PATH_MAX * 2 + 32];
    char ld_preload[PATH_MAX * 2 + 32];
    char path_env[PATH_MAX * 2 + 32];
    char classpath[PATH_MAX * 2 + 32];
    char proot_loader[PATH_MAX + 32];
    char proot_loader32[PATH_MAX + 32];
    char proot_tmp[PATH_MAX + 32];
} adjusted_env_storage_t;

static bool is_filtered_lib_dir(const char *dir) {
    if (!dir || dir[0] == '\0') return false;
    char clean[PATH_MAX];
    size_t len = strlen(dir);
    if (len >= sizeof(clean)) return false;
    memcpy(clean, dir, len + 1);
    while (len > 1 && clean[len - 1] == '/') {
        clean[--len] = '\0';
    }
    if (strcmp(clean, g_target_lib) == 0 || strcmp(clean, g_proot_deps_dir) == 0) return true;
    char alt_lib[PATH_MAX], old_d_lib[PATH_MAX], old_u_lib[PATH_MAX];
    snprintf(alt_lib, sizeof(alt_lib), "%s/files/usr/lib", g_alt_data_dir);
    snprintf(old_d_lib, sizeof(old_d_lib), "%s/files/usr/lib", OLD_PREFIX_DATA);
    snprintf(old_u_lib, sizeof(old_u_lib), "%s/files/usr/lib", OLD_PREFIX_USER0);
    return strcmp(clean, alt_lib) == 0 || strcmp(clean, old_d_lib) == 0 || strcmp(clean, old_u_lib) == 0;
}

static bool filter_prefix_libs_from_path_list(const char *val, char *out, size_t outsz) {
    if (!val || !out || outsz == 0) return false;
    out[0] = '\0';
    size_t pos = 0;
    const char *cur = val;
    while (1) {
        const char *sep = strchr(cur, ':');
        size_t seglen = sep ? (size_t)(sep - cur) : strlen(cur);
        char elem[PATH_MAX];
        if (seglen > 0 && seglen < sizeof(elem)) {
            memcpy(elem, cur, seglen);
            elem[seglen] = '\0';
            if (!is_filtered_lib_dir(elem)) {
                int n = snprintf(out + pos, outsz - pos, "%s%s", pos > 0 ? ":" : "", elem);
                if (n > 0 && (size_t)n < outsz - pos) {
                    pos += (size_t)n;
                }
            }
        }
        if (!sep) break;
        cur = sep + 1;
    }
    return pos > 0;
}

static bool filter_exec_preload_list(const char *val, bool include_self, char *out, size_t outsz) {
    if (!out || outsz == 0) return false;
    size_t pos = 0;
    out[0] = '\0';
    if (include_self) {
        int n = snprintf(out, outsz, "%s", g_self_so_path);
        if (n < 0 || (size_t)n >= outsz) return false;
        pos = (size_t)n;
    }
    if (!val || val[0] == '\0') return pos > 0;

    const char *cur = val;
    while (1) {
        const char *sep = strchr(cur, ':');
        size_t seglen = sep ? (size_t)(sep - cur) : strlen(cur);
        char elem[PATH_MAX];
        if (seglen > 0 && seglen < sizeof(elem)) {
            memcpy(elem, cur, seglen);
            elem[seglen] = '\0';
            if (strstr(elem, "libantigravity-exec") == NULL &&
                strstr(elem, "libtermux-exec") == NULL) {
                int n = snprintf(out + pos, outsz - pos, "%s%s", pos > 0 ? ":" : "", elem);
                if (n > 0 && (size_t)n < outsz - pos) {
                    pos += (size_t)n;
                }
            }
        }
        if (!sep) break;
        cur = sep + 1;
    }
    return pos > 0;
}

static char **build_adjusted_env_stack(
    char *const envp[],
    const char *exec_path,
    char **out_env,
    size_t out_env_cap,
    adjusted_env_storage_t *storage
) {
    if (!envp) return NULL;

    bool sys_bin = is_system_binary(exec_path);
    bool pfx_bin = is_prefix_binary(exec_path);
    bool proot_bin = is_proot_binary(exec_path);
    if (!sys_bin && !pfx_bin) return (char **)envp;

    const char *proot_ld_dir = g_target_lib;
    if (proot_bin && ensure_proot_deps_dir(exec_path)) {
        proot_ld_dir = g_proot_deps_dir;
    }

    bool sys_shell = sys_bin && is_system_shell(exec_path);
    bool has_ld_lib = false;
    bool has_ld_preload = false;
    bool has_proot_loader = false;
    bool has_proot_loader32 = false;
    bool has_proot_tmp = false;

    size_t j = 0;
    for (size_t i = 0; envp[i] && j + 8 < out_env_cap; i++) {
        const char *entry = envp[i];

        if (strncmp(entry, "LD_LIBRARY_PATH=", 16) == 0) {
            const char *val = entry + 16;
            if (sys_bin) {
                char filtered[PATH_MAX * 2];
                if (filter_prefix_libs_from_path_list(val, filtered, sizeof(filtered))) {
                    snprintf(storage->ld_lib, sizeof(storage->ld_lib), "LD_LIBRARY_PATH=%s", filtered);
                    out_env[j++] = storage->ld_lib;
                }
                continue;
            }
            if (proot_bin) {
                has_ld_lib = true;
                snprintf(storage->ld_lib, sizeof(storage->ld_lib), "LD_LIBRARY_PATH=%s", proot_ld_dir);
                out_env[j++] = storage->ld_lib;
                continue;
            }
            has_ld_lib = true;
            char remapped_val[PATH_MAX * 2];
            const char *use_val = remap_colon_paths(val, remapped_val, sizeof(remapped_val)) ? remapped_val : val;
            if (strstr(use_val, g_target_lib) != NULL) {
                if (use_val == val) {
                    out_env[j++] = (char *)entry;
                } else {
                    snprintf(storage->ld_lib, sizeof(storage->ld_lib), "LD_LIBRARY_PATH=%s", use_val);
                    out_env[j++] = storage->ld_lib;
                }
            } else if (use_val[0] == '\0') {
                snprintf(storage->ld_lib, sizeof(storage->ld_lib), "LD_LIBRARY_PATH=%s", g_target_lib);
                out_env[j++] = storage->ld_lib;
            } else {
                snprintf(storage->ld_lib, sizeof(storage->ld_lib), "LD_LIBRARY_PATH=%s:%s", use_val, g_target_lib);
                out_env[j++] = storage->ld_lib;
            }
            continue;
        }

        if (strncmp(entry, "LD_PRELOAD=", 11) == 0) {
            const char *val = entry + 11;
            if (proot_bin) {
                char filtered[PATH_MAX * 2];
                if (filter_exec_preload_list(val, false, filtered, sizeof(filtered))) {
                    snprintf(storage->ld_preload, sizeof(storage->ld_preload), "LD_PRELOAD=%s", filtered);
                    out_env[j++] = storage->ld_preload;
                }
                continue;
            }
            if (sys_bin) {
                bool had_exec_preload = (strstr(val, "libantigravity-exec") != NULL || strstr(val, "libtermux-exec") != NULL);
                bool keep_self = sys_shell && had_exec_preload;
                char filtered[PATH_MAX * 2];
                if (filter_exec_preload_list(val, keep_self, filtered, sizeof(filtered))) {
                    snprintf(storage->ld_preload, sizeof(storage->ld_preload), "LD_PRELOAD=%s", filtered);
                    out_env[j++] = storage->ld_preload;
                }
                continue;
            }
            has_ld_preload = true;
            char rebuilt[PATH_MAX * 2];
            filter_exec_preload_list(val, true, rebuilt, sizeof(rebuilt));
            snprintf(storage->ld_preload, sizeof(storage->ld_preload), "LD_PRELOAD=%s", rebuilt);
            out_env[j++] = storage->ld_preload;
            continue;
        }

        if (strncmp(entry, "CLASSPATH=", 10) == 0) {
            char remapped_cp[PATH_MAX * 2];
            if (remap_colon_paths(entry + 10, remapped_cp, sizeof(remapped_cp))) {
                snprintf(storage->classpath, sizeof(storage->classpath), "CLASSPATH=%s", remapped_cp);
                out_env[j++] = storage->classpath;
                continue;
            }
        }

        if (pfx_bin && !proot_bin && strncmp(entry, "PATH=", 5) == 0 && strstr(entry + 5, "com.termux") != NULL) {
            char remapped_path[PATH_MAX * 2];
            if (remap_colon_paths(entry + 5, remapped_path, sizeof(remapped_path))) {
                snprintf(storage->path_env, sizeof(storage->path_env), "PATH=%s", remapped_path);
                out_env[j++] = storage->path_env;
                continue;
            }
        }

        if (strncmp(entry, "PROOT_LOADER=", 13) == 0) has_proot_loader = true;
        else if (strncmp(entry, "PROOT_LOADER_32=", 16) == 0) has_proot_loader32 = true;
        else if (strncmp(entry, "PROOT_TMP_DIR=", 14) == 0) has_proot_tmp = true;

        out_env[j++] = (char *)entry;
    }

    if (pfx_bin && !has_ld_lib && j + 1 < out_env_cap) {
        snprintf(storage->ld_lib, sizeof(storage->ld_lib), "LD_LIBRARY_PATH=%s",
                 proot_bin ? proot_ld_dir : g_target_lib);
        out_env[j++] = storage->ld_lib;
    }

    if (pfx_bin && !proot_bin && !has_ld_preload && j + 1 < out_env_cap) {
        snprintf(storage->ld_preload, sizeof(storage->ld_preload), "LD_PRELOAD=%s", g_self_so_path);
        out_env[j++] = storage->ld_preload;
    }

    if (proot_bin) {
        if (!has_proot_loader && j + 1 < out_env_cap) {
            snprintf(storage->proot_loader, sizeof(storage->proot_loader), "PROOT_LOADER=%s", g_proot_loader);
            out_env[j++] = storage->proot_loader;
        }
        if (!has_proot_loader32 && j + 1 < out_env_cap) {
            snprintf(storage->proot_loader32, sizeof(storage->proot_loader32), "PROOT_LOADER_32=%s", g_proot_loader32);
            out_env[j++] = storage->proot_loader32;
        }
        if (!has_proot_tmp && j + 1 < out_env_cap) {
            snprintf(storage->proot_tmp, sizeof(storage->proot_tmp), "PROOT_TMP_DIR=%s", g_target_tmp);
            out_env[j++] = storage->proot_tmp;
        }
    }

    out_env[j] = NULL;
    return out_env;
}

static const char *rewrite_legacy_am_arg(
    const char *arg,
    char *arena,
    size_t arena_cap,
    size_t *arena_pos
) {
    if (!arg || strcmp(g_target_pkg, "com.termux") == 0 || strstr(arg, "com.termux") == NULL) {
        return arg;
    }

    char tmp[PATH_MAX + 128];
    const char *res = NULL;

    if (strcmp(arg, "com.termux") == 0) {
        res = g_target_pkg;
    } else if (strncmp(arg, "com.termux/", 11) == 0 ||
               strcmp(arg, "com.termux.app.reload_style") == 0 ||
               strcmp(arg, "com.termux.app.request_storage_permissions") == 0 ||
               strncmp(arg, "com.termux.service_", 19) == 0 ||
               strncmp(arg, "com.termux.execute.", 19) == 0 ||
               strncmp(arg, "com.termux.RUN_COMMAND", 22) == 0 ||
               strncmp(arg, "com.termux.shortcut.", 20) == 0 ||
               strncmp(arg, "com.termux.file:", 16) == 0) {
        snprintf(tmp, sizeof(tmp), "%s%s", g_target_pkg, arg + 10);
        res = tmp;
    } else if (strncmp(arg, "content://com.termux.", 21) == 0 &&
               (strncmp(arg + 21, "documents", 9) == 0 || strncmp(arg + 21, "files", 5) == 0)) {
        snprintf(tmp, sizeof(tmp), "content://%s.%s", g_target_pkg, arg + 21);
        res = tmp;
    } else if (strncmp(arg, "file://", 7) == 0) {
        char mbuf[PATH_MAX];
        const char *m = remap_path(arg + 7, mbuf, sizeof(mbuf));
        if (m != arg + 7) {
            snprintf(tmp, sizeof(tmp), "file://%s", m);
            res = tmp;
        }
    } else {
        char mbuf[PATH_MAX];
        const char *m = remap_path(arg, mbuf, sizeof(mbuf));
        if (m != arg) {
            snprintf(tmp, sizeof(tmp), "%s", m);
            res = tmp;
        }
    }

    if (!res) return arg;
    size_t len = strlen(res) + 1;
    if (*arena_pos + len > arena_cap) return arg;
    char *dst = arena + *arena_pos;
    memcpy(dst, res, len);
    *arena_pos += len;
    return dst;
}

static void maybe_rewrite_am_argv(
    const char *exec_target,
    char *const argv[],
    char **out_argv,
    size_t out_argv_cap,
    char *arena,
    size_t arena_cap,
    char *const **final_argv_out
) {
    *final_argv_out = argv;
    if (!argv || !is_app_process_binary(exec_target) || strcmp(g_target_pkg, "com.termux") == 0) {
        return;
    }

    size_t argc = 0;
    size_t am_idx = (size_t)-1;
    while (argv[argc] && argc + 1 < out_argv_cap) {
        if (argc > 0 && am_idx == (size_t)-1 && strcmp(argv[argc], "com.termux.termuxam.Am") == 0) {
            am_idx = argc;
        }
        argc++;
    }
    if (am_idx == (size_t)-1) return;

    size_t arena_pos = 0;
    for (size_t i = 0; i < argc; i++) {
        if (i <= am_idx) {
            out_argv[i] = argv[i];
        } else {
            out_argv[i] = (char *)rewrite_legacy_am_arg(argv[i], arena, arena_cap, &arena_pos);
        }
    }
    out_argv[argc] = NULL;
    *final_argv_out = out_argv;
}

static const char *resolve_exec_and_shebang(
    const char *target,
    char *const argv[],
    char **new_argv,
    size_t new_argv_cap,
    char *hdr,
    size_t hdr_sz,
    char *interp_buf,
    size_t interp_buf_sz,
    char *const **out_argv
) {
    *out_argv = argv;
    int fd = (int)syscall(__NR_openat, AT_FDCWD, target, O_RDONLY | O_CLOEXEC, 0);
    if (fd >= 0) {
        long n = syscall(__NR_read, fd, hdr, hdr_sz - 1);
        syscall(__NR_close, fd);
        if (n > 2 && hdr[0] == '#' && hdr[1] == '!') {
            hdr[n] = '\0';
            char *nl = strpbrk(hdr, "\r\n");
            if (nl) *nl = '\0';
            char *p = hdr + 2;
            while (*p == ' ' || *p == '\t') p++;
            if (*p != '\0') {
                char *interp_raw = p;
                char *arg1 = NULL;
                while (*p && *p != ' ' && *p != '\t') p++;
                if (*p) {
                    *p++ = '\0';
                    while (*p == ' ' || *p == '\t') p++;
                    if (*p) arg1 = p;
                }
                const char *interp = remap_exec_path(interp_raw, interp_buf, interp_buf_sz);

                size_t argc = 0;
                if (argv) while (argv[argc] && argc + 5 < new_argv_cap) argc++;
                size_t idx = 0;
                new_argv[idx++] = (char *)interp;
                if (arg1) new_argv[idx++] = arg1;
                new_argv[idx++] = (char *)target;
                for (size_t i = 1; i < argc; i++) {
                    new_argv[idx++] = argv[i];
                }
                new_argv[idx] = NULL;
                *out_argv = new_argv;
                return interp;
            }
        }
    }
    return target;
}

int execve(const char *pathname, char *const argv[], char *const envp[]) {
    if (!hooks_ready() || !real_execve_fn) {
        return (int)syscall(__NR_execve, pathname, argv, envp);
    }

    if (is_proot_guest() || !pathname) {
        return real_execve_fn(pathname, argv, envp);
    }

    char path_buf[PATH_MAX];
    const char *target = remap_exec_path(pathname, path_buf, sizeof(path_buf));

    char hdr[256];
    char interp_buf[PATH_MAX];
    char *shebang_argv[MAX_STACK_ARG];
    char *const *shebang_out_argv = argv;
    const char *exec_target = resolve_exec_and_shebang(
        target, argv, shebang_argv, MAX_STACK_ARG,
        hdr, sizeof(hdr), interp_buf, sizeof(interp_buf), &shebang_out_argv);

    char *am_argv[MAX_STACK_ARG];
    char am_arena[8192];
    char *const *final_argv = shebang_out_argv;
    maybe_rewrite_am_argv(
        exec_target, shebang_out_argv, am_argv, MAX_STACK_ARG,
        am_arena, sizeof(am_arena), &final_argv);

    char *stack_env[MAX_STACK_ENV];
    adjusted_env_storage_t storage;
    char **adj_env = build_adjusted_env_stack(
        envp, exec_target, stack_env, MAX_STACK_ENV, &storage);
    return real_execve_fn(exec_target, final_argv, adj_env ? adj_env : envp);
}

int fexecve(int fd, char *const argv[], char *const envp[]) {
    int (*real_fn)(int, char *const [], char *const []) = real_fexecve_fn;
    if (!real_fn) {
        real_fn = (int (*)(int, char *const [], char *const []))dlsym(RTLD_NEXT, "fexecve");
        real_fexecve_fn = real_fn;
    }

    if (hooks_ready() && !is_proot_guest() && fd >= 0) {
        char fdproc[64], fd_path[PATH_MAX];
        snprintf(fdproc, sizeof(fdproc), "/proc/self/fd/%d", fd);
        long len = syscall(__NR_readlinkat, AT_FDCWD, fdproc, fd_path, sizeof(fd_path) - 1);
        if (len > 0) {
            fd_path[len] = '\0';
            const char *del = strstr(fd_path, " (deleted)");
            if (fd_path[0] == '/' && (!del || del[10] != '\0') && strncmp(fd_path, "/memfd:", 7) != 0) {
                execve(fd_path, argv, envp);
                if (errno != ENOENT && errno != EACCES && errno != ENOTDIR) {
                    return -1;
                }
            }
        }
    }

    if (real_fn) return real_fn(fd, argv, envp);
#ifdef __NR_execveat
    return (int)syscall(__NR_execveat, fd, "", argv, envp, AT_EMPTY_PATH);
#else
    errno = ENOSYS;
    return -1;
#endif
}

int execveat(int dirfd, const char *pathname, char *const argv[], char *const envp[], int flags) {
    if (hooks_ready() && !is_proot_guest()) {
        if ((flags & AT_EMPTY_PATH) != 0 && (!pathname || pathname[0] == '\0')) {
            return fexecve(dirfd, argv, envp);
        }
        if (pathname) {
            char pbuf[PATH_MAX];
            const char *mapped = remap_path_at(dirfd, pathname, pbuf, sizeof(pbuf));
            if ((flags & AT_SYMLINK_NOFOLLOW) == 0) {
                if (mapped[0] == '/' || dirfd == AT_FDCWD) {
                    return execve(mapped, argv, envp);
                }
                if (dirfd >= 0) {
                    char fdproc[64], base[PATH_MAX], combined[PATH_MAX];
                    snprintf(fdproc, sizeof(fdproc), "/proc/self/fd/%d", dirfd);
                    long blen = syscall(__NR_readlinkat, AT_FDCWD, fdproc, base, sizeof(base) - 1);
                    if (blen > 0) {
                        base[blen] = '\0';
                        int n = snprintf(combined, sizeof(combined), "%s/%s",
                                         (blen == 1 && base[0] == '/') ? "" : base, mapped);
                        if (n > 0 && (size_t)n < sizeof(combined)) {
                            return execve(combined, argv, envp);
                        }
                    }
                }
            }
            char *stack_env[MAX_STACK_ENV];
            adjusted_env_storage_t storage;
            char **adj_env = build_adjusted_env_stack(
                envp, mapped, stack_env, MAX_STACK_ENV, &storage);
            if (real_execveat_fn) {
                return real_execveat_fn(dirfd, mapped, argv, adj_env ? adj_env : envp, flags);
            }
#ifdef __NR_execveat
            return (int)syscall(__NR_execveat, dirfd, mapped, argv, adj_env ? adj_env : envp, flags);
#endif
        }
    }
    if (real_execveat_fn) return real_execveat_fn(dirfd, pathname, argv, envp, flags);
#ifdef __NR_execveat
    return (int)syscall(__NR_execveat, dirfd, pathname, argv, envp, flags);
#else
    errno = ENOSYS;
    return -1;
#endif
}

static bool find_executable_in_path(const char *file, char *const envp[], char *out, size_t outsz) {
    const char *path_env = lookup_env_in(envp, "PATH");
    if (!path_env) path_env = my_getenv("PATH");
    if (!path_env) path_env = "/bin:/system/bin";

    char copy[PATH_MAX * 2];
    size_t plen = strlen(path_env);
    if (plen >= sizeof(copy)) plen = sizeof(copy) - 1;
    memcpy(copy, path_env, plen);
    copy[plen] = '\0';

    char *saveptr = NULL;
    for (char *dir = strtok_r(copy, ":", &saveptr); dir; dir = strtok_r(NULL, ":", &saveptr)) {
        char candidate[PATH_MAX], mapped_buf[PATH_MAX];
        int n = snprintf(candidate, sizeof(candidate), "%s/%s", dir[0] ? dir : ".", file);
        if (n <= 0 || (size_t)n >= sizeof(candidate)) continue;
        const char *mapped = remap_exec_path(candidate, mapped_buf, sizeof(mapped_buf));
        struct stat st;
        if (syscall(__NR_faccessat, AT_FDCWD, mapped, X_OK, 0) == 0 &&
            syscall(RAW_FSTATAT_SYSCALL, AT_FDCWD, mapped, &st, 0) == 0 &&
            !S_ISDIR(st.st_mode)) {
            snprintf(out, outsz, "%s", mapped);
            return true;
        }
    }
    return false;
}

static int spawn_common(
    pid_t *pid,
    const char *path,
    const posix_spawn_file_actions_t *actions,
    const posix_spawnattr_t *attr,
    char *const argv[],
    char *const envp[],
    bool search_path
) {
    int (*real_spawn)(pid_t *, const char *, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const [], char *const []) =
        search_path ? real_posix_spawnp_fn : real_posix_spawn_fn;
    if (!real_spawn) {
        real_spawn = (int (*)(pid_t *, const char *, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const [], char *const []))
            dlsym(RTLD_NEXT, search_path ? "posix_spawnp" : "posix_spawn");
        if (search_path) real_posix_spawnp_fn = real_spawn;
        else real_posix_spawn_fn = real_spawn;
    }

    int (*real_direct)(pid_t *, const char *, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const [], char *const []) = real_posix_spawn_fn;
    if (!real_direct) {
        real_direct = (int (*)(pid_t *, const char *, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const [], char *const []))dlsym(RTLD_NEXT, "posix_spawn");
        real_posix_spawn_fn = real_direct;
    }
    if (!real_spawn && !real_direct) return ENOSYS;

    if (!hooks_ready() || is_proot_guest() || !path) {
        return (real_spawn ? real_spawn : real_direct)(pid, path, actions, attr, argv, envp);
    }

    char resolved_buf[PATH_MAX], path_buf[PATH_MAX];
    const char *target = NULL;
    char *const *eff_env = envp ? envp : environ;

    if (search_path && strchr(path, '/') == NULL) {
        if (find_executable_in_path(path, eff_env, resolved_buf, sizeof(resolved_buf))) {
            target = resolved_buf;
        } else {
            return real_spawn ? real_spawn(pid, path, actions, attr, argv, envp) : ENOENT;
        }
    } else {
        target = remap_exec_path(path, path_buf, sizeof(path_buf));
    }

    char hdr[256];
    char interp_buf[PATH_MAX];
    char *shebang_argv[MAX_STACK_ARG];
    char *const *shebang_out_argv = argv;
    const char *exec_target = resolve_exec_and_shebang(
        target, argv, shebang_argv, MAX_STACK_ARG,
        hdr, sizeof(hdr), interp_buf, sizeof(interp_buf), &shebang_out_argv);

    char *am_argv[MAX_STACK_ARG];
    char am_arena[8192];
    char *const *final_argv = shebang_out_argv;
    maybe_rewrite_am_argv(
        exec_target, shebang_out_argv, am_argv, MAX_STACK_ARG,
        am_arena, sizeof(am_arena), &final_argv);

    char *stack_env[MAX_STACK_ENV];
    adjusted_env_storage_t storage;
    char **adj_env = build_adjusted_env_stack(
        eff_env, exec_target, stack_env, MAX_STACK_ENV, &storage);

    int (*call_fn)(pid_t *, const char *, const posix_spawn_file_actions_t *, const posix_spawnattr_t *, char *const [], char *const []) =
        real_direct ? real_direct : real_spawn;
    return call_fn(pid, exec_target, actions, attr, final_argv, adj_env ? adj_env : envp);
}

int posix_spawn(
    pid_t *pid,
    const char *path,
    const posix_spawn_file_actions_t *file_actions,
    const posix_spawnattr_t *attrp,
    char *const argv[],
    char *const envp[]
) {
    return spawn_common(pid, path, file_actions, attrp, argv, envp, false);
}

int posix_spawnp(
    pid_t *pid,
    const char *file,
    const posix_spawn_file_actions_t *file_actions,
    const posix_spawnattr_t *attrp,
    char *const argv[],
    char *const envp[]
) {
    return spawn_common(pid, file, file_actions, attrp, argv, envp, true);
}

int posix_spawn_file_actions_addopen(
    posix_spawn_file_actions_t *file_actions,
    int fd,
    const char *path,
    int oflag,
    mode_t mode
) {
    if (!real_posix_spawn_file_actions_addopen_fn) {
        real_posix_spawn_file_actions_addopen_fn =
            (int (*)(posix_spawn_file_actions_t *, int, const char *, int, mode_t))dlsym(RTLD_NEXT, "posix_spawn_file_actions_addopen");
    }
    if (!real_posix_spawn_file_actions_addopen_fn) return ENOSYS;
    if (!hooks_ready() || is_proot_guest()) {
        return real_posix_spawn_file_actions_addopen_fn(file_actions, fd, path, oflag, mode);
    }
    char buf[PATH_MAX];
    return real_posix_spawn_file_actions_addopen_fn(
        file_actions, fd, remap_path_at(AT_FDCWD, path, buf, sizeof(buf)), oflag, mode);
}

int execv(const char *pathname, char *const argv[]) {
    return execve(pathname, argv, environ);
}

int execvpe(const char *file, char *const argv[], char *const envp[]) {
    if (!file || strchr(file, '/') != NULL || !hooks_ready() || is_proot_guest()) {
        return execve(file, argv, envp);
    }
    const char *path_env = lookup_env_in(envp, "PATH");
    if (!path_env) path_env = my_getenv("PATH");
    if (!path_env) path_env = "/bin:/system/bin";
    char copy[PATH_MAX * 2];
    size_t plen = strlen(path_env);
    if (plen >= sizeof(copy)) plen = sizeof(copy) - 1;
    memcpy(copy, path_env, plen);
    copy[plen] = '\0';
    int last_err = ENOENT;
    char *saveptr = NULL;
    for (char *dir = strtok_r(copy, ":", &saveptr); dir; dir = strtok_r(NULL, ":", &saveptr)) {
        char candidate[PATH_MAX];
        snprintf(candidate, sizeof(candidate), "%s/%s", dir[0] ? dir : ".", file);
        execve(candidate, argv, envp);
        if (errno != ENOENT && errno != ENOTDIR) last_err = errno;
    }
    errno = last_err;
    return -1;
}

int execvp(const char *file, char *const argv[]) {
    return execvpe(file, argv, environ);
}

static char **collect_varargs(const char *arg, va_list ap, char ***envp_out) {
    va_list ap2;
    va_copy(ap2, ap);
    size_t argc = 1;
    while (va_arg(ap2, char *) != NULL) argc++;
    va_end(ap2);

    char **argv = (char **)calloc(argc + 1, sizeof(char *));
    if (!argv) return NULL;
    argv[0] = (char *)arg;
    for (size_t i = 1; i < argc; i++) {
        argv[i] = va_arg(ap, char *);
    }
    argv[argc] = NULL;
    if (envp_out) {
        (void)va_arg(ap, char *);
        *envp_out = va_arg(ap, char **);
    }
    return argv;
}

int execl(const char *pathname, const char *arg, ...) {
    va_list ap;
    va_start(ap, arg);
    char **argv = collect_varargs(arg, ap, NULL);
    va_end(ap);
    if (!argv) { errno = ENOMEM; return -1; }
    int rc = execve(pathname, argv, environ);
    int saved = errno;
    free(argv);
    errno = saved;
    return rc;
}

int execlp(const char *file, const char *arg, ...) {
    va_list ap;
    va_start(ap, arg);
    char **argv = collect_varargs(arg, ap, NULL);
    va_end(ap);
    if (!argv) { errno = ENOMEM; return -1; }
    int rc = execvp(file, argv);
    int saved = errno;
    free(argv);
    errno = saved;
    return rc;
}

int execle(const char *pathname, const char *arg, ...) {
    va_list ap;
    va_start(ap, arg);
    char **envp = NULL;
    char **argv = collect_varargs(arg, ap, &envp);
    va_end(ap);
    if (!argv) { errno = ENOMEM; return -1; }
    int rc = execve(pathname, argv, envp ? envp : environ);
    int saved = errno;
    free(argv);
    errno = saved;
    return rc;
}

int open(const char *pathname, int flags, ...) {
    mode_t mode = 0;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_list ap; va_start(ap, flags); mode = (mode_t)va_arg(ap, int); va_end(ap);
    }
    if (!hooks_ready() || !real_open_fn) {
        return (int)syscall(__NR_openat, AT_FDCWD, pathname, flags, mode);
    }
    char buf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf));
    return (flags & (O_CREAT | O_TMPFILE)) ? real_open_fn(p, flags, mode) : real_open_fn(p, flags);
}

int open64(const char *pathname, int flags, ...) {
    mode_t mode = 0;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_list ap; va_start(ap, flags); mode = (mode_t)va_arg(ap, int); va_end(ap);
    }
    if (!hooks_ready() || !real_open64_fn) {
        return (int)syscall(__NR_openat, AT_FDCWD, pathname, flags | O_LARGEFILE, mode);
    }
    char buf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf));
    return (flags & (O_CREAT | O_TMPFILE)) ? real_open64_fn(p, flags, mode) : real_open64_fn(p, flags);
}

int __open_2(const char *pathname, int flags) {
    if (!hooks_ready() || !real_open2_fn) {
        return (int)syscall(__NR_openat, AT_FDCWD, pathname, flags, 0);
    }
    char buf[PATH_MAX];
    return real_open2_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), flags);
}

int openat(int dirfd, const char *pathname, int flags, ...) {
    mode_t mode = 0;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_list ap; va_start(ap, flags); mode = (mode_t)va_arg(ap, int); va_end(ap);
    }
    if (!hooks_ready() || !real_openat_fn) {
        return (int)syscall(__NR_openat, dirfd, pathname, flags, mode);
    }
    char buf[PATH_MAX];
    const char *p = remap_path_at(dirfd, pathname, buf, sizeof(buf));
    return (flags & (O_CREAT | O_TMPFILE)) ? real_openat_fn(dirfd, p, flags, mode) : real_openat_fn(dirfd, p, flags);
}

int openat64(int dirfd, const char *pathname, int flags, ...) {
    mode_t mode = 0;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_list ap; va_start(ap, flags); mode = (mode_t)va_arg(ap, int); va_end(ap);
    }
    if (!hooks_ready() || !real_openat64_fn) {
        return (int)syscall(__NR_openat, dirfd, pathname, flags | O_LARGEFILE, mode);
    }
    char buf[PATH_MAX];
    const char *p = remap_path_at(dirfd, pathname, buf, sizeof(buf));
    return (flags & (O_CREAT | O_TMPFILE)) ? real_openat64_fn(dirfd, p, flags, mode) : real_openat64_fn(dirfd, p, flags);
}

int __openat_2(int dirfd, const char *pathname, int flags) {
    if (!hooks_ready() || !real_openat2_fn) {
        return (int)syscall(__NR_openat, dirfd, pathname, flags, 0);
    }
    char buf[PATH_MAX];
    return real_openat2_fn(dirfd, remap_path_at(dirfd, pathname, buf, sizeof(buf)), flags);
}

int creat(const char *pathname, mode_t mode) {
    return open(pathname, O_CREAT | O_WRONLY | O_TRUNC, mode);
}

FILE *fopen(const char *pathname, const char *mode) {
    if (!real_fopen_fn) real_fopen_fn = (FILE *(*)(const char *, const char *))dlsym(RTLD_NEXT, "fopen");
    if (!real_fopen_fn) { errno = ENOSYS; return NULL; }
    char buf[PATH_MAX];
    return real_fopen_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), mode);
}

FILE *fopen64(const char *pathname, const char *mode) {
    if (!real_fopen64_fn) real_fopen64_fn = (FILE *(*)(const char *, const char *))dlsym(RTLD_NEXT, "fopen64");
    if (!real_fopen64_fn) return fopen(pathname, mode);
    char buf[PATH_MAX];
    return real_fopen64_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), mode);
}

FILE *freopen(const char *pathname, const char *mode, FILE *stream) {
    if (!real_freopen_fn) real_freopen_fn = (FILE *(*)(const char *, const char *, FILE *))dlsym(RTLD_NEXT, "freopen");
    if (!real_freopen_fn) { errno = ENOSYS; return NULL; }
    char buf[PATH_MAX];
    return real_freopen_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), mode, stream);
}

FILE *freopen64(const char *pathname, const char *mode, FILE *stream) {
    if (!real_freopen64_fn) real_freopen64_fn = (FILE *(*)(const char *, const char *, FILE *))dlsym(RTLD_NEXT, "freopen64");
    if (!real_freopen64_fn) return freopen(pathname, mode, stream);
    char buf[PATH_MAX];
    return real_freopen64_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), mode, stream);
}

int stat(const char *pathname, struct stat *statbuf) {
    if (!hooks_ready() || !real_stat_fn) {
        return (int)syscall(RAW_FSTATAT_SYSCALL, AT_FDCWD, pathname, statbuf, 0);
    }
    char buf[PATH_MAX];
    return real_stat_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), statbuf);
}

int stat64(const char *pathname, struct stat64 *statbuf) {
    if (!hooks_ready() || !real_stat64_fn) {
        return (int)syscall(RAW_FSTATAT_SYSCALL, AT_FDCWD, pathname, statbuf, 0);
    }
    char buf[PATH_MAX];
    return real_stat64_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), statbuf);
}

int lstat(const char *pathname, struct stat *statbuf) {
    if (!hooks_ready() || !real_lstat_fn) {
        return (int)syscall(RAW_FSTATAT_SYSCALL, AT_FDCWD, pathname, statbuf, AT_SYMLINK_NOFOLLOW);
    }
    char buf[PATH_MAX];
    return real_lstat_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), statbuf);
}

int lstat64(const char *pathname, struct stat64 *statbuf) {
    if (!hooks_ready() || !real_lstat64_fn) {
        return (int)syscall(RAW_FSTATAT_SYSCALL, AT_FDCWD, pathname, statbuf, AT_SYMLINK_NOFOLLOW);
    }
    char buf[PATH_MAX];
    return real_lstat64_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), statbuf);
}

int fstatat(int dirfd, const char *pathname, struct stat *statbuf, int flags) {
    if (!hooks_ready() || !real_fstatat_fn) {
        return (int)syscall(RAW_FSTATAT_SYSCALL, dirfd, pathname, statbuf, flags);
    }
    char buf[PATH_MAX];
    return real_fstatat_fn(dirfd, remap_path_at(dirfd, pathname, buf, sizeof(buf)), statbuf, flags);
}

int fstatat64(int dirfd, const char *pathname, struct stat64 *statbuf, int flags) {
    if (!hooks_ready() || !real_fstatat64_fn) {
        return (int)syscall(RAW_FSTATAT_SYSCALL, dirfd, pathname, statbuf, flags);
    }
    char buf[PATH_MAX];
    return real_fstatat64_fn(dirfd, remap_path_at(dirfd, pathname, buf, sizeof(buf)), statbuf, flags);
}

int access(const char *pathname, int mode) {
    if (!hooks_ready() || !real_access_fn) {
        return (int)syscall(__NR_faccessat, AT_FDCWD, pathname, mode, 0);
    }
    char buf[PATH_MAX];
    return real_access_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), mode);
}

int faccessat(int dirfd, const char *pathname, int mode, int flags) {
    if (!hooks_ready() || !real_faccessat_fn) {
        return (int)syscall(__NR_faccessat, dirfd, pathname, mode, flags);
    }
    char buf[PATH_MAX];
    return real_faccessat_fn(dirfd, remap_path_at(dirfd, pathname, buf, sizeof(buf)), mode, flags);
}

int faccessat2(int dirfd, const char *pathname, int mode, int flags) {
    if (!real_faccessat2_fn) {
        real_faccessat2_fn = (int (*)(int, const char *, int, int))dlsym(RTLD_NEXT, "faccessat2");
    }
    const char *p = pathname;
    char buf[PATH_MAX];
    if (hooks_ready() && !is_proot_guest()) {
        p = remap_path_at(dirfd, pathname, buf, sizeof(buf));
    }
    if (real_faccessat2_fn) return real_faccessat2_fn(dirfd, p, mode, flags);
#ifdef __NR_faccessat2
    int rc = (int)syscall(__NR_faccessat2, dirfd, p, mode, flags);
    if (rc == -1 && errno == ENOSYS) {
        return faccessat(dirfd, p, mode, flags);
    }
    return rc;
#else
    return faccessat(dirfd, p, mode, flags);
#endif
}

int statx(int dirfd, const char *pathname, int flags, unsigned int mask, struct statx *statxbuf) {
    if (!real_statx_fn) {
        real_statx_fn = (int (*)(int, const char *, int, unsigned int, struct statx *))dlsym(RTLD_NEXT, "statx");
    }
    const char *p = pathname;
    char buf[PATH_MAX];
    if (hooks_ready() && !is_proot_guest() && pathname) {
        p = remap_path_at(dirfd, pathname, buf, sizeof(buf));
    }
    if (real_statx_fn) return real_statx_fn(dirfd, p, flags, mask, statxbuf);
#ifdef __NR_statx
    return (int)syscall(__NR_statx, dirfd, p, flags, mask, statxbuf);
#else
    errno = ENOSYS;
    return -1;
#endif
}

int mkdir(const char *pathname, mode_t mode) {
    if (!hooks_ready() || !real_mkdir_fn) return (int)syscall(__NR_mkdirat, AT_FDCWD, pathname, mode);
    char buf[PATH_MAX];
    return real_mkdir_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)), mode);
}

int mkdirat(int dirfd, const char *pathname, mode_t mode) {
    if (!hooks_ready() || !real_mkdirat_fn) return (int)syscall(__NR_mkdirat, dirfd, pathname, mode);
    char buf[PATH_MAX];
    return real_mkdirat_fn(dirfd, remap_path_at(dirfd, pathname, buf, sizeof(buf)), mode);
}

int rmdir(const char *pathname) {
    if (!hooks_ready() || !real_rmdir_fn) return (int)syscall(__NR_unlinkat, AT_FDCWD, pathname, AT_REMOVEDIR);
    char buf[PATH_MAX];
    return real_rmdir_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)));
}

int unlink(const char *pathname) {
    if (!hooks_ready() || !real_unlink_fn) return (int)syscall(__NR_unlinkat, AT_FDCWD, pathname, 0);
    char buf[PATH_MAX];
    return real_unlink_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)));
}

int unlinkat(int dirfd, const char *pathname, int flags) {
    if (!hooks_ready() || !real_unlinkat_fn) return (int)syscall(__NR_unlinkat, dirfd, pathname, flags);
    char buf[PATH_MAX];
    return real_unlinkat_fn(dirfd, remap_path_at(dirfd, pathname, buf, sizeof(buf)), flags);
}

int remove(const char *pathname) {
    if (!hooks_ready() || !real_remove_fn) {
        if (!real_remove_fn) real_remove_fn = (int (*)(const char *))dlsym(RTLD_NEXT, "remove");
        if (!real_remove_fn) { errno = ENOSYS; return -1; }
    }
    char buf[PATH_MAX];
    return real_remove_fn(remap_path_at(AT_FDCWD, pathname, buf, sizeof(buf)));
}

int rename(const char *oldpath, const char *newpath) {
    if (!hooks_ready() || !real_rename_fn) { errno = ENOSYS; return -1; }
    char buf1[PATH_MAX], buf2[PATH_MAX];
    return real_rename_fn(remap_path_at(AT_FDCWD, oldpath, buf1, sizeof(buf1)), remap_path_at(AT_FDCWD, newpath, buf2, sizeof(buf2)));
}

int renameat(int olddirfd, const char *oldpath, int newdirfd, const char *newpath) {
    if (!hooks_ready() || !real_renameat_fn) { errno = ENOSYS; return -1; }
    char buf1[PATH_MAX], buf2[PATH_MAX];
    return real_renameat_fn(olddirfd, remap_path_at(olddirfd, oldpath, buf1, sizeof(buf1)), newdirfd, remap_path_at(newdirfd, newpath, buf2, sizeof(buf2)));
}

int renameat2(int olddirfd, const char *oldpath, int newdirfd, const char *newpath, unsigned int flags) {
    if (!real_renameat2_fn) real_renameat2_fn = (int (*)(int, const char *, int, const char *, unsigned int))dlsym(RTLD_NEXT, "renameat2");
    char buf1[PATH_MAX], buf2[PATH_MAX];
    const char *op = remap_path_at(olddirfd, oldpath, buf1, sizeof(buf1));
    const char *np = remap_path_at(newdirfd, newpath, buf2, sizeof(buf2));
    if (!real_renameat2_fn) {
        return (int)syscall(__NR_renameat2, olddirfd, op, newdirfd, np, flags);
    }
    return real_renameat2_fn(olddirfd, op, newdirfd, np, flags);
}

int symlink(const char *target, const char *linkpath) {
    if (!hooks_ready() || !real_symlink_fn) return (int)syscall(__NR_symlinkat, target, AT_FDCWD, linkpath);
    char buf1[PATH_MAX], buf2[PATH_MAX];
    return real_symlink_fn(remap_path(target, buf1, sizeof(buf1)), remap_path_at(AT_FDCWD, linkpath, buf2, sizeof(buf2)));
}

int symlinkat(const char *target, int newdirfd, const char *linkpath) {
    if (!hooks_ready() || !real_symlinkat_fn) return (int)syscall(__NR_symlinkat, target, newdirfd, linkpath);
    char buf1[PATH_MAX], buf2[PATH_MAX];
    return real_symlinkat_fn(remap_path(target, buf1, sizeof(buf1)), newdirfd, remap_path_at(newdirfd, linkpath, buf2, sizeof(buf2)));
}

int link(const char *oldpath, const char *newpath) {
    if (!hooks_ready() || !real_link_fn) { errno = ENOSYS; return -1; }
    char buf1[PATH_MAX], buf2[PATH_MAX];
    return real_link_fn(remap_path_at(AT_FDCWD, oldpath, buf1, sizeof(buf1)), remap_path_at(AT_FDCWD, newpath, buf2, sizeof(buf2)));
}

int linkat(int olddirfd, const char *oldpath, int newdirfd, const char *newpath, int flags) {
    if (!hooks_ready() || !real_linkat_fn) return (int)syscall(__NR_linkat, olddirfd, oldpath, newdirfd, newpath, flags);
    char buf1[PATH_MAX], buf2[PATH_MAX];
    return real_linkat_fn(olddirfd, remap_path_at(olddirfd, oldpath, buf1, sizeof(buf1)), newdirfd, remap_path_at(newdirfd, newpath, buf2, sizeof(buf2)), flags);
}

ssize_t readlink(const char *pathname, char *buf, size_t bufsiz) {
    if (!hooks_ready() || !real_readlink_fn) {
        return syscall(__NR_readlinkat, AT_FDCWD, pathname, buf, bufsiz);
    }
    char pbuf[PATH_MAX];
    return real_readlink_fn(remap_path_at(AT_FDCWD, pathname, pbuf, sizeof(pbuf)), buf, bufsiz);
}

ssize_t __readlink_chk(const char *pathname, char *buf, size_t len, size_t buflen) {
    if (!hooks_ready() || !real_readlink_chk_fn) {
        return readlink(pathname, buf, len);
    }
    char pbuf[PATH_MAX];
    return real_readlink_chk_fn(remap_path_at(AT_FDCWD, pathname, pbuf, sizeof(pbuf)), buf, len, buflen);
}

ssize_t readlinkat(int dirfd, const char *pathname, char *buf, size_t bufsiz) {
    if (!hooks_ready() || !real_readlinkat_fn) {
        return syscall(__NR_readlinkat, dirfd, pathname, buf, bufsiz);
    }
    char pbuf[PATH_MAX];
    return real_readlinkat_fn(dirfd, remap_path_at(dirfd, pathname, pbuf, sizeof(pbuf)), buf, bufsiz);
}

ssize_t __readlinkat_chk(int dirfd, const char *pathname, char *buf, size_t len, size_t buflen) {
    if (!hooks_ready() || !real_readlinkat_chk_fn) {
        return readlinkat(dirfd, pathname, buf, len);
    }
    char pbuf[PATH_MAX];
    return real_readlinkat_chk_fn(dirfd, remap_path_at(dirfd, pathname, pbuf, sizeof(pbuf)), buf, len, buflen);
}

char *realpath(const char *path, char *resolved_path) {
    if (!real_realpath_fn) real_realpath_fn = (char *(*)(const char *, char *))dlsym(RTLD_NEXT, "realpath");
    if (!real_realpath_fn) { errno = ENOSYS; return NULL; }
    char pbuf[PATH_MAX];
    return real_realpath_fn(remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf)), resolved_path);
}

int chdir(const char *path) {
    if (!hooks_ready() || !real_chdir_fn) return (int)syscall(__NR_chdir, path);
    char pbuf[PATH_MAX];
    return real_chdir_fn(remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf)));
}

DIR *opendir(const char *name) {
    if (!real_opendir_fn) real_opendir_fn = (DIR *(*)(const char *))dlsym(RTLD_NEXT, "opendir");
    if (!real_opendir_fn) { errno = ENOSYS; return NULL; }
    char pbuf[PATH_MAX];
    return real_opendir_fn(remap_path_at(AT_FDCWD, name, pbuf, sizeof(pbuf)));
}

int scandir(
    const char *dirp,
    struct dirent ***namelist,
    int (*filter)(const struct dirent *),
    int (*compar)(const struct dirent **, const struct dirent **)
) {
    if (!real_scandir_fn) real_scandir_fn = (int (*)(const char *, struct dirent ***, int (*)(const struct dirent *), int (*)(const struct dirent **, const struct dirent **)))dlsym(RTLD_NEXT, "scandir");
    if (!real_scandir_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_scandir_fn(remap_path_at(AT_FDCWD, dirp, pbuf, sizeof(pbuf)), namelist, filter, compar);
}

int scandir64(
    const char *dirp,
    struct dirent64 ***namelist,
    int (*filter)(const struct dirent64 *),
    int (*compar)(const struct dirent64 **, const struct dirent64 **)
) {
    if (!real_scandir64_fn) real_scandir64_fn = (int (*)(const char *, struct dirent64 ***, int (*)(const struct dirent64 *), int (*)(const struct dirent64 **, const struct dirent64 **)))dlsym(RTLD_NEXT, "scandir64");
    if (!real_scandir64_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_scandir64_fn(remap_path_at(AT_FDCWD, dirp, pbuf, sizeof(pbuf)), namelist, filter, compar);
}

int scandirat(
    int dirfd,
    const char *dirp,
    struct dirent ***namelist,
    int (*filter)(const struct dirent *),
    int (*compar)(const struct dirent **, const struct dirent **)
) {
    if (!real_scandirat_fn) real_scandirat_fn = (int (*)(int, const char *, struct dirent ***, int (*)(const struct dirent *), int (*)(const struct dirent **, const struct dirent **)))dlsym(RTLD_NEXT, "scandirat");
    if (!real_scandirat_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_scandirat_fn(dirfd, remap_path_at(dirfd, dirp, pbuf, sizeof(pbuf)), namelist, filter, compar);
}

int scandirat64(
    int dirfd,
    const char *dirp,
    struct dirent64 ***namelist,
    int (*filter)(const struct dirent64 *),
    int (*compar)(const struct dirent64 **, const struct dirent64 **)
) {
    if (!real_scandirat64_fn) real_scandirat64_fn = (int (*)(int, const char *, struct dirent64 ***, int (*)(const struct dirent64 *), int (*)(const struct dirent64 **, const struct dirent64 **)))dlsym(RTLD_NEXT, "scandirat64");
    if (!real_scandirat64_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_scandirat64_fn(dirfd, remap_path_at(dirfd, dirp, pbuf, sizeof(pbuf)), namelist, filter, compar);
}

int glob(const char *pattern, int flags, int (*errfunc)(const char *, int), glob_t *pglob) {
    if (!real_glob_fn) real_glob_fn = (int (*)(const char *, int, int (*)(const char *, int), glob_t *))dlsym(RTLD_NEXT, "glob");
    if (!real_glob_fn) { errno = ENOSYS; return GLOB_ABORTED; }
    char pbuf[PATH_MAX];
    return real_glob_fn(remap_path_at(AT_FDCWD, pattern, pbuf, sizeof(pbuf)), flags, errfunc, pglob);
}

FTS *fts_open(char *const *path_argv, int options, int (*compar)(const FTSENT **, const FTSENT **)) {
    if (!real_fts_open_fn) real_fts_open_fn = (FTS *(*)(char *const *, int, int (*)(const FTSENT **, const FTSENT **)))dlsym(RTLD_NEXT, "fts_open");
    if (!real_fts_open_fn) { errno = ENOSYS; return NULL; }
    if (!path_argv || !hooks_ready() || is_proot_guest()) {
        return real_fts_open_fn(path_argv, options, compar);
    }

    size_t count = 0;
    while (path_argv[count] && count < 64) count++;
    if (path_argv[count] != NULL) {
        return real_fts_open_fn(path_argv, options, compar);
    }

    char *remapped[65];
    char *allocs[64];
    size_t n_allocs = 0;
    bool changed = false;
    for (size_t i = 0; i < count; i++) {
        char pbuf[PATH_MAX];
        const char *m = remap_path_at(AT_FDCWD, path_argv[i], pbuf, sizeof(pbuf));
        if (m != path_argv[i]) {
            changed = true;
            char *dup = strdup(m);
            if (dup) {
                allocs[n_allocs++] = dup;
                remapped[i] = dup;
            } else {
                remapped[i] = path_argv[i];
            }
        } else {
            remapped[i] = path_argv[i];
        }
    }
    remapped[count] = NULL;

    FTS *res = real_fts_open_fn(changed ? remapped : path_argv, options, compar);
    int saved = errno;
    for (size_t i = 0; i < n_allocs; i++) free(allocs[i]);
    errno = saved;
    return res;
}

int chroot(const char *path) {
    if (!real_chroot_fn) real_chroot_fn = (int (*)(const char *))dlsym(RTLD_NEXT, "chroot");
    if (!real_chroot_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_chroot_fn(remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf)));
}

int chmod(const char *pathname, mode_t mode) {
    if (!hooks_ready() || !real_chmod_fn) return (int)syscall(__NR_fchmodat, AT_FDCWD, pathname, mode, 0);
    char pbuf[PATH_MAX];
    return real_chmod_fn(remap_path_at(AT_FDCWD, pathname, pbuf, sizeof(pbuf)), mode);
}

int fchmodat(int dirfd, const char *pathname, mode_t mode, int flags) {
    if (!hooks_ready() || !real_fchmodat_fn) return (int)syscall(__NR_fchmodat, dirfd, pathname, mode, flags);
    char pbuf[PATH_MAX];
    return real_fchmodat_fn(dirfd, remap_path_at(dirfd, pathname, pbuf, sizeof(pbuf)), mode, flags);
}

int chown(const char *pathname, uid_t owner, gid_t group) {
    if (!hooks_ready() || !real_chown_fn) return (int)syscall(__NR_fchownat, AT_FDCWD, pathname, owner, group, 0);
    char pbuf[PATH_MAX];
    return real_chown_fn(remap_path_at(AT_FDCWD, pathname, pbuf, sizeof(pbuf)), owner, group);
}

int lchown(const char *pathname, uid_t owner, gid_t group) {
    if (!hooks_ready() || !real_lchown_fn) return (int)syscall(__NR_fchownat, AT_FDCWD, pathname, owner, group, AT_SYMLINK_NOFOLLOW);
    char pbuf[PATH_MAX];
    return real_lchown_fn(remap_path_at(AT_FDCWD, pathname, pbuf, sizeof(pbuf)), owner, group);
}

int fchownat(int dirfd, const char *pathname, uid_t owner, gid_t group, int flags) {
    if (!hooks_ready() || !real_fchownat_fn) return (int)syscall(__NR_fchownat, dirfd, pathname, owner, group, flags);
    char pbuf[PATH_MAX];
    return real_fchownat_fn(dirfd, remap_path_at(dirfd, pathname, pbuf, sizeof(pbuf)), owner, group, flags);
}

int utime(const char *filename, const struct utimbuf *times) {
    if (!real_utime_fn) real_utime_fn = (int (*)(const char *, const struct utimbuf *))dlsym(RTLD_NEXT, "utime");
    if (!real_utime_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_utime_fn(remap_path_at(AT_FDCWD, filename, pbuf, sizeof(pbuf)), times);
}

int utimes(const char *filename, const struct timeval times[2]) {
    if (!real_utimes_fn) real_utimes_fn = (int (*)(const char *, const struct timeval[2]))dlsym(RTLD_NEXT, "utimes");
    if (!real_utimes_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_utimes_fn(remap_path_at(AT_FDCWD, filename, pbuf, sizeof(pbuf)), times);
}

int futimesat(int dirfd, const char *pathname, const struct timeval times[2]) {
    if (!real_futimesat_fn) real_futimesat_fn = (int (*)(int, const char *, const struct timeval[2]))dlsym(RTLD_NEXT, "futimesat");
    if (!real_futimesat_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_futimesat_fn(dirfd, remap_path_at(dirfd, pathname, pbuf, sizeof(pbuf)), times);
}

int utimensat(int dirfd, const char *pathname, const struct timespec times[2], int flags) {
    if (!hooks_ready() || !real_utimensat_fn) return (int)syscall(__NR_utimensat, dirfd, pathname, times, flags);
    char pbuf[PATH_MAX];
    return real_utimensat_fn(dirfd, remap_path_at(dirfd, pathname, pbuf, sizeof(pbuf)), times, flags);
}

int truncate(const char *path, off_t length) {
    if (!hooks_ready() || !real_truncate_fn) return (int)syscall(__NR_truncate, path, length);
    char pbuf[PATH_MAX];
    return real_truncate_fn(remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf)), length);
}

int truncate64(const char *path, off64_t length) {
    if (!real_truncate64_fn) real_truncate64_fn = (int (*)(const char *, off64_t))dlsym(RTLD_NEXT, "truncate64");
    if (!real_truncate64_fn) return truncate(path, (off_t)length);
    char pbuf[PATH_MAX];
    return real_truncate64_fn(remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf)), length);
}

int statfs(const char *path, struct statfs *buf) {
    if (!hooks_ready() || !real_statfs_fn) return (int)syscall(__NR_statfs, path, buf);
    char pbuf[PATH_MAX];
    return real_statfs_fn(remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf)), buf);
}

int statfs64(const char *path, struct statfs64 *buf) {
    if (!real_statfs64_fn) real_statfs64_fn = (int (*)(const char *, struct statfs64 *))dlsym(RTLD_NEXT, "statfs64");
    if (!real_statfs64_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_statfs64_fn(remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf)), buf);
}

int statvfs(const char *path, struct statvfs *buf) {
    if (!real_statvfs_fn) real_statvfs_fn = (int (*)(const char *, struct statvfs *))dlsym(RTLD_NEXT, "statvfs");
    if (!real_statvfs_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_statvfs_fn(remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf)), buf);
}

int statvfs64(const char *path, struct statvfs64 *buf) {
    if (!real_statvfs64_fn) real_statvfs64_fn = (int (*)(const char *, struct statvfs64 *))dlsym(RTLD_NEXT, "statvfs64");
    if (!real_statvfs64_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_statvfs64_fn(remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf)), buf);
}

static void sync_template_suffix(char *orig, const char *remapped, int suffixlen) {
    if (!orig || !remapped || remapped == orig) return;
    size_t olen = strlen(orig);
    size_t rlen = strlen(remapped);
    size_t need = 6u + (suffixlen > 0 ? (size_t)suffixlen : 0u);
    if (olen >= need && rlen >= need) {
        memcpy(orig + olen - need, remapped + rlen - need, need);
    }
}

int mkstemp(char *template_str) {
    if (!real_mkstemp_fn) real_mkstemp_fn = (int (*)(char *))dlsym(RTLD_NEXT, "mkstemp");
    if (!real_mkstemp_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    const char *mapped = remap_path_at(AT_FDCWD, template_str, pbuf, sizeof(pbuf));
    if (mapped == template_str) return real_mkstemp_fn(template_str);
    int fd = real_mkstemp_fn(pbuf);
    if (fd >= 0) sync_template_suffix(template_str, pbuf, 0);
    return fd;
}

int mkstemp64(char *template_str) {
    if (!real_mkstemp64_fn) real_mkstemp64_fn = (int (*)(char *))dlsym(RTLD_NEXT, "mkstemp64");
    if (!real_mkstemp64_fn) return mkstemp(template_str);
    char pbuf[PATH_MAX];
    const char *mapped = remap_path_at(AT_FDCWD, template_str, pbuf, sizeof(pbuf));
    if (mapped == template_str) return real_mkstemp64_fn(template_str);
    int fd = real_mkstemp64_fn(pbuf);
    if (fd >= 0) sync_template_suffix(template_str, pbuf, 0);
    return fd;
}

int mkostemp(char *template_str, int flags) {
    if (!real_mkostemp_fn) real_mkostemp_fn = (int (*)(char *, int))dlsym(RTLD_NEXT, "mkostemp");
    if (!real_mkostemp_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    const char *mapped = remap_path_at(AT_FDCWD, template_str, pbuf, sizeof(pbuf));
    if (mapped == template_str) return real_mkostemp_fn(template_str, flags);
    int fd = real_mkostemp_fn(pbuf, flags);
    if (fd >= 0) sync_template_suffix(template_str, pbuf, 0);
    return fd;
}

int mkostemp64(char *template_str, int flags) {
    if (!real_mkostemp64_fn) real_mkostemp64_fn = (int (*)(char *, int))dlsym(RTLD_NEXT, "mkostemp64");
    if (!real_mkostemp64_fn) return mkostemp(template_str, flags);
    char pbuf[PATH_MAX];
    const char *mapped = remap_path_at(AT_FDCWD, template_str, pbuf, sizeof(pbuf));
    if (mapped == template_str) return real_mkostemp64_fn(template_str, flags);
    int fd = real_mkostemp64_fn(pbuf, flags);
    if (fd >= 0) sync_template_suffix(template_str, pbuf, 0);
    return fd;
}

int mkstemps(char *template_str, int suffixlen) {
    if (!real_mkstemps_fn) real_mkstemps_fn = (int (*)(char *, int))dlsym(RTLD_NEXT, "mkstemps");
    if (!real_mkstemps_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    const char *mapped = remap_path_at(AT_FDCWD, template_str, pbuf, sizeof(pbuf));
    if (mapped == template_str) return real_mkstemps_fn(template_str, suffixlen);
    int fd = real_mkstemps_fn(pbuf, suffixlen);
    if (fd >= 0) sync_template_suffix(template_str, pbuf, suffixlen);
    return fd;
}

char *mkdtemp(char *template_str) {
    if (!real_mkdtemp_fn) real_mkdtemp_fn = (char *(*)(char *))dlsym(RTLD_NEXT, "mkdtemp");
    if (!real_mkdtemp_fn) { errno = ENOSYS; return NULL; }
    char pbuf[PATH_MAX];
    const char *mapped = remap_path_at(AT_FDCWD, template_str, pbuf, sizeof(pbuf));
    if (mapped == template_str) return real_mkdtemp_fn(template_str);
    char *res = real_mkdtemp_fn(pbuf);
    if (res) {
        sync_template_suffix(template_str, pbuf, 0);
        return template_str;
    }
    return NULL;
}

char *mktemp(char *template_str) {
    if (!real_mktemp_fn) real_mktemp_fn = (char *(*)(char *))dlsym(RTLD_NEXT, "mktemp");
    if (!real_mktemp_fn) { errno = ENOSYS; return NULL; }
    char pbuf[PATH_MAX];
    const char *mapped = remap_path_at(AT_FDCWD, template_str, pbuf, sizeof(pbuf));
    if (mapped == template_str) return real_mktemp_fn(template_str);
    char *res = real_mktemp_fn(pbuf);
    if (res && pbuf[0] != '\0') {
        sync_template_suffix(template_str, pbuf, 0);
        return template_str;
    }
    if (res && pbuf[0] == '\0' && template_str) template_str[0] = '\0';
    return res ? template_str : NULL;
}

int mkfifo(const char *pathname, mode_t mode) {
    if (!real_mkfifo_fn) real_mkfifo_fn = (int (*)(const char *, mode_t))dlsym(RTLD_NEXT, "mkfifo");
    if (!real_mkfifo_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_mkfifo_fn(remap_path_at(AT_FDCWD, pathname, pbuf, sizeof(pbuf)), mode);
}

int mkfifoat(int dirfd, const char *pathname, mode_t mode) {
    if (!real_mkfifoat_fn) real_mkfifoat_fn = (int (*)(int, const char *, mode_t))dlsym(RTLD_NEXT, "mkfifoat");
    if (!real_mkfifoat_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_mkfifoat_fn(dirfd, remap_path_at(dirfd, pathname, pbuf, sizeof(pbuf)), mode);
}

int mknod(const char *pathname, mode_t mode, dev_t dev) {
    if (!real_mknod_fn) real_mknod_fn = (int (*)(const char *, mode_t, dev_t))dlsym(RTLD_NEXT, "mknod");
    char pbuf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, pathname, pbuf, sizeof(pbuf));
    if (!real_mknod_fn) return (int)syscall(__NR_mknodat, AT_FDCWD, p, mode, dev);
    return real_mknod_fn(p, mode, dev);
}

int mknodat(int dirfd, const char *pathname, mode_t mode, dev_t dev) {
    if (!real_mknodat_fn) real_mknodat_fn = (int (*)(int, const char *, mode_t, dev_t))dlsym(RTLD_NEXT, "mknodat");
    char pbuf[PATH_MAX];
    const char *p = remap_path_at(dirfd, pathname, pbuf, sizeof(pbuf));
    if (!real_mknodat_fn) return (int)syscall(__NR_mknodat, dirfd, p, mode, dev);
    return real_mknodat_fn(dirfd, p, mode, dev);
}

long pathconf(const char *path, int name) {
    if (!real_pathconf_fn) real_pathconf_fn = (long (*)(const char *, int))dlsym(RTLD_NEXT, "pathconf");
    if (!real_pathconf_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_pathconf_fn(remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf)), name);
}

int ftw(const char *dirpath, int (*fn)(const char *fpath, const struct stat *sb, int typeflag), int nopenfd) {
    if (!real_ftw_fn) real_ftw_fn = (int (*)(const char *, int (*)(const char *, const struct stat *, int), int))dlsym(RTLD_NEXT, "ftw");
    if (!real_ftw_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_ftw_fn(remap_path_at(AT_FDCWD, dirpath, pbuf, sizeof(pbuf)), fn, nopenfd);
}

int nftw(const char *dirpath, int (*fn)(const char *fpath, const struct stat *sb, int typeflag, struct FTW *ftwbuf), int nopenfd, int flags) {
    if (!real_nftw_fn) real_nftw_fn = (int (*)(const char *, int (*)(const char *, const struct stat *, int, struct FTW *), int, int))dlsym(RTLD_NEXT, "nftw");
    if (!real_nftw_fn) { errno = ENOSYS; return -1; }
    char pbuf[PATH_MAX];
    return real_nftw_fn(remap_path_at(AT_FDCWD, dirpath, pbuf, sizeof(pbuf)), fn, nopenfd, flags);
}

ssize_t getxattr(const char *path, const char *name, void *value, size_t size) {
    if (!real_getxattr_fn) real_getxattr_fn = (ssize_t (*)(const char *, const char *, void *, size_t))dlsym(RTLD_NEXT, "getxattr");
    char pbuf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf));
    if (!real_getxattr_fn) return syscall(__NR_getxattr, p, name, value, size);
    return real_getxattr_fn(p, name, value, size);
}

ssize_t lgetxattr(const char *path, const char *name, void *value, size_t size) {
    if (!real_lgetxattr_fn) real_lgetxattr_fn = (ssize_t (*)(const char *, const char *, void *, size_t))dlsym(RTLD_NEXT, "lgetxattr");
    char pbuf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf));
    if (!real_lgetxattr_fn) return syscall(__NR_lgetxattr, p, name, value, size);
    return real_lgetxattr_fn(p, name, value, size);
}

int setxattr(const char *path, const char *name, const void *value, size_t size, int flags) {
    if (!real_setxattr_fn) real_setxattr_fn = (int (*)(const char *, const char *, const void *, size_t, int))dlsym(RTLD_NEXT, "setxattr");
    char pbuf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf));
    if (!real_setxattr_fn) return (int)syscall(__NR_setxattr, p, name, value, size, flags);
    return real_setxattr_fn(p, name, value, size, flags);
}

int lsetxattr(const char *path, const char *name, const void *value, size_t size, int flags) {
    if (!real_lsetxattr_fn) real_lsetxattr_fn = (int (*)(const char *, const char *, const void *, size_t, int))dlsym(RTLD_NEXT, "lsetxattr");
    char pbuf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf));
    if (!real_lsetxattr_fn) return (int)syscall(__NR_lsetxattr, p, name, value, size, flags);
    return real_lsetxattr_fn(p, name, value, size, flags);
}

ssize_t listxattr(const char *path, char *list, size_t size) {
    if (!real_listxattr_fn) real_listxattr_fn = (ssize_t (*)(const char *, char *, size_t))dlsym(RTLD_NEXT, "listxattr");
    char pbuf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf));
    if (!real_listxattr_fn) return syscall(__NR_listxattr, p, list, size);
    return real_listxattr_fn(p, list, size);
}

ssize_t llistxattr(const char *path, char *list, size_t size) {
    if (!real_llistxattr_fn) real_llistxattr_fn = (ssize_t (*)(const char *, char *, size_t))dlsym(RTLD_NEXT, "llistxattr");
    char pbuf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf));
    if (!real_llistxattr_fn) return syscall(__NR_llistxattr, p, list, size);
    return real_llistxattr_fn(p, list, size);
}

int removexattr(const char *path, const char *name) {
    if (!real_removexattr_fn) real_removexattr_fn = (int (*)(const char *, const char *))dlsym(RTLD_NEXT, "removexattr");
    char pbuf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf));
    if (!real_removexattr_fn) return (int)syscall(__NR_removexattr, p, name);
    return real_removexattr_fn(p, name);
}

int lremovexattr(const char *path, const char *name) {
    if (!real_lremovexattr_fn) real_lremovexattr_fn = (int (*)(const char *, const char *))dlsym(RTLD_NEXT, "lremovexattr");
    char pbuf[PATH_MAX];
    const char *p = remap_path_at(AT_FDCWD, path, pbuf, sizeof(pbuf));
    if (!real_lremovexattr_fn) return (int)syscall(__NR_lremovexattr, p, name);
    return real_lremovexattr_fn(p, name);
}

static const struct sockaddr *maybe_remap_unix_sockaddr(
    const struct sockaddr *addr,
    socklen_t addrlen,
    struct sockaddr_un *out_un,
    socklen_t *out_len
) {
    if (!addr || addr->sa_family != AF_UNIX || !hooks_ready() || is_proot_guest()) {
        return addr;
    }
    const size_t path_off = offsetof(struct sockaddr_un, sun_path);
    if ((size_t)addrlen <= path_off) return addr;

    const struct sockaddr_un *un = (const struct sockaddr_un *)addr;
    if (un->sun_path[0] == '\0') return addr;

    size_t max_in = (size_t)addrlen - path_off;
    if (max_in > sizeof(un->sun_path)) max_in = sizeof(un->sun_path);
    size_t plen = strnlen(un->sun_path, max_in);
    if (plen == 0 || plen >= sizeof(out_un->sun_path)) return addr;

    char orig[PATH_MAX];
    if (plen >= sizeof(orig)) return addr;
    memcpy(orig, un->sun_path, plen);
    orig[plen] = '\0';

    char mbuf[PATH_MAX];
    const char *mapped = remap_path_at(AT_FDCWD, orig, mbuf, sizeof(mbuf));
    if (mapped == orig) return addr;

    size_t mlen = strlen(mapped);
    if (mlen == 0 || mlen >= sizeof(out_un->sun_path)) return addr;

    memset(out_un, 0, sizeof(*out_un));
    out_un->sun_family = AF_UNIX;
    memcpy(out_un->sun_path, mapped, mlen + 1);
    *out_len = (socklen_t)(path_off + mlen + 1);
    return (const struct sockaddr *)out_un;
}

int connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen) {
    if (!real_connect_fn) {
        real_connect_fn = (int (*)(int, const struct sockaddr *, socklen_t))dlsym(RTLD_NEXT, "connect");
    }
    struct sockaddr_un remapped_un;
    socklen_t remapped_len = addrlen;
    const struct sockaddr *use_addr = maybe_remap_unix_sockaddr(addr, addrlen, &remapped_un, &remapped_len);
    if (real_connect_fn) return real_connect_fn(sockfd, use_addr, remapped_len);
#ifdef __NR_connect
    return (int)syscall(__NR_connect, sockfd, use_addr, remapped_len);
#else
    errno = ENOSYS;
    return -1;
#endif
}

int bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen) {
    if (!real_bind_fn) {
        real_bind_fn = (int (*)(int, const struct sockaddr *, socklen_t))dlsym(RTLD_NEXT, "bind");
    }
    struct sockaddr_un remapped_un;
    socklen_t remapped_len = addrlen;
    const struct sockaddr *use_addr = maybe_remap_unix_sockaddr(addr, addrlen, &remapped_un, &remapped_len);
    if (real_bind_fn) return real_bind_fn(sockfd, use_addr, remapped_len);
#ifdef __NR_bind
    return (int)syscall(__NR_bind, sockfd, use_addr, remapped_len);
#else
    errno = ENOSYS;
    return -1;
#endif
}

void *dlopen(const char *filename, int flags) {
    void *(*real_fn)(const char *, int) = real_dlopen_fn;
    if (!real_fn) {
        real_fn = (void *(*)(const char *, int))dlsym(RTLD_NEXT, "dlopen");
        real_dlopen_fn = real_fn;
    }
    if (!real_fn) return NULL;
    if (!hooks_ready() || is_proot_guest() || !is_old_prefix_path(filename)) {
        // Tail-call preserves the original caller's return address so Bionic attributes DT_RUNPATH/namespace properly.
        __attribute__((musttail)) return real_fn(filename, flags);
    }
    char pbuf[PATH_MAX];
    const char *mapped = remap_path(filename, pbuf, sizeof(pbuf));
    return real_fn(mapped, flags);
}

void *android_dlopen_ext(const char *filename, int flags, const android_dlextinfo *extinfo) {
    void *(*real_fn)(const char *, int, const android_dlextinfo *) = real_android_dlopen_ext_fn;
    if (!real_fn) {
        real_fn = (void *(*)(const char *, int, const android_dlextinfo *))dlsym(RTLD_NEXT, "android_dlopen_ext");
        real_android_dlopen_ext_fn = real_fn;
    }
    if (!real_fn) return NULL;
    if (!hooks_ready() || is_proot_guest() || !is_old_prefix_path(filename)) {
        __attribute__((musttail)) return real_fn(filename, flags, extinfo);
    }
    char pbuf[PATH_MAX];
    const char *mapped = remap_path(filename, pbuf, sizeof(pbuf));
    return real_fn(mapped, flags, extinfo);
}
