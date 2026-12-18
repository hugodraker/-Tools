/* ============================================================================
 *
 * PDF Viewer
 * Lightweight Win32 GDI PDF Viewer with Sidecar Vector Annotations (make ListIndex=0 for fileopen dialogs, otherwise ListIndex=1)
 * 
 * Compile:
 * gc c -Os -s -static -static-libgcc -mwindows -o pdfviewer.exe pdfviewer.c miniz.c -lgdi32 -luser32 -lcomdlg32 -lmsimg32 -lcomctl32
 * g cc -Os -s -static -static-libgcc -o pdfviewer.exe pdfviewer.c miniz.c -lgdi32 -luser32 -lcomdlg32 -lmsimg32 -lcomctl32
 * gcc -g -O0 -g -static -static-libgcc -o pdfviewer.exe pdfviewer.c miniz.c -lgdi32 -luser32 -lcomdlg32 -lmsimg32 -lcomctl32
 * 
 * 2026 HUGO
 * 
 * THIS WORK IS NOT FIT FOR ANY FUNCTION OR PURPOSE, COMES WITH NO WARRANTY,
 * AND IS BEING RELEASED INTO THE PUBLIC DOMAIN.
 * ============================================================================ */

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0501
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <commdlg.h>
#include <commctrl.h>
#endif
#ifndef PDF_VIEWER_SEARCH_TYPES_DEFINED
#define PDF_VIEWER_SEARCH_TYPES_DEFINED
typedef struct {
    char* buf;
    size_t len;
    size_t cap;
} ScratchText;

typedef struct {
    int page;
    size_t offset;
    size_t length;
} PdfSearchHit;

typedef struct {
    PdfSearchHit* hits;
    int count;
    int cap;
} PdfSearchHits;
#endif
#define MINIZ_IMPLEMENTATION
#include "miniz.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define PDF_IMPLEMENTATION
#include "pdf.h"
#define DPI           72.0
#define TOOLBAR_H     60
#ifndef PI
#define PI            3.14159265358979323846
#endif
#define MIN(a, b)     ((a) < (b) ? (a) : (b))
#define MAX(a, b)     ((a) > (b) ? (a) : (b))
#define ROUND_TO_INT(v) ((int)((v) >= 0.0 ? ((v) + 0.5) : ((v) - 0.5)))
#define INK_BLUE_IDX  1
#define MAX_SAVE_TAGS 64
#define MAX_TEXT_ANNOTS 100
#define ANN_WRAP_WIDTH 300.0
#define MAX_COMMON_FILES 1000
#define MAX_ANN_DEFS  64
#define IDT_TOOLBAR     100
#define ID_BTN_OPEN     101
#define ID_BTN_CLOSE    102
#define ID_BTN_FIRST    103
#define ID_BTN_PREV     104
#define ID_TXT_PAGE     105
#define ID_BTN_NEXT     106
#define ID_BTN_LAST     107
#define ID_TXT_SEARCH   108
#define ID_BTN_SCH_PREV 109
#define ID_BTN_SCH_NEXT 110
#define ID_BTN_FIT_W    111
#define ID_BTN_FIT_P    112
#define ID_BTN_RESIZE   113
#define ID_BTN_ZOOM_IN  114
#define ID_TXT_ZOOM     115
#define ID_BTN_ZOOM_OUT 116
#define ID_BTN_PAN      117
#define ID_CHK_EDIT     118
#define ID_BTN_INK      119
#define ID_BTN_ERASE    120
#define ID_BTN_PROPS    121
#define ID_BTN_TEXT     122
#define ID_BTN_TINC     123
#define ID_BTN_TDEC     124
#define ID_CMB_EDIT     125
#define ID_CMB_TSIZE    126
#define ID_BTN_ROT_CCW  127
#define ID_BTN_ROT_CW   128
#define IDP_ED_TITLE    201
#define IDP_ED_AUTHOR   202
#define IDP_ED_SUBJECT  203
#define IDP_ED_KEYWORD  204
#define IDP_ED_CREATOR  205
#define IDP_ED_PRODUC   206
#define IDP_ED_CDATE    207
#define IDP_ED_MDATE    208
#define IDP_BTN_SAVE    209
#define IDP_BTN_CANCEL  210
#define IDE_ED_TEXT     301
#define IDE_BTN_OK      302
#define IDE_BTN_CANCEL  303
#define IDL_FLT         900
#define IDL_LIST        901
#define IDL_OK          902
#define IDL_CANCEL      903
#define IDC_SAVE_TAG_LABEL    4300
#define IDC_SAVE_TAG_COMBO    4301
#define IDC_SAVE_TAG_CLEAR    4302
#define IDC_SAVE_TAG_STUB1    4303
#define IDC_SAVE_TAG_STUB2    4304
#define IDC_SAVE_TAG_STUB3    4305
#define WM_SAVE_FIX_CARET     (WM_APP + 88)
#define DBG_LOG(fmt, ...) do { \
    printf("[WNDPROC] " fmt "\n", ##__VA_ARGS__); \
    fflush(stdout); \
} while (0)
typedef struct {
    char label[64];
    char pattern[128];
} SaveTagDef;

typedef struct {
    int refs;
    int laid_out;
    WNDPROC orig_dlg_proc;
    WNDPROC orig_edit_proc;
    WNDPROC orig_combo_proc;
    HWND h_dlg;
    HWND h_edit;
    HWND h_label;
    HWND h_combo;
    HWND h_clear;
    HWND h_stub1;
    HWND h_stub2;
    HWND h_stub3;
    char initial_name[MAX_PATH];
} SaveDlgSubclass;

typedef struct {
    char filepath[MAX_PATH];
    int is_loaded;
    int total_pages;
    int current_page;
    double page_width;
    double page_height;
    PdfDoc doc;
} PdfDocument;

typedef struct {
    double x;
    double y;
    double x2;
    double y2;
    char text[256];
    int font_size;
    COLORREF color;
    int valid;
    int page;
    int align;
    double rot;
} PdfAnnText;

typedef struct {
    char label[64];
    char call[256];
} AnnDef;

typedef struct {
    char* path;
    char desc[64];
    char date[12];
} CommonFile;

typedef struct {
    int idx;
    long dateval;
} ListItem;

enum ZoomMode { ZOOM_FIT_PAGE, ZOOM_FIT_WIDTH, ZOOM_CUSTOM };
enum EditMode {
    EDIT_MODE_NONE = 0,
    EDIT_MODE_MARKUP = 1,
    EDIT_MODE_TEXT = 2,
    EDIT_MODE_ERASER = 3
};
enum AnnotToolMode {
    TOOL_PAN = 0,
    TOOL_INK = 1,
    TOOL_TEXT = 2,
    TOOL_SELECTIVE_ERASE = 3
};

static SaveTagDef save_tags[MAX_SAVE_TAGS];
static int save_tag_count = 0;

static PdfDocument current_doc = {0};
static int pending_ann_def_idx = -1;
static enum ZoomMode zoom_mode = ZOOM_FIT_PAGE;
static double custom_zoom = 1.0;
static int pan_x = 0;
static int pan_y = 0;
static BOOL is_panning = FALSE;
static BOOL is_click = FALSE;
static int drag_start_x = 0;
static int drag_start_y = 0;
static BOOL pan_mode_active = TRUE;

static BOOL edit_mode = FALSE;
static BOOL is_drawing = FALSE;
static PdfAnnShape* cur_stroke = NULL;
static int cur_stroke_page = -1;
static int last_pt_sx = 0, last_pt_sy = 0;
static int ink_color_idx = 0;
static const COLORREF ink_palette[5] = {
    RGB(220, 0, 0), RGB(0, 0, 220), RGB(0, 150, 0), RGB(0, 0, 0), RGB(255, 150, 0)
};
static const char* ink_names[5] = { "Red", "Blue", "Green", "Black", "Orange" };

static enum AnnotToolMode annot_tool_mode = TOOL_PAN;
static int ann_font_size = 14;
static BOOL is_selective_erasing = FALSE;
static BOOL did_erase_on_click = FALSE;

static PdfAnnText text_annots[MAX_TEXT_ANNOTS] = {0};
static int num_text_annots = 0;

static AnnDef ann_defs[MAX_ANN_DEFS];
static int ann_def_count = 0;
static int cur_ann_def = 0;
static char last_ann_label[64] = "Pan";
static long saved_x = -1, saved_y = -1, saved_w = -1, saved_h = -1;

static HWND hwndMain, hwndToolbar;
static HWND hBtnOpen, hBtnClose, hBtnFirst, hBtnPrev, hTxtPage, hBtnNext, hBtnLast;
static HWND hTxtSearch, hBtnSchPrev, hBtnSchNext;
static HWND hBtnFitW, hBtnFitP, hBtnResize, hBtnZoomIn, hTxtZoom, hBtnZoomOut, hBtnPan;
static HWND hChkEdit, hBtnInk, hBtnErase, hBtnProps;
static HWND hCbAnnot = NULL, hCbFontSize = NULL;

static BOOL show_toolbar = FALSE;
static int win_width = 800, win_height = 800;

static const int font_size_choices[] = {
    6, 7, 8, 9, 10, 11, 12, 14, 16, 18, 20,
    22, 24, 26, 28, 32, 36, 40, 44, 48, 56, 72
};
static const int num_font_size_choices = (int)(sizeof(font_size_choices) / sizeof(font_size_choices[0]));

static HDC cache_dc = NULL;
static HBITMAP cache_bmp = NULL;
static HGDIOBJ cache_old_bmp = NULL;
static int cache_page = -1, cache_w = 0, cache_h = 0;
static double cache_scale = -1.0;
static int cache_dirty = 1;

static HWND hwndProps = NULL;
static HWND hEdTitle, hEdAuthor, hEdSubject, hEdKeywords, hEdCreator, hEdProducer, hEdCDate, hEdMDate;
static HWND hBtnText, hBtnTInc, hBtnTDec;

static int sel_text = -1;
static BOOL text_tool = FALSE;
static BOOL dragging_text = FALSE;
static double drag_grab_dx = 0.0, drag_grab_dy = 0.0;
static int default_text_size = 24;

static HWND hwndAnnEdit = NULL;
static HWND hEdAnn = NULL;
static int ann_edit_shape = -1;
static int ann_edit_page = -1;

static WNDPROC oldEditProc;
static HWND hCmbEdit, hCmbTSize, hBtnRotCCW, hBtnRotCW;

static CommonFile common_files[MAX_COMMON_FILES];
static int common_file_count = 0;
static int ini_list_index = 0;
static int ini_template_mode = 0;
static char ini_save_folder[MAX_PATH] = "";

static ListItem* list_items = NULL;
static int list_item_count = 0;
static int list_sort_col = 0;
static int list_sort_dir = 1;
static char list_filter[128] = "";
static HWND hwndFileList = NULL;
static HWND hFltEdit = NULL, hFileList = NULL;
static int list_item_cap = 0;

static WNDPROC oldToolbarProc = NULL;

/* Minimal forward declarations where mutually referenced */
static void update_ui_state(void);
static void open_document_path(HWND hwnd, const char* path);
static void show_pdf_viewer_window(void);
static void save_dlg_capture_initial_if_empty(SaveDlgSubclass* st, HWND hEd);
static void save_dlg_build_default_name(char* out, size_t out_sz);

/* =========================================
   STRING, SEARCH & DOCUMENT HELPERS
   ========================================= */

static char* dup_str_c(const char* s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char* p = (char*)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

static char* ini_trim(char* s) {
    while (*s == ' ' || *s == '\t') s++;
    char* e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
    *e = '\0';
    return s;
}

static const char* stristr(const char* hay, const char* needle) {
    if (!hay || !needle || !needle[0]) return hay;
    size_t nl = strlen(needle);
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < nl && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return hay;
    }
    return NULL;
}

static void free_search_hits(PdfSearchHits* hits) {
    if (!hits) return;
    free(hits->hits);
    hits->hits = NULL;
    hits->count = 0;
    hits->cap = 0;
}

static int record_hit(PdfSearchHits* hits, int page, size_t offset, size_t length) {
    if (!hits) return 0;
    if (hits->count >= hits->cap) {
        int ncap = hits->cap > 0 ? hits->cap * 2 : 64;
        PdfSearchHit* nh = (PdfSearchHit*)realloc(hits->hits, (size_t)ncap * sizeof(PdfSearchHit));
        if (!nh) return 0;
        hits->hits = nh;
        hits->cap = ncap;
    }
    hits->hits[hits->count].page = page;
    hits->hits[hits->count].offset = offset;
    hits->hits[hits->count].length = length;
    hits->count++;
    return 1;
}

static int scratch_append_char(ScratchText* s, char ch) {
    if (!s) return 0;
    if (s->len + 2 > s->cap) {
        size_t ncap = s->cap ? s->cap * 2 : 4096;
        char* nb = (char*)realloc(s->buf, ncap);
        if (!nb) return 0;
        s->buf = nb;
        s->cap = ncap;
    }
    s->buf[s->len++] = ch;
    s->buf[s->len] = '\0';
    return 1;
}

static int extract_page_stream_temp(PdfDoc* doc, int page_idx,
                                    unsigned char** out_buf, size_t* out_len) {
    if (!out_buf || !out_len) return -1;
    *out_buf = NULL;
    *out_len = 0;
    if (!doc || page_idx < 0 || page_idx >= doc->page_count) return -1;

    int page_id = doc->page_obj_ids[page_idx];
    const char* page_obj = pdf_get_object_data(doc, page_id);
    if (!page_obj) return -1;

    int content_ids[16];
    int n = pdf_get_content_ids(page_obj, content_ids, 16);
    if (n <= 0) return -1;

    size_t total = 0;
    unsigned char* combined = NULL;

    for (int s = 0; s < n; s++) {
        const char* content_obj = pdf_get_object_data(doc, content_ids[s]);
        if (!content_obj) continue;

        char* part = NULL;
        size_t part_len = 0;
        pdf_extract_stream_doc(doc, content_obj, &part, &part_len);
        if (part && part_len > 0) {
            unsigned char* nb = (unsigned char*)realloc(combined, total + part_len + 1);
            if (!nb) {
                free(part);
                free(combined);
                return -1;
            }
            combined = nb;
            memcpy(combined + total, part, part_len);
            total += part_len;
            combined[total] = '\0';
        }
        free(part);
    }

    if (!combined || total == 0) {
        free(combined);
        return -1;
    }

    *out_buf = combined;
    *out_len = total;
    return 0;
}

static void interpret_stream_into_scratch(PdfDoc* doc, int page_idx,
                                          const unsigned char* stream, size_t len,
                                          ScratchText* scratch) {
    (void)doc;
    (void)page_idx;
    if (!stream || len == 0 || !scratch) return;

    int in_text = 0;
    int in_str = 0;
    int escape = 0;

    for (size_t i = 0; i < len; i++) {
        unsigned char c = stream[i];

        if (!in_str) {
            if (c == '(') {
                if (in_text) in_str = 1;
                continue;
            }
            if (c == 'B' && i + 1 < len && stream[i + 1] == 'T') {
                in_text = 1;
                i++;
                continue;
            }
            if (c == 'E' && i + 1 < len && stream[i + 1] == 'T') {
                in_text = 0;
                scratch_append_char(scratch, '\n');
                i++;
                continue;
            }
            if (in_text && (c == '\n' || c == '\r')) {
                scratch_append_char(scratch, ' ');
            }
        } else {
            if (escape) {
                if (c == 'n') scratch_append_char(scratch, '\n');
                else if (c == 'r') scratch_append_char(scratch, '\r');
                else if (c == 't') scratch_append_char(scratch, '\t');
                else if (c >= 32 && c < 127) scratch_append_char(scratch, (char)c);
                escape = 0;
                continue;
            }
            if (c == '\\') {
                escape = 1;
                continue;
            }
            if (c == ')') {
                in_str = 0;
                continue;
            }
            if (c >= 32 && c < 127) {
                scratch_append_char(scratch, (char)c);
            }
        }
    }
}

static void scan_scratch_for_query(ScratchText* s, int page_idx,
                                   const char* query, PdfSearchHits* hits) {
    size_t qlen = strlen(query);
    if (qlen == 0 || s->len < qlen) return;

    for (size_t i = 0; i + qlen <= s->len; i++) {
        size_t k = 0;
        while (k < qlen) {
            unsigned char a = (unsigned char)s->buf[i + k];
            unsigned char b = (unsigned char)query[k];
            if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + ('a' - 'A'));
            if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + ('a' - 'A'));
            if (a != b) break;
            k++;
        }
        if (k == qlen) {
            record_hit(hits, page_idx, i, qlen);
            i += qlen - 1;
        }
    }
}

int pdf_search_streaming(PdfDoc* doc, int page_count, const char* query, PdfSearchHits* hits) {
    ScratchText scratch = {0};
    hits->count = 0;

    for (int p = 0; p < page_count; p++) {
        scratch.len = 0;
        if (scratch.buf) scratch.buf[0] = '\0';

        unsigned char* decoded_stream = NULL;
        size_t decoded_len = 0;
        if (extract_page_stream_temp(doc, p, &decoded_stream, &decoded_len) == 0 && decoded_stream) {
            interpret_stream_into_scratch(doc, p, decoded_stream, decoded_len, &scratch);
            free(decoded_stream);
        }

        scan_scratch_for_query(&scratch, p, query, hits);
    }

    free(scratch.buf);
    return 0;
}

static void run_doc_search(PdfDocument* pdoc, const char* query, int direction) {
    static char last_query[256] = {0};
    static char last_path[MAX_PATH] = {0};

    if (!pdoc || !pdoc->is_loaded) return;
    PdfDoc* doc = &pdoc->doc;
    PdfSearchIndex* sidx = &doc->search_index;

    if (!query || query[0] == '\0') {
        last_query[0] = '\0';
        sidx->match_count = 0;
        sidx->current_match_idx = -1;
        return;
    }

    char q_low[256];
    pdf_str_to_lower_copy(q_low, query, sizeof(q_low));
    if (q_low[0] == '\0') return;

    int query_changed = (strcmp(q_low, last_query) != 0) ||
                        (strcmp(pdoc->filepath, last_path) != 0) ||
                        (sidx->match_count <= 0);

    if (query_changed) {
        snprintf(last_query, sizeof(last_query), "%s", q_low);
        snprintf(last_path, sizeof(last_path), "%s", pdoc->filepath);

        sidx->match_count = 0;
        sidx->current_match_idx = -1;

        int item_cap = 4096;
        PdfTextItem* items = (PdfTextItem*)malloc((size_t)item_cap * sizeof(PdfTextItem));
        if (!items) return;

        for (int p = 0; p < pdoc->total_pages && sidx->match_count < PDF_MAX_MATCHES; p++) {
            int n = pdf_collect_page_text(doc, p, items, item_cap);
            for (int i = 0; i < n && sidx->match_count < PDF_MAX_MATCHES; i++) {
                if (!items[i].text[0]) continue;
                char item_low[512];
                pdf_str_to_lower_copy(item_low, items[i].text, sizeof(item_low));
                if (strstr(item_low, q_low) != NULL) {
                    PdfMatch* m = &sidx->matches[sidx->match_count++];
                    strncpy(m->text, items[i].text, sizeof(m->text) - 1);
                    m->text[sizeof(m->text) - 1] = '\0';
                    m->page_idx = p;
                    m->x = items[i].x;
                    m->y = items[i].y;
                }
            }
        }
        free(items);
    }

    if (sidx->match_count <= 0) {
        sidx->current_match_idx = -1;
        return;
    }

    int step = (direction < 0) ? -1 : 1;
    if (sidx->current_match_idx < 0 || sidx->current_match_idx >= sidx->match_count) {
        sidx->current_match_idx = (step < 0) ? (sidx->match_count - 1) : 0;
    } else {
        sidx->current_match_idx = (sidx->current_match_idx + step + sidx->match_count) % sidx->match_count;
    }
}

