// ============================================================================
// Astro Universal App Installer (uapp / universal-app-installer)
// macOS-Style Drag & Drop Universal Linux Package Installer & Uninstaller
// Native C installer using GTK4 and Libadwaita
//
// Supported package formats (host compatibility varies):
//   1. .rpm                  (Fedora, RHEL, openSUSE, CentOS)
//   2. .deb                  (Ubuntu, Debian, Linux Mint, Pop!_OS)
//   3. .AppImage / .appimage (Universal Linux AppImage Type 2)
//   4. .pkg.tar.zst / .xz    (Arch Linux, Manjaro, EndeavourOS, CachyOS)
//   5. .apk                  (Alpine Linux / Chimera Linux packages)
//   6. .flatpak              (Single-file Flatpak bundles)
//   7. .tar.gz / .tgz / .tar.xz / .tar.bz2 / .tar.zst / .zip (Portable tarballs)
// ============================================================================

#define _GNU_SOURCE
#include <adwaita.h>
#include <gio/gio.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <ctype.h>
#include <errno.h>
#include <elf.h>
#include <sys/utsname.h>
#include <fcntl.h>
#include <sys/file.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

// ----------------------------------------------------------------------------
// Package Format Enum & Metadata Structures
// ----------------------------------------------------------------------------

typedef enum {
    PKG_FMT_UNKNOWN = 0,
    PKG_FMT_RPM,
    PKG_FMT_DEB,
    PKG_FMT_APPIMAGE,
    PKG_FMT_ARCH,
    PKG_FMT_ALPINE,
    PKG_FMT_FLATPAK,
    PKG_FMT_ARCHIVE
} PackageFormat;

typedef struct {
    char *app_id;
    char *name;
    char *version;
    char *format_badge;
    char *summary;
    char *icon_path;
    char *exec_path;
    char *desktop_file;
    char *opt_dir;
    char *install_date;
    char *flatpak_ref;
    gint64 size_bytes;
} InstalledApp;

typedef struct {
    GtkApplication *app;
    AdwApplicationWindow *window;
    AdwToastOverlay *toast_overlay;
    GtkWidget *drop_box;
    GtkWidget *status_stack;
    GtkWidget *idle_page;
    GtkWidget *progress_page;
    GtkWidget *progress_title;
    GtkWidget *progress_subtitle;
    GtkProgressBar *progress_bar;
    GtkListBox *installed_list;
    GtkWidget *count_badge;
    guint pulse_timer_id;
    gboolean is_busy;
} AppUI;

typedef struct {
    AppUI *ui;
    char *pkg_path;
    char *app_id;
    char *app_name;
    char *app_version;
    char *format_badge;
    char *icon_path;
    char *error_msg;
    gboolean success;
    gboolean is_update;
} InstallTaskData;

// ----------------------------------------------------------------------------
// Global / Path Helpers
// ----------------------------------------------------------------------------

static char *get_uapps_base(void) {
    return g_build_filename(g_get_home_dir(), ".local", "opt", "uapps", NULL);
}

static char *get_legacy_rpm_base(void) {
    return g_build_filename(g_get_home_dir(), ".local", "opt", "rpm-apps", NULL);
}

static char *get_bin_dir(void) {
    return g_build_filename(g_get_home_dir(), ".local", "bin", NULL);
}

static char *get_applications_dir(void) {
    return g_build_filename(g_get_home_dir(), ".local", "share", "applications", NULL);
}

static void free_installed_app(InstalledApp *info) {
    if (!info) return;
    g_free(info->app_id);
    g_free(info->name);
    g_free(info->version);
    g_free(info->format_badge);
    g_free(info->summary);
    g_free(info->icon_path);
    g_free(info->exec_path);
    g_free(info->desktop_file);
    g_free(info->opt_dir);
    g_free(info->install_date);
    g_free(info->flatpak_ref);
    g_free(info);
}

static const char *format_to_badge(PackageFormat fmt) {
    switch (fmt) {
        case PKG_FMT_RPM:      return "RPM";
        case PKG_FMT_DEB:      return "DEB";
        case PKG_FMT_APPIMAGE: return "AppImage";
        case PKG_FMT_ARCH:     return "Arch PKG";
        case PKG_FMT_ALPINE:   return "Alpine APK";
        case PKG_FMT_FLATPAK:  return "Flatpak";
        case PKG_FMT_ARCHIVE:  return "Portable";
        default:               return "Linux App";
    }
}

// Detect package format by filename extension and magic bytes
static PackageFormat detect_package_format(const char *path) {
    if (!path) return PKG_FMT_UNKNOWN;
    char *lower = g_ascii_strdown(path, -1);
    PackageFormat fmt = PKG_FMT_UNKNOWN;

    if (g_str_has_suffix(lower, ".rpm")) {
        fmt = PKG_FMT_RPM;
    } else if (g_str_has_suffix(lower, ".deb")) {
        fmt = PKG_FMT_DEB;
    } else if (g_str_has_suffix(lower, ".appimage")) {
        fmt = PKG_FMT_APPIMAGE;
    } else if (g_str_has_suffix(lower, ".pkg.tar.zst") ||
               g_str_has_suffix(lower, ".pkg.tar.xz") ||
               g_str_has_suffix(lower, ".pkg.tar.gz") ||
               g_str_has_suffix(lower, ".pkg.tar")) {
        fmt = PKG_FMT_ARCH;
    } else if (g_str_has_suffix(lower, ".apk")) {
        fmt = PKG_FMT_ALPINE;
    } else if (g_str_has_suffix(lower, ".flatpak")) {
        fmt = PKG_FMT_FLATPAK;
    } else if (g_str_has_suffix(lower, ".tar.gz") ||
               g_str_has_suffix(lower, ".tgz") ||
               g_str_has_suffix(lower, ".tar.xz") ||
               g_str_has_suffix(lower, ".txz") ||
               g_str_has_suffix(lower, ".tar.bz2") ||
               g_str_has_suffix(lower, ".tbz2") ||
               g_str_has_suffix(lower, ".tar.zst") ||
               g_str_has_suffix(lower, ".zip")) {
        fmt = PKG_FMT_ARCHIVE;
    }
    g_free(lower);

    // Fallback: inspect magic bytes
    if (fmt == PKG_FMT_UNKNOWN) {
        FILE *f = fopen(path, "rb");
        if (f) {
            unsigned char magic[16] = {0};
            size_t n = fread(magic, 1, sizeof(magic), f);
            fclose(f);
            if (n >= 4 && magic[0] == 0xed && magic[1] == 0xab && magic[2] == 0xee && magic[3] == 0xdb) {
                fmt = PKG_FMT_RPM;
            } else if (n >= 7 && memcmp(magic, "!<arch>", 7) == 0) {
                fmt = PKG_FMT_DEB;
            } else if (n >= 11 && magic[0] == 0x7f && memcmp(magic + 1, "ELF", 3) == 0 &&
                       magic[8] == 'A' && magic[9] == 'I') {
                fmt = PKG_FMT_APPIMAGE;
            }
        }
    }
    return fmt;
}

static char *sanitize_slug(const char *raw) {
    if (!raw || !*raw) return g_strdup("linux-app");
    GString *s = g_string_new("");
    for (const char *p = raw; *p; p++) {
        if (isalnum((unsigned char)*p)) {
            g_string_append_c(s, tolower((unsigned char)*p));
        } else if (*p == '-' || *p == '_' || *p == '.') {
            g_string_append_c(s, '-');
        }
    }
    while (s->len > 0 && s->str[0] == '-') g_string_erase(s, 0, 1);
    while (s->len > 0 && s->str[s->len - 1] == '-') g_string_truncate(s, s->len - 1);
    if (s->len == 0) g_string_assign(s, "linux-app");
    return g_string_free(s, FALSE);
}

// Strip package extensions & architecture suffixes from filename
static char *derive_clean_name_from_filename(const char *path) {
    char *base = g_path_get_basename(path);
    const char *exts[] = {
        ".pkg.tar.zst", ".pkg.tar.xz", ".pkg.tar.gz",
        ".tar.gz", ".tar.xz", ".tar.bz2", ".tar.zst",
        ".tgz", ".txz", ".tbz2", ".AppImage", ".appimage",
        ".flatpak", ".rpm", ".deb", ".apk", ".zip", ".run", NULL
    };
    for (int i = 0; exts[i]; i++) {
        if (g_str_has_suffix(base, exts[i])) {
            base[strlen(base) - strlen(exts[i])] = '\0';
            break;
        }
    }
    // Strip common arch suffixes like .x86_64, _amd64, -x86_64
    const char *archs[] = {".x86_64", "_x86_64", "-x86_64", "_amd64", "-amd64", ".amd64", ".aarch64", "_arm64", NULL};
    for (int i = 0; archs[i]; i++) {
        char *pos = strstr(base, archs[i]);
        if (pos) *pos = '\0';
    }
    // Strip trailing version segment like -1.2.3 or _26.1120
    for (char *p = base; *p; p++) {
        if ((*p == '-' || *p == '_') && isdigit((unsigned char)*(p + 1))) {
            *p = '\0';
            break;
        }
    }
    char *slug = sanitize_slug(base);
    g_free(base);
    return slug;
}

static gboolean valid_app_id(const char *id) {
    if (!id || !g_ascii_isalnum(*id) || strlen(id) > 128) return FALSE;
    for (const char *c = id; *c; c++)
        if (!g_ascii_isalnum(*c) && *c != '-') return FALSE;
    return TRUE;
}

static gboolean is_inside(const char *directory, const char *path) {
    g_autofree char *prefix = g_strconcat(directory, "/", NULL);
    return path && g_str_has_prefix(path, prefix);
}

static gboolean check_elf_architecture(const char *executable, char **error) {
    unsigned char header[20];
    FILE *file = g_fopen(executable, "rb");
    if (!file) {
        *error = g_strdup("Could not read the staged executable.");
        return FALSE;
    }
    size_t bytes = fread(header, 1, sizeof(header), file);
    fclose(file);
    if (bytes != sizeof(header) || memcmp(header, ELFMAG, SELFMAG) != 0) return TRUE;
    if (header[EI_DATA] != ELFDATA2LSB && header[EI_DATA] != ELFDATA2MSB) {
        *error = g_strdup("The package contains an invalid ELF executable.");
        return FALSE;
    }
    unsigned machine = header[EI_DATA] == ELFDATA2LSB
        ? header[18] | (header[19] << 8) : (header[18] << 8) | header[19];
    struct utsname host;
    if (uname(&host) != 0) return TRUE;
    const char *arch = host.machine;
    unsigned expected = EM_NONE;
    unsigned compatibility = EM_NONE;
    if (strcmp(arch, "x86_64") == 0) {
        expected = EM_X86_64;
        compatibility = EM_386;
    } else if (strcmp(arch, "aarch64") == 0) {
        expected = EM_AARCH64;
        compatibility = EM_ARM;
    } else if (g_str_has_prefix(arch, "arm")) {
        expected = EM_ARM;
    } else if (g_str_has_prefix(arch, "ppc64")) {
        expected = EM_PPC64;
        compatibility = EM_PPC;
    } else if (strcmp(arch, "s390x") == 0) {
        expected = EM_S390;
    } else if (g_str_has_prefix(arch, "riscv")) {
        expected = EM_RISCV;
    }
    if (expected != EM_NONE && machine != expected && machine != compatibility) {
        *error = g_strdup_printf("This package contains an executable for a different CPU. Host: %s.", arch);
        return FALSE;
    }
    return TRUE;
}

static gboolean run_argv(const char *const *argv, GSubprocessFlags flags, char **out_error) {
    g_autoptr(GError) error = NULL;
    g_autoptr(GSubprocess) process =
        g_subprocess_newv(argv, flags, &error);
    if (process && g_subprocess_wait_check(process, NULL, &error))
        return TRUE;
    if (out_error) *out_error = g_strdup(error->message);
    return FALSE;
}

#include "uapp-system.inc"

static char *system_shell_path(void) {
    if (g_file_test("/bin/sh", G_FILE_TEST_IS_EXECUTABLE)) {
        return g_strdup("/bin/sh");
    }
    const char *prefix = g_getenv("PREFIX");
    if (prefix && *prefix) {
        g_autofree char *termux_sh = g_build_filename(prefix, "bin", "sh", NULL);
        if (g_file_test(termux_sh, G_FILE_TEST_IS_EXECUTABLE)) {
            return g_steal_pointer(&termux_sh);
        }
    }
    return g_strdup("/bin/sh");
}

static int system_install(const char *path, gboolean preview) {
    g_autofree char *sh = system_shell_path();
    const char *args[] = {sh, "-c", uapp_system_script, "uapp-system",
                          preview ? "--plan" : "--", path, NULL};
    g_autoptr(GError) error = NULL;
    g_autoptr(GSubprocess) process =
        g_subprocess_newv(args, G_SUBPROCESS_FLAGS_STDIN_INHERIT, &error);
    if (!process || !g_subprocess_wait(process, NULL, &error)) {
        g_printerr("Could not run the native installer: %s\n", error->message);
        return 1;
    }
    return g_subprocess_get_if_exited(process) ? g_subprocess_get_exit_status(process) : 1;
}

