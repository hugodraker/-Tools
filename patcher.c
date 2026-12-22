/*
 * patcher.c - Interactive Win32/C in-place patch shell
 *
 * Build (MinGW / GCC on Windows):
 *   gcc -O2 -Wall -Wextra -o patcher.exe patcher.c
 *
 * Usage:
 *   patcher.exe [file]
 *   If no file is given, starts empty; open a file with :open <file>
 *   or by pasting a unified diff header (--- <file> / +++ <file>).
 *
 * Paste modes (end input with a single '.' line):
 *   1) Unified diff hunks:
 *        --- path/to/file.c
 *        +++ path/to/file.c
 *        @@ ...
 *      - Opens --- <file> from the current folder if different from active file.
 *      - If +++ <file> specifies a different file, writes changes to the prior
 *        (---) file.
 *   2) Search/replace blocks:
 *        OLD:
 *        <lines>
 *        ---
 *        NEW:
 *        <lines>
 *        END
 *   3) Commands: :open <file>, :list, :undo, :save [file], :quit
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PATCHES 128

typedef struct {
    char *name;
    char *old_text;
    char *new_text;
} PatchEntry;

static char g_file_path[512] = "";
static char g_target_path[512] = "";
static char *g_buf = NULL;
static size_t g_len = 0;
static int g_dirty = 0;

static char *g_prev_buf = NULL;
static size_t g_prev_len = 0;
static int g_prev_dirty = 0;

static PatchEntry g_history[MAX_PATCHES];
static int g_history_count = 0;

static char *xstrdup(const char *s) {
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1);
    if (p) memcpy(p, s, n + 1);
    return p;
}

static char *read_file_all(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    long sz;
    char *buf;
    size_t got;
    if (!fp) {
        perror(path);
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    sz = ftell(fp);
    if (sz < 0) { fclose(fp); return NULL; }
    rewind(fp);
    buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[got] = '\0';
    if (out_len) *out_len = got;
    return buf;
}

static int write_file_all(const char *path, const char *data, size_t len) {
    FILE *fp = fopen(path, "wb");
    size_t put;
    if (!fp) {
        perror(path);
        return 0;
    }
    put = fwrite(data, 1, len, fp);
    fclose(fp);
    return put == len;
}

static void trim_crlf(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) {
        s[--n] = '\0';
    }
}

static void parse_diff_path(const char *line, char *dst, size_t dst_cap) {
    const char *p = line + 3;
    size_t len = 0;
    dst[0] = '\0';
    while (*p == ' ' || *p == '\t') p++;
    if ((p[0] == 'a' || p[0] == 'b') && p[1] == '/') p += 2;
    while (p[len] && p[len] != '\t' && p[len] != '\r' && p[len] != '\n') len++;
    while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t')) len--;
    if (len >= dst_cap) len = dst_cap - 1;
    memcpy(dst, p, len);
    dst[len] = '\0';
}

static int open_file_in_cwd(const char *path, int flush_dirty) {
    size_t new_len = 0;
    char *new_buf;

    if (!path || path[0] == '\0') return 0;

    if (flush_dirty && g_buf && g_dirty && g_file_path[0] != '\0') {
        if (write_file_all(g_file_path, g_buf, g_len)) {
            printf("[OK] Auto-saved %s (%zu bytes)\n", g_file_path, g_len);
            g_dirty = 0;
        }
    }

    new_buf = read_file_all(path, &new_len);
    if (!new_buf) return 0;

    free(g_buf);
    free(g_prev_buf);
    g_buf = new_buf;
    g_len = new_len;
    g_prev_buf = NULL;
    g_prev_len = 0;
    g_dirty = 0;
    g_prev_dirty = 0;

    snprintf(g_file_path, sizeof(g_file_path), "%s", path);
    snprintf(g_target_path, sizeof(g_target_path), "%s", path);
    printf("[OK] Opened %s (%zu bytes)\n", g_file_path, g_len);
    return 1;
}

static int replace_first(char **buf, size_t *len, const char *old_s, const char *new_s) {
    char *pos;
    size_t old_len, new_len, pre_len, suf_len, total;
    char *out;

    if (!old_s || old_s[0] == '\0') return 0;
    pos = strstr(*buf, old_s);
    if (!pos) return 0;

    old_len = strlen(old_s);
    new_len = strlen(new_s);
    pre_len = (size_t)(pos - *buf);
    suf_len = *len - pre_len - old_len;
    total = pre_len + new_len + suf_len;

    out = (char *)malloc(total + 1);
    if (!out) return -1;

    memcpy(out, *buf, pre_len);
    memcpy(out + pre_len, new_s, new_len);
    memcpy(out + pre_len + new_len, pos + old_len, suf_len);
    out[total] = '\0';

    free(*buf);
    *buf = out;
    *len = total;
    return 1;
}

static void record_history(const char *name, const char *old_s, const char *new_s) {
    if (g_history_count < MAX_PATCHES) {
        g_history[g_history_count].name = xstrdup(name ? name : "patch");
        g_history[g_history_count].old_text = xstrdup(old_s);
        g_history[g_history_count].new_text = xstrdup(new_s);
        g_history_count++;
    }
}

static void snapshot_undo(void) {
    free(g_prev_buf);
    g_prev_buf = (char *)malloc(g_len + 1);
    if (g_prev_buf) {
        memcpy(g_prev_buf, g_buf, g_len + 1);
        g_prev_len = g_len;
        g_prev_dirty = g_dirty;
    }
}

static int apply_patch_entry(const char *name, const char *old_s, const char *new_s) {
    int rc;
    if (!g_buf) {
        printf("[ERR] No file open. Use :open <file> or a --- <file> header.\n");
        return 0;
    }
    snapshot_undo();
    rc = replace_first(&g_buf, &g_len, old_s, new_s);
    if (rc > 0) {
        g_dirty = 1;
        record_history(name, old_s, new_s);
        printf("[OK] %s\n", name);
        return 1;
    }
    if (rc < 0) {
        fprintf(stderr, "[ERR] Out of memory applying %s\n", name);
        return -1;
    }
    printf("[MISS] %s (anchor not found)\n", name);
    return 0;
}

/* Parses a pasted unified diff block (--- / +++ / @@ hunks).
 * Opens --- <file> in current folder if different; if +++ <file> differs,
 * writes changes to the prior (---) file. */