static void clear_all_overlay_text_annots(void) {
    memset(text_annots, 0, sizeof(text_annots));
    num_text_annots = 0;
    sel_text = -1;
}

static void pdf_init_document(PdfDocument* doc) {
    memset(doc, 0, sizeof(PdfDocument));
    doc->page_width = 612.0;
    doc->page_height = 792.0;
    clear_all_overlay_text_annots();
}

static void pdf_close_document(PdfDocument* doc) {
    if (doc->is_loaded) {
        pdf_close(&doc->doc);
    }
    pdf_init_document(doc);
}

static int pdf_load_file_wrapper(PdfDocument* doc, const char* filepath) {
    if (!doc || !filepath || !filepath[0]) {
        DBG_LOG("pdf_load_file_wrapper: invalid args");
        return 0;
    }

    pdf_close_document(doc);

    if (!pdf_load_file(&doc->doc, filepath)) {
        DBG_LOG("pdf_load_file failed for: %s (encrypted=%d pages=%d xref=%d)",
                filepath, doc->doc.encrypted, doc->doc.page_count, doc->doc.xref_count);
        pdf_close(&doc->doc);
        pdf_init_document(doc);
        return 0;
    }

    strncpy(doc->filepath, filepath, MAX_PATH - 1);
    doc->filepath[MAX_PATH - 1] = '\0';
    doc->is_loaded = 1;
    doc->total_pages = pdf_get_page_count(&doc->doc);
    if (doc->total_pages <= 0) doc->total_pages = 1;
    doc->current_page = 0;
    doc->page_width = doc->doc.page_width > 0.0 ? doc->doc.page_width : 612.0;
    doc->page_height = doc->doc.page_height > 0.0 ? doc->doc.page_height : 792.0;
    pdf_page_media_size(&doc->doc, 0, &doc->page_width, &doc->page_height);

    return 1;
}

static void sync_current_page_size(void) {
    if (!current_doc.is_loaded || current_doc.current_page < 0) return;
    double w = current_doc.page_width > 0.0 ? current_doc.page_width : 612.0;
    double h = current_doc.page_height > 0.0 ? current_doc.page_height : 792.0;
    pdf_page_media_size(&current_doc.doc, current_doc.current_page, &w, &h);
    if (w > 0.0) current_doc.page_width = w;
    if (h > 0.0) current_doc.page_height = h;
}

static void format_hugo_window_title(const PdfDocument* doc, char* out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    if (doc && doc->is_loaded && doc->filepath[0]) {
        const char* slash = strrchr(doc->filepath, '\\');
        const char* slash2 = strrchr(doc->filepath, '/');
        if (slash2 > slash) slash = slash2;
        const char* fname = slash ? slash + 1 : doc->filepath;
        snprintf(out, out_sz, "HUGO PDF Viewer - %s", fname);
    } else {
        snprintf(out, out_sz, "HUGO PDF Viewer - Empty");
    }
}

static PdfVectorAnnotation* ann_current_page(void) {
    if (!current_doc.is_loaded || current_doc.current_page < 0) return NULL;
    if (current_doc.current_page >= current_doc.doc.page_count) return NULL;
    return &current_doc.doc.annotations[current_doc.current_page];
}

static void clear_page_all_annotations(int page) {
    if (!current_doc.is_loaded || page < 0) return;

    pdf_ann_clear_page(&current_doc.doc, page);
    if (page < PDF_MAX_PAGES) {
        current_doc.doc.annotations[page].shape_count = 0;
        pdf_ann_save_page(&current_doc.doc, page);
    }

    int write_idx = 0;
    for (int i = 0; i < num_text_annots; i++) {
        if (!text_annots[i].valid) continue;
        if (text_annots[i].page == page) continue;
        if (write_idx != i) {
            text_annots[write_idx] = text_annots[i];
        }
        write_idx++;
    }
    num_text_annots = write_idx;
}

/* =========================================
   INI, SAVE TAGS & COMMON FILES
   ========================================= */

static void save_tags_clear(void) {
    memset(save_tags, 0, sizeof(save_tags));
    save_tag_count = 0;
}

static void save_tags_add(const char* label, const char* pattern) {
    if (!label || !pattern || save_tag_count >= MAX_SAVE_TAGS) return;
    char lbuf[64], pbuf[128];
    snprintf(lbuf, sizeof(lbuf), "%s", label);
    snprintf(pbuf, sizeof(pbuf), "%s", pattern);
    char* tl = ini_trim(lbuf);
    char* tp = ini_trim(pbuf);
    if (!tl[0] || !tp[0]) return;
    snprintf(save_tags[save_tag_count].label, sizeof(save_tags[save_tag_count].label), "%s", tl);
    snprintf(save_tags[save_tag_count].pattern, sizeof(save_tags[save_tag_count].pattern), "%s", tp);
    save_tag_count++;
}

static void save_tags_set_defaults(void) {
    save_tags_clear();
    save_tags_add("Timestamp", "YYYY-MM-DD_HHmmSS");
    save_tags_add("Date", "YYYY-MM-DD");
    save_tags_add("Draft", "DRAFT_YYYY-MM-DD");
    save_tags_add("Final", "FINAL_YYYYMMDD");
}

static void save_tags_parse_line(const char* s) {
    if (!s) return;
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", s);
    char* bar = strchr(buf, '|');
    if (!bar) return;
    *bar = '\0';
    save_tags_add(buf, bar + 1);
}

static void save_tag_expand_tokens(const char* pattern, char* out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!pattern) return;

    SYSTEMTIME st;
    GetLocalTime(&st);

    char v_yyyy[8], v_yy[8], v_mm[8], v_dd[8], v_hh[8], v_min[8], v_ss[8];
    snprintf(v_yyyy, sizeof(v_yyyy), "%04d", (int)st.wYear);
    snprintf(v_yy,   sizeof(v_yy),   "%02d", (int)(st.wYear % 100));
    snprintf(v_mm,   sizeof(v_mm),   "%02d", (int)st.wMonth);
    snprintf(v_dd,   sizeof(v_dd),   "%02d", (int)st.wDay);
    snprintf(v_hh,   sizeof(v_hh),   "%02d", (int)st.wHour);
    snprintf(v_min,  sizeof(v_min),  "%02d", (int)st.wMinute);
    snprintf(v_ss,   sizeof(v_ss),   "%02d", (int)st.wSecond);

    size_t o = 0;
    const char* p = pattern;
    while (*p && o + 1 < out_sz) {
        const char* tok = NULL;
        size_t tlen = 0;

        if (strncmp(p, "YYYY", 4) == 0)      { tok = v_yyyy; tlen = 4; }
        else if (strncmp(p, "YY", 2) == 0)   { tok = v_yy;   tlen = 2; }
        else if (strncmp(p, "MM", 2) == 0)   { tok = v_mm;   tlen = 2; }
        else if (strncmp(p, "DD", 2) == 0)   { tok = v_dd;   tlen = 2; }
        else if (strncmp(p, "HH", 2) == 0)   { tok = v_hh;   tlen = 2; }
        else if (strncmp(p, "mm", 2) == 0)   { tok = v_min;  tlen = 2; }
        else if (strncmp(p, "SS", 2) == 0)   { tok = v_ss;   tlen = 2; }

        if (tok) {
            size_t vlen = strlen(tok);
            for (size_t k = 0; k < vlen && o + 1 < out_sz; k++) {
                out[o++] = tok[k];
            }
            p += tlen;
        } else {
            out[o++] = *p++;
        }
    }
    out[o] = '\0';
}

static void save_tag_append_filename(const char* cur_name, const char* expanded_tag,
                                     char* out_name, size_t out_sz) {
    if (!out_name || out_sz == 0) return;
    if (!cur_name) cur_name = "";
    if (!expanded_tag) expanded_tag = "";

    char stem[MAX_PATH];
    snprintf(stem, sizeof(stem), "%s", cur_name);

    char ext[64] = "";
    char* dot = strrchr(stem, '.');
    if (dot) {
        snprintf(ext, sizeof(ext), "%s", dot);
        *dot = '\0';
    }

    snprintf(out_name, out_sz, "%s%s%s", stem, expanded_tag, ext);
}

static void save_tags_populate_combo(HWND hCombo) {
    if (!hCombo || !IsWindow(hCombo)) return;
    if (save_tag_count <= 0) {
        save_tags_set_defaults();
    }
    SendMessageA(hCombo, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < save_tag_count; i++) {
        char item[160];
        snprintf(item, sizeof(item), "%s (%s)", save_tags[i].label, save_tags[i].pattern);
        SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)item);
    }
    if (save_tag_count > 0) {
        SendMessageA(hCombo, CB_SETCURSEL, 0, 0);
    }
}

static int add_ann_def(const char* label, const char* call) {
    if (!label || !call || ann_def_count < 0 || ann_def_count >= MAX_ANN_DEFS) return 0;

    char lbuf[64] = {0};
    char cbuf[256] = {0};
    snprintf(lbuf, sizeof(lbuf), "%s", label);
    snprintf(cbuf, sizeof(cbuf), "%s", call);

    char* tl = ini_trim(lbuf);
    char* tc = ini_trim(cbuf);
    if (!tl || !tc || !tl[0] || !tc[0]) return 0;

    snprintf(ann_defs[ann_def_count].label, sizeof(ann_defs[ann_def_count].label), "%s", tl);
    snprintf(ann_defs[ann_def_count].call,  sizeof(ann_defs[ann_def_count].call),  "%s", tc);
    ann_def_count++;
    return 1;
}

static void ann_defs_set_defaults(void) {
    static const char* const def[] = {
        "Note|TAG_TEXT(0,0,\"NOTE\",L,14)",
        "Approve|TAG_TEXT(0,0,\"APPROVED\",C,14)",
        "Reject|TAG_TEXT(0,0,\"REJECTED\",C,14)",
        "Reviewed|TAG_TEXT(0,0,\"REVIEWED - OK\",L,12)",
        "Initials|TAG_TEXT(0,0,\"________ (initials)\",L,12)",
        "Date|TAG_TEXT(0,0,\"DATE: ____ / ____ / ________\",L,12)",
        "Sign Here|TAG_TEXT(0,0,\"SIGN HERE: X____________\",L,12)"
    };
    DBG_LOG("ann_defs_set_defaults: start count=%d max=%d", ann_def_count, MAX_ANN_DEFS);
    ann_def_count = 0;
    memset(ann_defs, 0, sizeof(ann_defs));

    for (int i = 0; i < (int)(sizeof(def) / sizeof(def[0])); i++) {
        if (!def[i]) continue;
        const char* bar = strchr(def[i], '|');
        if (!bar || bar == def[i] || !bar[1]) continue;

        size_t llen = (size_t)(bar - def[i]);
        if (llen >= 64) llen = 63;

        char lab[64] = {0};
        memcpy(lab, def[i], llen);
        lab[llen] = '\0';

        DBG_LOG("ann_defs_set_defaults: adding[%d] lab='%s' call='%s'", i, lab, bar + 1);
        add_ann_def(lab, bar + 1);
    }
    DBG_LOG("ann_defs_set_defaults: done count=%d", ann_def_count);
}

static const char* common_file_name(const CommonFile* cf) {
    if (!cf || !cf->path) return "";
    const char* slash = strrchr(cf->path, '\\');
    const char* slash2 = strrchr(cf->path, '/');
    if (slash2 > slash) slash = slash2;
    return slash ? slash + 1 : cf->path;
}

static void clear_common_files(void) {
    for (int i = 0; i < common_file_count; i++) {
        free(common_files[i].path);
        common_files[i].path = NULL;
        common_files[i].desc[0] = '\0';
        common_files[i].date[0] = '\0';
    }
    common_file_count = 0;
}

static void add_common_file(const char* path, const char* desc, const char* date) {
    if (!path || !path[0]) return;
    for (int i = 0; i < common_file_count; i++) {
        if (common_files[i].path && _stricmp(common_files[i].path, path) == 0) {
            if (desc && desc[0]) snprintf(common_files[i].desc, sizeof(common_files[i].desc), "%s", desc);
            if (date && date[0]) snprintf(common_files[i].date, sizeof(common_files[i].date), "%s", date);
            return;
        }
    }
    if (common_file_count >= MAX_COMMON_FILES) return;
    char* copy = dup_str_c(path);
    if (!copy) return;
    common_files[common_file_count].path = copy;
    snprintf(common_files[common_file_count].desc, sizeof(common_files[common_file_count].desc), "%s", desc ? desc : "");
    snprintf(common_files[common_file_count].date, sizeof(common_files[common_file_count].date), "%s", date ? date : "");
    common_file_count++;
}

static int looks_like_path_token(const char* t) {
    return t && (strchr(t, '\\') || strchr(t, '/') || strchr(t, ':') || strchr(t, '.'));
}

static void parse_common_files_line(const char* val) {
    if (!val || !val[0]) return;
    size_t vlen = strlen(val);
    char* buf = (char*)malloc(vlen + 1);
    if (!buf) return;
    memcpy(buf, val, vlen + 1);

    size_t max_toks = 1;
    for (size_t k = 0; k < vlen; k++) {
        if (buf[k] == '|') max_toks++;
    }
    char** tok = (char**)malloc(max_toks * sizeof(char*));
    if (!tok) {
        free(buf);
        return;
    }

    int n = 0;
    char* p = buf;
    while ((size_t)n < max_toks) {
        char* bar = strchr(p, '|');
        if (bar) *bar = '\0';
        char* t = ini_trim(p);
        if (t && t[0]) tok[n++] = t;
        if (!bar) break;
        p = bar + 1;
    }

    int i = 0;
    while (i + 1 < n) {
        const char* path = tok[i];
        const char* desc = tok[i + 1];
        const char* date = NULL;
        if (i + 2 < n && !looks_like_path_token(tok[i + 2])) {
            date = tok[i + 2];
            i += 3;
        } else {
            i += 2;
        }
        add_common_file(path, desc, date);
    }

    free(tok);
    free(buf);
}

static int read_ini_line(FILE* f, char** pbuf, size_t* pcap) {
    if (!*pbuf || *pcap == 0) {
        *pcap = 2048;
        *pbuf = (char*)malloc(*pcap);
        if (!*pbuf) return 0;
    }
    size_t len = 0;
    int ch;
    while ((ch = fgetc(f)) != EOF) {
        if (len + 2 > *pcap) {
            size_t ncap = (*pcap) * 2;
            char* nb = (char*)realloc(*pbuf, ncap);
            if (!nb) return 0;
            *pbuf = nb;
            *pcap = ncap;
        }
        if (ch == '\r') continue;
        if (ch == '\n') break;
        (*pbuf)[len++] = (char)ch;
    }
    (*pbuf)[len] = '\0';
    return (ch != EOF || len > 0);
}

static void get_ini_path(char* out, int n) {
    if (!out || n <= 1) return;
    out[0] = '\0';
    DWORD len = GetModuleFileNameA(NULL, out, (DWORD)(n - 1));
    if (len == 0 || len >= (DWORD)n) {
        snprintf(out, (size_t)n, "pdfviewer.ini");
        return;
    }
    out[len] = '\0';
    char* slash = strrchr(out, '\\');
    if (slash) {
        slash[1] = '\0';
    } else {
        out[0] = '\0';
    }
    size_t cur = strlen(out);
    if (cur + 1 < (size_t)n) {
        snprintf(out + cur, (size_t)n - cur, "pdfviewer.ini");
    }
}

static int load_ini_file(void) {
    char path[MAX_PATH] = {0};
    get_ini_path(path, MAX_PATH);

    saved_x = saved_y = saved_w = saved_h = -1;
    snprintf(last_ann_label, sizeof(last_ann_label), "Pan");
    ann_font_size = 14;
    ann_def_count = 0;
    ini_list_index = 0;
    ini_template_mode = 0;
    ini_save_folder[0] = '\0';
    clear_common_files();
    save_tags_clear();
    int have_annots = 0;
    int opened_ok = 0;

    if (!path[0]) {
        ann_defs_set_defaults();
        save_tags_set_defaults();
        return 0;
    }

    FILE* f = fopen(path, "r");
    if (!f) {
        ann_defs_set_defaults();
        save_tags_set_defaults();
        return 0;
    }
    opened_ok = 1;

    size_t line_cap = 2048;
    char* line = (char*)malloc(line_cap);
    char sect[32] = "";
    while (line && read_ini_line(f, &line, &line_cap)) {
        char* s = ini_trim(line);
        if (!s[0] || s[0] == ';' || s[0] == '#') continue;

        if (s[0] == '[') {
            char* e = strchr(s + 1, ']');
            if (e) {
                *e = '\0';
                snprintf(sect, sizeof(sect), "%s", ini_trim(s + 1));
            }
            continue;
        }

        if (!_stricmp(sect, "Settings")) {
            char* eq = strchr(s, '=');
            if (!eq) continue;
            *eq = '\0';
            const char* key = ini_trim(s);
            const char* val = ini_trim(eq + 1);
            if      (!_stricmp(key, "WindowX")) saved_x = atol(val);
            else if (!_stricmp(key, "WindowY")) saved_y = atol(val);
            else if (!_stricmp(key, "WindowW")) saved_w = atol(val);
            else if (!_stricmp(key, "WindowH")) saved_h = atol(val);
            else if (!_stricmp(key, "LastAnnotation"))
                snprintf(last_ann_label, sizeof(last_ann_label), "%s", val);
            else if (!_stricmp(key, "FontSize")) {
                int fs = atoi(val);
                if (fs >= 6 && fs <= 96) ann_font_size = fs;
            }
            else if (!_stricmp(key, "ListIndex")) ini_list_index = atoi(val) ? 1 : 0;
            else if (!_stricmp(key, "TemplateMode")) ini_template_mode = atoi(val) ? 1 : 0;
            else if (!_stricmp(key, "SaveFolder"))
                snprintf(ini_save_folder, sizeof(ini_save_folder), "%s", val);
        } else if (!_stricmp(sect, "Annotations")) {
            char* bar = strchr(s, '|');
            if (bar) {
                *bar = '\0';
                if (add_ann_def(s, bar + 1)) have_annots = 1;
            }
        } else if (!_stricmp(sect, "SaveTags")) {
            save_tags_parse_line(s);
        } else if (!_stricmp(sect, "CommonFiles")) {
            const char* val = s;
            if (!_strnicmp(s, "Files", 5)) {
                const char* eq = strchr(s, '=');
                val = eq ? eq + 1 : s + 5;
            }
            parse_common_files_line(val);
        }
    }
    free(line);
    fclose(f);

    if (!have_annots) {
        ann_defs_set_defaults();
    }
    if (save_tag_count <= 0) {
        save_tags_set_defaults();
    }
    return opened_ok;
}