static gboolean can_install_system_package(const char *path) {
    g_autofree char *sh = system_shell_path();
    const char *args[] = {sh, "-c", uapp_system_script, "uapp-system",
                          "--supports", path, NULL};
    return run_argv(args, G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
}

static char *format_size(gint64 bytes) {
    if (bytes <= 0) return g_strdup("Installed");
    double mb = (double)bytes / (1024.0 * 1024.0);
    if (mb >= 1024.0) {
        return g_strdup_printf("%.2f GB", mb / 1024.0);
    }
    return g_strdup_printf("%.1f MB", mb);
}

static char *run_cmd_capture(const char *cmd, int *exit_code) {
    char *std_out = NULL;
    char *std_err = NULL;
    int status = 0;
    const char *argv[] = {"/bin/sh", "-c", cmd, NULL};
    GError *err = NULL;

    if (!g_spawn_sync(NULL, (char **)argv, NULL, G_SPAWN_DEFAULT, NULL, NULL,
                      &std_out, &std_err, &status, &err)) {
        if (err) g_error_free(err);
        if (exit_code) *exit_code = -1;
        g_free(std_out);
        g_free(std_err);
        return NULL;
    }
    g_free(std_err);
    if (exit_code) {
        if (WIFEXITED(status)) *exit_code = WEXITSTATUS(status);
        else *exit_code = -1;
    }
    if (std_out) g_strstrip(std_out);
    return std_out;
}

static gint64 compute_dir_size_bytes(const char *dir_path) {
    char *q = g_shell_quote(dir_path);
    char *cmd = g_strdup_printf("du -sb %s 2>/dev/null | awk '{print $1}'", q);
    int code = 0;
    char *out = run_cmd_capture(cmd, &code);
    gint64 val = 0;
    if (out && *out) val = g_ascii_strtoll(out, NULL, 10);
    g_free(out);
    g_free(cmd);
    g_free(q);
    return val;
}

static void find_files_recursive(const char *root, const char *base_dir, const char *ext,
                                 GPtrArray *results) {
    g_autofree char *canonical = realpath(base_dir, NULL);
    if (!canonical || (strcmp(root, canonical) != 0 && !is_inside(root, canonical)) ||
        g_file_test(base_dir, G_FILE_TEST_IS_SYMLINK)) return;
    GDir *dir = g_dir_open(base_dir, 0, NULL);
    if (!dir) return;
    const char *name;
    while ((name = g_dir_read_name(dir)) != NULL) {
        char *full = g_build_filename(base_dir, name, NULL);
        if (g_file_test(full, G_FILE_TEST_IS_DIR) && !g_file_test(full, G_FILE_TEST_IS_SYMLINK)) {
            find_files_recursive(root, full, ext, results);
            g_free(full);
        } else {
            if (g_str_has_suffix(name, ext) && !g_file_test(full, G_FILE_TEST_IS_SYMLINK) &&
                g_file_test(full, G_FILE_TEST_IS_REGULAR)) {
                g_ptr_array_add(results, full);
            } else {
                g_free(full);
            }
        }
    }
    g_dir_close(dir);
}

static gboolean copy_file_simple(const char *src, const char *dst) {
    GFile *f_src = g_file_new_for_path(src);
    GFile *f_dst = g_file_new_for_path(dst);
    gboolean ok = g_file_copy(f_src, f_dst, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, NULL);
    g_object_unref(f_src);
    g_object_unref(f_dst);
    return ok;
}

static gboolean remove_dir_recursive(const char *path) {
    if (!path || strlen(path) < 10) return FALSE;
    char *quoted = g_shell_quote(path);
    char *cmd = g_strdup_printf("rm -rf -- %s", quoted);
    int code = 0;
    char *out = run_cmd_capture(cmd, &code);
    g_free(out);
    g_free(cmd);
    g_free(quoted);
    return (code == 0);
}

static void refresh_desktop_databases(void) {
    char *apps_dir = get_applications_dir();
    char *icons_base = g_build_filename(g_get_home_dir(), ".local", "share", "icons", "hicolor", NULL);
    char *q_apps = g_shell_quote(apps_dir);
    char *q_icons = g_shell_quote(icons_base);

    char *cmd = g_strdup_printf(
        "update-desktop-database %s >/dev/null 2>&1 || true; "
        "gtk-update-icon-cache -f -t %s >/dev/null 2>&1 || true",
        q_apps, q_icons);
    int code = 0;
    char *out = run_cmd_capture(cmd, &code);
    g_free(out);
    g_free(cmd);
    g_free(q_apps);
    g_free(q_icons);
    g_free(apps_dir);
    g_free(icons_base);
}

// ----------------------------------------------------------------------------
// Format-Specific Extraction & Metadata Parsers (Distro-Agnostic)
// ----------------------------------------------------------------------------

// Parse Debian control or Arch .PKGINFO or Alpine .PKGINFO key-value files
static void parse_colon_or_eq_kv(const char *content, const char *key, char **out_val) {
    if (!content || !key || *out_val) return;
    char **lines = g_strsplit(content, "\n", -1);
    size_t klen = strlen(key);
    for (int i = 0; lines[i]; i++) {
        char *line = lines[i];
        if (g_ascii_strncasecmp(line, key, klen) == 0) {
            const char *p = line + klen;
            while (*p == ' ' || *p == '\t') p++;
            if (*p == ':' || *p == '=') {
                p++;
                while (*p == ' ' || *p == '\t') p++;
                *out_val = g_strdup(p);
                g_strstrip(*out_val);
                break;
            }
        }
    }
    g_strfreev(lines);
}

static gboolean extract_archive(const char *package, const char *destination, char **error) {
    g_autofree char *tar = g_find_program_in_path("bsdtar");
    if (!tar) {
        *error = g_strdup("Install bsdtar (libarchive tools) for archive packages.");
        return FALSE;
    }
    const char *args[] = {tar, "--no-same-owner", "--no-same-permissions",
                          "-xf", package, "-C", destination, NULL};
    return run_argv(args, G_SUBPROCESS_FLAGS_NONE, error);
}

static void read_metadata(const char *folder, const char *filename, const char *name_key,
                          const char *version_key, const char *summary_key,
                          char **pkg_name, char **pkg_version, char **pkg_summary) {
    g_autofree char *path = g_build_filename(folder, filename, NULL);
    g_autofree char *data = NULL;
    if (!g_file_test(path, G_FILE_TEST_IS_SYMLINK) &&
        g_file_test(path, G_FILE_TEST_IS_REGULAR) &&
        g_file_get_contents(path, &data, NULL, NULL)) {
        parse_colon_or_eq_kv(data, name_key, pkg_name);
        parse_colon_or_eq_kv(data, version_key, pkg_version);
        parse_colon_or_eq_kv(data, summary_key, pkg_summary);
    }
}

static gboolean extract_deb_payload(const char *package, const char *stage, const char *root,
                                    char **name, char **version, char **summary, char **error) {
    g_autofree char *outer = g_build_filename(stage, "deb-archives", NULL);
    g_autofree char *control = g_build_filename(stage, "deb-control", NULL);
    if (g_mkdir(outer, 0700) != 0 || g_mkdir(control, 0700) != 0) {
        *error = g_strdup("Could not create Debian staging folders.");
        return FALSE;
    }
    if (!extract_archive(package, outer, error)) return FALSE;
    const char *suffixes[] = {".zst", ".xz", ".gz", ".bz2", ".lzma", "", NULL};
    gboolean data_found = FALSE;
    gboolean control_found = FALSE;
    for (int i = 0; suffixes[i]; i++) {
        g_autofree char *data_name = g_strconcat("data.tar", suffixes[i], NULL);
        g_autofree char *data = g_build_filename(outer, data_name, NULL);
        if (!data_found && !g_file_test(data, G_FILE_TEST_IS_SYMLINK) &&
            g_file_test(data, G_FILE_TEST_IS_REGULAR)) {
            if (!extract_archive(data, root, error)) return FALSE;
            data_found = TRUE;
        }
        g_autofree char *control_name = g_strconcat("control.tar", suffixes[i], NULL);
        g_autofree char *metadata = g_build_filename(outer, control_name, NULL);
        if (!control_found && !g_file_test(metadata, G_FILE_TEST_IS_SYMLINK) &&
            g_file_test(metadata, G_FILE_TEST_IS_REGULAR)) {
            if (!extract_archive(metadata, control, error)) return FALSE;
            control_found = TRUE;
        }
    }
    if (!data_found) {
        *error = g_strdup("Debian package has no supported data archive.");
        return FALSE;
    }
    read_metadata(control, "control", "Package", "Version", "Description", name, version, summary);
    remove_dir_recursive(outer);
    remove_dir_recursive(control);
    return TRUE;
}

static guint16 read_u16_elf(const unsigned char *p, gboolean le) {
    return le ? (guint16)(p[0] | ((guint16)p[1] << 8))
              : (guint16)(((guint16)p[0] << 8) | p[1]);
}

static guint32 read_u32_elf(const unsigned char *p, gboolean le) {
    if (le) {
        return (guint32)p[0] | ((guint32)p[1] << 8) |
               ((guint32)p[2] << 16) | ((guint32)p[3] << 24);
    }
    return ((guint32)p[0] << 24) | ((guint32)p[1] << 16) |
           ((guint32)p[2] << 8) | (guint32)p[3];
}

static guint64 read_u64_elf(const unsigned char *p, gboolean le) {
    if (le) {
        return (guint64)read_u32_elf(p, TRUE) |
               ((guint64)read_u32_elf(p + 4, TRUE) << 32);
    }
    return ((guint64)read_u32_elf(p, FALSE) << 32) |
           (guint64)read_u32_elf(p + 4, FALSE);
}

static guint64 appimage_squashfs_offset(const char *package) {
    FILE *file = g_fopen(package, "rb");
    if (!file) return 0;
    unsigned char hdr[64];
    size_t n = fread(hdr, 1, sizeof(hdr), file);
    if (n < 52 || memcmp(hdr, ELFMAG, SELFMAG) != 0 || memcmp(hdr + 8, "AI\002", 3) != 0) {
        fclose(file);
        return 0;
    }
    if (hdr[EI_DATA] != ELFDATA2LSB && hdr[EI_DATA] != ELFDATA2MSB) {
        fclose(file);
        return 0;
    }
    gboolean le = (hdr[EI_DATA] == ELFDATA2LSB);
    guint64 shoff = 0;
    guint16 shentsize = 0;
    guint16 shnum = 0;
    if (hdr[EI_CLASS] == ELFCLASS64 && n >= 64) {
        shoff = read_u64_elf(hdr + 40, le);
        shentsize = read_u16_elf(hdr + 58, le);
        shnum = read_u16_elf(hdr + 60, le);
    } else if (hdr[EI_CLASS] == ELFCLASS32) {
        shoff = read_u32_elf(hdr + 32, le);
        shentsize = read_u16_elf(hdr + 46, le);
        shnum = read_u16_elf(hdr + 48, le);
    } else {
        fclose(file);
        return 0;
    }
    guint64 section_bytes = (guint64)shentsize * (guint64)shnum;
    if (shoff == 0 || shoff > G_MAXUINT64 - section_bytes) {
        fclose(file);
        return 0;
    }
    guint64 offset = shoff + section_bytes;
    unsigned char sqmagic[4] = {0};
    if (offset > (guint64)G_MAXINT64 || fseeko(file, (off_t)offset, SEEK_SET) != 0 ||
        fread(sqmagic, 1, sizeof(sqmagic), file) != sizeof(sqmagic) ||
        (memcmp(sqmagic, "hsqs", 4) != 0 && memcmp(sqmagic, "sqsh", 4) != 0)) {
        fclose(file);
        return 0;
    }
    fclose(file);
    return offset;
}

static void extract_appimage_metadata(const char *package, const char *root) {
    guint64 offset = appimage_squashfs_offset(package);
    if (offset == 0) return;
    g_autofree char *unsquashfs = g_find_program_in_path("unsquashfs");
    if (!unsquashfs) return;
    g_autofree char *offset_str = g_strdup_printf("%" G_GUINT64_FORMAT, offset);
    const char *args[] = {
        unsquashfs, "-o", offset_str, "-f", "-no-xattrs", "-d", root, package,
        "*.desktop", ".DirIcon", "*.png", "*.svg",
        "usr/share/applications", "usr/share/icons", "usr/share/pixmaps",
        NULL
    };
    run_argv(args, G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);

    g_autofree char *diricon = g_build_filename(root, ".DirIcon", NULL);
    if (g_file_test(diricon, G_FILE_TEST_IS_SYMLINK) &&
        !g_file_test(diricon, G_FILE_TEST_IS_REGULAR)) {
        g_autofree char *target = g_file_read_link(diricon, NULL);
        const char *rel = target;
        while (rel && g_str_has_prefix(rel, "./")) rel += 2;
        if (rel && *rel && rel[0] != '/' && !strstr(rel, "..")) {
            const char *link_args[] = {
                unsquashfs, "-o", offset_str, "-f", "-no-xattrs", "-d", root, package, rel, NULL
            };
            run_argv(link_args,
                     G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
        }
    }
}

static gboolean stage_appimage(const char *package, const char *root, char **relative_exec,
                               char **error) {
    unsigned char header[11];
    FILE *file = g_fopen(package, "rb");
    gboolean valid = file && fread(header, 1, sizeof(header), file) == sizeof(header) &&
        memcmp(header, "\177ELF", 4) == 0 && memcmp(header + 8, "AI\002", 3) == 0;
    if (file) fclose(file);
    if (!valid) {
        *error = g_strdup("This file is not a Type 2 AppImage.");
        return FALSE;
    }
    extract_appimage_metadata(package, root);
    g_autofree char *dir = g_build_filename(root, "usr", "bin", NULL);
    g_autofree char *dest = g_build_filename(dir, "app.AppImage", NULL);
    if (g_mkdir_with_parents(dir, 0700) != 0 || !copy_file_simple(package, dest) ||
        g_chmod(dest, 0755) != 0) {
        *error = g_strdup("Could not copy the AppImage to the staging folder.");
        return FALSE;
    }
    *relative_exec = g_strdup("usr/bin/app.AppImage");
    return TRUE;
}

static char *resolve_regular_inside(const char *canonical_root, const char *path) {
    if (!canonical_root || !path) return NULL;
    char *resolved = realpath(path, NULL);
    if (!resolved) return NULL;
    if (is_inside(canonical_root, resolved) && g_file_test(resolved, G_FILE_TEST_IS_REGULAR)) {
        return resolved;
    }
    free(resolved);
    return NULL;
}

static char *strip_icon_ext(const char *name) {
    if (!name || !*name) return NULL;
    char *base = g_path_get_basename(name);
    const char *exts[] = {".svg", ".png", ".xpm", ".ico", ".webp", NULL};
    for (int i = 0; exts[i]; i++) {
        if (g_str_has_suffix(base, exts[i])) {
            base[strlen(base) - strlen(exts[i])] = '\0';
            break;
        }
    }
    return base;
}

static const char *detect_icon_extension(const char *path) {
    if (!path) return ".png";
    if (g_str_has_suffix(path, ".svg")) return ".svg";
    if (g_str_has_suffix(path, ".png")) return ".png";
    if (g_str_has_suffix(path, ".xpm")) return ".xpm";
    if (g_str_has_suffix(path, ".ico")) return ".ico";
    if (g_str_has_suffix(path, ".webp")) return ".webp";
    FILE *f = g_fopen(path, "rb");
    if (!f) return ".png";
    unsigned char buf[256] = {0};
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    if (n >= 8 && memcmp(buf, "\x89PNG\r\n\x1a\n", 8) == 0) return ".png";
    buf[n] = '\0';
    if (strstr((const char *)buf, "<svg") || strstr((const char *)buf, "<?xml")) return ".svg";
    return ".png";
}

static char *find_icon_by_name_in_dir(const char *canonical_root, const char *dir, const char *stem) {
    if (!dir || !stem || !*stem) return NULL;
    const char *exts[] = {".svg", ".png", ".xpm", "", NULL};
    for (int i = 0; exts[i]; i++) {
        g_autofree char *fname = g_strconcat(stem, exts[i], NULL);
        g_autofree char *cand = g_build_filename(dir, fname, NULL);
        char *resolved = resolve_regular_inside(canonical_root, cand);
        if (resolved) return resolved;
    }
    return NULL;
}

static char *find_package_icon(const char *root_stage, const char *canonical_root,
                               const char *desktop_icon, const char *app_id) {
    static const char *icon_dirs[] = {
        "usr/share/icons/hicolor/scalable/apps",
        "usr/share/icons/hicolor/512x512/apps",
        "usr/share/icons/hicolor/256x256/apps",
        "usr/share/icons/hicolor/128x128/apps",
        "usr/share/icons/hicolor/96x96/apps",
        "usr/share/icons/hicolor/64x64/apps",
        "usr/share/icons/hicolor/48x48/apps",
        "usr/share/pixmaps",
        "",
        NULL
    };
    g_autofree char *icon_stem = strip_icon_ext(desktop_icon);

    if (desktop_icon && *desktop_icon) {
        if (strchr(desktop_icon, '/')) {
            const char *rel = desktop_icon;
            while (*rel == '/') rel++;
            g_autofree char *direct = g_build_filename(root_stage, rel, NULL);
            char *resolved = resolve_regular_inside(canonical_root, direct);
            if (resolved) return resolved;
        }
        if (icon_stem && *icon_stem) {
            for (int i = 0; icon_dirs[i]; i++) {
                g_autofree char *idir = *icon_dirs[i]
                    ? g_build_filename(root_stage, icon_dirs[i], NULL)
                    : g_strdup(root_stage);
                if (g_file_test(idir, G_FILE_TEST_IS_DIR)) {
                    char *found = find_icon_by_name_in_dir(canonical_root, idir, icon_stem);
                    if (found) return found;
                }
            }
        }
    }

    g_autofree char *diricon = g_build_filename(root_stage, ".DirIcon", NULL);
    char *resolved_diricon = resolve_regular_inside(canonical_root, diricon);
    if (resolved_diricon) return resolved_diricon;

    for (int i = 0; icon_dirs[i] && *icon_dirs[i]; i++) {
        g_autofree char *idir = g_build_filename(root_stage, icon_dirs[i], NULL);
        if (g_file_test(idir, G_FILE_TEST_IS_DIR)) {
            GPtrArray *imgs = g_ptr_array_new_with_free_func(g_free);
            find_files_recursive(canonical_root, idir, ".svg", imgs);
            find_files_recursive(canonical_root, idir, ".png", imgs);
            if (imgs->len > 0) {
                char *found = g_strdup((const char *)g_ptr_array_index(imgs, 0));
                g_ptr_array_free(imgs, TRUE);
                return found;
            }
            g_ptr_array_free(imgs, TRUE);
        }
    }

    GPtrArray *all_imgs = g_ptr_array_new_with_free_func(g_free);
    find_files_recursive(canonical_root, root_stage, ".png", all_imgs);
    find_files_recursive(canonical_root, root_stage, ".svg", all_imgs);
    char *found = NULL;
    for (guint i = 0; i < all_imgs->len; i++) {
        const char *p = (const char *)g_ptr_array_index(all_imgs, i);
        g_autofree char *bn = g_path_get_basename(p);
        if ((icon_stem && *icon_stem && strstr(bn, icon_stem)) ||
            (app_id && *app_id && strstr(bn, app_id)) ||
            strstr(bn, "icon") || strstr(bn, "logo")) {
            found = g_strdup(p);
            break;
        }
    }
    if (!found && all_imgs->len > 0) {
        found = g_strdup((const char *)g_ptr_array_index(all_imgs, 0));
    }
    g_ptr_array_free(all_imgs, TRUE);
    return found;
}

static char *find_flatpak_icon(const char *flatpak_ref) {
    if (!flatpak_ref || !*flatpak_ref) return NULL;
    const char *ref = g_str_has_prefix(flatpak_ref, "app/") ? flatpak_ref + 4 : flatpak_ref;
    const char *slash = strchr(ref, '/');
    g_autofree char *fp_id = slash ? g_strndup(ref, (gsize)(slash - ref)) : g_strdup(ref);
    if (!fp_id || !*fp_id) return NULL;

    g_autofree char *user_exports =
        g_build_filename(g_get_user_data_dir(), "flatpak", "exports", "share", NULL);
    const char *export_bases[] = {user_exports, "/var/lib/flatpak/exports/share", NULL};

    g_autofree char *desktop_icon = NULL;
    for (int b = 0; export_bases[b] && !desktop_icon; b++) {
        g_autofree char *dt_name = g_strconcat(fp_id, ".desktop", NULL);
        g_autofree char *dt_path = g_build_filename(export_bases[b], "applications", dt_name, NULL);
        g_autoptr(GKeyFile) kf = g_key_file_new();
        if (g_key_file_load_from_file(kf, dt_path, G_KEY_FILE_NONE, NULL)) {
            desktop_icon = g_key_file_get_string(kf, "Desktop Entry", "Icon", NULL);
            if (desktop_icon) g_strstrip(desktop_icon);
        }
    }

    if (desktop_icon && *desktop_icon && g_path_is_absolute(desktop_icon) &&
        g_file_test(desktop_icon, G_FILE_TEST_IS_REGULAR)) {
        return g_strdup(desktop_icon);
    }

    const char *icon_name = (desktop_icon && *desktop_icon) ? desktop_icon : fp_id;
    g_autofree char *stem = strip_icon_ext(icon_name);
    static const char *sizes[] = {
        "scalable", "512x512", "256x256", "128x128", "96x96", "64x64", "48x48", "32x32", NULL
    };
    static const char *exts[] = {".svg", ".png", NULL};

    if (stem && *stem) {
        for (int b = 0; export_bases[b]; b++) {
            for (int s = 0; sizes[s]; s++) {
                for (int e = 0; exts[e]; e++) {
                    g_autofree char *fname = g_strconcat(stem, exts[e], NULL);
                    g_autofree char *cand = g_build_filename(
                        export_bases[b], "icons", "hicolor", sizes[s], "apps", fname, NULL);
                    if (g_file_test(cand, G_FILE_TEST_IS_REGULAR)) {
                        return g_strdup(cand);
                    }
                }
            }
        }
    }
    return g_strdup(icon_name);
}

// ----------------------------------------------------------------------------
// Universal Installation Engine (Supports all 7 Linux package formats)
// ----------------------------------------------------------------------------

static gboolean managed_app(const char *folder, const char *id) {
    if (g_file_test(folder, G_FILE_TEST_IS_SYMLINK)) return FALSE;
    g_autofree char *meta = g_build_filename(folder, "metadata.ini", NULL);
    if (g_file_test(meta, G_FILE_TEST_IS_SYMLINK)) return FALSE;
    g_autoptr(GKeyFile) key = g_key_file_new();
    if (!g_key_file_load_from_file(key, meta, G_KEY_FILE_NONE, NULL)) return FALSE;
    g_autofree char *stored = g_key_file_get_string(key, "App", "AppId", NULL);
    return g_strcmp0(id, stored) == 0;
}

static void close_lock(int *descriptor) {
    if (*descriptor >= 0) close(*descriptor);
}

static int lock_installs(char **error) {
    g_autofree char *base = get_uapps_base();
    g_autofree char *lock = g_build_filename(base, ".lock", NULL);
    int fd = -1;
    if (!g_file_test(base, G_FILE_TEST_IS_SYMLINK) &&
        g_mkdir_with_parents(base, 0700) == 0)
        fd = open(lock, O_CREAT | O_NOFOLLOW | O_CLOEXEC | O_RDWR, 0600);
    if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) == 0) return fd;
    if (fd >= 0) close(fd);
    *error = g_strdup("Could not obtain the app registry lock. Another operation may be running.");
    return -1;
}