static int apply_unified_diff_block(const char *block) {
    char *copy = xstrdup(block);
    char *line;
    char src_path[512] = {0};
    char dst_path[512] = {0};
    int have_src = 0, have_dst = 0;
    size_t old_cap = 1024, new_cap = 1024, old_len = 0, new_len = 0;
    char *old_s = (char *)malloc(old_cap);
    char *new_s = (char *)malloc(new_cap);
    int saw_hunk = 0, applied = 0;

    if (!copy || !old_s || !new_s) {
        free(copy); free(old_s); free(new_s);
        return -1;
    }
    old_s[0] = '\0';
    new_s[0] = '\0';

    for (line = copy; *line; ) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        trim_crlf(line);

        if (strncmp(line, "diff ", 5) == 0) {
            /* header */
        } else if (strncmp(line, "---", 3) == 0) {
            parse_diff_path(line, src_path, sizeof(src_path));
            have_src = (src_path[0] != '\0');
            if (have_src && strcmp(src_path, g_file_path) != 0) {
                open_file_in_cwd(src_path, 1);
            }
            if (have_src) {
                snprintf(g_target_path, sizeof(g_target_path), "%s", src_path);
            }
        } else if (strncmp(line, "+++", 3) == 0) {
            parse_diff_path(line, dst_path, sizeof(dst_path));
            have_dst = (dst_path[0] != '\0');
            if (have_src && have_dst && strcmp(dst_path, src_path) != 0) {
                printf("[INFO] +++ %s differs from --- %s; writing changes to %s\n",
                       dst_path, src_path, src_path);
                snprintf(g_target_path, sizeof(g_target_path), "%s", src_path);
            } else if (have_src) {
                snprintf(g_target_path, sizeof(g_target_path), "%s", src_path);
            }
        } else if (strncmp(line, "@@", 2) == 0) {
            if (saw_hunk && (old_len > 0 || new_len > 0)) {
                if (apply_patch_entry("diff hunk", old_s, new_s) > 0) applied++;
                old_len = 0; new_len = 0; old_s[0] = '\0'; new_s[0] = '\0';
            }
            saw_hunk = 1;
        } else if (saw_hunk) {
            char prefix = line[0];
            const char *body = (prefix == '-' || prefix == '+' || prefix == ' ') ? (line + 1) : line;
            size_t blen = strlen(body);

            if (prefix == '-' || prefix == ' ') {
                if (old_len + blen + 2 >= old_cap) {
                    old_cap = (old_cap + blen + 64) * 2;
                    old_s = (char *)realloc(old_s, old_cap);
                }
                memcpy(old_s + old_len, body, blen);
                old_len += blen;
                old_s[old_len++] = '\n';
                old_s[old_len] = '\0';
            }
            if (prefix == '+' || prefix == ' ') {
                if (new_len + blen + 2 >= new_cap) {
                    new_cap = (new_cap + blen + 64) * 2;
                    new_s = (char *)realloc(new_s, new_cap);
                }
                memcpy(new_s + new_len, body, blen);
                new_len += blen;
                new_s[new_len++] = '\n';
                new_s[new_len] = '\0';
            }
        }

        if (!nl) break;
        line = nl + 1;
    }

    if (saw_hunk && (old_len > 0 || new_len > 0)) {
        if (old_len > 0 && old_s[old_len - 1] == '\n') old_s[--old_len] = '\0';
        if (new_len > 0 && new_s[new_len - 1] == '\n') new_s[--new_len] = '\0';
        if (apply_patch_entry("diff hunk", old_s, new_s) > 0) applied++;
    }

    if (applied > 0 && g_buf && g_dirty && g_target_path[0] != '\0') {
        if (write_file_all(g_target_path, g_buf, g_len)) {
            printf("[OK] Wrote %s (%zu bytes)\n", g_target_path, g_len);
            g_dirty = 0;
        }
    }

    free(copy);
    free(old_s);
    free(new_s);
    return applied;
}