static void save_ini_file(HWND hwnd) {
    char path[MAX_PATH];
    get_ini_path(path, MAX_PATH);
    FILE* f = fopen(path, "w");
    if (!f) return;

    if (save_tag_count <= 0) {
        save_tags_set_defaults();
    }

    RECT wr;
    GetWindowRect(hwnd, &wr);

    const char* last = "Pan";
    int sel = hCbAnnot ? (int)SendMessageA(hCbAnnot, CB_GETCURSEL, 0, 0) : (int)annot_tool_mode;
    if (sel == TOOL_INK) last = "Ink";
    else if (sel == TOOL_TEXT) last = "Text";
    else if (sel == TOOL_SELECTIVE_ERASE) last = "Selective Erase";

    fprintf(f, "[Settings]\n");
    fprintf(f, "WindowX=%ld\n", (long)wr.left);
    fprintf(f, "WindowY=%ld\n", (long)wr.top);
    fprintf(f, "WindowW=%ld\n", (long)(wr.right - wr.left));
    fprintf(f, "WindowH=%ld\n", (long)(wr.bottom - wr.top));
    fprintf(f, "LastAnnotation=%s\n", last);
    fprintf(f, "FontSize=%d\n", ann_font_size);
    fprintf(f, "ListIndex=%d\n", ini_list_index);
    fprintf(f, "TemplateMode=%d\n", ini_template_mode);
    fprintf(f, "SaveFolder=%s\n", ini_save_folder);

    fprintf(f, "\n[Annotations]\n");
    fprintf(f, "; label|entire annotation function call\n");
    for (int i = 0; i < ann_def_count; i++)
        fprintf(f, "%s|%s\n", ann_defs[i].label, ann_defs[i].call);

    fprintf(f, "\n[SaveTags]\n");
    fprintf(f, "; label|pattern (supports YYYY, YY, MM, DD, HH, mm, SS)\n");
    for (int i = 0; i < save_tag_count; i++)
        fprintf(f, "%s|%s\n", save_tags[i].label, save_tags[i].pattern);

    fprintf(f, "\n[CommonFiles]\n");
    fprintf(f, "; commonly used files, pipe-delimited: path|description|path|description|\n");
    fprintf(f, "Files=");
    for (int i = 0; i < common_file_count; i++)
        fprintf(f, "%s|%s|", common_files[i].path, common_files[i].desc);
    fprintf(f, "\n");

    fclose(f);
}

/* =========================================
   VIEW GEOMETRY, CACHE & RENDERING
   ========================================= */

static void render_cache_reset(void) {
    if (cache_dc && cache_old_bmp) {
        SelectObject(cache_dc, cache_old_bmp);
        cache_old_bmp = NULL;
    }
    if (cache_dc) { DeleteDC(cache_dc); cache_dc = NULL; }
    if (cache_bmp) { DeleteObject(cache_bmp); cache_bmp = NULL; }
    cache_page = -1;
    cache_w = cache_h = 0;
    cache_scale = -1.0;
    cache_dirty = 1;
}

static void compute_view(double* scale_out, int* pw_out, int* ph_out, int* ox_out, int* oy_out) {
    sync_current_page_size();
    double pw_doc = current_doc.page_width > 0 ? current_doc.page_width : 612.0;
    double ph_doc = current_doc.page_height > 0 ? current_doc.page_height : 792.0;
    double avail_w = (double)(win_width - 40);
    double avail_h = (double)(win_height - 40);
    if (avail_w < 1.0) avail_w = 1.0;
    if (avail_h < 1.0) avail_h = 1.0;

    double scale = custom_zoom;
    if (zoom_mode == ZOOM_FIT_PAGE) {
        scale = min(avail_w / pw_doc, avail_h / ph_doc);
    } else if (zoom_mode == ZOOM_FIT_WIDTH) {
        scale = avail_w / pw_doc;
    }
    if (scale <= 0) scale = 0.1;
    int pw = (int)(pw_doc * scale + 0.5);
    int ph = (int)(ph_doc * scale + 0.5);
    if (pw < 1) pw = 1;
    if (ph < 1) ph = 1;
    *scale_out = scale;
    *pw_out = pw;
    *ph_out = ph;
    *ox_out = (win_width - pw) / 2 + pan_x;
    *oy_out = (win_height - ph) / 2 + pan_y;
}

static void screen_to_page(int sx, int sy, double* px, double* py) {
    double scale;
    int pw, ph, ox, oy;
    compute_view(&scale, &pw, &ph, &ox, &oy);
    double ax = ((double)sx - ox) / scale;
    double ay = ((double)sy - oy) / scale;
    if (ax < 0) ax = 0;
    if (ay < 0) ay = 0;
    if (ax > current_doc.page_width) ax = current_doc.page_width;
    if (ay > current_doc.page_height) ay = current_doc.page_height;
    *px = ax;
    *py = ay;
}

static int is_page_fully_zoomed_out(int pw, int ph) {
    if (zoom_mode == ZOOM_FIT_PAGE) return 1;
    return (pw <= win_width && ph <= win_height) ? 1 : 0;
}

static LRESULT CALLBACK ToolbarWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND: {
            HWND parent = GetParent(hwnd);
            if (parent && IsWindow(parent)) {
                return SendMessageA(parent, msg, wParam, lParam);
            }
            return 0;
        }
        case WM_ERASEBKGND: {
            HDC hdc = (HDC)wParam;
            RECT rc;
            GetClientRect(hwnd, &rc);
            HBRUSH br = (HBRUSH)(COLOR_BTNFACE + 1);
            FillRect(hdc, &rc, br);
            return 1;
        }
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK ToolbarProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_COMMAND) {
        HWND parent = GetParent(hwnd);
        if (parent && IsWindow(parent)) {
            return SendMessageA(parent, msg, wParam, lParam);
        }
    }
    if (msg == WM_NCDESTROY && oldToolbarProc) {
        WNDPROC orig = oldToolbarProc;
        oldToolbarProc = NULL;
        SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)orig);
        return CallWindowProcA(orig, hwnd, msg, wParam, lParam);
    }
    return oldToolbarProc ? CallWindowProcA(oldToolbarProc, hwnd, msg, wParam, lParam)
                          : DefWindowProcA(hwnd, msg, wParam, lParam);
}

static int wrap_annot_lines(HDC hdc, const char* text, int max_w,
                            char lines[][256], int max_lines) {
    int n = 0;
    const char* p = text;
    if (!text) return 0;
    while (*p && n < max_lines) {
        const char* nl = strchr(p, '\n');
        int seg = nl ? (int)(nl - p) : (int)strlen(p);
        if (seg == 0) {
            lines[n++][0] = '\0';
        } else {
            char word[256], line[512];
            int wi = 0, li = 0, i;
            line[0] = '\0';
            for (i = 0; i <= seg && n < max_lines; i++) {
                char ch = (i < seg) ? p[i] : ' ';
                if (ch == ' ' || ch == '\t') {
                    if (wi > 0) {
                        word[wi] = '\0';
                        char cand[512];
                        snprintf(cand, sizeof(cand), "%s%s%s", line, li ? " " : "", word);
                        SIZE e;
                        GetTextExtentPoint32A(hdc, cand, (int)strlen(cand), &e);
                        if (e.cx > max_w && li > 0) {
                            snprintf(lines[n++], 256, "%s", line);
                            if (n >= max_lines) break;
                            li = snprintf(line, sizeof(line), "%s", word);
                        } else {
                            li = snprintf(line, sizeof(line), "%s", cand);
                        }
                        wi = 0;
                    }
                } else if (wi < 255) {
                    word[wi++] = ch;
                }
            }
            if (li > 0 && n < max_lines) snprintf(lines[n++], 256, "%s", line);
        }
        p = nl ? nl + 1 : p + seg;
    }
    return n;
}

static void render_text_annots(HDC hdc) {
    if (!current_doc.is_loaded) return;
    double scale;
    int pw, ph, ox, oy;
    compute_view(&scale, &pw, &ph, &ox, &oy);

    for (int i = 0; i < num_text_annots; i++) {
        PdfAnnText* t = &text_annots[i];
        if (!t->valid || t->page != current_doc.current_page) continue;

        int fH = (int)(t->font_size * scale + 0.5);
        if (fH < 4) fH = 4;
        int esc = (int)(t->rot * 10.0);
        HFONT hf = CreateFontA(-fH, 0, esc, esc, FW_NORMAL, 0, 0, 0, ANSI_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, "Arial");
        if (!hf) continue;
        HGDIOBJ of = SelectObject(hdc, hf);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, t->color);

        double wrap_units = fabs(t->x2 - t->x);
        if (wrap_units <= 0.01) wrap_units = ANN_WRAP_WIDTH;
        int wrap_px = (int)(wrap_units * scale);
        if (wrap_px < 16) wrap_px = 16;

        char lines[16][256];
        int nlines = wrap_annot_lines(hdc, t->text, wrap_px, lines, 16);
        int maxw = 1, li;
        for (li = 0; li < nlines; li++) {
            SIZE e;
            if (GetTextExtentPoint32A(hdc, lines[li], (int)strlen(lines[li]), &e) &&
                e.cx > maxw) maxw = e.cx;
        }

        int ax = ox + (int)(t->x * scale + 0.5);
        int ay = oy + (int)(t->y * scale + 0.5);
        int dx = 0;
        if (t->align == 1) dx = -maxw / 2;
        else if (t->align == 2) dx = -maxw;

        for (li = 0; li < nlines; li++)
            TextOutA(hdc, ax + dx, ay + li * fH, lines[li], (int)strlen(lines[li]));

        SelectObject(hdc, of);
        DeleteObject(hf);
    }
}

static void render_active_stroke(HDC hdc) {
    if (!current_doc.is_loaded || !cur_stroke || cur_stroke->ptCount <= 0) return;
    if (cur_stroke_page != current_doc.current_page) return;

    double scale;
    int pw, ph, ox, oy;
    compute_view(&scale, &pw, &ph, &ox, &oy);

    int pen_w = (int)(2.0 * scale + 0.5);
    if (pen_w < 2) pen_w = 2;

    COLORREF col = ink_palette[ink_color_idx];
    HPEN pen = CreatePen(PS_SOLID, pen_w, col);
    if (!pen) return;
    HGDIOBJ old_pen = SelectObject(hdc, pen);

    int n = cur_stroke->ptCount;
    if (n == 1) {
        int x = ox + (int)(cur_stroke->ptsX[0] * scale + 0.5);
        int y = oy + (int)(cur_stroke->ptsY[0] * scale + 0.5);
        MoveToEx(hdc, x, y, NULL);
        LineTo(hdc, x + 1, y);
    } else {
        POINT* pts = (POINT*)malloc((size_t)n * sizeof(POINT));
        if (pts) {
            for (int i = 0; i < n; i++) {
                pts[i].x = ox + (int)(cur_stroke->ptsX[i] * scale + 0.5);
                pts[i].y = oy + (int)(cur_stroke->ptsY[i] * scale + 0.5);
            }
            Polyline(hdc, pts, n);
            free(pts);
        }
    }

    SelectObject(hdc, old_pen);
    DeleteObject(pen);
}

static BOOL ann_text_corners_screen(int shape_idx, POINT out_pts[4]) {
    PdfVectorAnnotation* ann = ann_current_page();
    if (!ann || !ann->shapes || shape_idx < 0 || shape_idx >= ann->shape_count || !out_pts) {
        return FALSE;
    }
    PdfAnnShape* s = &ann->shapes[shape_idx];
    if (s->type != 4 || s->ptCount < 1) return FALSE;

    double scale;
    int pw, ph, ox, oy;
    compute_view(&scale, &pw, &ph, &ox, &oy);

    double p_w = 0.0, p_h = 0.0;
    pdf_page_media_size(&current_doc.doc, current_doc.current_page, &p_w, &p_h);
    if (p_w <= 0.0) p_w = current_doc.page_width > 0.0 ? current_doc.page_width : 612.0;
    if (p_h <= 0.0) p_h = current_doc.page_height > 0.0 ? current_doc.page_height : 792.0;

    double scX = (double)pw / p_w;
    double scY = (double)ph / p_h;

    int tx = ox + (int)(s->ptsX[0] * scX + 0.5);
    int ty = oy + (int)(s->ptsY[0] * scY + 0.5);
    int fSize = s->fontSize > 0 ? s->fontSize : 24;
    if (fSize > 400) fSize = 400;
    int fH = (int)((double)fSize * (scY / 10.0));
    if (fH < 4) fH = 4;
    if (fH > 2000) fH = 2000;

    double angleDeg = fmod(s->rot, 360.0);
    if (angleDeg < 0.0) angleDeg += 360.0;

    HDC hdc = GetDC(hwndMain);
    if (!hdc) return FALSE;
    HFONT hFont = CreateFontA(fH, 0, 0, 0, FW_NORMAL, 0, 0, 0,
                              ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, "Arial");
    HGDIOBJ oldFont = hFont ? SelectObject(hdc, hFont) : NULL;

    char dispT[256];
    if (s->text[0] == '{' && s->text[1] == '{') {
        strncpy(dispT, s->text + 2, sizeof(dispT) - 1);
        dispT[sizeof(dispT) - 1] = '\0';
        char* pEnd = strstr(dispT, "}}");
        if (pEnd) *pEnd = '\0';
    } else {
        strncpy(dispT, s->text, sizeof(dispT) - 1);
        dispT[sizeof(dispT) - 1] = '\0';
    }

    int lwmax = 0, lh = fH, lines = 0;
    char* line = dispT;
    while (line) {
        char* nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        SIZE ext;
        if (GetTextExtentPoint32A(hdc, line, (int)strlen(line), &ext)) {
            if (ext.cx > lwmax) lwmax = ext.cx;
            if (ext.cy > 0) lh = ext.cy;
        }
        lines++;
        if (nl) *nl = '\n';
        line = nl ? nl + 1 : NULL;
    }
    if (lines < 1) lines = 1;
    if (lwmax < 12) lwmax = 12;

    if (oldFont) SelectObject(hdc, oldFont);
    if (hFont) DeleteObject(hFont);
    ReleaseDC(hwndMain, hdc);

    int x0 = -2, x1 = lwmax + 2;
    if (s->useFill == 1) {
        x0 = -lwmax / 2 - 2;
        x1 = lwmax - (lwmax / 2) + 2;
    } else if (s->useFill == 2) {
        x0 = -lwmax - 2;
        x1 = 2;
    }

    int y0 = -2;
    int y1 = lines * lh + 2;

    double rad = angleDeg * PI / 180.0;
    double cosR = cos(rad);
    double sinR = -sin(rad);

    int cx[4] = { x0, x1, x1, x0 };
    int cy[4] = { y0, y0, y1, y1 };
    for (int i = 0; i < 4; i++) {
        double rx = cx[i] * cosR - cy[i] * sinR;
        double ry = cx[i] * sinR + cy[i] * cosR;
        out_pts[i].x = tx + (int)(rx + (rx >= 0.0 ? 0.5 : -0.5));
        out_pts[i].y = ty + (int)(ry + (ry >= 0.0 ? 0.5 : -0.5));
    }
    return TRUE;
}

static void ann_draw_selection(HDC hdc) {
    POINT corners[5];
    if (!hdc || !ann_text_corners_screen(sel_text, corners)) return;
    corners[4] = corners[0];

    HPEN pen = CreatePen(PS_DASH, 1, RGB(255, 120, 0));
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    Polyline(hdc, corners, 5);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

#ifdef _WIN32
static void pdf_render_page_stub(HDC hdc, PdfDocument* doc, int x, int y, int width, int height) {
    if (!doc->is_loaded) return;
    pdf_render_page(hdc, &doc->doc, doc->current_page, x, y, width, height);
}
#endif
/* =========================================
   ANNOTATION & TOOL ACTIONS
   ========================================= */

static void apply_tool_mode(enum AnnotToolMode mode) {
    annot_tool_mode = mode;
    pan_mode_active = (mode == TOOL_PAN);
    if (mode == TOOL_PAN) snprintf(last_ann_label, sizeof(last_ann_label), "Pan");
    else if (mode == TOOL_INK) snprintf(last_ann_label, sizeof(last_ann_label), "Ink");
    else if (mode == TOOL_TEXT) snprintf(last_ann_label, sizeof(last_ann_label), "Text");
    else if (mode == TOOL_SELECTIVE_ERASE) snprintf(last_ann_label, sizeof(last_ann_label), "Selective Erase");
}

static void reset_to_pan_mode(HWND hwnd) {
    pending_ann_def_idx = -1;
    pan_mode_active = TRUE;
    annot_tool_mode = TOOL_PAN;
    edit_mode = EDIT_MODE_NONE;
    apply_tool_mode(TOOL_PAN);
    if (hCbAnnot && IsWindow(hCbAnnot)) {
        SendMessageA(hCbAnnot, CB_SETCURSEL, TOOL_PAN, 0);
    }
    if (hBtnPan && IsWindow(hBtnPan)) {
        SetWindowTextA(hBtnPan, "Pan: ON");
    }
    if (hwnd && IsWindow(hwnd)) {
        InvalidateRect(hwnd, NULL, FALSE);
    }
}

static void set_ink_color_index(int idx) {
    if (idx < 0 || idx >= 5) idx = INK_BLUE_IDX;
    ink_color_idx = idx;
    if (hBtnInk && IsWindow(hBtnInk)) {
        char lbl[32];
        snprintf(lbl, sizeof(lbl), "Ink: %s", ink_names[ink_color_idx]);
        SetWindowTextA(hBtnInk, lbl);
    }
}

static void ann_combo_populate_with_ini(HWND hCb) {
    if (!hCb || !IsWindow(hCb)) return;
    SendMessageA(hCb, CB_RESETCONTENT, 0, 0);

    SendMessageA(hCb, CB_ADDSTRING, 0, (LPARAM)"Pan");
    SendMessageA(hCb, CB_ADDSTRING, 0, (LPARAM)"Ink / Markup");
    SendMessageA(hCb, CB_ADDSTRING, 0, (LPARAM)"Text Note");
    SendMessageA(hCb, CB_ADDSTRING, 0, (LPARAM)"Selective Erase");

    for (int i = 0; i < ann_def_count && i < MAX_ANN_DEFS; i++) {
        if (ann_defs[i].label[0]) {
            SendMessageA(hCb, CB_ADDSTRING, 0, (LPARAM)ann_defs[i].label);
        }
    }

    SendMessageA(hCb, CB_SETCURSEL, TOOL_PAN, 0);
}

static void font_size_combo_populate(HWND hCombo) {
    if (!hCombo || !IsWindow(hCombo)) return;
    char buf[16];
    int best_idx = -1;

    SendMessageA(hCombo, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < num_font_size_choices; i++) {
        snprintf(buf, sizeof(buf), "%d", font_size_choices[i]);
        SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)buf);
        if (font_size_choices[i] == ann_font_size) {
            best_idx = i;
        }
    }

    if (best_idx >= 0) {
        SendMessageA(hCombo, CB_SETCURSEL, best_idx, 0);
    } else {
        snprintf(buf, sizeof(buf), "%d", ann_font_size > 0 ? ann_font_size : 14);
        SetWindowTextA(hCombo, buf);
    }
}

static void ann_sync_font_size_dropdown(void) {
    if (!hCmbTSize) return;
    int sz = default_text_size;
    PdfVectorAnnotation* ann = ann_current_page();
    if (ann && ann->shapes && sel_text >= 0 && sel_text < ann->shape_count &&
        ann->shapes[sel_text].type == 4) {
        if (ann->shapes[sel_text].fontSize > 0) {
            sz = ann->shapes[sel_text].fontSize;
        }
    }
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", sz);
    SetWindowTextA(hCmbTSize, buf);
}