static char *desktop_exec_value(const char *launcher) {
    GString *value = g_string_new("\"");
    for (const char *c = launcher; *c; c++) {
        if (strchr("\\\"`$", *c)) g_string_append_c(value, '\\');
        if (*c == '%') g_string_append_c(value, '%');
        g_string_append_c(value, *c);
    }
    g_string_append(value, "\" %U");
    return g_string_free(value, FALSE);
}

static gboolean desktop_owned(const char *path, const char *id) {
    if (g_file_test(path, G_FILE_TEST_IS_SYMLINK)) return FALSE;
    g_autoptr(GKeyFile) file = g_key_file_new();
    if (!g_key_file_load_from_file(file, path, G_KEY_FILE_NONE, NULL)) return FALSE;
    g_autofree char *stored = g_key_file_get_string(file, "Desktop Entry", "X-Astro-UApp-Id", NULL);
    return g_strcmp0(id, stored) == 0;
}

static gboolean register_app(const char *stage, const char *app_dir, const char *id,
                             const char *desktop_file, const char *launcher,
                             const GKeyFile *desktop, gboolean *updated, char **error) {
    g_autofree char *bin = get_bin_dir();
    g_autofree char *link = g_build_filename(bin, id, NULL);
    g_autofree char *old_link = g_file_read_link(link, NULL);
    g_autofree char *desktop_dir = g_path_get_dirname(desktop_file);
    g_autofree char *parent = g_path_get_dirname(app_dir);
    g_autofree char *backup = g_build_filename(parent, ".rollback-XXXXXX", NULL);
    g_autofree char *previous = NULL;
    gboolean had_app = g_file_test(app_dir, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK);
    gboolean link_created = FALSE;

    if ((had_app && !managed_app(app_dir, id)) ||
        (g_file_test(desktop_file, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK) &&
         !desktop_owned(desktop_file, id))) {
        *error = g_strdup("An unmanaged app or desktop entry already uses this ID.");
        return FALSE;
    }
    if (g_mkdir_with_parents(bin, 0755) != 0 || g_mkdir_with_parents(desktop_dir, 0755) != 0) {
        *error = g_strdup("Could not prepare desktop launcher folders.");
        return FALSE;
    }
    if (had_app) {
        if (!g_mkdtemp(backup)) {
            *error = g_strdup("Could not prepare a rollback folder.");
            return FALSE;
        }
        previous = g_build_filename(backup, id, NULL);
        if (g_rename(app_dir, previous) != 0) {
            g_rmdir(backup);
            *error = g_strdup("Could not preserve the installed version.");
            return FALSE;
        }
    }
    if (g_rename(stage, app_dir) != 0) {
        *error = g_strdup("Could not move the staged app into place.");
        goto rollback;
    }
    if (!old_link && !g_file_test(link, G_FILE_TEST_EXISTS))
        link_created = symlink(launcher, link) == 0;
    if (!g_key_file_save_to_file((GKeyFile *)desktop, desktop_file, NULL)) {
        if (link_created) g_unlink(link);
        if (!remove_dir_recursive(app_dir)) {
            *error = g_strdup_printf("Desktop registration failed. Previous app was preserved at %s.",
                                     previous ? previous : app_dir);
            return FALSE;
        }
        *error = g_strdup("Could not write the desktop launcher.");
        goto rollback;
    }
    if (!link_created && g_strcmp0(old_link, launcher) != 0)
        g_printerr("Kept the existing command at %s. Launch this app from the desktop menu.\n", link);
    if (previous) remove_dir_recursive(backup);
    if (updated) *updated = had_app;
    return TRUE;

rollback:
    if (previous && g_rename(previous, app_dir) != 0) {
        g_free(*error);
        *error = g_strdup_printf("Could not restore the previous app. Its files are at %s.", previous);
    } else if (previous) {
        g_rmdir(backup);
    }
    return FALSE;
}