static void print_help(void) {
    printf("Commands:\n");
    printf("  :open <file>       Open file from current folder\n");
    printf("  :list              Show applied patches in this session\n");
    printf("  :undo              Revert the last patch operation\n");
    printf("  :save [path]       Save file (defaults to target/active file)\n");
    printf("  :quit              Exit shell\n");
    printf("Paste modes (end input with a single '.' line):\n");
    printf("  1) Unified diff (--- file / +++ file / @@ ...)\n");
    printf("  2) OLD: / --- / NEW: / END block\n");
}

int main(int argc, char **argv) {
    char line[4096];

    if (argc > 1 && argv[1][0] != '\0') {
        open_file_in_cwd(argv[1], 0);
    } else {
        printf("[INFO] No file loaded. Use :open <file> or paste a --- <file> diff header.\n");
    }
    print_help();

    while (1) {
        printf("\npatch> ");
        fflush(stdout);
        if (!fgets(line, sizeof(line), stdin)) break;
        trim_crlf(line);

        if (line[0] == '\0') continue;
        if (strcmp(line, ":quit") == 0 || strcmp(line, ":q") == 0) break;
        if (strcmp(line, ":help") == 0 || strcmp(line, ":h") == 0) { print_help(); continue; }
        if (strncmp(line, ":open ", 6) == 0 && line[6] != '\0') {
            open_file_in_cwd(line + 6, 1);
            continue;
        }
        if (strcmp(line, ":list") == 0) {
            int i;
            for (i = 0; i < g_history_count; i++) {
                printf("  %d. %s\n", i + 1, g_history[i].name);
            }
            if (g_history_count == 0) printf("  (none)\n");
            continue;
        }
        if (strcmp(line, ":undo") == 0) {
            if (g_prev_buf) {
                char *tmp = g_buf; size_t tlen = g_len; int tdirty = g_dirty;
                g_buf = g_prev_buf; g_len = g_prev_len; g_dirty = g_prev_dirty;
                g_prev_buf = tmp; g_prev_len = tlen; g_prev_dirty = tdirty;
                printf("[OK] Reverted last patch\n");
            } else {
                printf("[INFO] Nothing to undo\n");
            }
            continue;
        }
        if (strncmp(line, ":save", 5) == 0) {
            const char *target = g_target_path[0] ? g_target_path : g_file_path;
            if (line[5] == ' ' && line[6] != '\0') target = line + 6;
            if (!g_buf || target[0] == '\0') {
                printf("[ERR] No file loaded to save.\n");
            } else if (write_file_all(target, g_buf, g_len)) {
                g_dirty = 0;
                printf("[OK] Saved %s (%zu bytes)\n", target, g_len);
            }
            continue;
        }

        /* Multi-line paste buffer terminated by a single '.' line */
        {
            size_t cap = 8192, used = 0;
            char *blk = (char *)malloc(cap);
            size_t l_len = strlen(line);
            if (!blk) return 1;
            memcpy(blk, line, l_len);
            used = l_len;
            blk[used++] = '\n';
            blk[used] = '\0';

            printf("(paste patch; end with a line containing only '.')\n");
            while (fgets(line, sizeof(line), stdin)) {
                trim_crlf(line);
                if (strcmp(line, ".") == 0) break;
                l_len = strlen(line);
                if (used + l_len + 2 >= cap) {
                    cap = (cap + l_len + 4096) * 2;
                    blk = (char *)realloc(blk, cap);
                }
                memcpy(blk + used, line, l_len);
                used += l_len;
                blk[used++] = '\n';
                blk[used] = '\0';
            }

            if (strstr(blk, "@@") != NULL || strncmp(blk, "---", 3) == 0) {
                apply_unified_diff_block(blk);
            } else {
                char *old_tag = strstr(blk, "OLD:\n");
                char *sep = old_tag ? strstr(old_tag + 5, "\n---\n") : NULL;
                char *new_tag = sep ? strstr(sep + 5, "NEW:\n") : NULL;
                char *end_tag = new_tag ? strstr(new_tag + 5, "\nEND") : NULL;

                if (old_tag && sep && new_tag) {
                    *sep = '\0';
                    if (end_tag) *end_tag = '\0';
                    apply_patch_entry("pasted OLD/NEW block", old_tag + 5, new_tag + 5);
                } else {
                    printf("[WARN] Unrecognized patch format. Use unified diff (---/+++/@@) or OLD:/---/NEW:/END.\n");
                }
            }
            free(blk);
        }
    }

    if (g_buf && g_dirty && g_target_path[0] != '\0') {
        if (write_file_all(g_target_path, g_buf, g_len)) {
            printf("[OK] Saved %s (%zu bytes)\n", g_target_path, g_len);
        }
    }
    free(g_buf);
    free(g_prev_buf);
    return 0;
}