static void apply_custom_font_size_value(HWND hwnd, int sz) {
    if (sz < 4) sz = 4;
    if (sz > 400) sz = 400;

    ann_font_size = sz;
    default_text_size = sz;

    PdfVectorAnnotation* ann = ann_current_page();
    if (ann && ann->shapes && sel_text >= 0 && sel_text < ann->shape_count &&
        ann->shapes[sel_text].type == 4) {
        ann->shapes[sel_text].fontSize = sz;
        pdf_ann_save_page(&current_doc.doc, current_doc.current_page);
    }

    cache_dirty = 1;
    if (hwnd && IsWindow(hwnd)) {
        InvalidateRect(hwnd, NULL, FALSE);
    }
}

static void ann_change_selected_font(HWND hwnd, int delta) {
    PdfVectorAnnotation* ann = ann_current_page();
    if (!ann || !ann->shapes) return;
    if (sel_text >= 0 && sel_text < ann->shape_count && ann->shapes[sel_text].type == 4) {
        PdfAnnShape* s = &ann->shapes[sel_text];
        int nf = (s->fontSize > 0 ? s->fontSize : 24) + delta;
        if (nf < 4) nf = 4;
        if (nf > 400) nf = 400;
        s->fontSize = nf;
        pdf_ann_save_page(&current_doc.doc, current_doc.current_page);
    } else {
        default_text_size += delta;
        if (default_text_size < 4) default_text_size = 4;
        if (default_text_size > 400) default_text_size = 400;
    }
    ann_sync_font_size_dropdown();
    cache_dirty = 1;
    InvalidateRect(hwnd, NULL, FALSE);
}

static void ann_rotate_selected_text(HWND hwnd, double delta_deg) {
    PdfVectorAnnotation* ann = ann_current_page();
    if (!ann || !ann->shapes) return;
    if (sel_text >= 0 && sel_text < ann->shape_count && ann->shapes[sel_text].type == 4) {
        PdfAnnShape* s = &ann->shapes[sel_text];
        double nr = fmod(s->rot + delta_deg, 360.0);
        if (nr < 0.0) nr += 360.0;
        s->rot = nr;
        pdf_ann_save_page(&current_doc.doc, current_doc.current_page);
        cache_dirty = 1;
        InvalidateRect(hwnd, NULL, FALSE);
    }
}

static BOOL ann_text_bbox_screen(int shape_idx, RECT* rc) {
    POINT pts[4];
    if (!rc || !ann_text_corners_screen(shape_idx, pts)) return FALSE;

    int minX = pts[0].x, maxX = pts[0].x;
    int minY = pts[0].y, maxY = pts[0].y;
    for (int i = 1; i < 4; i++) {
        if (pts[i].x < minX) minX = pts[i].x;
        if (pts[i].x > maxX) maxX = pts[i].x;
        if (pts[i].y < minY) minY = pts[i].y;
        if (pts[i].y > maxY) maxY = pts[i].y;
    }
    SetRect(rc, minX, minY, maxX, maxY);
    return TRUE;
}

static int ann_hit_test_text(int sx, int sy) {
    PdfVectorAnnotation* ann = ann_current_page();
    if (!ann || !ann->shapes) return -1;
    POINT pt = { sx, sy };
    for (int i = ann->shape_count - 1; i >= 0; i--) {
        RECT rc;
        if (ann->shapes[i].type == 4 && ann_text_bbox_screen(i, &rc)) {
            if (PtInRect(&rc, pt)) return i;
        }
    }
    return -1;
}

static void ann_erase_at(HWND hwnd, int sx, int sy) {
    if (!current_doc.is_loaded || current_doc.current_page < 0) return;
    PdfVectorAnnotation* ann = ann_current_page();
    if (!ann || !ann->shapes || ann->shape_count <= 0) return;

    double scale;
    int pw, ph, ox, oy;
    compute_view(&scale, &pw, &ph, &ox, &oy);

    int hit_idx = ann_hit_test_text(sx, sy);

    if (hit_idx < 0) {
        double best_dist2 = 12.0 * 12.0;
        for (int i = ann->shape_count - 1; i >= 0; i--) {
            PdfAnnShape* s = &ann->shapes[i];
            if (s->type == 4 || s->ptCount <= 0) continue;
            for (int j = 0; j < s->ptCount; j++) {
                double px = ox + s->ptsX[j] * scale;
                double py = oy + s->ptsY[j] * scale;
                double dx = px - sx;
                double dy = py - sy;
                double d2 = dx * dx + dy * dy;
                if (d2 <= best_dist2) {
                    best_dist2 = d2;
                    hit_idx = i;
                }
                if (j + 1 < s->ptCount) {
                    double qx = ox + s->ptsX[j + 1] * scale;
                    double qy = oy + s->ptsY[j + 1] * scale;
                    double seg_dx = qx - px;
                    double seg_dy = qy - py;
                    double len2 = seg_dx * seg_dx + seg_dy * seg_dy;
                    double t = 0.0;
                    if (len2 > 1e-6) {
                        t = ((sx - px) * seg_dx + (sy - py) * seg_dy) / len2;
                        if (t < 0.0) t = 0.0;
                        else if (t > 1.0) t = 1.0;
                    }
                    double proj_x = px + t * seg_dx;
                    double proj_y = py + t * seg_dy;
                    double pdx = proj_x - sx;
                    double pdy = proj_y - sy;
                    double pd2 = pdx * pdx + pdy * pdy;
                    if (pd2 <= best_dist2) {
                        best_dist2 = pd2;
                        hit_idx = i;
                    }
                }
            }
        }
    }

    if (hit_idx < 0 || hit_idx >= ann->shape_count) return;

    for (int i = hit_idx; i < ann->shape_count - 1; i++) {
        ann->shapes[i] = ann->shapes[i + 1];
    }
    ann->shape_count--;
    if (sel_text == hit_idx) sel_text = -1;
    else if (sel_text > hit_idx) sel_text--;

    pdf_ann_save_page(&current_doc.doc, current_doc.current_page);
    ann_sync_font_size_dropdown();
    cache_dirty = 1;
    InvalidateRect(hwnd, NULL, FALSE);
}

static void ann_begin_stroke(HWND hwnd, int sx, int sy) {
    if (!current_doc.is_loaded || current_doc.current_page < 0) return;
    cur_stroke = pdf_ann_begin_ink(&current_doc.doc, current_doc.current_page,
                                   ink_palette[ink_color_idx], 2);
    cur_stroke_page = current_doc.current_page;
    if (cur_stroke && cur_stroke->ptCount < PDF_ANN_MAX_POINTS) {
        double px, py;
        screen_to_page(sx, sy, &px, &py);
        cur_stroke->ptsX[0] = px;
        cur_stroke->ptsY[0] = py;
        cur_stroke->ptCount = 1;
    }
    last_pt_sx = sx;
    last_pt_sy = sy;
    is_drawing = TRUE;
    SetCapture(hwnd);
    InvalidateRect(hwnd, NULL, FALSE);
}

static void ann_extend_stroke(HWND hwnd, int sx, int sy) {
    if (!is_drawing || !cur_stroke) return;
    if (abs(sx - last_pt_sx) < 2 && abs(sy - last_pt_sy) < 2) return;
    if (cur_stroke->ptCount >= PDF_ANN_MAX_POINTS) {
        double lx = cur_stroke->ptsX[cur_stroke->ptCount - 1];
        double ly = cur_stroke->ptsY[cur_stroke->ptCount - 1];
        cur_stroke = pdf_ann_begin_ink(&current_doc.doc, cur_stroke_page,
                                       ink_palette[ink_color_idx], 2);
        if (!cur_stroke) { is_drawing = FALSE; return; }
        if (cur_stroke->ptCount < PDF_ANN_MAX_POINTS) {
            cur_stroke->ptsX[0] = lx;
            cur_stroke->ptsY[0] = ly;
            cur_stroke->ptCount = 1;
        }
    }
    double px, py;
    screen_to_page(sx, sy, &px, &py);
    if (cur_stroke->ptCount < PDF_ANN_MAX_POINTS) {
        cur_stroke->ptsX[cur_stroke->ptCount] = px;
        cur_stroke->ptsY[cur_stroke->ptCount] = py;
        cur_stroke->ptCount++;
    }
    last_pt_sx = sx;
    last_pt_sy = sy;
    InvalidateRect(hwnd, NULL, FALSE);
}

static void ann_end_stroke(HWND hwnd) {
    if (is_drawing) ReleaseCapture();
    is_drawing = FALSE;
    if (cur_stroke && cur_stroke_page >= 0) {
        if (cur_stroke->ptCount == 1) {
            cur_stroke->ptsX[1] = cur_stroke->ptsX[0] + 0.5;
            cur_stroke->ptsY[1] = cur_stroke->ptsY[0] + 0.5;
            cur_stroke->ptCount = 2;
        }
        pdf_ann_save_page(&current_doc.doc, cur_stroke_page);
    }
    cur_stroke = NULL;
    cache_dirty = 1;
    InvalidateRect(hwnd, NULL, FALSE);
}

static void extract_preset_text(const AnnDef* def, char* out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!def) return;

    if (def->call[0]) {
        const char* lp = strchr(def->call, '(');
        const char* q1 = lp ? strchr(lp, '"') : strchr(def->call, '"');
        if (q1) {
            const char* q2 = strchr(q1 + 1, '"');
            if (q2 && q2 > q1 + 1) {
                size_t len = (size_t)(q2 - (q1 + 1));
                if (len >= out_sz) len = out_sz - 1;
                memcpy(out, q1 + 1, len);
                out[len] = '\0';
                return;
            }
        }
    }

    if (def->label[0]) {
        snprintf(out, out_sz, "%s", def->label);
    } else {
        snprintf(out, out_sz, "Stamp");
    }
}

static int place_preset_annotation_at(HWND hwnd, int sx, int sy) {
    if (pending_ann_def_idx < 0 || pending_ann_def_idx >= ann_def_count) return 0;
    if (!current_doc.is_loaded || current_doc.current_page < 0) return 0;

    double px = 0.0, py = 0.0;
    screen_to_page(sx, sy, &px, &py);
    if (px < 0.0) px = 0.0;
    if (py < 0.0) py = 0.0;
    if (current_doc.page_width > 0.0 && px > current_doc.page_width) px = current_doc.page_width;
    if (current_doc.page_height > 0.0 && py > current_doc.page_height) py = current_doc.page_height;

    const AnnDef* def = &ann_defs[pending_ann_def_idx];
    char stamp_text[256] = {0};
    extract_preset_text(def, stamp_text, sizeof(stamp_text));

    int preset_font = (ann_font_size > 0) ? ann_font_size : default_text_size;
    if (preset_font < 4) preset_font = 14;

    COLORREF col = ink_palette[ink_color_idx];
    int placed = 0;

    PdfAnnShape* s = pdf_ann_begin_text(&current_doc.doc, current_doc.current_page,
                                        px, py, col, stamp_text, preset_font);
    if (s) {
        PdfVectorAnnotation* ann = ann_current_page();
        if (ann && ann->shapes && ann->shape_count > 0) {
            sel_text = ann->shape_count - 1;
            if (def->call[0]) {
                const char* lp = strchr(def->call, '(');
                const char* q = lp ? strchr(lp, '"') : NULL;
                const char* c1 = q ? strchr(q, ',') : NULL;
                while (c1) {
                    const char* j = c1 + 1;
                    while (*j == ' ' || *j == '\t') j++;
                    if (toupper((unsigned char)j[0]) == 'C') {
                        ann->shapes[sel_text].useFill = 1;
                        break;
                    }
                    if (toupper((unsigned char)j[0]) == 'R') {
                        ann->shapes[sel_text].useFill = 2;
                        break;
                    }
                    c1 = strchr(c1 + 1, ',');
                }
            }
        }
        pdf_ann_save_page(&current_doc.doc, current_doc.current_page);
        placed = 1;
    }

    cache_dirty = 1;
    reset_to_pan_mode(hwnd);
    if (hwnd && IsWindow(hwnd)) {
        InvalidateRect(hwnd, NULL, FALSE);
    }
    return placed;
}

/* =========================================
   SUB-DIALOGS & SAVE HOOK PROCS
   ========================================= */

static void ann_editor_close(HWND hwnd) {
    if (hwndMain) EnableWindow(hwndMain, TRUE);
    if (hwnd) DestroyWindow(hwnd);
    if (hwnd == hwndAnnEdit) hwndAnnEdit = NULL;
}

static void ann_editor_save(HWND hwnd) {
    if (current_doc.is_loaded && ann_edit_page >= 0 && ann_edit_page < current_doc.doc.page_count) {
        PdfVectorAnnotation* ann = &current_doc.doc.annotations[ann_edit_page];
        if (ann->shapes && ann_edit_shape >= 0 && ann_edit_shape < ann->shape_count &&
            ann->shapes[ann_edit_shape].type == 4) {
            char buf[512];
            GetWindowTextA(hEdAnn, buf, (int)sizeof(buf));
            char* dst = ann->shapes[ann_edit_shape].text;
            int o = 0;
            for (int i = 0; buf[i] && o < (int)sizeof(ann->shapes[ann_edit_shape].text) - 1; i++) {
                if (buf[i] == '\r' && buf[i + 1] == '\n') continue;
                dst[o++] = buf[i];
            }
            dst[o] = '\0';
            pdf_ann_save_page(&current_doc.doc, ann_edit_page);
            cache_dirty = 1;
            InvalidateRect(hwndMain, NULL, FALSE);
        }
    }
    ann_editor_close(hwnd);
}

static LRESULT CALLBACK AnnEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
            hEdAnn = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
                                     WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                                     ES_MULTILINE | ES_AUTOVSCROLL,
                                     10, 10, 340, 110, hwnd, (HMENU)IDE_ED_TEXT, NULL, NULL);
            HWND hOk = CreateWindowA("BUTTON", "OK", WS_CHILD | WS_VISIBLE,
                                     170, 130, 80, 26, hwnd, (HMENU)IDE_BTN_OK, NULL, NULL);
            HWND hCancel = CreateWindowA("BUTTON", "Cancel", WS_CHILD | WS_VISIBLE,
                                         260, 130, 80, 26, hwnd, (HMENU)IDE_BTN_CANCEL, NULL, NULL);
            SendMessageA(hEdAnn, WM_SETFONT, (WPARAM)hFont, TRUE);
            SendMessageA(hOk, WM_SETFONT, (WPARAM)hFont, TRUE);
            SendMessageA(hCancel, WM_SETFONT, (WPARAM)hFont, TRUE);

            if (current_doc.is_loaded && ann_edit_page >= 0 && ann_edit_page < current_doc.doc.page_count) {
                PdfVectorAnnotation* ann = &current_doc.doc.annotations[ann_edit_page];
                if (ann->shapes && ann_edit_shape >= 0 && ann_edit_shape < ann->shape_count) {
                    char tmp[256];
                    strncpy(tmp, ann->shapes[ann_edit_shape].text, sizeof(tmp) - 1);
                    tmp[sizeof(tmp) - 1] = '\0';
                    char out[512];
                    int o = 0;
                    for (int i = 0; tmp[i] && o < (int)sizeof(out) - 2; i++) {
                        if (tmp[i] == '\n') out[o++] = '\r';
                        out[o++] = tmp[i];
                    }
                    out[o] = '\0';
                    SetWindowTextA(hEdAnn, out);
                }
            }
            SetFocus(hEdAnn);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDE_BTN_OK) ann_editor_save(hwnd);
            else if (id == IDE_BTN_CANCEL) ann_editor_close(hwnd);
            return 0;
        }
        case WM_CLOSE:
            ann_editor_close(hwnd);
            return 0;
        case WM_DESTROY:
            if (hwndMain) EnableWindow(hwndMain, TRUE);
            if (hwnd == hwndAnnEdit) hwndAnnEdit = NULL;
            return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static void open_text_editor(HWND hwndOwner, int shape_idx) {
    PdfVectorAnnotation* ann = ann_current_page();
    if (!ann || !ann->shapes || shape_idx < 0 || shape_idx >= ann->shape_count) return;
    if (ann->shapes[shape_idx].type != 4) return;
    if (hwndAnnEdit) { SetFocus(hwndAnnEdit); return; }

    ann_edit_shape = shape_idx;
    ann_edit_page = current_doc.current_page;

    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = AnnEditProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "PdfAnnEditClass";
    RegisterClassExA(&wc);

    EnableWindow(hwndOwner, FALSE);
    hwndAnnEdit = CreateWindowExA(0, "PdfAnnEditClass", "Edit Text Annotation",
                                  WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                                  CW_USEDEFAULT, CW_USEDEFAULT, 370, 200,
                                  hwndOwner, NULL, GetModuleHandle(NULL), NULL);
    if (!hwndAnnEdit) EnableWindow(hwndOwner, TRUE);
    else SetFocus(hwndAnnEdit);
}

static void props_close(HWND hwnd) {
    if (hwndMain) EnableWindow(hwndMain, TRUE);
    if (hwnd) DestroyWindow(hwnd);
    if (hwnd == hwndProps) hwndProps = NULL;
}

static void props_save_clicked(HWND hwnd) {
    PdfInfoFields f;
    memset(&f, 0, sizeof(f));
    GetWindowTextA(hEdTitle, f.title, (int)sizeof(f.title));
    GetWindowTextA(hEdAuthor, f.author, (int)sizeof(f.author));
    GetWindowTextA(hEdSubject, f.subject, (int)sizeof(f.subject));
    GetWindowTextA(hEdKeywords, f.keywords, (int)sizeof(f.keywords));
    GetWindowTextA(hEdCreator, f.creator, (int)sizeof(f.creator));
    GetWindowTextA(hEdProducer, f.producer, (int)sizeof(f.producer));
    GetWindowTextA(hEdCDate, f.creation_date, (int)sizeof(f.creation_date));
    GetWindowTextA(hEdMDate, f.mod_date, (int)sizeof(f.mod_date));

    char szFile[MAX_PATH];
    strncpy(szFile, current_doc.filepath, MAX_PATH - 1);
    szFile[MAX_PATH - 1] = '\0';
    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);
    ofn.lpstrFilter = "PDF Files\0*.pdf\0All Files\0*.*\0";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
    if (!GetSaveFileNameA(&ofn)) return;

    if (!pdf_save_with_info(&current_doc.doc, szFile, &f)) {
        MessageBoxA(hwnd, current_doc.doc.encrypted
                    ? "Cannot save properties: document is encrypted."
                    : "Failed to write the PDF (is the file read-only?)",
                    "Properties", MB_OK | MB_ICONERROR);
        return;
    }

    int page = current_doc.current_page;
    if (pdf_load_file_wrapper(&current_doc, szFile)) {
        if (page >= 0 && page < current_doc.total_pages) current_doc.current_page = page;
        pan_x = pan_y = 0;
    }
    render_cache_reset();
    update_ui_state();
    InvalidateRect(hwndMain, NULL, FALSE);
    MessageBoxA(hwnd, "Properties saved.", "Properties", MB_OK | MB_ICONINFORMATION);
    props_close(hwnd);
}