static gboolean perform_universal_install(
    const char *pkg_path,
    char **out_app_id,
    char **out_name,
    char **out_version,
    char **out_format_badge,
    char **out_icon_path,
    gboolean *out_is_update,
    char **out_error
) {
    if (!g_file_test(pkg_path, G_FILE_TEST_IS_REGULAR)) {
        *out_error = g_strdup_printf("File not found: %s", pkg_path);
        return FALSE;
    }

    PackageFormat fmt = detect_package_format(pkg_path);
    if (fmt == PKG_FMT_UNKNOWN) {
        *out_error = g_strdup("Unsupported file format. Supported: .rpm, .deb, .AppImage, .pkg.tar.zst, .apk, .flatpak, .tar.*, .zip");
        return FALSE;
    }

    const char *badge = format_to_badge(fmt);
    if (out_format_badge) *out_format_badge = g_strdup(badge);

    // Special Case: Single-file .flatpak bundle -> install via `flatpak install --user -y --bundle`
    if (fmt == PKG_FMT_FLATPAK) {
        const char *args[] = {"flatpak", "install", "--user", "--noninteractive",
                              "--or-update", "--bundle", pkg_path, NULL};
        if (!run_argv(args, G_SUBPROCESS_FLAGS_NONE, out_error)) return FALSE;
        *out_app_id = NULL;
        *out_name = derive_clean_name_from_filename(pkg_path);
        *out_version = g_strdup("managed by Flatpak");
        *out_icon_path = NULL;
        if (out_is_update) *out_is_update = FALSE;
        return TRUE;
    }

    __attribute__((cleanup(close_lock))) int registry_lock = lock_installs(out_error);
    if (registry_lock < 0) return FALSE;

    // Standard Universal User-Space Extraction Pipeline
    char *uapps_base = get_uapps_base();
    g_mkdir_with_parents(uapps_base, 0755);

    char *stage_dir = g_build_filename(uapps_base, ".stage-XXXXXX", NULL);
    char *root_stage = NULL;
    if (g_mkdtemp(stage_dir)) root_stage = g_build_filename(stage_dir, "root", NULL);
    if (!root_stage || g_mkdir(root_stage, 0700) != 0) {
        if (root_stage) remove_dir_recursive(stage_dir);
        *out_error = g_strdup("Could not create a private staging folder.");
        g_free(uapps_base); g_free(stage_dir); g_free(root_stage);
        return FALSE;
    }

    char *pkg_name = NULL;
    char *pkg_version = NULL;
    char *pkg_summary = NULL;
    char *explicit_exec_rel = NULL;
    gboolean extracted_ok = FALSE;

    if (fmt == PKG_FMT_DEB) {
        extracted_ok = extract_deb_payload(pkg_path, stage_dir, root_stage, &pkg_name,
                                           &pkg_version, &pkg_summary, out_error);
    } else if (fmt == PKG_FMT_APPIMAGE) {
        extracted_ok = stage_appimage(pkg_path, root_stage, &explicit_exec_rel, out_error);
    } else {
        extracted_ok = extract_archive(pkg_path, root_stage, out_error);
        if (extracted_ok && (fmt == PKG_FMT_ARCH || fmt == PKG_FMT_ALPINE))
            read_metadata(root_stage, ".PKGINFO", "pkgname", "pkgver", "pkgdesc",
                          &pkg_name, &pkg_version, &pkg_summary);
        g_autofree char *rpm = fmt == PKG_FMT_RPM ? g_find_program_in_path("rpm") : NULL;
        if (extracted_ok && rpm) {
            g_autofree char *quoted = g_shell_quote(pkg_path);
            g_autofree char *command = g_strdup_printf(
                "rpm -qp --queryformat '%%{NAME}\\n%%{VERSION}\\n%%{SUMMARY}' -- %s", quoted);
            int status = 0;
            g_autofree char *metadata = run_cmd_capture(command, &status);
            if (metadata && status == 0) {
                g_auto(GStrv) values = g_strsplit(metadata, "\n", 3);
                if (g_strv_length(values) == 3) {
                    pkg_name = g_strdup(values[0]);
                    pkg_version = g_strdup(values[1]);
                    pkg_summary = g_strdup(values[2]);
                }
            }
        }
    }
    if (!extracted_ok) {
        remove_dir_recursive(stage_dir);
        g_free(uapps_base); g_free(stage_dir); g_free(root_stage);
        g_free(pkg_name); g_free(pkg_version); g_free(pkg_summary);
        return FALSE;
    }

    g_autofree char *canonical_root = realpath(root_stage, NULL);
    if (!canonical_root || g_file_test(root_stage, G_FILE_TEST_IS_SYMLINK)) {
        *out_error = g_strdup("Invalid package staging directory.");
        remove_dir_recursive(stage_dir);
        g_free(uapps_base); g_free(stage_dir); g_free(root_stage);
        g_free(pkg_name); g_free(pkg_version); g_free(pkg_summary); g_free(explicit_exec_rel);
        return FALSE;
    }

    // Locate .desktop file inside extracted payload
    GPtrArray *desktop_files = g_ptr_array_new_with_free_func(g_free);
    char *usr_share_apps = g_build_filename(root_stage, "usr", "share", "applications", NULL);
    if (g_file_test(usr_share_apps, G_FILE_TEST_IS_DIR)) {
        find_files_recursive(canonical_root, usr_share_apps, ".desktop", desktop_files);
    }
    g_free(usr_share_apps);
    if (desktop_files->len == 0) {
        find_files_recursive(canonical_root, root_stage, ".desktop", desktop_files);
    }

    char *display_name = NULL;
    char *desktop_comment = NULL;
    char *desktop_categories = NULL;
    char *desktop_mime = NULL;
    char *desktop_wmclass = NULL;
    char *desktop_exec_raw = NULL;
    char *desktop_icon = NULL;

    if (desktop_files->len > 0) {
        const char *chosen_dt = (const char *)g_ptr_array_index(desktop_files, 0);
        for (guint i = 0; i < desktop_files->len; i++) {
            const char *cand = (const char *)g_ptr_array_index(desktop_files, i);
            if (!strstr(cand, "url-handler") && !strstr(cand, "deeplink")) {
                chosen_dt = cand;
                break;
            }
        }
        GKeyFile *kf = g_key_file_new();
        if (g_key_file_load_from_file(kf, chosen_dt, G_KEY_FILE_NONE, NULL)) {
            display_name = g_key_file_get_string(kf, "Desktop Entry", "Name", NULL);
            desktop_comment = g_key_file_get_string(kf, "Desktop Entry", "Comment", NULL);
            desktop_categories = g_key_file_get_string(kf, "Desktop Entry", "Categories", NULL);
            desktop_mime = g_key_file_get_string(kf, "Desktop Entry", "MimeType", NULL);
            desktop_wmclass = g_key_file_get_string(kf, "Desktop Entry", "StartupWMClass", NULL);
            desktop_exec_raw = g_key_file_get_string(kf, "Desktop Entry", "Exec", NULL);
            desktop_icon = g_key_file_get_string(kf, "Desktop Entry", "Icon", NULL);
            if (desktop_icon) g_strstrip(desktop_icon);
            if (!pkg_version) {
                pkg_version = g_key_file_get_string(kf, "Desktop Entry", "X-AppImage-Version", NULL);
            }
        }
        g_key_file_free(kf);
    }
    g_ptr_array_free(desktop_files, TRUE);

    if (!pkg_name) {
        if (display_name && *display_name) {
            pkg_name = sanitize_slug(display_name);
        } else {
            pkg_name = derive_clean_name_from_filename(pkg_path);
        }
    }
    char *app_id = sanitize_slug(pkg_name);

    if (!display_name || !*display_name) {
        display_name = g_strdup(app_id);
        if (display_name[0]) display_name[0] = toupper((unsigned char)display_name[0]);
    }
    if (!pkg_version || !*pkg_version) {
        g_free(pkg_version);
        pkg_version = g_strdup("unknown");
    }
    if (!desktop_comment || !*desktop_comment) {
        g_free(desktop_comment);
        desktop_comment = pkg_summary ? g_strdup(pkg_summary) : g_strdup_printf("%s (%s Application)", display_name, badge);
    }
    if (!desktop_categories || !*desktop_categories) {
        g_free(desktop_categories);
        desktop_categories = g_strdup("Utility;");
    }

    // Locate best application icon inside extracted payload
    char *found_icon_src = find_package_icon(root_stage, canonical_root, desktop_icon, app_id);
    const char *icon_ext = detect_icon_extension(found_icon_src);
    g_autofree char *icon_filename = g_strdup_printf("icon%s", icon_ext);
    g_autofree char *staged_icon_path = g_build_filename(stage_dir, icon_filename, NULL);
    gboolean has_icon = FALSE;
    if (found_icon_src) {
        has_icon = copy_file_simple(found_icon_src, staged_icon_path);
        g_free(found_icon_src);
    }

    // Resolve executables within the staged payload, including internal symlinks.
    gchar *rel_exec_target = g_strdup(explicit_exec_rel);
    if (!rel_exec_target && desktop_exec_raw) {
        g_auto(GStrv) args = NULL;
        if (g_shell_parse_argv(desktop_exec_raw, NULL, &args, NULL) && args[0]) {
            const char *program = args[0];
            while (*program == '/') program++;
            g_autofree char *path = strchr(program, '/')
                ? g_build_filename(root_stage, program, NULL)
                : g_build_filename(root_stage, "usr", "bin", program, NULL);
            g_autofree char *resolved = realpath(path, NULL);
            if (canonical_root && is_inside(canonical_root, resolved) &&
                g_file_test(resolved, G_FILE_TEST_IS_REGULAR) && access(resolved, X_OK) == 0)
                rel_exec_target = g_strdup(resolved + strlen(canonical_root) + 1);
        }
    }
    if (!rel_exec_target && canonical_root) {
        const char *bin_dirs[] = {"usr/bin", "usr/games", "bin", NULL};
        for (int i = 0; bin_dirs[i] && !rel_exec_target; i++) {
            g_autofree char *candidate = g_build_filename(root_stage, bin_dirs[i], app_id, NULL);
            g_autofree char *resolved = realpath(candidate, NULL);
            if (is_inside(canonical_root, resolved) && g_file_test(resolved, G_FILE_TEST_IS_REGULAR) &&
                access(resolved, X_OK) == 0)
                rel_exec_target = g_strdup(resolved + strlen(canonical_root) + 1);
        }
    }
    if (!rel_exec_target && canonical_root) {
        g_autofree char *quoted = g_shell_quote(root_stage);
        g_autofree char *command = g_strdup_printf(
            "cd %s && find . -maxdepth 4 -type f -executable "
            "! -name '*.so*' ! -name 'chrome-sandbox' ! -name '*crashpad*' "
            "| LC_ALL=C sort | head -n 1", quoted);
        g_autofree char *found = run_cmd_capture(command, NULL);
        if (found && g_str_has_prefix(found, "./")) rel_exec_target = g_strdup(found + 2);
    }

    g_autofree char *candidate = rel_exec_target ? g_build_filename(root_stage, rel_exec_target, NULL) : NULL;
    g_autofree char *resolved = candidate ? realpath(candidate, NULL) : NULL;
    char *app_dir = g_build_filename(uapps_base, app_id, NULL);
    char *launcher_path = g_build_filename(app_dir, "launcher.sh", NULL);
    char *final_icon_in_app = g_build_filename(app_dir, icon_filename, NULL);
    char *apps_dir = get_applications_dir();
    char *desktop_filename = g_strdup_printf("astro-uapp-%s.desktop", app_id);
    char *desktop_dest = g_build_filename(apps_dir, desktop_filename, NULL);
    char *meta_ini_path = g_build_filename(stage_dir, "metadata.ini", NULL);
    g_autofree char *staged_launcher = g_build_filename(stage_dir, "launcher.sh", NULL);
    g_autoptr(GDateTime) now = g_date_time_new_now_local();
    char *date_str = g_date_time_format(now, "%Y-%m-%d %H:%M");
    g_autoptr(GKeyFile) mkf = g_key_file_new();
    g_autoptr(GKeyFile) dt = g_key_file_new();
    gboolean success = FALSE;

    {
        if (!canonical_root || !is_inside(canonical_root, resolved) ||
            !g_file_test(resolved, G_FILE_TEST_IS_REGULAR) || access(resolved, X_OK) != 0 ||
            !valid_app_id(app_id)) {
            *out_error = g_strdup("The package has no supported executable or application ID.");
            goto finish;
        }

        if (!check_elf_architecture(resolved, out_error)) goto finish;

        g_autofree char *app_root = g_build_filename(app_dir, "root", NULL);
        g_autofree char *target = g_build_filename(app_root, resolved + strlen(canonical_root) + 1, NULL);
        g_autofree char *quoted_root = g_shell_quote(app_root);
        g_autofree char *quoted_target = g_shell_quote(target);
        g_autofree char *launcher_content = g_strdup_printf(
            "#!/bin/sh\n"
            "APP_ROOT=%s\n"
            "export PATH=\"$APP_ROOT/usr/bin:$APP_ROOT/bin:$PATH\"\n"
            "export LD_LIBRARY_PATH=\"$APP_ROOT/usr/lib64:$APP_ROOT/usr/lib:$APP_ROOT/usr/lib/x86_64-linux-gnu:$APP_ROOT/usr/lib/aarch64-linux-gnu:$APP_ROOT/usr/lib/%s:$APP_ROOT/opt/%s${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}\"\n"
            "export XDG_DATA_DIRS=\"$APP_ROOT/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}\"\n"
            "exec %s \"$@\"\n", quoted_root, app_id, app_id, quoted_target);
        g_autofree char *desktop_exec = desktop_exec_value(launcher_path);
        if (!g_file_set_contents(staged_launcher, launcher_content, -1, NULL) ||
            g_chmod(staged_launcher, 0755) != 0) {
            *out_error = g_strdup("Could not create the application launcher.");
            goto finish;
        }

        g_key_file_set_string(dt, "Desktop Entry", "Type", "Application");
        g_key_file_set_string(dt, "Desktop Entry", "Name", display_name);
        g_key_file_set_string(dt, "Desktop Entry", "Comment", desktop_comment);
        g_key_file_set_string(dt, "Desktop Entry", "Exec", desktop_exec);
        g_key_file_set_string(dt, "Desktop Entry", "Icon", has_icon
                              ? final_icon_in_app : "application-x-executable");
        g_key_file_set_string(dt, "Desktop Entry", "Categories", desktop_categories);
        g_key_file_set_boolean(dt, "Desktop Entry", "Terminal", FALSE);
        if (desktop_wmclass && *desktop_wmclass)
            g_key_file_set_string(dt, "Desktop Entry", "StartupWMClass", desktop_wmclass);
        if (desktop_mime && *desktop_mime)
            g_key_file_set_string(dt, "Desktop Entry", "MimeType", desktop_mime);
        g_key_file_set_string(dt, "Desktop Entry", "X-Astro-UApp-Id", app_id);

        g_key_file_set_string(mkf, "App", "AppId", app_id);
        g_key_file_set_string(mkf, "App", "Name", display_name);
        g_key_file_set_string(mkf, "App", "Version", pkg_version);
        g_key_file_set_string(mkf, "App", "Format", badge);
        g_key_file_set_string(mkf, "App", "Summary", desktop_comment);
        g_key_file_set_string(mkf, "App", "IconPath", has_icon ? final_icon_in_app : "");
        g_key_file_set_string(mkf, "App", "ExecPath", launcher_path);
        g_key_file_set_string(mkf, "App", "DesktopFile", desktop_dest);
        g_key_file_set_string(mkf, "App", "InstallDate", date_str);
        g_key_file_set_int64(mkf, "App", "SizeBytes", compute_dir_size_bytes(stage_dir));
        if (!g_key_file_save_to_file(mkf, meta_ini_path, NULL)) {
            *out_error = g_strdup("Could not save the app manifest.");
            goto finish;
        }
        success = register_app(stage_dir, app_dir, app_id, desktop_dest, launcher_path, dt,
                               out_is_update, out_error);
    }

finish:
    if (!success) remove_dir_recursive(stage_dir);
    else refresh_desktop_databases();

    if (success) {
        *out_app_id = g_strdup(app_id);
        *out_name = g_strdup(display_name);
        *out_version = g_strdup(pkg_version);
        *out_icon_path = has_icon ? g_strdup(final_icon_in_app) : NULL;
    }

    g_free(date_str);
    g_free(meta_ini_path);
    g_free(desktop_dest);
    g_free(desktop_filename);
    g_free(apps_dir);
    g_free(final_icon_in_app);
    g_free(launcher_path);
    g_free(rel_exec_target);
    g_free(explicit_exec_rel);
    g_free(display_name);
    g_free(desktop_comment);
    g_free(desktop_categories);
    g_free(desktop_mime);
    g_free(desktop_wmclass);
    g_free(desktop_exec_raw);
    g_free(desktop_icon);
    g_free(uapps_base);
    g_free(app_dir);
    g_free(stage_dir);
    g_free(root_stage);
    g_free(pkg_name);
    g_free(pkg_version);
    g_free(pkg_summary);
    g_free(app_id);

    return success;
}

// ----------------------------------------------------------------------------
// Dual-Mode Uninstall Engine (Keep User Data vs. Complete Purge)
// ----------------------------------------------------------------------------

static gboolean valid_flatpak_ref(const char *ref) {
    if (!ref) return FALSE;
    if (g_str_has_prefix(ref, "app/")) ref += 4;
    g_auto(GStrv) parts = g_strsplit(ref, "/", -1);
    if (g_strv_length(parts) != 3 || !strchr(parts[0], '.')) return FALSE;
    for (unsigned i = 0; i < 3; i++) {
        if (!g_ascii_isalnum(parts[i][0]) || strstr(parts[i], "..")) return FALSE;
        for (const char *c = parts[i]; *c; c++)
            if (!g_ascii_isalnum(*c) && !strchr("._-", *c)) return FALSE;
    }
    return TRUE;
}

static gboolean perform_universal_uninstall(const char *app_id, gboolean purge_data, char **out_error) {
    if (g_str_has_prefix(app_id, "flatpak:")) {
        const char *ref = app_id + strlen("flatpak:");
        if (!valid_flatpak_ref(ref)) {
            *out_error = g_strdup("Invalid Flatpak application reference.");
            return FALSE;
        }
        const char *args[] = {"flatpak", "uninstall", "--user", "--app",
                              "--noninteractive", purge_data ? "--delete-data" : ref,
                              purge_data ? ref : NULL, NULL};
        return run_argv(args, G_SUBPROCESS_FLAGS_NONE, out_error);
    }
    if (!valid_app_id(app_id)) {
        *out_error = g_strdup("Invalid application ID. Choose an ID shown by uapp --list.");
        return FALSE;
    }
    if (purge_data) {
        *out_error = g_strdup("Only Flatpak can verify which user data it owns. Use --uninstall to preserve your settings.");
        return FALSE;
    }

    __attribute__((cleanup(close_lock))) int registry_lock = lock_installs(out_error);
    if (registry_lock < 0) return FALSE;
    g_autofree char *base = get_uapps_base();
    g_autofree char *legacy = get_legacy_rpm_base();
    g_autofree char *app = g_build_filename(base, app_id, NULL);
    gboolean is_legacy = FALSE;
    if (!managed_app(app, app_id)) {
        g_free(g_steal_pointer(&app));
        app = g_build_filename(legacy, app_id, NULL);
        is_legacy = TRUE;
    }
    if (!managed_app(app, app_id)) {
        *out_error = g_strdup("No managed application with that ID.");
        return FALSE;
    }
    g_autofree char *apps = get_applications_dir();
    g_autofree char *desktop_name = g_strdup_printf(is_legacy ? "astro-rpm-%s.desktop" : "astro-uapp-%s.desktop", app_id);
    g_autofree char *desktop = g_build_filename(apps, desktop_name, NULL);
    g_autofree char *bin = get_bin_dir();
    g_autofree char *link = g_build_filename(bin, app_id, NULL);
    g_autofree char *expected = g_build_filename(app, "launcher.sh", NULL);
    g_autofree char *points_to = g_file_read_link(link, NULL);
    if (!remove_dir_recursive(app)) {
        *out_error = g_strdup("Could not remove the application files.");
        return FALSE;
    }

    gboolean removed = TRUE;
    if (desktop_owned(desktop, app_id) && g_unlink(desktop) != 0) removed = FALSE;
    if (g_strcmp0(points_to, expected) == 0 && g_unlink(link) != 0) removed = FALSE;
    if (!removed) {
        *out_error = g_strdup("App files were removed, but a desktop or command shortcut could not be removed.");
        return FALSE;
    }
    refresh_desktop_databases();
    return TRUE;
}

static void scan_apps_in_dir(const char *base_dir, const char *default_badge, GPtrArray *list) {
    if (!base_dir || !g_file_test(base_dir, G_FILE_TEST_IS_DIR)) return;
    GDir *dir = g_dir_open(base_dir, 0, NULL);
    if (!dir) return;

    const char *entry;
    while ((entry = g_dir_read_name(dir)) != NULL) {
        if (!valid_app_id(entry)) continue;
        char *app_dir = g_build_filename(base_dir, entry, NULL);
        char *meta_path = g_build_filename(app_dir, "metadata.ini", NULL);
        if (managed_app(app_dir, entry)) {
            GKeyFile *kf = g_key_file_new();
            if (g_key_file_load_from_file(kf, meta_path, G_KEY_FILE_NONE, NULL)) {
                InstalledApp *info = g_new0(InstalledApp, 1);
                info->app_id = g_key_file_get_string(kf, "App", "AppId", NULL);
                info->name = g_key_file_get_string(kf, "App", "Name", NULL);
                info->version = g_key_file_get_string(kf, "App", "Version", NULL);
                info->format_badge = g_key_file_get_string(kf, "App", "Format", NULL);
                if (!info->format_badge) info->format_badge = g_strdup(default_badge);
                info->summary = g_key_file_get_string(kf, "App", "Summary", NULL);
                info->icon_path = g_key_file_get_string(kf, "App", "IconPath", NULL);
                info->exec_path = g_key_file_get_string(kf, "App", "ExecPath", NULL);
                info->desktop_file = g_key_file_get_string(kf, "App", "DesktopFile", NULL);
                info->install_date = g_key_file_get_string(kf, "App", "InstallDate", NULL);
                info->size_bytes = g_key_file_get_int64(kf, "App", "SizeBytes", NULL);
                info->opt_dir = g_strdup(app_dir);
                g_ptr_array_add(list, info);
            }
            g_key_file_free(kf);
        }
        g_free(meta_path);
        g_free(app_dir);
    }
    g_dir_close(dir);
}

static void list_user_flatpaks(GPtrArray *list) {
    g_autofree char *flatpak = g_find_program_in_path("flatpak");
    if (!flatpak) return;
    const char *args[] = {flatpak, "list", "--user", "--app", "--columns=ref,name,version", NULL};
    g_autoptr(GSubprocess) child = g_subprocess_newv(args,
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, NULL);
    g_autofree char *output = NULL;
    if (!child || !g_subprocess_communicate_utf8(child, NULL, NULL, &output, NULL, NULL) ||
        !g_subprocess_get_successful(child)) return;
    g_auto(GStrv) rows = g_strsplit(output, "\n", -1);
    for (unsigned i = 0; rows[i]; i++) {
        g_auto(GStrv) parts = g_strsplit(rows[i], "\t", 3);
        unsigned count = g_strv_length(parts);
        if (!count || !valid_flatpak_ref(parts[0])) continue;
        InstalledApp *item = g_new0(InstalledApp, 1);
        item->flatpak_ref = g_strdup(parts[0]);
        item->app_id = g_strconcat("flatpak:", parts[0], NULL);
        item->exec_path = g_strdup(item->app_id);
        item->name = g_strdup(count > 1 && *parts[1] ? parts[1] : parts[0]);
        item->version = g_strdup(count > 2 && *parts[2] ? parts[2] : "—");
        item->format_badge = g_strdup("Flatpak");
        item->icon_path = find_flatpak_icon(parts[0]);
        g_ptr_array_add(list, item);
    }
}

static GPtrArray *load_installed_apps(void) {
    GPtrArray *list = g_ptr_array_new_with_free_func((GDestroyNotify)free_installed_app);
    char *uapps_base = get_uapps_base();
    char *legacy_base = get_legacy_rpm_base();
    scan_apps_in_dir(uapps_base, "Universal", list);
    scan_apps_in_dir(legacy_base, "RPM", list);
    list_user_flatpaks(list);
    g_free(uapps_base);
    g_free(legacy_base);
    return list;
}

// ----------------------------------------------------------------------------
// GUI Implementation (macOS Drag & Drop Style with GTK4 + Libadwaita)
// ----------------------------------------------------------------------------

static void refresh_installed_list(AppUI *ui);
static void start_async_install(AppUI *ui, const char *pkg_path);