static LRESULT CALLBACK PropsProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
            struct { int id; const char* label; int y; HWND* ed; } rows[8] = {
                { IDP_ED_TITLE,   "Title:",       10, &hEdTitle },
                { IDP_ED_AUTHOR,  "Author:",      40, &hEdAuthor },
                { IDP_ED_SUBJECT, "Subject:",     70, &hEdSubject },
                { IDP_ED_KEYWORD, "Keywords:",   100, &hEdKeywords },
                { IDP_ED_CREATOR, "Creator:",    130, &hEdCreator },
                { IDP_ED_PRODUC,  "Producer:",   160, &hEdProducer },
                { IDP_ED_CDATE,   "Created:",    190, &hEdCDate },
                { IDP_ED_MDATE,   "Modified:",   220, &hEdMDate },
            };
            for (int i = 0; i < 8; i++) {
                HWND hLbl = CreateWindowA("STATIC", rows[i].label, WS_CHILD | WS_VISIBLE,
                                          10, rows[i].y + 3, 88, 18, hwnd, NULL, NULL, NULL);
                *rows[i].ed = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
                                              WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                              100, rows[i].y, 320, 22, hwnd,
                                              (HMENU)(INT_PTR)rows[i].id, NULL, NULL);
                SendMessageA(hLbl, WM_SETFONT, (WPARAM)hFont, TRUE);
                SendMessageA(*rows[i].ed, WM_SETFONT, (WPARAM)hFont, TRUE);
            }
            HWND hSave = CreateWindowA("BUTTON", "Save...", WS_CHILD | WS_VISIBLE,
                                       100, 258, 90, 26, hwnd, (HMENU)IDP_BTN_SAVE, NULL, NULL);
            HWND hCancel = CreateWindowA("BUTTON", "Cancel", WS_CHILD | WS_VISIBLE,
                                         200, 258, 90, 26, hwnd, (HMENU)IDP_BTN_CANCEL, NULL, NULL);
            SendMessageA(hSave, WM_SETFONT, (WPARAM)hFont, TRUE);
            SendMessageA(hCancel, WM_SETFONT, (WPARAM)hFont, TRUE);

            PdfInfoFields cur;
            memset(&cur, 0, sizeof(cur));
            if (current_doc.is_loaded) pdf_get_info_fields(&current_doc.doc, &cur);
            SetWindowTextA(hEdTitle, cur.title);
            SetWindowTextA(hEdAuthor, cur.author);
            SetWindowTextA(hEdSubject, cur.subject);
            SetWindowTextA(hEdKeywords, cur.keywords);
            SetWindowTextA(hEdCreator, cur.creator);
            SetWindowTextA(hEdProducer, cur.producer);
            SetWindowTextA(hEdCDate, cur.creation_date);
            SetWindowTextA(hEdMDate, cur.mod_date);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDP_BTN_SAVE) props_save_clicked(hwnd);
            else if (id == IDP_BTN_CANCEL) props_close(hwnd);
            return 0;
        }
        case WM_CLOSE:
            props_close(hwnd);
            return 0;
        case WM_DESTROY:
            if (hwndMain) EnableWindow(hwndMain, TRUE);
            if (hwnd == hwndProps) hwndProps = NULL;
            return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static void open_properties(HWND hwnd) {
    if (!current_doc.is_loaded) return;
    if (hwndProps) { SetFocus(hwndProps); return; }

    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(WNDCLASSEXA));
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = PropsProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "PdfPropsClass";
    RegisterClassExA(&wc);

    EnableWindow(hwnd, FALSE);
    hwndProps = CreateWindowExA(0, "PdfPropsClass", "PDF Properties",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 440, 330,
        hwnd, NULL, GetModuleHandle(NULL), NULL);
    if (!hwndProps) EnableWindow(hwnd, TRUE);
    else SetFocus(hwndProps);
}

static void file_date_string(const char* path, char* out, int out_sz, long* out_val) {
    out[0] = '\0';
    if (out_val) *out_val = 0;
    if (!path || !path[0] || !out || out_sz <= 0) return;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fa)) {
        snprintf(out, (size_t)out_sz, "n/a");
        return;
    }
    FILETIME lt;
    SYSTEMTIME st;
    FileTimeToLocalFileTime(&fa.ftLastWriteTime, &lt);
    FileTimeToSystemTime(&lt, &st);
    snprintf(out, (size_t)out_sz, "%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
    if (out_val) *out_val = (long)st.wYear * 10000L + (long)st.wMonth * 100L + (long)st.wDay;
}

static void ensure_list_item_dateval(ListItem* it) {
    if (!it || it->dateval != 0 || it->idx < 0 || it->idx >= common_file_count) return;
    const CommonFile* cf = &common_files[it->idx];
    if (cf->date[0]) {
        long v = 0;
        for (const char* c = cf->date; *c; c++) {
            if (*c >= '0' && *c <= '9') v = v * 10L + (*c - '0');
        }
        it->dateval = v ? v : -1L;
    } else {
        char tmp[16];
        file_date_string(cf->path, tmp, (int)sizeof(tmp), &it->dateval);
        if (it->dateval == 0) it->dateval = -1L;
    }
}

static int list_item_cmp(const void* a, const void* b) {
    ListItem* x = (ListItem*)a;
    ListItem* y = (ListItem*)b;
    const CommonFile* cx = &common_files[x->idx];
    const CommonFile* cy = &common_files[y->idx];
    int r;
    if (list_sort_col == 1) {
        r = _stricmp(cx->desc, cy->desc);
    } else if (list_sort_col == 2) {
        ensure_list_item_dateval(x);
        ensure_list_item_dateval(y);
        if (x->dateval < y->dateval) r = -1;
        else if (x->dateval > y->dateval) r = 1;
        else r = _stricmp(cx->date, cy->date);
    } else {
        r = _stricmp(common_file_name(cx), common_file_name(cy));
    }
    return r * list_sort_dir;
}

static void file_list_fill(HWND hList, const char* filter) {
    if (!hList) return;
    SendMessageA(hList, WM_SETREDRAW, FALSE, 0);
    SendMessageA(hList, LVM_DELETEALLITEMS, 0, 0);

    if (common_file_count > list_item_cap) {
        ListItem* ni = (ListItem*)realloc(list_items, (size_t)common_file_count * sizeof(ListItem));
        if (!ni) {
            SendMessageA(hList, WM_SETREDRAW, TRUE, 0);
            return;
        }
        list_items = ni;
        list_item_cap = common_file_count;
    }

    list_item_count = 0;
    for (int i = 0; i < common_file_count; i++) {
        const CommonFile* cf = &common_files[i];
        const char* p = cf->path ? cf->path : "";
        const char* nm = common_file_name(cf);
        if (filter && filter[0]) {
            if (!stristr(nm, filter) && !stristr(cf->desc, filter) && !stristr(p, filter)) {
                continue;
            }
        }
        list_items[list_item_count].idx = i;
        list_items[list_item_count].dateval = 0;
        list_item_count++;
    }

    if (list_item_count > 1) {
        qsort(list_items, (size_t)list_item_count, sizeof(ListItem), list_item_cmp);
    }

    for (int i = 0; i < list_item_count; i++) {
        const CommonFile* cf = &common_files[list_items[i].idx];
        char date_buf[16];
        const char* dstr = cf->date;
        if (!dstr[0]) {
            file_date_string(cf->path, date_buf, (int)sizeof(date_buf), &list_items[i].dateval);
            dstr = date_buf;
        }

        LVITEMA lvi;
        memset(&lvi, 0, sizeof(lvi));
        lvi.mask = LVIF_TEXT | LVIF_PARAM;
        lvi.iItem = i;
        lvi.pszText = (LPSTR)common_file_name(cf);
        lvi.lParam = (LPARAM)i;
        int idx = (int)SendMessageA(hList, LVM_INSERTITEMA, 0, (LPARAM)&lvi);
        if (idx < 0) continue;

        const char* subs[2] = { cf->desc, dstr };
        for (int s = 0; s < 2; s++) {
            LVITEMA lv;
            memset(&lv, 0, sizeof(lv));
            lv.mask = LVIF_TEXT;
            lv.iItem = idx;
            lv.iSubItem = s + 1;
            lv.pszText = (LPSTR)subs[s];
            SendMessageA(hList, LVM_SETITEMA, 0, (LPARAM)&lv);
        }
    }

    SendMessageA(hList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hList, NULL, FALSE);
}

static void file_list_open_selected(HWND hwnd) {
    (void)hwnd;
    if (!hFileList || !list_items) return;
    int sel = (int)SendMessageA(hFileList, LVM_GETNEXTITEM, (WPARAM)-1,
                                MAKELPARAM(LVNI_SELECTED, 0));
    if (sel < 0 || sel >= list_item_count) return;
    int cidx = list_items[sel].idx;
    if (cidx < 0 || cidx >= common_file_count || !common_files[cidx].path) return;
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s", common_files[cidx].path);
    EnableWindow(hwndMain, TRUE);
    DestroyWindow(hwndFileList);
    open_document_path(hwndMain, path);
}

static LRESULT CALLBACK FileListProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
            CREATESTRUCTA* cs = (CREATESTRUCTA*)lp;

            HWND hLbl = CreateWindowA("STATIC", "Filter:", WS_CHILD | WS_VISIBLE,
                                      10, 13, 40, 18, hwnd, NULL, NULL, NULL);
            hFltEdit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
                                       WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                       55, 10, 385, 24, hwnd, (HMENU)IDL_FLT, NULL, NULL);
            HWND hOk = CreateWindowA("BUTTON", "OK",
                                     WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                     450, 10, 48, 24, hwnd, (HMENU)IDL_OK, NULL, NULL);
            HWND hCancel = CreateWindowA("BUTTON", "Cancel", WS_CHILD | WS_VISIBLE,
                                         502, 10, 48, 24, hwnd, (HMENU)IDL_CANCEL, NULL, NULL);

            hFileList = CreateWindowExA(WS_EX_CLIENTEDGE, WC_LISTVIEWA, "",
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                        LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL,
                                        10, 42, 540, 310, hwnd, (HMENU)IDL_LIST, NULL, NULL);
            if (hFileList) {
                DWORD ex = (DWORD)SendMessageA(hFileList, LVM_GETEXTENDEDLISTVIEWSTYLE, 0, 0);
                SendMessageA(hFileList, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                             ex | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
                LVCOLUMNA col;
                static const char* titles[3] = { "Filename", "Description", "Document Date" };
                static const int widths[3] = { 220, 220, 90 };
                for (int i = 0; i < 3; i++) {
                    memset(&col, 0, sizeof(col));
                    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
                    col.pszText = (LPSTR)titles[i];
                    col.cx = widths[i];
                    col.iSubItem = i;
                    SendMessageA(hFileList, LVM_INSERTCOLUMNA, (WPARAM)i, (LPARAM)&col);
                }
            }

            SendMessageA(hLbl, WM_SETFONT, (WPARAM)hFont, TRUE);
            SendMessageA(hFltEdit, WM_SETFONT, (WPARAM)hFont, TRUE);
            SendMessageA(hOk, WM_SETFONT, (WPARAM)hFont, TRUE);
            SendMessageA(hCancel, WM_SETFONT, (WPARAM)hFont, TRUE);

            list_filter[0] = '\0';
            file_list_fill(hFileList, "");
            SetFocus(hFltEdit);
            (void)cs;
            return 0;
        }
        case WM_SIZE: {
            int w = LOWORD(lp), h = HIWORD(lp);
            if (hFltEdit) MoveWindow(hFltEdit, 55, 10, w - 165, 24, TRUE);
            if (hFileList) MoveWindow(hFileList, 10, 42, w - 20, h - 52, TRUE);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDL_FLT && HIWORD(wp) == EN_CHANGE) {
                GetWindowTextA(hFltEdit, list_filter, (int)sizeof(list_filter));
                file_list_fill(hFileList, list_filter);
            } else if (id == IDL_OK) {
                file_list_open_selected(hwnd);
            } else if (id == IDL_CANCEL) {
                DestroyWindow(hwnd);
            }
            return 0;
        }
        case WM_NOTIFY: {
            NMHDR* nm = (NMHDR*)lp;
            if (nm && nm->idFrom == IDL_LIST) {
                if (nm->code == LVN_COLUMNCLICK) {
                    NMLISTVIEW* nml = (NMLISTVIEW*)lp;
                    if (nml->iSubItem == list_sort_col) list_sort_dir = -list_sort_dir;
                    else { list_sort_col = nml->iSubItem; list_sort_dir = 1; }
                    file_list_fill(hFileList, list_filter);
                } else if (nm->code == NM_DBLCLK) {
                    NMITEMACTIVATE* ia = (NMITEMACTIVATE*)lp;
                    if (ia->iItem >= 0) file_list_open_selected(hwnd);
                }
            }
            return 0;
        }
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (hwndMain) EnableWindow(hwndMain, TRUE);
            if (hwnd == hwndFileList) {
                hwndFileList = NULL;
                hFileList = NULL;
                hFltEdit = NULL;
            }
            return 0;
    }
    return DefWindowProc(hwnd, msg, wp, lp);
}

static void open_file_list_window(HWND owner) {
    if (!owner) owner = hwndMain;
    if (hwndFileList) { SetFocus(hwndFileList); return; }
    if (common_file_count <= 0) {
        MessageBoxA(owner, "No common files are defined in pdfviewer.ini under [CommonFiles].",
                    "Open PDF", MB_OK | MB_ICONINFORMATION);
        return;
    }
    InitCommonControls();

    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = FileListProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "PdfFileListClass";
    RegisterClassExA(&wc);

    EnableWindow(owner, FALSE);
    hwndFileList = CreateWindowExA(0, "PdfFileListClass", "Open PDF - Common Files",
                                   WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
                                   WS_MINIMIZEBOX | WS_VISIBLE,
                                   CW_USEDEFAULT, CW_USEDEFAULT, 570, 420,
                                   owner, NULL, GetModuleHandle(NULL), NULL);
    if (!hwndFileList) EnableWindow(owner, TRUE);
    else SetFocus(hwndFileList);
}

static HWND save_dlg_resolve_edit(HWND hDlgParent, SaveDlgSubclass* st) {
    if (st && st->h_edit && IsWindow(st->h_edit)) {
        return st->h_edit;
    }
    HWND hEd = NULL;
    if (hDlgParent) {
        hEd = GetDlgItem(hDlgParent, 0x0480);
        if (!hEd) hEd = GetDlgItem(hDlgParent, 0x047C);
        if (!hEd) hEd = FindWindowExA(hDlgParent, NULL, "Edit", NULL);
        if (!hEd) {
            HWND hChild = GetWindow(hDlgParent, GW_CHILD);
            while (hChild && !hEd) {
                hEd = GetDlgItem(hChild, 0x0480);
                if (!hEd) hEd = GetDlgItem(hChild, 0x047C);
                if (!hEd) hEd = FindWindowExA(hChild, NULL, "Edit", NULL);
                hChild = GetWindow(hChild, GW_HWNDNEXT);
            }
        }
    }
    if (st && hEd && IsWindow(hEd)) {
        st->h_edit = hEd;
    }
    return (hEd && IsWindow(hEd)) ? hEd : NULL;
}

static void save_dlg_build_default_name(char* out, size_t out_sz) {
    if (!out || out_sz == 0) return;
    out[0] = '\0';
    if (!current_doc.is_loaded || !current_doc.filepath[0]) return;

    const char* slash = strrchr(current_doc.filepath, '\\');
    const char* slash2 = strrchr(current_doc.filepath, '/');
    if (slash2 > slash) slash = slash2;
    const char* fname = slash ? slash + 1 : current_doc.filepath;

    char base[MAX_PATH];
    char ext[32] = "";
    snprintf(base, sizeof(base), "%s", fname);
    char* dot = strrchr(base, '.');
    if (dot) {
        snprintf(ext, sizeof(ext), "%s", dot);
        *dot = '\0';
    }
    snprintf(out, out_sz, "%s_%s", base, ext[0] ? ext : ".pdf");
}

static void save_dlg_capture_initial_if_empty(SaveDlgSubclass* st, HWND hEd) {
    if (!st || st->initial_name[0] != '\0') return;
    if (hEd && IsWindow(hEd)) {
        char cur[MAX_PATH] = {0};
        GetWindowTextA(hEd, cur, (int)sizeof(cur));
        if (cur[0] != '\0') {
            snprintf(st->initial_name, sizeof(st->initial_name), "%s", cur);
            return;
        }
    }
    save_dlg_build_default_name(st->initial_name, sizeof(st->initial_name));
}

static void save_dlg_caret_end(HWND hCtrl) {
    if (!hCtrl || !IsWindow(hCtrl)) return;
    int len = GetWindowTextLengthA(hCtrl);
    SendMessageA(hCtrl, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageA(hCtrl, EM_SCROLLCARET, 0, 0);
}

static void save_dlg_apply_tag_index(SaveDlgSubclass* st, int idx) {
    if (!st || !st->h_edit || !IsWindow(st->h_edit) || idx < 0 || idx >= save_tag_count) return;

    char expanded[128] = {0};
    save_tag_expand_tokens(save_tags[idx].pattern, expanded, sizeof(expanded));

    char cur_name[MAX_PATH] = {0};
    GetWindowTextA(st->h_edit, cur_name, (int)sizeof(cur_name));

    char next_name[MAX_PATH] = {0};
    save_tag_append_filename(cur_name, expanded, next_name, sizeof(next_name));

    SetWindowTextA(st->h_edit, next_name);
    save_dlg_caret_end(st->h_edit);
    SetFocus(st->h_edit);
}

static void save_dlg_reset_initial_name(SaveDlgSubclass* st) {
    if (!st) return;
    HWND hEd = save_dlg_resolve_edit(st->h_dlg, st);
    if (!hEd) return;

    save_dlg_capture_initial_if_empty(st, hEd);

    char target[MAX_PATH] = {0};
    if (st->initial_name[0]) {
        snprintf(target, sizeof(target), "%s", st->initial_name);
    } else {
        save_dlg_build_default_name(target, sizeof(target));
    }
    if (!target[0]) {
        GetWindowTextA(hEd, target, (int)sizeof(target));
    }

    if (st->h_combo && IsWindow(st->h_combo)) {
        SendMessageA(st->h_combo, CB_SETCURSEL, (WPARAM)-1, 0);
    }

    SetWindowTextA(hEd, target);
    SendMessageA(hEd, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hEd), EN_CHANGE), (LPARAM)hEd);
    save_dlg_caret_end(hEd);
    if (st->h_dlg && IsWindow(st->h_dlg)) {
        PostMessageA(st->h_dlg, WM_SAVE_FIX_CARET, 0, 0);
    }
    SetFocus(hEd);
}