static const char *CUSTOM_CSS =
    ".drop-zone {"
    "  border: 2px dashed alpha(@accent_color, 0.55);"
    "  border-radius: 22px;"
    "  background: linear-gradient(145deg, alpha(@accent_bg_color, 0.10), alpha(@card_bg_color, 0.85));"
    "  padding: 26px;"
    "  transition: all 200ms cubic-bezier(0.25, 0.46, 0.45, 0.94);"
    "}"
    ".drop-zone-active {"
    "  border: 2.5px solid @accent_color;"
    "  background: linear-gradient(145deg, alpha(@accent_bg_color, 0.28), alpha(@card_bg_color, 0.95));"
    "  box-shadow: 0 0 24px alpha(@accent_color, 0.35);"
    "}"
    ".mac-arrow {"
    "  font-size: 28px;"
    "  font-weight: 800;"
    "  color: @accent_color;"
    "}"
    ".drop-title {"
    "  font-size: 20px;"
    "  font-weight: 800;"
    "}"
    ".drop-subtitle {"
    "  font-size: 13px;"
    "  opacity: 0.80;"
    "}"
    ".fmt-pill {"
    "  background: alpha(@accent_bg_color, 0.18);"
    "  color: @accent_color;"
    "  border: 1px solid alpha(@accent_color, 0.35);"
    "  border-radius: 999px;"
    "  padding: 2px 10px;"
    "  font-weight: 700;"
    "  font-size: 11px;"
    "}"
    ".count-pill {"
    "  background: alpha(@accent_bg_color, 0.25);"
    "  color: @accent_color;"
    "  border-radius: 999px;"
    "  padding: 3px 12px;"
    "  font-weight: 700;"
    "  font-size: 12px;"
    "}"
    ".app-card-row {"
    "  padding: 6px 4px;"
    "}";

static void show_toast(AppUI *ui, const char *msg) {
    if (!ui || !ui->toast_overlay) return;
    AdwToast *toast = adw_toast_new(msg);
    adw_toast_set_timeout(toast, 4);
    adw_toast_overlay_add_toast(ui->toast_overlay, toast);
}

static gboolean on_progress_pulse(gpointer user_data) {
    AppUI *ui = (AppUI *)user_data;
    if (!ui->is_busy) return G_SOURCE_REMOVE;
    gtk_progress_bar_pulse(ui->progress_bar);
    return G_SOURCE_CONTINUE;
}

static void on_launch_app_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    const char *exec_path = (const char *)user_data;
    if (!exec_path || !*exec_path) return;
    const char *args[] = {exec_path, NULL, NULL, NULL, NULL};
    if (g_str_has_prefix(exec_path, "flatpak:")) {
        const char *ref = exec_path + strlen("flatpak:");
        if (!valid_flatpak_ref(ref)) return;
        args[0] = "flatpak";
        args[1] = "run";
        args[2] = "--user";
        args[3] = ref;
    }
    g_autoptr(GSubprocess) process = g_subprocess_newv(args, G_SUBPROCESS_FLAGS_NONE, NULL);
    (void)process;
}

typedef struct {
    AppUI *ui;
    char *app_id;
    char *app_name;
} UninstallActionCtx;

static void on_uninstall_dialog_response(AdwMessageDialog *dialog, const char *choice, gpointer user_data) {
    (void)dialog;
    UninstallActionCtx *ctx = (UninstallActionCtx *)user_data;

    if (!choice || strcmp(choice, "cancel") == 0) {
        g_free(ctx->app_id);
        g_free(ctx->app_name);
        g_free(ctx);
        return;
    }

    gboolean purge_data = (strcmp(choice, "purge") == 0);
    char *err = NULL;

    if (perform_universal_uninstall(ctx->app_id, purge_data, &err)) {
        char *msg = purge_data
            ? g_strdup_printf("Uninstalled %s and removed its Flatpak data", ctx->app_name)
            : g_strdup_printf("Uninstalled %s (user data & settings preserved)", ctx->app_name);
        show_toast(ctx->ui, msg);
        g_free(msg);
        refresh_installed_list(ctx->ui);
    } else {
        char *msg = g_strdup_printf("Uninstall failed: %s", err ? err : "Unknown error");
        show_toast(ctx->ui, msg);
        g_free(msg);
        g_free(err);
    }

    g_free(ctx->app_id);
    g_free(ctx->app_name);
    g_free(ctx);
}

static void on_uninstall_app_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    UninstallActionCtx *btn_ctx = (UninstallActionCtx *)user_data;
    if (!btn_ctx || !btn_ctx->ui) return;

    char *heading = g_strdup_printf("Uninstall %s?", btn_ctx->app_name);
    gboolean flatpak = g_str_has_prefix(btn_ctx->app_id, "flatpak:");
    GtkWidget *dlg = adw_message_dialog_new(GTK_WINDOW(btn_ctx->ui->window), heading, flatpak
        ? "Choose whether Flatpak should keep or remove this app’s data."
        : "This removes the managed app. Your personal settings and data will stay.");
    g_free(heading);
    adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dlg),
        "cancel", "Cancel", "keep", "Uninstall and Keep Data", NULL);
    if (flatpak) {
        adw_message_dialog_add_response(ADW_MESSAGE_DIALOG(dlg), "purge", "Uninstall and Delete Data");
        adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dlg), "purge", ADW_RESPONSE_DESTRUCTIVE);
    }
    adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dlg), "keep", ADW_RESPONSE_SUGGESTED);
    adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dlg), "keep");
    adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dlg), "cancel");

    UninstallActionCtx *async_ctx = g_new0(UninstallActionCtx, 1);
    async_ctx->ui = btn_ctx->ui;
    async_ctx->app_id = g_strdup(btn_ctx->app_id);
    async_ctx->app_name = g_strdup(btn_ctx->app_name);

    g_signal_connect(dlg, "response", G_CALLBACK(on_uninstall_dialog_response), async_ctx);
    gtk_window_present(GTK_WINDOW(dlg));
}

static void free_gstr_closure(gpointer data, GClosure *closure) {
    (void)closure;
    g_free(data);
}

static void free_uninstall_ctx(gpointer data, GClosure *closure) {
    (void)closure;
    UninstallActionCtx *ctx = (UninstallActionCtx *)data;
    if (!ctx) return;
    g_free(ctx->app_id);
    g_free(ctx->app_name);
    g_free(ctx);
}

static void refresh_installed_list(AppUI *ui) {
    if (!ui || !ui->installed_list) return;

    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(GTK_WIDGET(ui->installed_list))) != NULL) {
        gtk_list_box_remove(ui->installed_list, child);
    }

    GPtrArray *apps = load_installed_apps();
    char *badge_txt = g_strdup_printf("%u Installed", apps->len);
    gtk_label_set_text(GTK_LABEL(ui->count_badge), badge_txt);
    g_free(badge_txt);

    if (apps->len == 0) {
        AdwActionRow *empty_row = ADW_ACTION_ROW(adw_action_row_new());
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(empty_row), "No Applications Installed Yet");
        adw_action_row_set_subtitle(empty_row,
            "Drop a DEB, RPM, AppImage, Arch package, APK, Flatpak, or portable archive above.");
        GtkWidget *empty_icon = gtk_image_new_from_icon_name("package-x-generic-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(empty_icon), 32);
        adw_action_row_add_prefix(empty_row, empty_icon);
        gtk_list_box_append(ui->installed_list, GTK_WIDGET(empty_row));
        g_ptr_array_free(apps, TRUE);
        return;
    }

    for (guint i = 0; i < apps->len; i++) {
        InstalledApp *app = (InstalledApp *)g_ptr_array_index(apps, i);
        AdwActionRow *row = ADW_ACTION_ROW(adw_action_row_new());
        gtk_widget_add_css_class(GTK_WIDGET(row), "app-card-row");

        char *title_escaped = g_markup_escape_text(app->name ? app->name : app->app_id, -1);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title_escaped);
        g_free(title_escaped);

        char *sz = format_size(app->size_bytes);
        char *sub = g_strdup_printf("[%s]  •  v%s  •  %s  •  CLI: %s",
                                    app->format_badge ? app->format_badge : "App",
                                    app->version ? app->version : "1.0",
                                    sz,
                                    app->app_id);
        char *sub_escaped = g_markup_escape_text(sub, -1);
        adw_action_row_set_subtitle(row, sub_escaped);
        g_free(sub_escaped);
        g_free(sub);
        g_free(sz);

        GtkWidget *icon_img = NULL;
        if (app->icon_path && *app->icon_path && g_file_test(app->icon_path, G_FILE_TEST_IS_REGULAR)) {
            icon_img = gtk_image_new_from_file(app->icon_path);
        } else if (app->icon_path && *app->icon_path && !strchr(app->icon_path, '/')) {
            GdkDisplay *display = gdk_display_get_default();
            GtkIconTheme *theme = display ? gtk_icon_theme_get_for_display(display) : NULL;
            if (theme && gtk_icon_theme_has_icon(theme, app->icon_path)) {
                icon_img = gtk_image_new_from_icon_name(app->icon_path);
            }
        }
        if (!icon_img) {
            icon_img = gtk_image_new_from_icon_name("application-x-executable");
        }
        gtk_image_set_pixel_size(GTK_IMAGE(icon_img), 44);
        gtk_widget_set_margin_top(icon_img, 6);
        gtk_widget_set_margin_bottom(icon_img, 6);
        gtk_widget_set_margin_start(icon_img, 4);
        gtk_widget_set_margin_end(icon_img, 6);
        adw_action_row_add_prefix(row, icon_img);

        GtkWidget *btn_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_widget_set_valign(btn_box, GTK_ALIGN_CENTER);

        GtkWidget *launch_btn = gtk_button_new_with_label("Open");
        gtk_widget_add_css_class(launch_btn, "suggested-action");
        gtk_widget_add_css_class(launch_btn, "pill");
        g_signal_connect_data(launch_btn, "clicked",
                              G_CALLBACK(on_launch_app_clicked),
                              g_strdup(app->exec_path),
                              free_gstr_closure, 0);

        GtkWidget *uninstall_btn = gtk_button_new_from_icon_name("user-trash-symbolic");
        gtk_widget_set_tooltip_text(uninstall_btn, "Uninstall application");
        gtk_widget_add_css_class(uninstall_btn, "destructive-action");
        gtk_widget_add_css_class(uninstall_btn, "circular");

        UninstallActionCtx *uctx = g_new0(UninstallActionCtx, 1);
        uctx->ui = ui;
        uctx->app_id = g_strdup(app->app_id);
        uctx->app_name = g_strdup(app->name ? app->name : app->app_id);
        g_signal_connect_data(uninstall_btn, "clicked",
                              G_CALLBACK(on_uninstall_app_clicked),
                              uctx,
                              free_uninstall_ctx, 0);

        gtk_box_append(GTK_BOX(btn_box), launch_btn);
        gtk_box_append(GTK_BOX(btn_box), uninstall_btn);
        adw_action_row_add_suffix(row, btn_box);

        gtk_list_box_append(ui->installed_list, GTK_WIDGET(row));
    }

    g_ptr_array_free(apps, TRUE);
}

static void install_worker_thread(GTask *task, gpointer source_object, gpointer task_data, GCancellable *cancellable) {
    (void)source_object;
    (void)cancellable;
    InstallTaskData *td = (InstallTaskData *)task_data;

    td->success = perform_universal_install(
        td->pkg_path,
        &td->app_id,
        &td->app_name,
        &td->app_version,
        &td->format_badge,
        &td->icon_path,
        &td->is_update,
        &td->error_msg
    );
    g_task_return_boolean(task, td->success);
}

static void on_install_complete(GObject *source_object, GAsyncResult *res, gpointer user_data) {
    (void)source_object;
    (void)res;
    InstallTaskData *td = (InstallTaskData *)user_data;
    AppUI *ui = td->ui;

    ui->is_busy = FALSE;
    if (ui->pulse_timer_id > 0) {
        g_source_remove(ui->pulse_timer_id);
        ui->pulse_timer_id = 0;
    }

    gtk_stack_set_visible_child_name(GTK_STACK(ui->status_stack), "idle");

    if (td->success) {
        char *msg = g_strdup_printf("✓ %s [%s] (%s v%s) installed to Applications!",
                                    td->app_name,
                                    td->format_badge ? td->format_badge : "App",
                                    td->is_update ? "Updated" : "Installed",
                                    td->app_version);
        show_toast(ui, msg);
        g_free(msg);
        refresh_installed_list(ui);

        char *q_title = g_shell_quote(td->app_name);
        char *q_icon = g_shell_quote(td->icon_path ? td->icon_path : "package-x-generic");
        char *ncmd = g_strdup_printf(
            "notify-send -a 'Universal App Installer' -i %s %s 'Installed and added to your Applications grid!' >/dev/null 2>&1 || true",
            q_icon, q_title);
        int code = 0;
        char *out = run_cmd_capture(ncmd, &code);
        g_free(out);
        g_free(ncmd);
        g_free(q_title);
        g_free(q_icon);
    } else {
        char *msg = g_strdup_printf("Installation failed: %s", td->error_msg ? td->error_msg : "Unknown error");
        show_toast(ui, msg);
        g_free(msg);
    }

    g_free(td->pkg_path);
    g_free(td->app_id);
    g_free(td->app_name);
    g_free(td->app_version);
    g_free(td->format_badge);
    g_free(td->icon_path);
    g_free(td->error_msg);
    g_free(td);
}

static void start_async_install(AppUI *ui, const char *pkg_path) {
    if (ui->is_busy) {
        show_toast(ui, "An installation is already in progress...");
        return;
    }

    PackageFormat fmt = detect_package_format(pkg_path);
    if (fmt == PKG_FMT_UNKNOWN) {
        show_toast(ui, "Unsupported file. Drop .deb, .rpm, .AppImage, .pkg.tar.zst, .apk, .flatpak, .tar.*, or .zip");
        return;
    }

    ui->is_busy = TRUE;
    char *bn = g_path_get_basename(pkg_path);
    char *title = g_strdup_printf("Installing %s [%s]…", bn, format_to_badge(fmt));
    gtk_label_set_text(GTK_LABEL(ui->progress_title), title);
    gtk_label_set_text(GTK_LABEL(ui->progress_subtitle),
                       "Extracting payload, configuring multi-distro runtime & registering desktop icon…");
    g_free(title);
    g_free(bn);

    gtk_stack_set_visible_child_name(GTK_STACK(ui->status_stack), "progress");
    ui->pulse_timer_id = g_timeout_add(80, on_progress_pulse, ui);

    InstallTaskData *td = g_new0(InstallTaskData, 1);
    td->ui = ui;
    td->pkg_path = g_strdup(pkg_path);

    GTask *task = g_task_new(NULL, NULL, on_install_complete, td);
    g_task_set_task_data(task, td, NULL);
    g_task_run_in_thread(task, install_worker_thread);
    g_object_unref(task);
}

// Drag & Drop Handlers
typedef struct {
    AppUI *ui;
    char *path;
} ReviewPackage;

static void finish_review(AdwMessageDialog *dialog, const char *choice, gpointer data) {
    (void)dialog;
    ReviewPackage *review = data;
    review->ui->is_busy = FALSE;
    if (g_strcmp0(choice, "install") == 0) {
        start_async_install(review->ui, review->path);
    } else if (g_strcmp0(choice, "system") == 0) {
        g_autofree char *quoted = g_shell_quote(review->path);
        g_autofree char *command = g_strdup_printf("uapp --system %s", quoted);
        gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(review->ui->window)), command);
        show_toast(review->ui, "System install command copied. Run it in your terminal.");
    }
    g_free(review->path);
    g_free(review);
}

static void review_package(AppUI *ui, const char *path) {
    if (ui->is_busy) {
        show_toast(ui, "Another installation or review is in progress.");
        return;
    }
    PackageFormat format = detect_package_format(path);
    if (format == PKG_FMT_UNKNOWN) {
        show_toast(ui, "Unsupported package format.");
        return;
    }
    g_autofree char *name = g_path_get_basename(path);
    GStatBuf info;
    if (g_stat(path, &info) != 0 || !S_ISREG(info.st_mode)) {
        show_toast(ui, "Choose a local package file.");
        return;
    }
    g_autofree char *size = format_size(info.st_size);
    g_autofree char *text = g_strdup_printf(
        "%s\n\nFormat: %s\nSize: %s\nScope: your account\n\nOnly install packages from a publisher you trust. "
        "For a system install, use the native package manager through uapp --system in a terminal.",
        name, format_to_badge(format), size);
    GtkWidget *dialog = adw_message_dialog_new(GTK_WINDOW(ui->window), "Review package", text);
    adw_message_dialog_add_responses(ADW_MESSAGE_DIALOG(dialog), "cancel", "Cancel",
                                    "install", "Install for Me", NULL);
    if (can_install_system_package(path))
        adw_message_dialog_add_response(ADW_MESSAGE_DIALOG(dialog), "system", "Copy System Command");
    adw_message_dialog_set_close_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
    adw_message_dialog_set_default_response(ADW_MESSAGE_DIALOG(dialog), "cancel");
    adw_message_dialog_set_response_appearance(ADW_MESSAGE_DIALOG(dialog), "install", ADW_RESPONSE_SUGGESTED);
    ReviewPackage *review = g_new0(ReviewPackage, 1);
    review->ui = ui;
    review->path = g_canonicalize_filename(path, NULL);
    ui->is_busy = TRUE;
    g_signal_connect(dialog, "response", G_CALLBACK(finish_review), review);
    gtk_window_present(GTK_WINDOW(dialog));
}

static gboolean on_drop_accept(GtkDropTarget *target, const GValue *value, double x, double y, gpointer user_data) {
    (void)target; (void)x; (void)y;
    AppUI *ui = (AppUI *)user_data;
    gtk_widget_remove_css_class(ui->drop_box, "drop-zone-active");

    if (G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST)) {
        GdkFileList *flist = g_value_get_boxed(value);
        GSList *files = gdk_file_list_get_files(flist);
        if (files && files->data) {
            GFile *gfile = G_FILE(files->data);
            char *path = g_file_get_path(gfile);
            if (path) {
                review_package(ui, path);
                g_free(path);
                return TRUE;
            }
        }
    } else if (G_VALUE_HOLDS(value, G_TYPE_FILE)) {
        GFile *gfile = g_value_get_object(value);
        if (gfile) {
            char *path = g_file_get_path(gfile);
            if (path) {
                review_package(ui, path);
                g_free(path);
                return TRUE;
            }
        }
    }
    return FALSE;
}

static GdkDragAction on_drop_enter(GtkDropTarget *target, double x, double y, gpointer user_data) {
    (void)target; (void)x; (void)y;
    AppUI *ui = (AppUI *)user_data;
    gtk_widget_add_css_class(ui->drop_box, "drop-zone-active");
    return GDK_ACTION_COPY;
}

static void on_drop_leave(GtkDropTarget *target, gpointer user_data) {
    (void)target;
    AppUI *ui = (AppUI *)user_data;
    gtk_widget_remove_css_class(ui->drop_box, "drop-zone-active");
}

static void on_file_dialog_ready(GtkNativeDialog *dialog, int response, gpointer user_data) {
    AppUI *ui = (AppUI *)user_data;
    GFile *file = response == GTK_RESPONSE_ACCEPT
        ? gtk_file_chooser_get_file(GTK_FILE_CHOOSER(dialog)) : NULL;
    if (file) {
        char *path = g_file_get_path(file);
        if (path) {
            review_package(ui, path);
            g_free(path);
        }
        g_object_unref(file);
    }
    g_object_unref(dialog);
}

static void on_browse_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppUI *ui = (AppUI *)user_data;
    GtkFileChooserNative *dialog = gtk_file_chooser_native_new("Choose Linux Package",
        GTK_WINDOW(ui->window), GTK_FILE_CHOOSER_ACTION_OPEN, "Review", "Cancel");

    GtkFileFilter *filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "All Linux App Packages (.deb, .rpm, .AppImage, .pkg.tar.zst, .apk, .flatpak, .tar.*, .zip)");
    const char *patterns[] = {
        "*.rpm", "*.RPM", "*.deb", "*.DEB", "*.AppImage", "*.appimage",
        "*.pkg.tar.zst", "*.pkg.tar.xz", "*.apk", "*.flatpak",
        "*.tar.gz", "*.tgz", "*.tar.xz", "*.txz", "*.tar.bz2", "*.tar.zst", "*.zip", NULL
    };
    for (int i = 0; patterns[i]; i++) {
        gtk_file_filter_add_pattern(filter, patterns[i]);
    }

    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(dialog), filter);
    g_object_unref(filter);

    char *dl_dir = g_build_filename(g_get_home_dir(), "Downloads", NULL);
    if (g_file_test(dl_dir, G_FILE_TEST_IS_DIR)) {
        GFile *init_folder = g_file_new_for_path(dl_dir);
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dialog), init_folder, NULL);
        g_object_unref(init_folder);
    }
    g_free(dl_dir);

    g_signal_connect(dialog, "response", G_CALLBACK(on_file_dialog_ready), ui);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(dialog));
}

static char *PENDING_STARTUP_PKG = NULL;

static gboolean trigger_startup_pkg(gpointer user_data) {
    AppUI *ui = (AppUI *)user_data;
    if (PENDING_STARTUP_PKG) {
        review_package(ui, PENDING_STARTUP_PKG);
        g_free(PENDING_STARTUP_PKG);
        PENDING_STARTUP_PKG = NULL;
    }
    return G_SOURCE_REMOVE;
}

static void on_info_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    AppUI *ui = (AppUI *)user_data;

    AdwAboutWindow *about = ADW_ABOUT_WINDOW(adw_about_window_new());
    adw_about_window_set_application_name(about, "Universal Linux App Installer");
    adw_about_window_set_application_icon(about, "com.astro.UniversalAppInstaller");
    adw_about_window_set_developer_name(about, "Saurav Kumar (@cyberhavik)");
    adw_about_window_set_version(about, "v" UAPP_VERSION);
    adw_about_window_set_comments(about,
        "macOS-Style Drag & Drop Universal Linux Package Installer & Uninstaller (.deb, .rpm, .AppImage, .pkg.tar.zst, .apk, .flatpak, .tar.gz) — Built in Native C with GTK4 & Libadwaita.");
    adw_about_window_set_website(about, "https://github.com/cyberhavik/universal-linux-app-installer");
    adw_about_window_set_issue_url(about, "https://github.com/cyberhavik/universal-linux-app-installer/issues");
    adw_about_window_set_support_url(about, "https://github.com/cyberhavik");
    adw_about_window_set_copyright(about, "© 2026 Saurav Kumar (cyberhavik)");
    adw_about_window_set_license_type(about, GTK_LICENSE_MIT_X11);

    adw_about_window_add_link(about, "GitHub Profile (@cyberhavik)", "https://github.com/cyberhavik");
    adw_about_window_add_link(about, "Universal Linux App Installer Repository", "https://github.com/cyberhavik/universal-linux-app-installer");

    const char *devs[] = { "Saurav Kumar (cyberhavik) https://github.com/cyberhavik", NULL };
    adw_about_window_set_developers(about, devs);

    gtk_window_set_transient_for(GTK_WINDOW(about), GTK_WINDOW(ui->window));
    gtk_window_set_modal(GTK_WINDOW(about), TRUE);
    gtk_window_present(GTK_WINDOW(about));
}