static void save_dlg_apply_tab_zorder(SaveDlgSubclass* st) {
    if (!st) return;
    HWND prev = st->h_combo;
    HWND chain[4] = { st->h_clear, st->h_stub1, st->h_stub2, st->h_stub3 };
    for (int i = 0; i < 4; i++) {
        if (prev && chain[i] && IsWindow(prev) && IsWindow(chain[i])) {
            SetWindowPos(chain[i], prev, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            prev = chain[i];
        }
    }
}

static void save_dlg_position_strip(HWND hDlgParent, SaveDlgSubclass* st) {
    if (!hDlgParent || !st) return;

    RECT rcClient;
    if (!GetClientRect(hDlgParent, &rcClient)) return;

    int margin = 12;
    int gap = 6;
    int row_y = rcClient.bottom - 34;
    if (row_y < 10) row_y = 10;

    int label_w = 58;
    int clear_w = 52;
    int stub_w  = 54;

    int right_align = rcClient.right - margin;
    HWND hCancel = GetDlgItem(hDlgParent, IDCANCEL);
    if (hCancel && IsWindow(hCancel)) {
        RECT rcCancel;
        if (GetWindowRect(hCancel, &rcCancel)) {
            MapWindowPoints(HWND_DESKTOP, hDlgParent, (POINT*)&rcCancel, 2);
            if (rcCancel.right > margin + 120) {
                right_align = rcCancel.right;
            }
        }
    }

    int stub3_x = right_align - stub_w;
    int stub2_x = stub3_x - gap - stub_w;
    int stub1_x = stub2_x - gap - stub_w;
    int clear_x = stub1_x - gap - clear_w;

    int label_x = margin;
    int cb_x = label_x + label_w + gap;
    int cb_w = clear_x - gap - cb_x;
    if (cb_w < 80) cb_w = 80;

    if (st->h_label && IsWindow(st->h_label)) {
        SetWindowPos(st->h_label, HWND_TOP, label_x, row_y + 3, label_w, 18, SWP_NOACTIVATE);
        ShowWindow(st->h_label, SW_SHOW);
    }
    if (st->h_combo && IsWindow(st->h_combo)) {
        SetWindowPos(st->h_combo, HWND_TOP, cb_x, row_y, cb_w, 180, SWP_NOACTIVATE);
        ShowWindow(st->h_combo, SW_SHOW);
    }
    if (st->h_clear && IsWindow(st->h_clear)) {
        SetWindowPos(st->h_clear, HWND_TOP, clear_x, row_y - 1, clear_w, 23, SWP_NOACTIVATE);
        ShowWindow(st->h_clear, SW_SHOW);
    }
    if (st->h_stub1 && IsWindow(st->h_stub1)) {
        SetWindowPos(st->h_stub1, HWND_TOP, stub1_x, row_y - 1, stub_w, 23, SWP_NOACTIVATE);
        ShowWindow(st->h_stub1, SW_SHOW);
    }
    if (st->h_stub2 && IsWindow(st->h_stub2)) {
        SetWindowPos(st->h_stub2, HWND_TOP, stub2_x, row_y - 1, stub_w, 23, SWP_NOACTIVATE);
        ShowWindow(st->h_stub2, SW_SHOW);
    }
    if (st->h_stub3 && IsWindow(st->h_stub3)) {
        SetWindowPos(st->h_stub3, HWND_TOP, stub3_x, row_y - 1, stub_w, 23, SWP_NOACTIVATE);
        ShowWindow(st->h_stub3, SW_SHOW);
    }

    save_dlg_apply_tab_zorder(st);
    InvalidateRect(hDlgParent, NULL, TRUE);
}

static void save_dlg_layout_controls(HWND hDlgParent, SaveDlgSubclass* st) {
    if (!hDlgParent || !st) return;

    if (!st->laid_out) {
        st->laid_out = 1;
        RECT rcDlg;
        if (GetWindowRect(hDlgParent, &rcDlg)) {
            int cur_w = rcDlg.right - rcDlg.left;
            int cur_h = rcDlg.bottom - rcDlg.top;
            int min_w = 560;
            int new_w = cur_w + 180;
            if (new_w < min_w) new_w = min_w;
            int new_h = cur_h + 42;
            SetWindowPos(hDlgParent, NULL, 0, 0, new_w, new_h,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }

    save_dlg_position_strip(hDlgParent, st);
}

static void save_dlg_release(SaveDlgSubclass* st) {
    if (!st) return;
    st->refs--;
    if (st->refs <= 0) {
        free(st);
    }
}

static LRESULT CALLBACK save_edit_subclass_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    SaveDlgSubclass* st = (SaveDlgSubclass*)GetPropA(hwnd, "SaveDlgSubState");
    WNDPROC orig = st ? st->orig_edit_proc : NULL;

    if (msg == WM_SETFOCUS) {
        LRESULT res = orig ? CallWindowProcA(orig, hwnd, msg, wp, lp)
                           : DefWindowProcA(hwnd, msg, wp, lp);
        save_dlg_caret_end(hwnd);
        return res;
    }

    if (msg == WM_NCDESTROY) {
        if (orig) SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)orig);
        RemovePropA(hwnd, "SaveDlgSubState");
        if (st) {
            st->orig_edit_proc = NULL;
            st->h_edit = NULL;
            save_dlg_release(st);
        }
        return orig ? CallWindowProcA(orig, hwnd, msg, wp, lp)
                    : DefWindowProcA(hwnd, msg, wp, lp);
    }

    return orig ? CallWindowProcA(orig, hwnd, msg, wp, lp)
                : DefWindowProcA(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK save_combo_subclass_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    SaveDlgSubclass* st = (SaveDlgSubclass*)GetPropA(hwnd, "SaveDlgSubState");
    WNDPROC orig = st ? st->orig_combo_proc : NULL;

    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        int sel = (int)SendMessageA(hwnd, CB_GETCURSEL, 0, 0);
        if (st && sel >= 0 && sel < save_tag_count) {
            save_dlg_apply_tag_index(st, sel);
            return 0;
        }
    }

    if (msg == WM_NCDESTROY) {
        if (orig) SetWindowLongPtrA(hwnd, GWLP_WNDPROC, (LONG_PTR)orig);
        RemovePropA(hwnd, "SaveDlgSubState");
        if (st) {
            st->orig_combo_proc = NULL;
            st->h_combo = NULL;
            save_dlg_release(st);
        }
        return orig ? CallWindowProcA(orig, hwnd, msg, wp, lp)
                    : DefWindowProcA(hwnd, msg, wp, lp);
    }

    return orig ? CallWindowProcA(orig, hwnd, msg, wp, lp)
                : DefWindowProcA(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK save_dlg_subclass_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    SaveDlgSubclass* st = (SaveDlgSubclass*)GetPropA(hwnd, "SaveDlgSubState");
    WNDPROC orig = (st && st->orig_dlg_proc) ? st->orig_dlg_proc : DefDlgProcA;

    if (msg == WM_SAVE_FIX_CARET) {
        if (st) {
            HWND hEd = save_dlg_resolve_edit(hwnd, st);
            save_dlg_capture_initial_if_empty(st, hEd);
            save_dlg_caret_end(hEd);
        }
        return 0;
    }

    if (msg == WM_SIZE || msg == WM_WINDOWPOSCHANGED) {
        LRESULT lr = CallWindowProcA(orig, hwnd, msg, wp, lp);
        if (st) {
            save_dlg_position_strip(hwnd, st);
        }
        return lr;
    }

    if (msg == WM_KEYDOWN && wp == VK_TAB && st) {
        BOOL prev_tab = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        HWND cur = GetFocus();
        HWND hEd = save_dlg_resolve_edit(hwnd, st);
        if (cur == hEd || cur == st->h_combo ||
            cur == st->h_clear || cur == st->h_stub1 ||
            cur == st->h_stub2 || cur == st->h_stub3) {
            HWND next = GetNextDlgTabItem(hwnd, cur, prev_tab);
            if (next && IsWindow(next)) {
                SetFocus(next);
                return 0;
            }
        }
    }

    if (msg == WM_COMMAND) {
        int id = LOWORD(wp);
        int code = HIWORD(wp);

        if (id == IDC_SAVE_TAG_CLEAR) {
            save_dlg_reset_initial_name(st);
            return 0;
        }
        if (id == IDC_SAVE_TAG_STUB1 || id == IDC_SAVE_TAG_STUB2 || id == IDC_SAVE_TAG_STUB3) {
            if (st) {
                HWND hEd = save_dlg_resolve_edit(hwnd, st);
                if (hEd && IsWindow(hEd)) SetFocus(hEd);
            }
            return 0;
        }
        if (id == IDC_SAVE_TAG_COMBO && code == CBN_SELCHANGE) {
            if (st && st->h_combo && IsWindow(st->h_combo)) {
                int sel = (int)SendMessageA(st->h_combo, CB_GETCURSEL, 0, 0);
                save_dlg_apply_tag_index(st, sel);
            }
            return 0;
        }
    }

    if (msg == WM_NCDESTROY) {
        if (st) {
            RemovePropA(hwnd, "SaveDlgSubState");
            st->h_dlg = NULL;
            st->orig_dlg_proc = NULL;
        }
        LRESULT lr = CallWindowProcA(orig, hwnd, msg, wp, lp);
        save_dlg_release(st);
        return lr;
    }

    return CallWindowProcA(orig, hwnd, msg, wp, lp);
}

static UINT_PTR CALLBACK template_save_hook_proc(HWND hdlg, UINT msg, WPARAM wp, LPARAM lp) {
    (void)wp;
    if (msg == WM_NOTIFY) {
        OFNOTIFYA* ofn_notify = (OFNOTIFYA*)lp;
        if (ofn_notify && ofn_notify->hdr.code == CDN_INITDONE) {
            HWND hDlgParent = GetParent(hdlg);
            if (hDlgParent && !GetPropA(hDlgParent, "SaveDlgSubState")) {
                SaveDlgSubclass* st = (SaveDlgSubclass*)calloc(1, sizeof(SaveDlgSubclass));
                if (st) {
                    st->refs = 1;
                    st->h_dlg = hDlgParent;
                    st->orig_dlg_proc = (WNDPROC)SetWindowLongPtrA(
                        hDlgParent, GWLP_WNDPROC, (LONG_PTR)save_dlg_subclass_proc);
                    SetPropA(hDlgParent, "SaveDlgSubState", (HANDLE)st);

                    st->h_edit = save_dlg_resolve_edit(hDlgParent, st);
                    st->initial_name[0] = '\0';
                    save_dlg_capture_initial_if_empty(st, st->h_edit);
                    if (st->h_edit) {
                        st->refs++;
                        st->orig_edit_proc = (WNDPROC)SetWindowLongPtrA(
                            st->h_edit, GWLP_WNDPROC, (LONG_PTR)save_edit_subclass_proc);
                        SetPropA(st->h_edit, "SaveDlgSubState", (HANDLE)st);
                    }

                    HINSTANCE hInst = (HINSTANCE)GetWindowLongPtrA(hDlgParent, GWLP_HINSTANCE);
                    if (!hInst) hInst = GetModuleHandleA(NULL);
                    HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

                    st->h_label = CreateWindowExA(
                        0, "STATIC", "Save Tag:",
                        WS_CHILD | WS_VISIBLE,
                        12, 10, 58, 18,
                        hDlgParent, (HMENU)(INT_PTR)IDC_SAVE_TAG_LABEL, hInst, NULL);
                    if (st->h_label && hFont) {
                        SendMessageA(st->h_label, WM_SETFONT, (WPARAM)hFont, TRUE);
                    }

                    st->h_combo = CreateWindowExA(
                        WS_EX_CLIENTEDGE, "COMBOBOX", "",
                        WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP,
                        76, 7, 165, 180,
                        hDlgParent, (HMENU)(INT_PTR)IDC_SAVE_TAG_COMBO, hInst, NULL);
                    if (st->h_combo) {
                        if (hFont) SendMessageA(st->h_combo, WM_SETFONT, (WPARAM)hFont, TRUE);
                        save_tags_populate_combo(st->h_combo);
                        st->refs++;
                        st->orig_combo_proc = (WNDPROC)SetWindowLongPtrA(
                            st->h_combo, GWLP_WNDPROC, (LONG_PTR)save_combo_subclass_proc);
                        SetPropA(st->h_combo, "SaveDlgSubState", (HANDLE)st);
                    }

                    st->h_clear = CreateWindowExA(
                        0, "BUTTON", "Clear",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        247, 7, 52, 23,
                        hDlgParent, (HMENU)(INT_PTR)IDC_SAVE_TAG_CLEAR, hInst, NULL);
                    if (st->h_clear && hFont) {
                        SendMessageA(st->h_clear, WM_SETFONT, (WPARAM)hFont, TRUE);
                    }

                    st->h_stub1 = CreateWindowExA(
                        0, "BUTTON", "Stub 1",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        305, 7, 54, 23,
                        hDlgParent, (HMENU)(INT_PTR)IDC_SAVE_TAG_STUB1, hInst, NULL);
                    if (st->h_stub1 && hFont) {
                        SendMessageA(st->h_stub1, WM_SETFONT, (WPARAM)hFont, TRUE);
                    }

                    st->h_stub2 = CreateWindowExA(
                        0, "BUTTON", "Stub 2",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        365, 7, 54, 23,
                        hDlgParent, (HMENU)(INT_PTR)IDC_SAVE_TAG_STUB2, hInst, NULL);
                    if (st->h_stub2 && hFont) {
                        SendMessageA(st->h_stub2, WM_SETFONT, (WPARAM)hFont, TRUE);
                    }

                    st->h_stub3 = CreateWindowExA(
                        0, "BUTTON", "Stub 3",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        425, 7, 54, 23,
                        hDlgParent, (HMENU)(INT_PTR)IDC_SAVE_TAG_STUB3, hInst, NULL);
                    if (st->h_stub3 && hFont) {
                        SendMessageA(st->h_stub3, WM_SETFONT, (WPARAM)hFont, TRUE);
                    }

                    save_dlg_layout_controls(hDlgParent, st);
                    PostMessageA(hDlgParent, WM_SAVE_FIX_CARET, 0, 0);
                }
            }
        }
    }
    return 0;
}

static void template_copy_prompt(HWND hwnd, const char* pdf_path) {
    if (!ini_template_mode || !pdf_path || !pdf_path[0]) return;
    if (!current_doc.is_loaded) return;

    const char* slash = strrchr(pdf_path, '\\');
    const char* slash2 = strrchr(pdf_path, '/');
    if (slash2 > slash) slash = slash2;
    const char* fname = slash ? slash + 1 : pdf_path;

    char base[MAX_PATH];
    char ext[32];
    snprintf(base, sizeof(base), "%s", fname);
    char* dot = strrchr(base, '.');
    if (dot) {
        snprintf(ext, sizeof(ext), "%s", dot);
        *dot = '\0';
    } else {
        ext[0] = '\0';
    }

    char init_dir[MAX_PATH];
    if (ini_save_folder[0]) {
        snprintf(init_dir, sizeof(init_dir), "%s", ini_save_folder);
        CreateDirectoryA(init_dir, NULL);
    } else {
        size_t dir_len = slash ? (size_t)(slash - pdf_path) : 0;
        if (dir_len >= sizeof(init_dir)) dir_len = sizeof(init_dir) - 1;
        memcpy(init_dir, pdf_path, dir_len);
        init_dir[dir_len] = '\0';
    }

    char szFile[MAX_PATH];
    snprintf(szFile, sizeof(szFile), "%s_%s", base, ext);

    char filter_ext[48];
    if (ext[0]) {
        snprintf(filter_ext, sizeof(filter_ext), "*%s", ext);
    } else {
        snprintf(filter_ext, sizeof(filter_ext), "*.pdf");
    }

    char filter[128];
    int pos = 0;
    pos += snprintf(filter + pos, sizeof(filter) - (size_t)pos, "PDF Files (%s)", filter_ext) + 1;
    pos += snprintf(filter + pos, sizeof(filter) - (size_t)pos, "%s", filter_ext) + 1;
    pos += snprintf(filter + pos, sizeof(filter) - (size_t)pos, "All Files (*.*)") + 1;
    pos += snprintf(filter + pos, sizeof(filter) - (size_t)pos, "*.*") + 1;
    if ((size_t)pos < sizeof(filter)) filter[pos] = '\0';

    OPENFILENAMEA ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrInitialDir = init_dir[0] ? init_dir : NULL;
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);
    ofn.lpstrFilter = filter;
    ofn.nFilterIndex = 1;
    ofn.lpstrDefExt = (ext[0] == '.') ? (ext + 1) : "pdf";
    ofn.lpfnHook = template_save_hook_proc;
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_EXPLORER | OFN_ENABLEHOOK | OFN_NOCHANGEDIR;

    if (!GetSaveFileNameA(&ofn)) return;
    if (!CopyFileA(pdf_path, szFile, FALSE)) return;

    char ann_dest[MAX_PATH + 16];
    snprintf(ann_dest, sizeof(ann_dest), "%s.ann", szFile);
    pdf_ann_save_doc_file(&current_doc.doc, ann_dest);

    /* Reopen the newly saved copy as the active document */
    int prev_page = current_doc.current_page;
    if (pdf_load_file_wrapper(&current_doc, szFile)) {
        if (prev_page >= 0 && prev_page < current_doc.total_pages) {
            current_doc.current_page = prev_page;
            sync_current_page_size();
        }
        pan_x = pan_y = 0;
        zoom_mode = ZOOM_FIT_PAGE;
        sel_text = -1;
        pending_ann_def_idx = -1;
        dragging_text = FALSE;
        render_cache_reset();
        update_ui_state();
        InvalidateRect(hwnd, NULL, FALSE);
    }
}
static void open_document_path(HWND hwnd, const char* path) {
    if (!path || !path[0]) return;
    if (pdf_load_file_wrapper(&current_doc, path)) {
        pan_x = pan_y = 0;
        zoom_mode = ZOOM_FIT_PAGE;
        sel_text = -1;
        pending_ann_def_idx = -1;
        dragging_text = FALSE;
        update_ui_state();
        InvalidateRect(hwnd, NULL, FALSE);
        template_copy_prompt(hwnd, path);
    } else {
        MessageBoxA(hwnd, path, "Could not open PDF", MB_OK | MB_ICONERROR);
    }
}

static void do_open_command(HWND hwnd) {
    DBG_LOG("do_open_command: ini_list_index=%d", ini_list_index);
    if (ini_list_index) {
        open_file_list_window(hwnd);
        return;
    }
    OPENFILENAMEA ofn;
    char szFile[MAX_PATH] = {0};
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);
    ofn.lpstrFilter = "PDF Files\0*.pdf\0All Files\0*.*\0";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_EXPLORER;
    if (GetOpenFileNameA(&ofn)) {
        open_document_path(hwnd, szFile);
    } else {
        DWORD err = CommDlgExtendedError();
        if (err != 0) {
            DBG_LOG("GetOpenFileNameA failed: CommDlgExtendedError=0x%08lX", (unsigned long)err);
        }
    }
}
/* =========================================
   MAIN WINDOW, TOOLBAR & ENTRY POINTS
   ========================================= */

static void reset_viewer(void) {
    pdf_close_document(&current_doc);
    pan_x = 0;
    pan_y = 0;
    zoom_mode = ZOOM_FIT_PAGE;
    custom_zoom = 1.0;
    render_cache_reset();
}

static void update_ui_state(void) {
    char buf[512];
    cache_dirty = 1;
    snprintf(buf, sizeof(buf), "%d", current_doc.is_loaded ? current_doc.current_page + 1 : 0);
    SetWindowTextA(hTxtPage, buf);

    double actual_scale = custom_zoom;
    if (current_doc.is_loaded) {
        if (zoom_mode == ZOOM_FIT_PAGE) {
            actual_scale = min((double)(win_width - 40) / current_doc.page_width, (double)(win_height - 40) / current_doc.page_height);
        } else if (zoom_mode == ZOOM_FIT_WIDTH) {
            actual_scale = (double)(win_width - 40) / current_doc.page_width;
        }
    }
    snprintf(buf, sizeof(buf), "%d%%", (int)(actual_scale * 100));
    SetWindowTextA(hTxtZoom, buf);

    format_hugo_window_title(&current_doc, buf, sizeof(buf));
    SetWindowTextA(hwndMain, buf);
}

static void do_search(int direction) {
    char query[256] = {0};
    if (hTxtSearch && IsWindow(hTxtSearch)) {
        GetWindowTextA(hTxtSearch, query, (int)sizeof(query));
    }
    if (!current_doc.is_loaded) return;

    run_doc_search(&current_doc, query, direction);

    PdfSearchIndex* sidx = &current_doc.doc.search_index;
    if (sidx->current_match_idx >= 0 && sidx->current_match_idx < sidx->match_count) {
        int found_page = sidx->matches[sidx->current_match_idx].page_idx;
        if (found_page >= 0 && found_page < current_doc.total_pages) {
            current_doc.current_page = found_page;
            sync_current_page_size();
        }
    }

    cache_dirty = 1;
    update_ui_state();
    InvalidateRect(hwndMain, NULL, FALSE);
}

static void step_to_page(HWND hwnd, int new_page, int align_top) {
    if (!current_doc.is_loaded || current_doc.total_pages <= 0) return;
    if (new_page < 0 || new_page >= current_doc.total_pages) return;

    double scale;
    int pw, ph, ox, oy;
    compute_view(&scale, &pw, &ph, &ox, &oy);

    current_doc.current_page = new_page;
    sel_text = -1;
    sync_current_page_size();

    compute_view(&scale, &pw, &ph, &ox, &oy);
    pan_x = 0;
    if (is_page_fully_zoomed_out(pw, ph)) {
        pan_y = 0;
    } else if (ph > win_height) {
        int max_pan_y = (ph - win_height) / 2;
        pan_y = align_top ? max_pan_y : -max_pan_y;
    } else {
        pan_y = 0;
    }

    update_ui_state();
    InvalidateRect(hwnd, NULL, FALSE);
}

static LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        SendMessage(hwndMain, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hwnd), 0), (LPARAM)hwnd);
        return 0;
    }
    return CallWindowProc(oldEditProc, hwnd, msg, wp, lp);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            DBG_LOG("WM_CREATE enter hwnd=%p w=%d h=%d", (void*)hwnd, win_width, win_height);
            hwndMain = hwnd;
            DragAcceptFiles(hwnd, TRUE);
            pending_ann_def_idx = -1;
            if (!load_ini_file()) {
                if (win_width <= 0) win_width = 960;
                if (win_height <= 0) win_height = 680;
                pan_x = 0;
                pan_y = 0;
                zoom_mode = ZOOM_FIT_PAGE;
                custom_zoom = 1.0;
                show_toolbar = TRUE;
                pan_mode_active = TRUE;
                edit_mode = EDIT_MODE_NONE;
                annot_tool_mode = TOOL_PAN;
                ink_color_idx = INK_BLUE_IDX;
                if (ann_font_size <= 0) ann_font_size = 16;
                if (default_text_size <= 0) default_text_size = 16;
            }
            hwndToolbar = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_CLIPSIBLINGS,
                                          0, 0, win_width, 60, hwnd,
                                          (HMENU)IDT_TOOLBAR, GetModuleHandleA(NULL), NULL);
            HFONT hGuiFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

            hBtnOpen    = CreateWindowA("BUTTON", "Open PDF", WS_CHILD|WS_VISIBLE, 5, 5, 80, 22, hwndToolbar, (HMENU)ID_BTN_OPEN, NULL, NULL);
            hBtnClose   = CreateWindowA("BUTTON", "Close", WS_CHILD|WS_VISIBLE, 90, 5, 60, 22, hwndToolbar, (HMENU)ID_BTN_CLOSE, NULL, NULL);
            hBtnFirst   = CreateWindowA("BUTTON", "|<", WS_CHILD|WS_VISIBLE, 160, 5, 30, 22, hwndToolbar, (HMENU)ID_BTN_FIRST, NULL, NULL);
            hBtnPrev    = CreateWindowA("BUTTON", "<", WS_CHILD|WS_VISIBLE, 195, 5, 30, 22, hwndToolbar, (HMENU)ID_BTN_PREV, NULL, NULL);
            hTxtPage    = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "0", WS_CHILD|WS_VISIBLE|ES_CENTER|ES_NUMBER, 230, 5, 40, 22, hwndToolbar, (HMENU)ID_TXT_PAGE, NULL, NULL);
            hBtnNext    = CreateWindowA("BUTTON", ">", WS_CHILD|WS_VISIBLE, 275, 5, 30, 22, hwndToolbar, (HMENU)ID_BTN_NEXT, NULL, NULL);
            hBtnLast    = CreateWindowA("BUTTON", ">|", WS_CHILD|WS_VISIBLE, 310, 5, 30, 22, hwndToolbar, (HMENU)ID_BTN_LAST, NULL, NULL);
            hTxtSearch  = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD|WS_VISIBLE, 360, 5, 120, 22, hwndToolbar, (HMENU)ID_TXT_SEARCH, NULL, NULL);
            hBtnSchPrev = CreateWindowA("BUTTON", "Srch Prev", WS_CHILD|WS_VISIBLE, 485, 5, 70, 22, hwndToolbar, (HMENU)ID_BTN_SCH_PREV, NULL, NULL);
            hBtnSchNext = CreateWindowA("BUTTON", "Srch Next", WS_CHILD|WS_VISIBLE, 560, 5, 70, 22, hwndToolbar, (HMENU)ID_BTN_SCH_NEXT, NULL, NULL);
            hBtnProps   = CreateWindowA("BUTTON", "Properties", WS_CHILD|WS_VISIBLE, 635, 5, 80, 22, hwndToolbar, (HMENU)ID_BTN_PROPS, NULL, NULL);

            hBtnFitW    = CreateWindowA("BUTTON", "Fit Width", WS_CHILD|WS_VISIBLE, 5, 32, 80, 22, hwndToolbar, (HMENU)ID_BTN_FIT_W, NULL, NULL);
            hBtnFitP    = CreateWindowA("BUTTON", "Fit Page", WS_CHILD|WS_VISIBLE, 90, 32, 80, 22, hwndToolbar, (HMENU)ID_BTN_FIT_P, NULL, NULL);
            hBtnResize  = CreateWindowA("BUTTON", "Reset View", WS_CHILD|WS_VISIBLE, 175, 32, 100, 22, hwndToolbar, (HMENU)ID_BTN_RESIZE, NULL, NULL);
            hBtnZoomOut = CreateWindowA("BUTTON", "-", WS_CHILD|WS_VISIBLE, 280, 32, 30, 22, hwndToolbar, (HMENU)ID_BTN_ZOOM_OUT, NULL, NULL);
            hTxtZoom    = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "100%", WS_CHILD|WS_VISIBLE|ES_CENTER, 315, 32, 50, 22, hwndToolbar, (HMENU)ID_TXT_ZOOM, NULL, NULL);
            hBtnZoomIn  = CreateWindowA("BUTTON", "+", WS_CHILD|WS_VISIBLE, 370, 32, 30, 22, hwndToolbar, (HMENU)ID_BTN_ZOOM_IN, NULL, NULL);
            hBtnPan     = CreateWindowA("BUTTON", "Pan: ON", WS_CHILD|WS_VISIBLE, 405, 32, 70, 22, hwndToolbar, (HMENU)ID_BTN_PAN, NULL, NULL);

            hCbAnnot    = CreateWindowA("COMBOBOX", "", WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST|WS_VSCROLL, 480, 32, 125, 140, hwndToolbar, (HMENU)ID_CMB_EDIT, NULL, NULL);
            hCmbEdit    = hCbAnnot;
            if (hCbAnnot) {
                if (hGuiFont) SendMessageA(hCbAnnot, WM_SETFONT, (WPARAM)hGuiFont, TRUE);
                ann_combo_populate_with_ini(hCbAnnot);
            }

            hBtnInk     = CreateWindowA("BUTTON", "Ink: Blue", WS_CHILD|WS_VISIBLE, 610, 32, 70, 22, hwndToolbar, (HMENU)ID_BTN_INK, NULL, NULL);
            set_ink_color_index(INK_BLUE_IDX);

            hBtnErase   = CreateWindowA("BUTTON", "Erase", WS_CHILD|WS_VISIBLE, 685, 32, 50, 22, hwndToolbar, (HMENU)ID_BTN_ERASE, NULL, NULL);

            hCbFontSize = CreateWindowExA(WS_EX_CLIENTEDGE, "COMBOBOX", "",
                                          WS_CHILD|WS_VISIBLE|CBS_DROPDOWN|WS_VSCROLL,
                                          740, 32, 65, 220, hwndToolbar, (HMENU)ID_CMB_TSIZE, NULL, NULL);
            hCmbTSize   = hCbFontSize;
            if (hCbFontSize) {
                if (hGuiFont) SendMessageA(hCbFontSize, WM_SETFONT, (WPARAM)hGuiFont, TRUE);
                font_size_combo_populate(hCbFontSize);
            }

            hBtnRotCCW  = CreateWindowA("BUTTON", "Rot -15", WS_CHILD|WS_VISIBLE, 810, 32, 55, 22, hwndToolbar, (HMENU)ID_BTN_ROT_CCW, NULL, NULL);
            hBtnRotCW   = CreateWindowA("BUTTON", "Rot +15", WS_CHILD|WS_VISIBLE, 870, 32, 55, 22, hwndToolbar, (HMENU)ID_BTN_ROT_CW, NULL, NULL);

            if (hTxtPage) {
                oldEditProc = (WNDPROC)SetWindowLongPtrA(hTxtPage, GWLP_WNDPROC, (LONG_PTR)EditProc);
            }
            if (hTxtZoom && oldEditProc) {
                SetWindowLongPtrA(hTxtZoom, GWLP_WNDPROC, (LONG_PTR)EditProc);
            }
            if (hTxtSearch && oldEditProc) {
                SetWindowLongPtrA(hTxtSearch, GWLP_WNDPROC, (LONG_PTR)EditProc);
            }

            update_ui_state();
            return 0;
        }
        case WM_DROPFILES: {
            HDROP hDrop = (HDROP)wParam;
            UINT count = DragQueryFileA(hDrop, 0xFFFFFFFF, NULL, 0);
            if (count > 0) {
                char dropped_path[MAX_PATH] = {0};
                if (DragQueryFileA(hDrop, 0, dropped_path, MAX_PATH) > 0 && dropped_path[0]) {
                    if (GetCapture() == hwnd) ReleaseCapture();
                    is_drawing = FALSE;
                    dragging_text = FALSE;
                    is_panning = FALSE;
                    pending_ann_def_idx = -1;
                    open_document_path(hwnd, dropped_path);
                    SetForegroundWindow(hwnd);
                    SetFocus(hwnd);
                }
            }
            DragFinish(hDrop);
            return 0;
        }
        case WM_COMMAND: {
            if ((HWND)lParam && GetParent((HWND)lParam) == hwndToolbar) {
                /* Child control command routed from toolbar */
            }
            int wmId = LOWORD(wParam);
            int wmCode = HIWORD(wParam);
            switch (wmId) {
                case ID_BTN_OPEN:
                    do_open_command(hwnd);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_CLOSE:
                    sel_text = -1;
                    pending_ann_def_idx = -1;
                    dragging_text = FALSE;
                    is_drawing = FALSE;
                    is_panning = FALSE;
                    reset_viewer();
                    InvalidateRect(hwnd, NULL, FALSE);
                    update_ui_state();
                    SetFocus(hwnd);
                    break;
                case ID_BTN_FIRST:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) {
                        current_doc.current_page = 0;
                        sel_text = -1;
                        sync_current_page_size();
                    }
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_PREV:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) {
                        current_doc.current_page = (current_doc.current_page - 1 + current_doc.total_pages) % current_doc.total_pages;
                        sel_text = -1;
                        sync_current_page_size();
                    }
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_NEXT:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) {
                        current_doc.current_page = (current_doc.current_page + 1) % current_doc.total_pages;
                        sel_text = -1;
                        sync_current_page_size();
                    }
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_LAST:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) {
                        current_doc.current_page = current_doc.total_pages - 1;
                        sel_text = -1;
                        sync_current_page_size();
                    }
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_TXT_PAGE: {
                    if (wmCode != 0 || !current_doc.is_loaded || !hTxtPage) break;
                    char buf[32] = {0}; GetWindowTextA(hTxtPage, buf, 32);
                    int p = atoi(buf) - 1;
                    if (p >= 0 && p < current_doc.total_pages) {
                        current_doc.current_page = p;
                        sel_text = -1;
                        sync_current_page_size();
                        update_ui_state();
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    SetFocus(hwnd);
                    break;
                }
                case ID_BTN_FIT_W:
                    zoom_mode = ZOOM_FIT_WIDTH; pan_x = pan_y = 0;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_FIT_P:
                    zoom_mode = ZOOM_FIT_PAGE; pan_x = pan_y = 0;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_RESIZE:
                    zoom_mode = ZOOM_FIT_PAGE; pan_x = pan_y = 0;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_ZOOM_IN:
                    sync_current_page_size();
                    if (current_doc.is_loaded && current_doc.page_width > 0 && current_doc.page_height > 0) {
                        if (zoom_mode != ZOOM_CUSTOM) {
                            custom_zoom = min((double)(win_width - 40) / current_doc.page_width, (double)(win_height - 40) / current_doc.page_height);
                            if (custom_zoom <= 0.05) custom_zoom = 0.1;
                            zoom_mode = ZOOM_CUSTOM;
                        }
                        custom_zoom *= 1.25;
                        if (custom_zoom > 50.0) custom_zoom = 50.0;
                        update_ui_state(); InvalidateRect(hwnd, NULL, FALSE);
                    }
                    SetFocus(hwnd);
                    break;
                case ID_BTN_ZOOM_OUT: {
                    sync_current_page_size();
                    if (current_doc.is_loaded && current_doc.page_width > 0 && current_doc.page_height > 0) {
                        double min_zoom = min((double)(win_width - 40) / current_doc.page_width, (double)(win_height - 40) / current_doc.page_height);
                        if (min_zoom <= 0.05) min_zoom = 0.1;
                        if (zoom_mode != ZOOM_CUSTOM) {
                            custom_zoom = min_zoom;
                            zoom_mode = ZOOM_CUSTOM;
                        }
                        double new_zoom = custom_zoom * 0.8;
                        if (new_zoom < min_zoom) {
                            custom_zoom = min_zoom;
                            zoom_mode = ZOOM_FIT_PAGE;
                        } else {
                            custom_zoom = new_zoom;
                        }
                        update_ui_state(); InvalidateRect(hwnd, NULL, FALSE);
                    }
                    SetFocus(hwnd);
                    break;
                }
                case ID_TXT_ZOOM: {
                    if (wmCode != 0 || !hTxtZoom) break;
                    char buf[32] = {0}; GetWindowTextA(hTxtZoom, buf, 32);
                    int z = atoi(buf);
                    if (z > 0 && z < 5000) {
                        custom_zoom = z / 100.0;
                        zoom_mode = ZOOM_CUSTOM;
                        update_ui_state();
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    SetFocus(hwnd);
                    break;
                }
                case ID_BTN_PAN:
                    pending_ann_def_idx = -1;
                    pan_mode_active = !pan_mode_active;
                    if (pan_mode_active) {
                        apply_tool_mode(TOOL_PAN);
                        annot_tool_mode = TOOL_PAN;
                        edit_mode = EDIT_MODE_NONE;
                        if (hCbAnnot) SendMessageA(hCbAnnot, CB_SETCURSEL, TOOL_PAN, 0);
                    } else {
                        edit_mode = EDIT_MODE_NONE;
                    }
                    if (hBtnPan) SetWindowTextA(hBtnPan, pan_mode_active ? "Pan: ON" : "Pan: OFF");
                    SetFocus(hwnd);
                    break;
                case ID_CMB_EDIT:
                    if (wmCode == CBN_SELCHANGE && hCbAnnot) {
                        int sel = (int)SendMessageA(hCbAnnot, CB_GETCURSEL, 0, 0);
                        const int builtin_count = 4;

                        if (is_drawing) ann_end_stroke(hwnd);
                        if (dragging_text) {
                            if (GetCapture() == hwnd) ReleaseCapture();
                            dragging_text = FALSE;
                        }
                        if (is_panning) {
                            if (GetCapture() == hwnd) ReleaseCapture();
                            is_panning = FALSE;
                        }

                        if (sel >= builtin_count && (sel - builtin_count) < ann_def_count) {
                            pending_ann_def_idx = sel - builtin_count;
                            pan_mode_active = FALSE;
                            annot_tool_mode = TOOL_TEXT;
                            edit_mode = EDIT_MODE_TEXT;
                            sel_text = -1;
                            if (hBtnPan) SetWindowTextA(hBtnPan, "Pan: OFF");
                            InvalidateRect(hwnd, NULL, FALSE);
                            SetFocus(hwnd);
                            break;
                        }

                        pending_ann_def_idx = -1;
                        if (sel < TOOL_PAN || sel > TOOL_SELECTIVE_ERASE) sel = TOOL_PAN;
                        apply_tool_mode((enum AnnotToolMode)sel);
                        annot_tool_mode = (enum AnnotToolMode)sel;
                        if (sel == TOOL_INK) {
                            edit_mode = EDIT_MODE_MARKUP;
                            pan_mode_active = FALSE;
                            set_ink_color_index(INK_BLUE_IDX);
                        } else if (sel == TOOL_TEXT) {
                            edit_mode = EDIT_MODE_TEXT;
                            pan_mode_active = FALSE;
                        } else if (sel == TOOL_SELECTIVE_ERASE) {
                            edit_mode = EDIT_MODE_ERASER;
                            pan_mode_active = FALSE;
                        } else {
                            edit_mode = EDIT_MODE_NONE;
                            pan_mode_active = TRUE;
                        }
                        if (hBtnPan) SetWindowTextA(hBtnPan, pan_mode_active ? "Pan: ON" : "Pan: OFF");
                        if (edit_mode == EDIT_MODE_NONE || edit_mode == EDIT_MODE_ERASER) {
                            sel_text = -1;
                        }
                        InvalidateRect(hwnd, NULL, FALSE);
                        SetFocus(hwnd);
                    }
                    break;
                case ID_CMB_TSIZE:
                    if (hCbFontSize && (wmCode == CBN_SELCHANGE || wmCode == 0 || wmCode == CBN_KILLFOCUS)) {
                        char buf[32] = {0};
                        if (wmCode == CBN_SELCHANGE) {
                            int fidx = (int)SendMessageA(hCbFontSize, CB_GETCURSEL, 0, 0);
                            if (fidx >= 0 && fidx < num_font_size_choices) {
                                SendMessageA(hCbFontSize, CB_GETLBTEXT, (WPARAM)fidx, (LPARAM)buf);
                            }
                        }
                        if (!buf[0]) {
                            GetWindowTextA(hCbFontSize, buf, (int)sizeof(buf));
                        }
                        int sz = atoi(buf);
                        if (sz > 0) {
                            apply_custom_font_size_value(hwnd, sz);
                            if (wmCode == CBN_SELCHANGE || wmCode == 0) {
                                char norm[16];
                                snprintf(norm, sizeof(norm), "%d", ann_font_size);
                                SetWindowTextA(hCbFontSize, norm);
                            }
                        }
                        if (wmCode == 0) SetFocus(hwnd);
                    }
                    break;
                case ID_BTN_ROT_CCW:
                    ann_rotate_selected_text(hwnd, -15.0);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_ROT_CW:
                    ann_rotate_selected_text(hwnd, 15.0);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_INK:
                    set_ink_color_index((ink_color_idx + 1) % 5);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_ERASE:
                    if (current_doc.is_loaded && current_doc.current_page >= 0) {
                        if (GetCapture() == hwnd) ReleaseCapture();
                        is_drawing = FALSE;
                        dragging_text = FALSE;
                        is_panning = FALSE;
                        is_selective_erasing = FALSE;
                        did_erase_on_click = FALSE;
                        sel_text = -1;
                        pending_ann_def_idx = -1;
                        cur_stroke = NULL;
                        cur_stroke_page = -1;
                        clear_page_all_annotations(current_doc.current_page);
                        cache_dirty = 1;
                        RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE);
                    }
                    SetFocus(hwnd);
                    break;
                case ID_BTN_PROPS:
                    open_properties(hwnd);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_SCH_PREV:
                    do_search(-1); SetFocus(hwnd); break;
                case ID_BTN_SCH_NEXT:
                    do_search(1); SetFocus(hwnd); break;
                case ID_TXT_SEARCH:
                    if (wmCode == 0) {
                        do_search(1); SetFocus(hwnd);
                    }
                    break;
            }
            return 0;
        }
        case WM_RBUTTONDOWN:
            if (!is_drawing && !dragging_text && hwndToolbar) {
                show_toolbar = !show_toolbar;
                ShowWindow(hwndToolbar, show_toolbar ? SW_SHOW : SW_HIDE);
            }
            return 0;
        case WM_LBUTTONDBLCLK: {
            int sx = (short)LOWORD(lParam);
            int sy = (short)HIWORD(lParam);
            if (edit_mode == EDIT_MODE_TEXT && current_doc.is_loaded) {
                int hit = ann_hit_test_text(sx, sy);
                if (hit >= 0) {
                    sel_text = hit;
                    dragging_text = FALSE;
                    InvalidateRect(hwnd, NULL, FALSE);
                    open_text_editor(hwnd, hit);
                    return 0;
                }
            }
            break;
        }
        case WM_LBUTTONDOWN:
            drag_start_x = (short)LOWORD(lParam);
            drag_start_y = (short)HIWORD(lParam);

            if (pending_ann_def_idx >= 0) {
                is_click = FALSE;
                is_panning = FALSE;
                if (!current_doc.is_loaded || current_doc.current_page < 0) {
                    reset_to_pan_mode(hwnd);
                    return 0;
                }
                place_preset_annotation_at(hwnd, drag_start_x, drag_start_y);
                return 0;
            }

            if (current_doc.is_loaded && current_doc.current_page >= 0 && edit_mode == EDIT_MODE_ERASER) {
                is_click = FALSE;
                is_panning = FALSE;
                ann_erase_at(hwnd, drag_start_x, drag_start_y);
                return 0;
            }

            if (current_doc.is_loaded && current_doc.current_page >= 0 && edit_mode == EDIT_MODE_TEXT) {
                is_click = FALSE;
                is_panning = FALSE;
                int hit = ann_hit_test_text(drag_start_x, drag_start_y);
                if (hit >= 0) {
                    sel_text = hit;
                    PdfVectorAnnotation* ann = ann_current_page();
                    if (ann && ann->shapes && hit < ann->shape_count) {
                        PdfAnnShape* s = &ann->shapes[hit];
                        double px = 0.0, py = 0.0;
                        screen_to_page(drag_start_x, drag_start_y, &px, &py);
                        drag_grab_dx = px - s->ptsX[0];
                        drag_grab_dy = py - s->ptsY[0];
                        dragging_text = TRUE;
                        SetCapture(hwnd);
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    return 0;
                }
                sel_text = -1;
                double px = 0.0, py = 0.0;
                screen_to_page(drag_start_x, drag_start_y, &px, &py);
                int fsz = (ann_font_size > 0) ? ann_font_size : default_text_size;
                if (fsz < 4) fsz = 14;
                PdfAnnShape* s = pdf_ann_begin_text(&current_doc.doc, current_doc.current_page,
                                                    px, py, ink_palette[ink_color_idx],
                                                    "Note", fsz);
                if (s) {
                    PdfVectorAnnotation* ann = ann_current_page();
                    sel_text = (ann && ann->shape_count > 0) ? (ann->shape_count - 1) : -1;
                    pdf_ann_save_page(&current_doc.doc, current_doc.current_page);
                }
                cache_dirty = 1;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }

            if (current_doc.is_loaded && current_doc.current_page >= 0 && edit_mode == EDIT_MODE_MARKUP) {
                is_click = FALSE;
                is_panning = FALSE;
                sel_text = -1;
                ann_begin_stroke(hwnd, drag_start_x, drag_start_y);
                return 0;
            }

            if (current_doc.is_loaded && current_doc.current_page >= 0 && edit_mode == EDIT_MODE_NONE) {
                int hit = ann_hit_test_text(drag_start_x, drag_start_y);
                if (hit >= 0) {
                    PdfVectorAnnotation* ann = ann_current_page();
                    if (ann && ann->shapes && hit < ann->shape_count) {
                        PdfAnnShape* s = &ann->shapes[hit];
                        double px = 0.0, py = 0.0;
                        screen_to_page(drag_start_x, drag_start_y, &px, &py);
                        sel_text = hit;
                        drag_grab_dx = px - s->ptsX[0];
                        drag_grab_dy = py - s->ptsY[0];
                        dragging_text = TRUE;
                        is_click = FALSE;
                        is_panning = FALSE;
                        SetCapture(hwnd);
                        InvalidateRect(hwnd, NULL, FALSE);
                        return 0;
                    }
                }
            }

            is_click = TRUE;
            if (pan_mode_active) {
                is_panning = TRUE;
                SetCapture(hwnd);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (dragging_text) {
                PdfVectorAnnotation* ann = ann_current_page();
                if (ann && ann->shapes && sel_text >= 0 && sel_text < ann->shape_count) {
                    double px, py;
                    screen_to_page((short)LOWORD(lParam), (short)HIWORD(lParam), &px, &py);
                    double nx = px - drag_grab_dx;
                    double ny = py - drag_grab_dy;
                    if (nx < 0) nx = 0;
                    if (ny < 0) ny = 0;
                    if (nx > current_doc.page_width) nx = current_doc.page_width;
                    if (ny > current_doc.page_height) ny = current_doc.page_height;
                    ann->shapes[sel_text].ptsX[0] = nx;
                    ann->shapes[sel_text].ptsY[0] = ny;
                    cache_dirty = 1;
                    InvalidateRect(hwnd, NULL, FALSE);
                }
                return 0;
            }
            if (is_drawing) {
                ann_extend_stroke(hwnd, (short)LOWORD(lParam), (short)HIWORD(lParam));
                return 0;
            }
            if (is_panning) {
                int nx = (short)LOWORD(lParam);
                int ny = (short)HIWORD(lParam);
                if (abs(nx - drag_start_x) > 3 || abs(ny - drag_start_y) > 3) is_click = FALSE;
                pan_x += nx - drag_start_x;
                pan_y += ny - drag_start_y;
                drag_start_x = nx;
                drag_start_y = ny;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (dragging_text) {
                if (GetCapture() == hwnd) ReleaseCapture();
                dragging_text = FALSE;
                if (current_doc.is_loaded && current_doc.current_page >= 0) {
                    pdf_ann_save_page(&current_doc.doc, current_doc.current_page);
                }
                cache_dirty = 1;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (is_drawing) {
                ann_end_stroke(hwnd);
                return 0;
            }
            if (is_panning) {
                if (GetCapture() == hwnd) ReleaseCapture();
            }
            is_panning = FALSE;
            if (is_click && edit_mode == EDIT_MODE_NONE && hwndToolbar) {
                show_toolbar = !show_toolbar;
                ShowWindow(hwndToolbar, show_toolbar ? SW_SHOW : SW_HIDE);
            }
            return 0;
        case WM_MOUSEWHEEL: {
            int keys = GET_KEYSTATE_WPARAM(wParam);
            int zDelta = GET_WHEEL_DELTA_WPARAM(wParam);
            int notches = zDelta / WHEEL_DELTA;
            if (notches == 0 && zDelta != 0) {
                notches = (zDelta > 0) ? 1 : -1;
            }

            if ((keys & MK_CONTROL) && current_doc.is_loaded) {
                int delta = (zDelta > 0) ? 4 : -4;
                ann_change_selected_font(hwnd, delta);
                return 0;
            }

            if (current_doc.is_loaded && current_doc.total_pages > 0 && notches != 0) {
                double scale;
                int pw, ph, ox, oy;
                compute_view(&scale, &pw, &ph, &ox, &oy);

                if (is_page_fully_zoomed_out(pw, ph)) {
                    int target = current_doc.current_page - notches;
                    if (target < 0) target = 0;
                    if (target >= current_doc.total_pages) target = current_doc.total_pages - 1;
                    if (target != current_doc.current_page) {
                        step_to_page(hwnd, target, 1);
                    }
                    return 0;
                }

                int scroll_step = notches * 80;
                int next_pan_y = pan_y + scroll_step;
                int min_pan_y = (ph > win_height) ? -((ph - win_height) / 2) : 0;
                int max_pan_y = (ph > win_height) ? ((ph - win_height) / 2) : 0;

                if (next_pan_y < min_pan_y) {
                    if (current_doc.current_page + 1 < current_doc.total_pages) {
                        step_to_page(hwnd, current_doc.current_page + 1, 1);
                    } else {
                        pan_y = min_pan_y;
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    return 0;
                }

                if (next_pan_y > max_pan_y) {
                    if (current_doc.current_page > 0) {
                        step_to_page(hwnd, current_doc.current_page - 1, 0);
                    } else {
                        pan_y = max_pan_y;
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    return 0;
                }

                pan_y = next_pan_y;
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            break;
        }
        case WM_SETCURSOR:
            if ((pending_ann_def_idx >= 0 || edit_mode != EDIT_MODE_NONE) && LOWORD(lParam) == HTCLIENT) {
                LPCSTR cur = IDC_CROSS;
                if (pending_ann_def_idx >= 0 || edit_mode == EDIT_MODE_TEXT) cur = IDC_IBEAM;
                else if (edit_mode == EDIT_MODE_ERASER) cur = IDC_HAND;
                SetCursor(LoadCursorA(NULL, cur));
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
            if (current_doc.is_loaded && current_doc.total_pages > 0) {
                if (wParam == VK_RIGHT || wParam == VK_DOWN || wParam == VK_NEXT || wParam == VK_SPACE) {
                    current_doc.current_page = (current_doc.current_page + 1) % current_doc.total_pages;
                    sel_text = -1;
                    sync_current_page_size();
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE);
                } else if (wParam == VK_LEFT || wParam == VK_UP || wParam == VK_PRIOR) {
                    current_doc.current_page = (current_doc.current_page - 1 + current_doc.total_pages) % current_doc.total_pages;
                    sel_text = -1;
                    sync_current_page_size();
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE);
                }
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (!hdc) return 0;

            RECT rc;
            GetClientRect(hwnd, &rc);

            HBRUSH winBg = CreateSolidBrush(RGB(230, 230, 230));
            if (winBg) {
                FillRect(hdc, &rc, winBg);
                DeleteObject(winBg);
            }

            if (current_doc.is_loaded) {
                double scale = 1.0;
                int pw = 0, ph = 0, ox = 0, oy = 0;
                compute_view(&scale, &pw, &ph, &ox, &oy);

                BOOL painted = FALSE;
                if (pw > 0 && ph > 0 && pw <= 8000 && ph <= 8000) {
                    if (cache_dirty || !cache_dc || cache_page != current_doc.current_page ||
                        cache_w != pw || cache_h != ph || fabs(cache_scale - scale) > 1e-9) {
                        if (cache_dc && (cache_w != pw || cache_h != ph)) {
                            if (cache_old_bmp) {
                                SelectObject(cache_dc, cache_old_bmp);
                                cache_old_bmp = NULL;
                            }
                            if (cache_bmp) { DeleteObject(cache_bmp); cache_bmp = NULL; }
                            DeleteDC(cache_dc);
                            cache_dc = NULL;
                        }
                        if (!cache_dc) cache_dc = CreateCompatibleDC(hdc);
                        if (cache_dc) {
                            if (!cache_bmp) {
                                cache_bmp = CreateCompatibleBitmap(hdc, pw, ph);
                                if (cache_bmp) cache_old_bmp = SelectObject(cache_dc, cache_bmp);
                            }
                            if (cache_bmp) {
                                pdf_render_page_stub(cache_dc, &current_doc, 0, 0, pw, ph);
                                cache_page = current_doc.current_page;
                                cache_w = pw;
                                cache_h = ph;
                                cache_scale = scale;
                                cache_dirty = 0;
                            }
                        }
                    }
                    if (cache_dc && cache_bmp && !cache_dirty) {
                        BitBlt(hdc, ox, oy, pw, ph, cache_dc, 0, 0, SRCCOPY);
                        painted = TRUE;
                    }
                }
                if (!painted) {
                    pdf_render_page_stub(hdc, &current_doc, ox, oy, pw, ph);
                }
                render_text_annots(hdc);
                render_active_stroke(hdc);
                ann_draw_selection(hdc);
            } else {
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, RGB(120, 120, 120));
                SetTextAlign(hdc, TA_CENTER | TA_BASELINE);
                HFONT font = CreateFontA(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Arial");
                if (font) {
                    HGDIOBJ oldFont = SelectObject(hdc, font);
                    TextOutA(hdc, win_width / 2, win_height / 2, "No PDF Loaded. Click 'Open PDF' or drop a file.", 46);
                    if (oldFont) SelectObject(hdc, oldFont);
                    DeleteObject(font);
                }
            }

            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE:
            win_width = (short)LOWORD(lParam);
            win_height = (short)HIWORD(lParam);
            if (win_width < 1) win_width = 1;
            if (win_height < 1) win_height = 1;
            if (hwndToolbar) MoveWindow(hwndToolbar, 0, 0, win_width, 60, TRUE);
            update_ui_state();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_DESTROY:
            DragAcceptFiles(hwnd, FALSE);
            if (GetCapture() == hwnd) ReleaseCapture();
            is_drawing = FALSE;
            dragging_text = FALSE;
            is_panning = FALSE;
            pending_ann_def_idx = -1;
            save_ini_file(hwnd);
            if (hwndAnnEdit) { ann_editor_close(hwndAnnEdit); }
            if (hwndProps) { props_close(hwndProps); }
            if (hCbAnnot && IsWindow(hCbAnnot)) SendMessageA(hCbAnnot, CB_RESETCONTENT, 0, 0);
            if (hCbFontSize && IsWindow(hCbFontSize)) SendMessageA(hCbFontSize, CB_RESETCONTENT, 0, 0);
            render_cache_reset();
            pdf_close_document(&current_doc);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}
static void GetMonitorRectCompat(HMONITOR mon, RECT* rc) {
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoA(mon, &mi)) {
        SetRect(rc, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
        return;
    }
    *rc = mi.rcWork;
}

static void apply_saved_window_rect(HWND hwnd) {
    const long sane_min = 100;
    if (saved_w < sane_min) saved_w = -1;
    if (saved_h < sane_min) saved_h = -1;

    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
    RECT mr;
    GetMonitorRectCompat(mon, &mr);

    int x = CW_USEDEFAULT, y = CW_USEDEFAULT;
    int w = (saved_w > 0) ? (int)saved_w : win_width;
    int h = (saved_h > 0) ? (int)saved_h : win_height;

    if (saved_x >= 0 && saved_y >= 0) {
        POINT pt = { (LONG)saved_x, (LONG)saved_y };
        if (MonitorFromPoint(pt, MONITOR_DEFAULTTONULL) != NULL) {
            x = (int)saved_x;
            y = (int)saved_y;
        }
    }
    if (x != CW_USEDEFAULT && y != CW_USEDEFAULT) {
        if (x + w < mr.left + 40)   x = mr.left;
        if (y + h < mr.top + 40)    y = mr.top;
        if (x > mr.right - 40)      x = mr.right - w;
        if (y > mr.bottom - 40)     y = mr.bottom - h;
        MoveWindow(hwnd, x, y, w, h, TRUE);
    } else if (w != win_width || h != win_height) {
        RECT wr;
        GetWindowRect(hwnd, &wr);
        MoveWindow(hwnd, wr.left, wr.top, w, h, TRUE);
    }
}

void show_pdf_viewer_window(void) {
    WNDCLASSEXA wc = {0};
    wc.style = CS_DBLCLKS;
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = "PdfViewerGDIClass";
    RegisterClassExA(&wc);

    char init_title[512];
    format_hugo_window_title(&current_doc, init_title, sizeof(init_title));

    HWND hwnd = CreateWindowExA(0, "PdfViewerGDIClass", init_title,
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, win_width, win_height,
        NULL, NULL, wc.hInstance, NULL);

    apply_saved_window_rect(hwnd);
    RECT rcClient;
    GetClientRect(hwnd, &rcClient);
    win_width = rcClient.right - rcClient.left;
    win_height = rcClient.bottom - rcClient.top;
    if (hwndToolbar) {
        SetWindowLongPtrA(hwndToolbar, GWLP_WNDPROC, (LONG_PTR)ToolbarWndProc);
        MoveWindow(hwndToolbar, 0, 0, win_width, TOOLBAR_H, TRUE);
        ShowWindow(hwndToolbar, show_toolbar ? SW_SHOW : SW_HIDE);
    }

    SetFocus(hwnd);
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
}
//#endif

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hInstance;
    (void)hPrevInstance;
    (void)nCmdShow;

    pdf_init_document(&current_doc);

    if (lpCmdLine && lpCmdLine[0]) {
        char path_buf[MAX_PATH] = {0};
        const char* p = lpCmdLine;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '"') {
            p++;
            size_t i = 0;
            while (*p && *p != '"' && i < MAX_PATH - 1) path_buf[i++] = *p++;
            path_buf[i] = '\0';
        } else {
            size_t i = 0;
            while (*p && i < MAX_PATH - 1) path_buf[i++] = *p++;
            while (i > 0 && (path_buf[i - 1] == ' ' || path_buf[i - 1] == '\t')) path_buf[--i] = '\0';
        }
        if (path_buf[0]) {
            pdf_load_file_wrapper(&current_doc, path_buf);
        }
    }

    show_pdf_viewer_window();
    return 0;
}

int main(int argc, char** argv) {
    pdf_init_document(&current_doc);

#ifdef _WIN32
    DWORD mode;
    int has_console = GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode);

    if (argc >= 2) {
        if (has_console) printf("Loading PDF '%s'...\n", argv[1]);
        if (!pdf_load_file_wrapper(&current_doc, argv[1])) {
            if (has_console) fprintf(stderr, "Failed to open %s\n", argv[1]);
        }
    }

    if (has_console) printf("Opening PDF Viewer window (Click canvas to toggle Toolbar)...\n");
    show_pdf_viewer_window();
#else
    (void)argc;
    (void)argv;
    printf("PDF Viewer requires Windows GDI.\n");
#endif

    return 0;
}