static gboolean on_close_request(GtkWindow *window, gpointer data) {
    (void)window;
    AppUI *ui = data;
    return ui->is_busy;
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    AppUI *ui = (AppUI *)user_data;
    ui->app = app;

    GtkCssProvider *provider = gtk_css_provider_new();
#if GTK_CHECK_VERSION(4, 12, 0)
    gtk_css_provider_load_from_string(provider, CUSTOM_CSS);
#else
    gtk_css_provider_load_from_data(provider, CUSTOM_CSS, -1);
#endif
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(provider);

    ui->window = ADW_APPLICATION_WINDOW(adw_application_window_new(app));
    gtk_window_set_title(GTK_WINDOW(ui->window), "Universal Linux App Installer");
    gtk_window_set_default_size(GTK_WINDOW(ui->window), 700, 650);
    g_signal_connect(ui->window, "close-request", G_CALLBACK(on_close_request), ui);

    GtkWidget *layout = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    AdwHeaderBar *header = ADW_HEADER_BAR(adw_header_bar_new());

    // Header browse button
    GtkWidget *header_open_btn = gtk_button_new_from_icon_name("document-open-symbolic");
    gtk_widget_set_tooltip_text(header_open_btn, "Browse Any Linux Package");
    g_signal_connect(header_open_btn, "clicked", G_CALLBACK(on_browse_clicked), ui);
    adw_header_bar_pack_start(header, header_open_btn);

    // Circled 'i' Info / About Developer & GitHub button (next to Folder button & also visible in header)
    GtkWidget *info_btn = gtk_button_new_from_icon_name("dialog-information-symbolic");
    gtk_widget_set_tooltip_text(info_btn, "About Developer & GitHub Repository (Saurav Kumar • @cyberhavik)");
    gtk_widget_add_css_class(info_btn, "circular");
    g_signal_connect(info_btn, "clicked", G_CALLBACK(on_info_clicked), ui);
    adw_header_bar_pack_start(header, info_btn);

    ui->count_badge = gtk_label_new("0 Installed");
    gtk_widget_add_css_class(ui->count_badge, "count-pill");
    adw_header_bar_pack_end(header, ui->count_badge);

    gtk_box_append(GTK_BOX(layout), GTK_WIDGET(header));

    ui->toast_overlay = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    GtkWidget *scrolled = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);

    AdwClamp *clamp = ADW_CLAMP(adw_clamp_new());
    adw_clamp_set_maximum_size(clamp, 640);
    gtk_widget_set_margin_top(GTK_WIDGET(clamp), 20);
    gtk_widget_set_margin_bottom(GTK_WIDGET(clamp), 28);
    gtk_widget_set_margin_start(GTK_WIDGET(clamp), 20);
    gtk_widget_set_margin_end(GTK_WIDGET(clamp), 20);

    GtkWidget *main_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 22);

    // 1. Universal macOS-Style Drag & Drop Zone
    ui->drop_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(ui->drop_box, "drop-zone");

    ui->status_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(ui->status_stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);

    ui->idle_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_halign(ui->idle_page, GTK_ALIGN_CENTER);

    GtkWidget *graphic_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 26);
    gtk_widget_set_halign(graphic_row, GTK_ALIGN_CENTER);

    GtkWidget *pkg_icon = gtk_image_new_from_icon_name("package-x-generic");
    gtk_image_set_pixel_size(GTK_IMAGE(pkg_icon), 64);

    GtkWidget *arrow_lbl = gtk_label_new("━━━▶");
    gtk_widget_add_css_class(arrow_lbl, "mac-arrow");

    GtkWidget *apps_icon = gtk_image_new_from_icon_name("system-software-install");
    gtk_image_set_pixel_size(GTK_IMAGE(apps_icon), 64);

    gtk_box_append(GTK_BOX(graphic_row), pkg_icon);
    gtk_box_append(GTK_BOX(graphic_row), arrow_lbl);
    gtk_box_append(GTK_BOX(graphic_row), apps_icon);

    GtkWidget *drop_title = gtk_label_new("Drop a Linux Package Here");
    gtk_widget_add_css_class(drop_title, "drop-title");

    // Supported format pills row
    GtkWidget *pills_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(pills_row, GTK_ALIGN_CENTER);
    const char *pill_labels[] = {".deb", ".rpm", ".AppImage", ".pkg.tar.zst", ".apk", ".flatpak", ".tar.gz / .zip", NULL};
    for (int i = 0; pill_labels[i]; i++) {
        GtkWidget *p = gtk_label_new(pill_labels[i]);
        gtk_widget_add_css_class(p, "fmt-pill");
        gtk_box_append(GTK_BOX(pills_row), p);
    }

    GtkWidget *drop_sub = gtk_label_new("Review and install compatible packages for your account");
    gtk_widget_add_css_class(drop_sub, "drop-subtitle");
    gtk_label_set_wrap(GTK_LABEL(drop_sub), TRUE);
    gtk_label_set_justify(GTK_LABEL(drop_sub), GTK_JUSTIFY_CENTER);

    GtkWidget *browse_btn = gtk_button_new_with_label("Or Choose Package File…");
    gtk_widget_add_css_class(browse_btn, "suggested-action");
    gtk_widget_add_css_class(browse_btn, "pill");
    gtk_widget_set_halign(browse_btn, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(browse_btn, 4);
    g_signal_connect(browse_btn, "clicked", G_CALLBACK(on_browse_clicked), ui);

    gtk_box_append(GTK_BOX(ui->idle_page), graphic_row);
    gtk_box_append(GTK_BOX(ui->idle_page), drop_title);
    gtk_box_append(GTK_BOX(ui->idle_page), pills_row);
    gtk_box_append(GTK_BOX(ui->idle_page), drop_sub);
    gtk_box_append(GTK_BOX(ui->idle_page), browse_btn);

    ui->progress_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_valign(ui->progress_page, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_top(ui->progress_page, 18);
    gtk_widget_set_margin_bottom(ui->progress_page, 18);

    ui->progress_title = gtk_label_new("Installing Application…");
    gtk_widget_add_css_class(ui->progress_title, "drop-title");

    ui->progress_subtitle = gtk_label_new("Extracting payload and registering icon…");
    gtk_widget_add_css_class(ui->progress_subtitle, "drop-subtitle");

    ui->progress_bar = GTK_PROGRESS_BAR(gtk_progress_bar_new());
    gtk_progress_bar_set_pulse_step(ui->progress_bar, 0.08);
    gtk_widget_set_margin_start(GTK_WIDGET(ui->progress_bar), 32);
    gtk_widget_set_margin_end(GTK_WIDGET(ui->progress_bar), 32);

    gtk_box_append(GTK_BOX(ui->progress_page), ui->progress_title);
    gtk_box_append(GTK_BOX(ui->progress_page), GTK_WIDGET(ui->progress_bar));
    gtk_box_append(GTK_BOX(ui->progress_page), ui->progress_subtitle);

    gtk_stack_add_named(GTK_STACK(ui->status_stack), ui->idle_page, "idle");
    gtk_stack_add_named(GTK_STACK(ui->status_stack), ui->progress_page, "progress");
    gtk_box_append(GTK_BOX(ui->drop_box), ui->status_stack);

    GtkDropTarget *drop_target = gtk_drop_target_new(G_TYPE_INVALID, GDK_ACTION_COPY);
    GType drop_types[2] = { GDK_TYPE_FILE_LIST, G_TYPE_FILE };
    gtk_drop_target_set_gtypes(drop_target, drop_types, 2);
    g_signal_connect(drop_target, "enter", G_CALLBACK(on_drop_enter), ui);
    g_signal_connect(drop_target, "leave", G_CALLBACK(on_drop_leave), ui);
    g_signal_connect(drop_target, "drop", G_CALLBACK(on_drop_accept), ui);
    gtk_widget_add_controller(ui->drop_box, GTK_EVENT_CONTROLLER(drop_target));

    gtk_box_append(GTK_BOX(main_vbox), ui->drop_box);

    // 2. Installed Applications List
    AdwPreferencesGroup *installed_group = ADW_PREFERENCES_GROUP(adw_preferences_group_new());
    adw_preferences_group_set_title(installed_group, "Installed Applications");
    adw_preferences_group_set_description(installed_group,
        "Open or remove apps managed by uapp and user-installed Flatpaks.");

    ui->installed_list = GTK_LIST_BOX(gtk_list_box_new());
    gtk_list_box_set_selection_mode(ui->installed_list, GTK_SELECTION_NONE);
    gtk_widget_add_css_class(GTK_WIDGET(ui->installed_list), "boxed-list");
    adw_preferences_group_add(installed_group, GTK_WIDGET(ui->installed_list));

    gtk_box_append(GTK_BOX(main_vbox), GTK_WIDGET(installed_group));

    adw_clamp_set_child(clamp, main_vbox);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), GTK_WIDGET(clamp));
    adw_toast_overlay_set_child(ui->toast_overlay, scrolled);
    gtk_widget_set_vexpand(GTK_WIDGET(ui->toast_overlay), TRUE);
    gtk_box_append(GTK_BOX(layout), GTK_WIDGET(ui->toast_overlay));
    adw_application_window_set_content(ui->window, layout);

    refresh_installed_list(ui);
    gtk_window_present(GTK_WINDOW(ui->window));

    if (PENDING_STARTUP_PKG) {
        g_idle_add(trigger_startup_pkg, ui);
    }
}

// ----------------------------------------------------------------------------
// CLI Mode + Entrypoint
// ----------------------------------------------------------------------------

static void print_cli_help(void) {
    printf("\033[1;36m╭──────────────────────────────────────────────────────────────────────╮\033[0m\n");
    printf("\033[1;36m│\033[0m  \033[1;35muapp\033[0m — Universal Linux Drag & Drop App Installer (Native C / GTK4)  \033[1;36m│\033[0m\n");
    printf("\033[1;36m╰──────────────────────────────────────────────────────────────────────╯\033[0m\n");
    printf("  \033[1;33mSupported package formats (host compatibility varies):\033[0m\n");
    printf("    • \033[1;32m.deb\033[0m          (Ubuntu, Debian, Mint, Pop!_OS)\n");
    printf("    • \033[1;32m.rpm\033[0m          (Fedora, RHEL, openSUSE)\n");
    printf("    • \033[1;32m.AppImage\033[0m     (Universal AppImage with desktop launcher)\n");
    printf("    • \033[1;32m.pkg.tar.zst\033[0m  (Arch Linux, Manjaro, CachyOS packages)\n");
    printf("    • \033[1;32m.apk\033[0m          (Alpine / Chimera Linux packages)\n");
    printf("    • \033[1;32m.flatpak\033[0m      (Single-file Flatpak bundles)\n");
    printf("    • \033[1;32m.tar.* / .zip\033[0m (Portable Linux application tarballs & archives)\n\n");
    printf("  \033[1;33mUsage:\033[0m\n");
    printf("    uapp                              Launch Universal Drag & Drop GUI\n");
    printf("    uapp <package_file>               Review a package in the GUI\n");
    printf("    uapp --cli <package_file>         Install package silently in terminal\n");
    printf("    uapp --system-plan <file>         Preview native system installation\n");
    printf("    uapp --system <file>              Install native package with sudo or doas\n");
    printf("    uapp --list                       List all installed applications\n");
    printf("    uapp --uninstall <app_id>         Uninstall app (keep user data & login)\n");
    printf("    uapp --purge <app_id>             Remove a user Flatpak and its Flatpak data\n");
    printf("    uapp -h, --h, --help              Show this help message\n");
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        g_print("uapp %s\n", UAPP_VERSION);
        return 0;
    }
    if (argc >= 2 && (strcmp(argv[1], "--system") == 0 || strcmp(argv[1], "--system-plan") == 0)) {
        if (argc != 3) {
            g_printerr("Usage: uapp %s <native-package>\n", argv[1]);
            return 1;
        }
        return system_install(argv[2], strcmp(argv[1], "--system-plan") == 0);
    }
    if (geteuid() == 0 && !(argc == 2 && g_str_has_suffix(argv[1], "help"))) {
        g_printerr("Open uapp as your regular user. Use uapp --system for package-manager sudo.\n");
        return 1;
    }
    g_autofree char *absolute_package = NULL;

    if (argc >= 2) {
        const char *arg1 = argv[1];
        if (strcmp(arg1, "-h") == 0 || strcmp(arg1, "--h") == 0 ||
            strcmp(arg1, "--help") == 0 || strcmp(arg1, "help") == 0) {
            print_cli_help();
            return 0;
        }
        if (strcmp(arg1, "--list") == 0 || strcmp(arg1, "-l") == 0) {
            GPtrArray *apps = load_installed_apps();
            if (apps->len == 0) {
                printf("No applications installed yet.\n");
            } else {
                printf("\033[1;36m%-16s %-10s %-22s %-14s %s\033[0m\n", "APP ID", "FORMAT", "NAME", "VERSION", "EXEC");
                for (guint i = 0; i < apps->len; i++) {
                    InstalledApp *a = (InstalledApp *)g_ptr_array_index(apps, i);
                    printf("\033[1;32m%-16s\033[0m %-10s %-22s %-14s %s\n",
                           a->app_id ? a->app_id : "-",
                           a->format_badge ? a->format_badge : "App",
                           a->name ? a->name : "-",
                           a->version ? a->version : "-",
                           a->exec_path ? a->exec_path : "-");
                }
            }
            g_ptr_array_free(apps, TRUE);
            return 0;
        }
        if (strcmp(arg1, "--uninstall") == 0 || strcmp(arg1, "--remove") == 0 ||
            strcmp(arg1, "--purge") == 0) {
            if (argc < 3) {
                fprintf(stderr, "Usage: uapp %s <app_id> [--purge]\n", arg1);
                return 1;
            }
            gboolean purge = (strcmp(arg1, "--purge") == 0) ||
                             (argc >= 4 && strcmp(argv[3], "--purge") == 0);
            char *err = NULL;
            if (perform_universal_uninstall(argv[2], purge, &err)) {
                if (purge) {
                    printf("\033[1;32m[SUCCESS]\033[0m Uninstalled '%s' and removed its Flatpak data.\n", argv[2]);
                } else {
                    printf("\033[1;32m[SUCCESS]\033[0m Uninstalled '%s' (user data & settings preserved).\n", argv[2]);
                }
                return 0;
            } else {
                fprintf(stderr, "\033[1;31m[ERROR]\033[0m %s\n", err ? err : "Uninstall failed");
                g_free(err);
                return 1;
            }
        }
        if (strcmp(arg1, "--cli") == 0 || strcmp(arg1, "--install") == 0) {
            if (argc < 3) {
                fprintf(stderr, "Usage: uapp --cli <package_file>\n");
                return 1;
            }
            char *app_id = NULL, *name = NULL, *ver = NULL, *badge = NULL, *icon = NULL, *err = NULL;
            gboolean is_upd = FALSE;
            printf("\033[1;34m==>\033[0m Installing \033[1m%s\033[0m into user space (no root required)...\n", argv[2]);
            absolute_package = g_canonicalize_filename(argv[2], NULL);
            if (perform_universal_install(absolute_package, &app_id, &name, &ver, &badge, &icon, &is_upd, &err)) {
                printf("\033[1;32m[SUCCESS]\033[0m %s %s [%s] (v%s) as desktop app!\n",
                       is_upd ? "Updated" : "Installed", name, badge ? badge : "App", ver);
                if (app_id) printf("  • App ID : %s\n  • Format : %s\n", app_id, badge ? badge : "App");
                else puts("  Use uapp --list to see the installed Flatpak reference.");
                g_free(app_id); g_free(name); g_free(ver); g_free(badge); g_free(icon);
                return 0;
            } else {
                fprintf(stderr, "\033[1;31m[ERROR]\033[0m %s\n", err ? err : "Install failed");
                g_free(err);
                return 1;
            }
        }

        if (g_file_test(arg1, G_FILE_TEST_IS_REGULAR)) {
            GFile *gf = g_file_new_for_commandline_arg(arg1);
            PENDING_STARTUP_PKG = g_file_get_path(gf);
            g_object_unref(gf);
        }
    }

    adw_init();
    AppUI ui = {0};
    GtkApplication *app = gtk_application_new("com.astro.UniversalAppInstaller", G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), &ui);

    int status = g_application_run(G_APPLICATION(app), 1, argv);
    g_object_unref(app);
    return status;
}
