/* ============================================================================
 *
 * PDF Viewer
 * Lightweight Win32 GDI PDF Viewer with Sidecar Vector Annotations (make ListIndex=0 for fileopen dialogs, otherwise ListIndex=1)
 * 
 * Compile:
 * gcc -Os -s -static -static-libgcc -mwindows -o pdfviewer.exe pdfviewer.c miniz.c -lgdi32 -luser32 -lcomdlg32 -lmsimg32 -lcomctl32
 * g cc -Os -s -static -static-libgcc -o pdfviewer.exe pdfviewer.c miniz.c -lgdi32 -luser32 -lcomdlg32 -lmsimg32 -lcomctl32
 * g cc -g -O0 -g -static -static-libgcc -o pdfviewer.exe pdfviewer.c miniz.c -lgdi32 -luser32 -lcomdlg32 -lmsimg32 -lcomctl32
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
#include <commdlg.h>
#include <commctrl.h>
#endif
#define MINIZ_IMPLEMENTATION
#include "miniz.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define PDF_IMPLEMENTATION
#include "pdf.h"
#define DPI         72.0
#define TOOLBAR_H   60
#ifndef PI
#define PI          3.14159265358979323846
#endif
#define MIN(a, b)   ((a) < (b) ? (a) : (b))
#define MAX(a, b)   ((a) > (b) ? (a) : (b))
#define ROUND_TO_INT(v) ((int)((v) >= 0.0 ? ((v) + 0.5) : ((v) - 0.5)))
#define INK_BLUE_IDX 1
/* =========================================
   PDF DOCUMENT STATE (WRAPPING PdfDoc)
   ========================================= */

typedef struct {
    char filepath[MAX_PATH];
    int is_loaded;
    int total_pages;
    int current_page;
    double page_width;
    double page_height;
    PdfDoc doc;
} PdfDocument;

static PdfDocument current_doc = {0};

enum ZoomMode { ZOOM_FIT_PAGE, ZOOM_FIT_WIDTH, ZOOM_CUSTOM };
enum EditMode {
    EDIT_MODE_NONE = 0,
    EDIT_MODE_MARKUP = 1,
    EDIT_MODE_TEXT = 2,
    EDIT_MODE_ERASER = 3
};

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

/* ---- Ink annotation (Edit mode) state ---- */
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

/* ---- Text & stamp annotation state ---- */
enum AnnotToolMode {
    TOOL_PAN = 0,
    TOOL_INK = 1,
    TOOL_TEXT = 2,
    TOOL_SELECTIVE_ERASE = 3
};
static enum AnnotToolMode annot_tool_mode = TOOL_PAN;
static int ann_font_size = 14;
static BOOL is_selective_erasing = FALSE;
static BOOL did_erase_on_click = FALSE;

#define MAX_TEXT_ANNOTS 100
#define ANN_WRAP_WIDTH 300.0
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

static PdfAnnText text_annots[MAX_TEXT_ANNOTS] = {0};
static int num_text_annots = 0;

#define MAX_COMMON_FILES 100
/* ---- Annotation definitions (fed from pdfviewer.ini) ---- */
#define MAX_ANN_DEFS 64
typedef struct {
    char label[64];
    char call[256];
} AnnDef;
typedef struct {
    char path[MAX_PATH];
    char desc[128];
    char date[32];      /* optional date from the ini; else file date */
} CommonFile;
static AnnDef ann_defs[MAX_ANN_DEFS];
static int ann_def_count = 0;
static int cur_ann_def = 0;
static char last_ann_label[64] = "Pan";
static long saved_x = -1, saved_y = -1, saved_w = -1, saved_h = -1;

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

/* ---- Render cache: page bitmap keyed on page+scale+size so panning and
   toolbar interaction never re-render or flicker. ---- */
static HDC cache_dc = NULL;
static HBITMAP cache_bmp = NULL;
static HGDIOBJ cache_old_bmp = NULL;
static int cache_page = -1, cache_w = 0, cache_h = 0;
static double cache_scale = -1.0;
static int cache_dirty = 1;

static WNDPROC oldToolbarProc;
/* =========================================
   PROPERTIES WINDOW (PDF Info dictionary)
   ========================================= */

static HWND hwndProps = NULL;
static HWND hEdTitle, hEdAuthor, hEdSubject, hEdKeywords, hEdCreator, hEdProducer, hEdCDate, hEdMDate;

static HWND hBtnText, hBtnTInc, hBtnTDec;

/* ---- Text annotation state ---- */
static int sel_text = -1;
static BOOL text_tool = FALSE;
static BOOL dragging_text = FALSE;
static double drag_grab_dx = 0.0, drag_grab_dy = 0.0;
static int default_text_size = 24;

/* =========================================
   TEXT ANNOTATION EDITOR WINDOW
   ========================================= */

static HWND hwndAnnEdit = NULL;
static HWND hEdAnn = NULL;
static int ann_edit_shape = -1;
static int ann_edit_page = -1;

#define IDP_ED_TITLE   201
#define IDP_ED_AUTHOR  202
#define IDP_ED_SUBJECT 203
#define IDP_ED_KEYWORD 204
#define IDP_ED_CREATOR 205
#define IDP_ED_PRODUC  206
#define IDP_ED_CDATE   207
#define IDP_ED_MDATE   208
#define IDP_BTN_SAVE   209
#define IDP_BTN_CANCEL 210
#define ID_BTN_TEXT   122
#define ID_BTN_TINC   123
#define ID_BTN_TDEC   124
#define IDE_ED_TEXT    301
#define IDE_BTN_OK     302
static void pdf_close_document(PdfDocument* doc);

static void show_pdf_viewer_window(void);
#define IDE_BTN_CANCEL 303
#define ID_CMB_EDIT    125
#define ID_CMB_TSIZE   126
#define ID_BTN_ROT_CCW 127
#define ID_BTN_ROT_CW  128
static WNDPROC oldEditProc;
static HWND hCmbEdit, hCmbTSize, hBtnRotCCW, hBtnRotCW;


static CommonFile common_files[MAX_COMMON_FILES];
static int common_file_count = 0;
static int ini_list_index = 0;     
/* ListIndex=1: list window instead of browse dialog */
static int ini_template_mode = 0;  
/* TemplateMode=1: save a copy on open */
static char ini_save_folder[MAX_PATH] = "";
#define DBG_LOG(fmt, ...) do { \
    printf("[WNDPROC] " fmt "\n", ##__VA_ARGS__); \
    fflush(stdout); \
} while (0)
static PdfVectorAnnotation* ann_current_page(void);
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
static void clear_all_overlay_text_annots(void) {
    memset(text_annots, 0, sizeof(text_annots));
    num_text_annots = 0;
    sel_text = -1;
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

static void sync_current_page_size(void) {
    if (!current_doc.is_loaded || current_doc.current_page < 0) return;
    double w = current_doc.page_width > 0.0 ? current_doc.page_width : 612.0;
    double h = current_doc.page_height > 0.0 ? current_doc.page_height : 792.0;
    pdf_page_media_size(&current_doc.doc, current_doc.current_page, &w, &h);
    if (w > 0.0) current_doc.page_width = w;
    if (h > 0.0) current_doc.page_height = h;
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

static void toggle_toolbar(HWND hwnd) {
    show_toolbar = !show_toolbar;
    if (hwndToolbar) {
        MoveWindow(hwndToolbar, 0, 0, win_width, TOOLBAR_H, FALSE);
        ShowWindow(hwndToolbar, show_toolbar ? SW_SHOW : SW_HIDE);
    }
    RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

/* View geometry shared by painting, UI state and mouse mapping. */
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

/* Screen client coords -> page coords (top-left origin, page units). */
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
/* =========================================
   PDFVIEWER.INI HANDLING
   ========================================= */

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

static char* ini_trim(char* s) {
    while (*s == ' ' || *s == '\t') s++;
    char* e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
    *e = '\0';
    return s;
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

static void apply_tool_mode(enum AnnotToolMode mode) {
    annot_tool_mode = mode;
    pan_mode_active = (mode == TOOL_PAN);
    if (mode == TOOL_PAN) snprintf(last_ann_label, sizeof(last_ann_label), "Pan");
    else if (mode == TOOL_INK) snprintf(last_ann_label, sizeof(last_ann_label), "Ink");
    else if (mode == TOOL_TEXT) snprintf(last_ann_label, sizeof(last_ann_label), "Text");
    else if (mode == TOOL_SELECTIVE_ERASE) snprintf(last_ann_label, sizeof(last_ann_label), "Selective Erase");
}

static void ann_combo_populate(HWND hCombo) {
    if (!hCombo) return;
    SendMessageA(hCombo, CB_RESETCONTENT, 0, 0);
    SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)"Pan");
    SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)"Ink");
    SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)"Text");
    SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)"Selective Erase");

    int sel = 0;
    if (_stricmp(last_ann_label, "Ink") == 0) sel = 1;
    else if (_stricmp(last_ann_label, "Text") == 0) sel = 2;
    else if (_stricmp(last_ann_label, "Selective Erase") == 0) sel = 3;

    SendMessageA(hCombo, CB_SETCURSEL, sel, 0);
    apply_tool_mode((enum AnnotToolMode)sel);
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

static int looks_like_path_token(const char* t) {
    return t && (strchr(t, '\\') || strchr(t, '/') || strchr(t, ':') || strchr(t, '.'));
}

static void add_common_file(const char* path, const char* desc, const char* date) {
    if (!path || !path[0] || common_file_count >= MAX_COMMON_FILES) return;
    for (int i = 0; i < common_file_count; i++) {
        if (_stricmp(common_files[i].path, path) == 0) {
            if (desc && desc[0]) snprintf(common_files[i].desc, sizeof(common_files[i].desc), "%s", desc);
            if (date && date[0]) snprintf(common_files[i].date, sizeof(common_files[i].date), "%s", date);
            return;
        }
    }
    snprintf(common_files[common_file_count].path, sizeof(common_files[common_file_count].path), "%s", path);
    snprintf(common_files[common_file_count].desc, sizeof(common_files[common_file_count].desc), "%s", desc ? desc : "");
    snprintf(common_files[common_file_count].date, sizeof(common_files[common_file_count].date), "%s", date ? date : "");
    common_file_count++;
}

/* Parses one pipe-delimited line: path|desc[|date]|path|desc[|date]|...
   A token is treated as a date when it does not look like a path. */
static void parse_common_files_line(const char* val) {
    if (!val) return;
    char buf[2048];
    snprintf(buf, sizeof(buf), "%s", val);
    char* tok[256];
    int n = 0;
    char* p = buf;
    while (n < 256) {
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
}

/* File date (local) as YYYY-MM-DD plus a yyyymmdd value for sorting. */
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

static int load_ini_file(void) {
    char path[MAX_PATH] = {0};
    DBG_LOG("load_ini_file: get_ini_path...");
    get_ini_path(path, MAX_PATH);
    DBG_LOG("load_ini_file: path='%s'", path);

    saved_x = saved_y = saved_w = saved_h = -1;
    snprintf(last_ann_label, sizeof(last_ann_label), "Pan");
    ann_font_size = 14;
    ann_def_count = 0;
    ini_list_index = 0;
    ini_template_mode = 0;
    ini_save_folder[0] = '\0';
    common_file_count = 0;
    int have_annots = 0;

    if (!path[0]) {
        DBG_LOG("load_ini_file: empty path, using defaults");
        ann_defs_set_defaults();
        return 0;
    }

    DBG_LOG("load_ini_file: fopen...");
    FILE* f = fopen(path, "r");
    if (!f) {
        DBG_LOG("load_ini_file: fopen returned NULL (no INI), seeding defaults");
        ann_defs_set_defaults();
        DBG_LOG("load_ini_file: defaults seeded count=%d", ann_def_count);
        return 0;
    }

    char line[2048];
    char sect[32] = "";
    while (fgets(line, (int)sizeof(line), f)) {
        line[sizeof(line) - 1] = '\0';
        char* s = line + strcspn(line, "\r\n");
        *s = '\0';
        s = ini_trim(line);
        if (!s[0] || s[0] == ';' || s[0] == '#') continue;

        if (s[0] == '[') {
            char* e = strchr(s + 1, ']');
            if (e) {
                *e = '\0';
                snprintf(sect, sizeof(sect), "%s", s + 1);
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
        } else if (!_stricmp(sect, "CommonFiles")) {
            /* Accepts "Files=path|desc|path|desc|" or bare pipe-delimited
               lines; entries may be path|desc or path|desc|date triples. */
            const char* val = s;
            if (!_strnicmp(s, "Files", 5)) {
                const char* eq = strchr(s, '=');
                val = eq ? eq + 1 : s + 5;
            }
            parse_common_files_line(val);
        }
    }
    fclose(f);

    if (!have_annots) {
        DBG_LOG("load_ini_file: no annotations in INI, seeding defaults");
        ann_defs_set_defaults();
    }
    DBG_LOG("load_ini_file: done have_annots=%d count=%d common=%d",
            have_annots, ann_def_count, common_file_count);
    return have_annots;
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

static void save_ini_file(HWND hwnd) {
    char path[MAX_PATH];
    get_ini_path(path, MAX_PATH);
    FILE* f = fopen(path, "w");
    if (!f) return;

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

    fprintf(f, "\n[CommonFiles]\n");
    fprintf(f, "; commonly used files, pipe-delimited: path|description|path|description|\n");
    fprintf(f, "Files=");
    for (int i = 0; i < common_file_count; i++)
        fprintf(f, "%s|%s|", common_files[i].path, common_files[i].desc);
    fprintf(f, "\n");

    fclose(f);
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

static void place_annotation_call(HWND hwnd, int sx, int sy) {
    if (!current_doc.is_loaded || current_doc.current_page < 0) return;

    double px, py;
    screen_to_page(sx, sy, &px, &py);

    char text[256] = "TEXT";
    int align = 0;
    double rot = 0.0;

    if (cur_ann_def >= 0 && cur_ann_def < ann_def_count) {
        const char* call = ann_defs[cur_ann_def].call;
        const char* lp = strchr(call, '(');
        const char* q = lp ? strchr(lp, '"') : NULL;
        const char* close = lp ? strchr(lp, ')') : NULL;

        if (q && (!close || q < close)) {
            char* e = text;
            const char* c = q + 1;
            while (*c && e < text + sizeof(text) - 2) {
                if (*c == '\\' && c[1]) {
                    if (c[1] == 'n') { *e++ = '\n'; c += 2; }
                    else if (c[1] == '"') { *e++ = '"'; c += 2; }
                    else { *e++ = c[1]; c += 2; }
                    continue;
                }
                if (*c == '"') break;
                *e++ = *c++;
            }
            *e = '\0';

            const char* c1 = strchr(c + 1, ',');
            if (c1 && (!close || c1 < close)) {
                const char* j = c1 + 1;
                while (*j == ' ' || *j == '\t') j++;
                if (toupper((unsigned char)j[0]) == 'C') align = 1;
                else if (toupper((unsigned char)j[0]) == 'R') align = 2;

                const char* c2 = strchr(c1 + 1, ',');
                if (c2 && (!close || c2 < close)) {
                    const char* c3 = strchr(c2 + 1, ',');
                    if (c3 && (!close || c3 < close)) rot = atof(c3 + 1);
                }
            }
        }
    }

    int fsz = ann_font_size > 0 ? ann_font_size : 14;
    PdfAnnShape* s = pdf_ann_begin_text(&current_doc.doc, current_doc.current_page,
                                        px, py, ink_palette[ink_color_idx], text, fsz);
    if (s) {
        s->useFill = align;
        s->rot = rot;
        PdfVectorAnnotation* ann = ann_current_page();
        if (ann && ann->shape_count > 0) {
            sel_text = ann->shape_count - 1;
        }
        pdf_ann_save_page(&current_doc.doc, current_doc.current_page);
    }
    cache_dirty = 1;
    InvalidateRect(hwnd, NULL, FALSE);
}
static int selective_erase_at(HWND hwnd, int sx, int sy) {
    if (!current_doc.is_loaded || current_doc.current_page < 0) return 0;

    double px, py;
    screen_to_page(sx, sy, &px, &py);
    int page = current_doc.current_page;
    int erased = 0;

    /* Legacy overlay text list: erase only the single topmost hit. */
    for (int i = num_text_annots - 1; i >= 0; i--) {
        PdfAnnText* t = &text_annots[i];
        if (!t->valid || t->page != page) continue;
        double est_w = (double)strlen(t->text) * (double)t->font_size * 0.6;
        if (est_w < 24.0) est_w = 24.0;
        double line_h = (double)(t->font_size > 0 ? t->font_size : 14);
        double minx = t->x - 8.0;
        double maxx = t->x + est_w + 8.0;
        double miny = t->y - 6.0;
        double maxy = t->y + line_h + 6.0;
        if (px >= minx && px <= maxx && py >= miny && py <= maxy) {
            for (int m = i; m < num_text_annots - 1; m++) {
                text_annots[m] = text_annots[m + 1];
            }
            num_text_annots--;
            erased = 1;
            break;   /* exactly one text item per click */
        }
    }

    if (!erased && page < PDF_MAX_PAGES && current_doc.doc.annotations[page].shapes) {
        PdfVectorAnnotation* ann = &current_doc.doc.annotations[page];
        /* Erase only the single nearest vector stroke; text shapes (type 4)
           are handled by their bounding box elsewhere and are skipped here so
           their anchor point can never cause an unintended erase. */
        double best = 10.0 * 10.0;
        int hit = -1;
        for (int s = ann->shape_count - 1; s >= 0; s--) {
            PdfAnnShape* sh = &ann->shapes[s];
            if (sh->type == 4 || sh->ptCount <= 0) continue;
            for (int k = 0; k < sh->ptCount; k++) {
                double dx = sh->ptsX[k] - px;
                double dy = sh->ptsY[k] - py;
                double d2 = dx * dx + dy * dy;
                if (d2 <= best) {
                    best = d2;
                    hit = s;
                }
            }
        }
        if (hit >= 0) {
            for (int m = hit; m < ann->shape_count - 1; m++) {
                ann->shapes[m] = ann->shapes[m + 1];
            }
            ann->shape_count--;
            pdf_ann_save_page(&current_doc.doc, page);
            erased = 1;
        }
    }

    if (erased) {
        cache_dirty = 1;
        InvalidateRect(hwnd, NULL, FALSE);
    }
    return erased;
}
/* ---- Ink stroke editing on the built-in sidecar annotations ---- */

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
    cache_dirty = 1;
    InvalidateRect(hwnd, NULL, FALSE);
}

static void ann_extend_stroke(HWND hwnd, int sx, int sy) {
    if (!is_drawing || !cur_stroke) return;
    if (abs(sx - last_pt_sx) < 2 && abs(sy - last_pt_sy) < 2) return;
    if (cur_stroke->ptCount >= PDF_ANN_MAX_POINTS) {
        /* Stroke full: start a continuation stroke from the last point so
           long drags stay visually continuous. */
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
    cache_dirty = 1;
    InvalidateRect(hwnd, NULL, FALSE);
}

static void ann_end_stroke(HWND hwnd) {
    if (is_drawing) ReleaseCapture();
    is_drawing = FALSE;
    if (cur_stroke && cur_stroke_page >= 0) {
        if (cur_stroke->ptCount == 1) {
            /* Single click: leave a visible dot. */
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
    cache_dirty = 1;   /* page/zoom/state changes invalidate the cached page */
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

static void pdf_init_document(PdfDocument* doc) {
    memset(doc, 0, sizeof(PdfDocument));
    doc->page_width = 612.0;   // Default US Letter Width (8.5 in * 72 DPI)
    doc->page_height = 792.0;  // Default US Letter Height (11 in * 72 DPI)
    clear_all_overlay_text_annots();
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
static void pdf_close_document(PdfDocument* doc) {
    if (doc->is_loaded) {
        pdf_close(&doc->doc);
    }
    pdf_init_document(doc);
}

static int pdf_search_text_wrapper(PdfDocument* doc, const char* query, int direction) {
    if (!doc->is_loaded || !query || query[0] == '\0') return -1;
    int found_page = pdf_search_text(&doc->doc, query, direction);
    if (found_page >= 0) {
        return found_page;
    }
    // Fallback behavior if text search index misses
    if (doc->total_pages > 1) {
        return (doc->current_page + (direction >= 0 ? 1 : -1) + doc->total_pages) % doc->total_pages;
    }
    return doc->current_page;
}

#ifdef _WIN32
static void pdf_render_page_stub(HDC hdc, PdfDocument* doc, int x, int y, int width, int height) {
    if (!doc->is_loaded) return;

    // Render the active PDF page using pdf.h (annotations drawn on top inside)
    pdf_render_page(hdc, &doc->doc, doc->current_page, x, y, width, height);
}
#endif
/* =========================================
   WIN32 GDI INTERACTIVE VIEWER & TOOLBAR
   ========================================= */

#ifdef _WIN32
static void do_search(int direction) {
    char query[256];
    GetWindowTextA(hTxtSearch, query, sizeof(query));
    if (query[0] == '\0' || !current_doc.is_loaded) return;

    int found_page = pdf_search_text_wrapper(&current_doc, query, direction);
    if (found_page >= 0 && found_page < current_doc.total_pages) {
        current_doc.current_page = found_page;
        update_ui_state();
        InvalidateRect(hwndMain, NULL, FALSE);
    }
}

static LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        SendMessage(GetParent(GetParent(hwnd)), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hwnd), 0), (LPARAM)hwnd);
        return 0;
    }
    return CallWindowProc(oldEditProc, hwnd, msg, wp, lp);
}

static LRESULT CALLBACK ToolbarProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COMMAND) {
        SendMessage(GetParent(hwnd), msg, wp, lp);
        return 0;
    }
    return CallWindowProc(oldToolbarProc, hwnd, msg, wp, lp);
}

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

static PdfVectorAnnotation* ann_current_page(void) {
    if (!current_doc.is_loaded || current_doc.current_page < 0) return NULL;
    if (current_doc.current_page >= current_doc.doc.page_count) return NULL;
    return &current_doc.doc.annotations[current_doc.current_page];
}

static BOOL ann_text_corners_screen(int shape_idx, POINT out_pts[4]) {
    PdfVectorAnnotation* ann = ann_current_page();
    if (!ann || !ann->shapes || shape_idx < 0 || shape_idx >= ann->shape_count || !out_pts) {
        return FALSE;
    }
    PdfAnnShape* s = &ann->shapes[shape_idx];
    if (s->type != 4 || s->ptCount < 1) return FALSE;

    double scale;              /* compute_view's uniform scale - kept for callers */
    int pw, ph, ox, oy;
    compute_view(&scale, &pw, &ph, &ox, &oy);

    /* FIX 1: use the exact transform pdf_render_page() applies to
       annotations (pdf.h): scX = dest_w / mediabox_w, scY = dest_h / mediabox_h,
       drawn at (ox, oy) on screen (cache path renders at (0,0) into a pw x ph
       bitmap which WM_PAINT blits to (ox, oy) - same screen geometry).
       compute_view()'s uniform 'scale' is derived from the fixed 612x792
       defaults and differs from pw/mediabox_w, ph/mediabox_h on any other page
       size, which made the hitbox drift with page position: correct at the top,
       progressively below the text toward the bottom. pdf_page_media_size()
       is the same helper pdf_render_page() uses, so they cannot diverge. */
    double p_w = 0.0, p_h = 0.0;
    pdf_page_media_size(&current_doc.doc, current_doc.current_page, &p_w, &p_h);
    double scX = (double)pw / p_w;
    double scY = (double)ph / p_h;

    int tx = ox + (int)(s->ptsX[0] * scX + 0.5);
    int ty = oy + (int)(s->ptsY[0] * scY + 0.5);
    int fSize = s->fontSize > 0 ? s->fontSize : 24;
    int fH = (int)((double)fSize * (scY / 10.0));
    if (fH < 4) fH = 4;

    double angleDeg = s->rot;
    int escapement = (int)(angleDeg * 10.0);

    HDC hdc = GetDC(hwndMain);
    if (!hdc) return FALSE;
    HFONT hFont = CreateFontA(fH, 0, escapement, escapement, FW_NORMAL, 0, 0, 0,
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
        line = nl ? nl + 1 : NULL;
    }
    if (lines < 1) lines = 1;
    if (lwmax < 12) lwmax = 12;

    /* FIX 2: baseline-aware extents. TA_LEFT|TA_BASELINE stays set on the DC
       (pdf.h's content renderer), so (tx, ty) is the BASELINE of line 0, not
       its top-left. Derive real ascent/descent from GetTextMetricsA on the
       same font/DC the renderer uses, so the bounds hold at every font size. */
    int asc = lh, desc = 2;
    if (oldFont) {
        TEXTMETRICA tm;
        if (GetTextMetricsA(hdc, &tm)) {
            if (tm.tmAscent > 0)   asc = tm.tmAscent;
            if (tm.tmDescent > 0)  desc = tm.tmDescent;
        }
    }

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

    int y0 = -asc - 2;                             /* above line-0 baseline */
    int y1 = (lines - 1) * lh + desc + 2;          /* below last baseline */

    double rad = angleDeg * PI / 180.0;
    double cosR = cos(rad);
    double     sinR = -sin(rad);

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
    snprintf(buf, sizeof(buf), "%d", sz * 10);
    SetWindowTextA(hCmbTSize, buf);
}
static void ann_erase_at(HWND hwnd, int sx, int sy) {
    if (!current_doc.is_loaded || current_doc.current_page < 0) return;
    PdfVectorAnnotation* ann = ann_current_page();
    if (!ann || !ann->shapes || ann->shape_count <= 0) return;

    double scale;
    int pw, ph, ox, oy;
    compute_view(&scale, &pw, &ph, &ox, &oy);

    int hit_idx = -1;

    /* 1) Text annotations: only erased when the click lands inside the
          rendered text bounding box (never on the bare anchor point). */
    hit_idx = ann_hit_test_text(sx, sy);

    /* 2) Vector strokes/lines: nearest point or segment within tolerance.
          Type-4 (text) shapes are excluded here so a click near a text
          anchor but off the glyphs can never erase the text. */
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

    /* Erase exactly the one shape that was hit. */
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

    /* Reload so the viewer reflects the saved document. */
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

            /* Prefill with the current Info dictionary values. */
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
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = PropsProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "PdfPropsClass";
    RegisterClassExA(&wc);   /* fails harmlessly if already registered */

    EnableWindow(hwnd, FALSE);
    hwndProps = CreateWindowExA(0, "PdfPropsClass", "PDF Properties",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 440, 330,
        hwnd, NULL, GetModuleHandle(NULL), NULL);
    if (!hwndProps) EnableWindow(hwnd, TRUE);
    else SetFocus(hwndProps);
}

/* =========================================
   OPEN FLOW (ListIndex / TemplateMode)
   ========================================= */

static void open_document_path(HWND hwnd, const char* path);

/* TemplateMode=1: after opening, offer to save a copy of the PDF plus its
   annotations (.ann sidecar) into SaveFolder. */
static void template_copy_prompt(HWND hwnd, const char* pdf_path) {
    if (!ini_template_mode || !ini_save_folder[0] || !pdf_path || !pdf_path[0]) return;
    if (!current_doc.is_loaded) return;

    /* Nothing to copy when the opened file already lives in the save folder. */
    size_t dlen = strlen(ini_save_folder);
    if (_strnicmp(pdf_path, ini_save_folder, dlen) == 0 &&
        (pdf_path[dlen] == '\\' || pdf_path[dlen] == '/')) {
        return;
    }

    char msg[MAX_PATH + 160];
    snprintf(msg, sizeof(msg),
             "TemplateMode is on.\n\nSave a copy of this document (with its annotations) to:\n%s ?",
             ini_save_folder);
    if (MessageBoxA(hwnd, msg, "Template Copy", MB_YESNO | MB_ICONQUESTION) != IDYES) return;

    CreateDirectoryA(ini_save_folder, NULL);

    const char* slash = strrchr(pdf_path, '\\');
    const char* slash2 = strrchr(pdf_path, '/');
    if (slash2 > slash) slash = slash2;
    const char* fname = slash ? slash + 1 : pdf_path;

    char dest[MAX_PATH];
    snprintf(dest, sizeof(dest), "%s\\%s", ini_save_folder, fname);

    if (GetFileAttributesA(dest) != INVALID_FILE_ATTRIBUTES) {
        snprintf(msg, sizeof(msg),
                 "A file named '%s' already exists in the save folder.\nOverwrite it?", fname);
        if (MessageBoxA(hwnd, msg, "Template Copy", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            char base[MAX_PATH], ext[32];
            snprintf(base, sizeof(base), "%s", fname);
            char* dot = strrchr(base, '.');
            if (dot) { snprintf(ext, sizeof(ext), "%s", dot); *dot = '\0'; }
            else ext[0] = '\0';
            SYSTEMTIME st;
            GetLocalTime(&st);
            snprintf(dest, sizeof(dest), "%s\\%s_%04d%02d%02d_%02d%02d%02d%s",
                     ini_save_folder, base, st.wYear, st.wMonth, st.wDay,
                     st.wHour, st.wMinute, st.wSecond, ext);
        }
    }

    if (!CopyFileA(pdf_path, dest, FALSE)) {
        MessageBoxA(hwnd, "Could not copy the document to the save folder.",
                    "Template Copy", MB_OK | MB_ICONERROR);
        return;
    }

    char ann_dest[300];
    snprintf(ann_dest, sizeof(ann_dest), "%s.ann", dest);
    if (!pdf_ann_save_doc_file(&current_doc.doc, ann_dest)) {
        MessageBoxA(hwnd, "Document copied, but the annotation sidecar could not be written.",
                    "Template Copy", MB_OK | MB_ICONWARNING);
        return;
    }

    snprintf(msg, sizeof(msg), "Template copy saved:\n%s", dest);
    MessageBoxA(hwnd, msg, "Template Copy", MB_OK | MB_ICONINFORMATION);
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

/* =========================================
   COMMON-FILE LIST WINDOW (ListIndex=1)
   ========================================= */

#define IDL_FLT     900
#define IDL_LIST    901
#define IDL_OK      902
#define IDL_CANCEL  903
typedef struct {
    char name[MAX_PATH];
    char path[MAX_PATH];
    char desc[128];
    char date[32];
    long dateval;
} ListItem;

static ListItem list_items[MAX_COMMON_FILES];
static int list_item_count = 0;
static int list_sort_col = 0;    
/* 0 name, 1 description, 2 date */
static int list_sort_dir = 1;    
/* 1 ascending, -1 descending */
static char list_filter[128] = "";
static HWND hwndFileList = NULL;
static HWND hFltEdit = NULL, hFileList = NULL;

static int list_item_cmp(const void* a, const void* b) {
    const ListItem* x = (const ListItem*)a;
    const ListItem* y = (const ListItem*)b;
    int r;
    if (list_sort_col == 1) {
        r = _stricmp(x->desc, y->desc);
    } else if (list_sort_col == 2) {
        if (x->dateval < y->dateval) r = -1;
        else if (x->dateval > y->dateval) r = 1;
        else r = _stricmp(x->date, y->date);
    } else {
        r = _stricmp(x->name, y->name);
    }
    return r * list_sort_dir;
}

static void file_list_fill(HWND hList, const char* filter) {
    if (!hList) return;
    SendMessageA(hList, WM_SETREDRAW, FALSE, 0);
    SendMessageA(hList, LVM_DELETEALLITEMS, 0, 0);

    list_item_count = 0;
    for (int i = 0; i < common_file_count; i++) {
        ListItem* it = &list_items[list_item_count];
        const char* slash = strrchr(common_files[i].path, '\\');
        const char* slash2 = strrchr(common_files[i].path, '/');
        if (slash2 > slash) slash = slash2;
        snprintf(it->name, sizeof(it->name), "%s", slash ? slash + 1 : common_files[i].path);
        snprintf(it->path, sizeof(it->path), "%s", common_files[i].path);
        snprintf(it->desc, sizeof(it->desc), "%s", common_files[i].desc);
        if (common_files[i].date[0]) {
            snprintf(it->date, sizeof(it->date), "%s", common_files[i].date);
            it->dateval = 0;
            for (const char* c = it->date; *c; c++) {
                if (*c >= '0' && *c <= '9') it->dateval = it->dateval * 10L + (*c - '0');
            }
        } else {
            file_date_string(common_files[i].path, it->date, (int)sizeof(it->date), &it->dateval);
        }
        if (filter && filter[0]) {
            if (!stristr(it->name, filter) && !stristr(it->desc, filter) &&
                !stristr(it->path, filter)) continue;
        }
        list_item_count++;
    }

    if (list_item_count > 1) {
        qsort(list_items, (size_t)list_item_count, sizeof(ListItem), list_item_cmp);
    }

    for (int i = 0; i < list_item_count; i++) {
        LVITEMA lvi;
        memset(&lvi, 0, sizeof(lvi));
        lvi.mask = LVIF_TEXT | LVIF_PARAM;
        lvi.iItem = i;
        lvi.pszText = list_items[i].name;
        lvi.lParam = (LPARAM)i;
        int idx = (int)SendMessageA(hList, LVM_INSERTITEMA, 0, (LPARAM)&lvi);
        if (idx < 0) continue;
        const char* subs[2] = { list_items[i].desc, list_items[i].date };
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
    if (!hFileList) return;
    int sel = (int)SendMessageA(hFileList, LVM_GETNEXTITEM, (WPARAM)-1,
                                MAKELPARAM(LVNI_SELECTED, 0));
    if (sel < 0 || sel >= list_item_count) return;
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s", list_items[sel].path);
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
    RegisterClassExA(&wc);   /* fails harmlessly if already registered */

    EnableWindow(owner, FALSE);
    hwndFileList = CreateWindowExA(0, "PdfFileListClass", "Open PDF - Common Files",
                                   WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
                                   WS_MINIMIZEBOX | WS_VISIBLE,
                                   CW_USEDEFAULT, CW_USEDEFAULT, 570, 420,
                                   owner, NULL, GetModuleHandle(NULL), NULL);
    if (!hwndFileList) EnableWindow(owner, TRUE);
    else SetFocus(hwndFileList);
}

static void do_open_command(HWND hwnd) {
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
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) {
        open_document_path(hwnd, szFile);
    }
}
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

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            DBG_LOG("WM_CREATE enter hwnd=%p w=%d h=%d", (void*)hwnd, win_width, win_height);
            hwndMain = hwnd;
            pending_ann_def_idx = -1;
            DBG_LOG("calling load_ini_file...");
            if (load_ini_file()) {
                DBG_LOG("load_ini_file loaded existing INI");
            } else {
                DBG_LOG("load_ini_file returned 0 - applying defaults");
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
            DBG_LOG("creating hwndToolbar...");
            hwndToolbar = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_CLIPSIBLINGS,
                                          0, 0, win_width, 60, hwnd,
                                          (HMENU)IDT_TOOLBAR, GetModuleHandleA(NULL), NULL);
            DBG_LOG("hwndToolbar=%p", (void*)hwndToolbar);
            if (hwndToolbar) {
                oldToolbarProc = (WNDPROC)SetWindowLongPtrA(hwndToolbar, GWLP_WNDPROC, (LONG_PTR)ToolbarProc);
                DBG_LOG("oldToolbarProc=%p", (void*)oldToolbarProc);
            }
            HFONT hGuiFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
            DBG_LOG("hGuiFont=%p", (void*)hGuiFont);

            // Row 1: File & Page Navigation & Search & Properties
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

            // Row 2: Zoom, Pan, Annotation Mode Dropdown, Ink, Erase, Font Size Dropdown, Rotate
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
                DBG_LOG("calling ann_combo_populate_with_ini...");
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
                DBG_LOG("calling font_size_combo_populate...");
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

            DBG_LOG("calling update_ui_state in WM_CREATE...");
            update_ui_state();
            DBG_LOG("WM_CREATE exit");
            return 0;
        }
        case WM_COMMAND: {
            int wmId = LOWORD(wParam);
            int wmCode = HIWORD(wParam);
            DBG_LOG("WM_COMMAND id=%d code=%d", wmId, wmCode);
            switch (wmId) {
                case ID_BTN_OPEN:
                    DBG_LOG("ID_BTN_OPEN list_index=%d", ini_list_index);
                    do_open_command(hwnd);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_CLOSE:
                    DBG_LOG("ID_BTN_CLOSE");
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
                    DBG_LOG("ID_BTN_FIRST page=%d", current_doc.current_page);
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_PREV:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) {
                        current_doc.current_page = (current_doc.current_page - 1 + current_doc.total_pages) % current_doc.total_pages;
                        sel_text = -1;
                        sync_current_page_size();
                    }
                    DBG_LOG("ID_BTN_PREV page=%d", current_doc.current_page);
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_NEXT:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) {
                        current_doc.current_page = (current_doc.current_page + 1) % current_doc.total_pages;
                        sel_text = -1;
                        sync_current_page_size();
                    }
                    DBG_LOG("ID_BTN_NEXT page=%d", current_doc.current_page);
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_LAST:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) {
                        current_doc.current_page = current_doc.total_pages - 1;
                        sel_text = -1;
                        sync_current_page_size();
                    }
                    DBG_LOG("ID_BTN_LAST page=%d", current_doc.current_page);
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_TXT_PAGE: {
                    if (wmCode != 0 || !current_doc.is_loaded || !hTxtPage) break;
                    char buf[32] = {0}; GetWindowTextA(hTxtPage, buf, 32);
                    int p = atoi(buf) - 1;
                    DBG_LOG("ID_TXT_PAGE raw='%s' p=%d", buf, p);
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
                    DBG_LOG("ID_BTN_FIT_W");
                    zoom_mode = ZOOM_FIT_WIDTH; pan_x = pan_y = 0;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_FIT_P:
                    DBG_LOG("ID_BTN_FIT_P");
                    zoom_mode = ZOOM_FIT_PAGE; pan_x = pan_y = 0;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_RESIZE:
                    DBG_LOG("ID_BTN_RESIZE");
                    zoom_mode = ZOOM_FIT_PAGE; pan_x = pan_y = 0;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_ZOOM_IN:
                    sync_current_page_size();
                    DBG_LOG("ID_BTN_ZOOM_IN loaded=%d pw=%.1f ph=%.1f", current_doc.is_loaded, current_doc.page_width, current_doc.page_height);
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
                    DBG_LOG("ID_BTN_ZOOM_OUT loaded=%d pw=%.1f ph=%.1f", current_doc.is_loaded, current_doc.page_width, current_doc.page_height);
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
                    DBG_LOG("ID_TXT_ZOOM raw='%s' z=%d", buf, z);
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
                    DBG_LOG("ID_BTN_PAN pan_mode_active=%d", pan_mode_active);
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
                        const int builtin_count = 4; /* 0: Pan, 1: Ink, 2: Text, 3: Selective Erase */
                        DBG_LOG("ID_CMB_EDIT sel=%d ann_def_count=%d", sel, ann_def_count);

                        if (is_drawing) {
                            ann_end_stroke(hwnd);
                        }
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
                            DBG_LOG("armed preset idx=%d label='%s'",
                                    pending_ann_def_idx, ann_defs[pending_ann_def_idx].label);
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
                        DBG_LOG("ID_CMB_EDIT applied sel=%d edit_mode=%d pan=%d", sel, edit_mode, pan_mode_active);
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
                        DBG_LOG("ID_CMB_TSIZE code=%d raw='%s' sz=%d", wmCode, buf, sz);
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
                    DBG_LOG("ID_BTN_ROT_CCW sel_text=%d", sel_text);
                    ann_rotate_selected_text(hwnd, -15.0);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_ROT_CW:
                    DBG_LOG("ID_BTN_ROT_CW sel_text=%d", sel_text);
                    ann_rotate_selected_text(hwnd, 15.0);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_INK:
                    set_ink_color_index((ink_color_idx + 1) % 5);
                    DBG_LOG("ID_BTN_INK idx=%d", ink_color_idx);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_ERASE:
                    DBG_LOG("ID_BTN_ERASE loaded=%d page=%d", current_doc.is_loaded, current_doc.current_page);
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
                    DBG_LOG("ID_BTN_PROPS");
                    open_properties(hwnd);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_SCH_PREV:
                    DBG_LOG("ID_BTN_SCH_PREV");
                    do_search(-1); SetFocus(hwnd); break;
                case ID_BTN_SCH_NEXT:
                    DBG_LOG("ID_BTN_SCH_NEXT");
                    do_search(1); SetFocus(hwnd); break;
                case ID_TXT_SEARCH:
                    if (wmCode == 0) {
                        DBG_LOG("ID_TXT_SEARCH enter");
                        do_search(1); SetFocus(hwnd);
                    }
                    break;
            }
            return 0;
        }
        case WM_RBUTTONDOWN:
            DBG_LOG("WM_RBUTTONDOWN drawing=%d drag=%d", is_drawing, dragging_text);
            if (!is_drawing && !dragging_text && hwndToolbar) {
                show_toolbar = !show_toolbar;
                ShowWindow(hwndToolbar, show_toolbar ? SW_SHOW : SW_HIDE);
            }
            return 0;
        case WM_LBUTTONDBLCLK: {
            int sx = (short)LOWORD(lParam);
            int sy = (short)HIWORD(lParam);
            DBG_LOG("WM_LBUTTONDBLCLK x=%d y=%d mode=%d", sx, sy, edit_mode);
            if (edit_mode == EDIT_MODE_TEXT && current_doc.is_loaded) {
                int hit = ann_hit_test_text(sx, sy);
                DBG_LOG("dblclk text hit=%d", hit);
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
            DBG_LOG("WM_LBUTTONDOWN x=%d y=%d loaded=%d page=%d/%d mode=%d pan=%d pending_preset=%d",
                    drag_start_x, drag_start_y,
                    current_doc.is_loaded, current_doc.current_page, current_doc.total_pages,
                    edit_mode, pan_mode_active, pending_ann_def_idx);

            if (pending_ann_def_idx >= 0) {
                is_click = FALSE;
                is_panning = FALSE;
                if (!current_doc.is_loaded || current_doc.current_page < 0) {
                    DBG_LOG("preset placement skipped: doc not loaded or invalid page");
                    reset_to_pan_mode(hwnd);
                    return 0;
                }
                DBG_LOG("placing preset idx=%d at (%d, %d)", pending_ann_def_idx, drag_start_x, drag_start_y);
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
                DBG_LOG("lbuttondown text hit=%d", hit);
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
                DBG_LOG("pdf_ann_begin_text note s=%p at page=(%.1f, %.1f) sz=%d", (void*)s, px, py, fsz);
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
                DBG_LOG("calling ann_begin_stroke...");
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
            DBG_LOG("WM_LBUTTONUP drag_text=%d drawing=%d panning=%d click=%d",
                    dragging_text, is_drawing, is_panning, is_click);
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
        case WM_MOUSEWHEEL:
            if ((GET_KEYSTATE_WPARAM(wParam) & MK_CONTROL) && current_doc.is_loaded) {
                int delta = (GET_WHEEL_DELTA_WPARAM(wParam) > 0) ? 4 : -4;
                DBG_LOG("WM_MOUSEWHEEL ctrl delta=%d", delta);
                ann_change_selected_font(hwnd, delta);
                return 0;
            }
            break;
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
            DBG_LOG("WM_KEYDOWN vk=0x%X loaded=%d pages=%d", (unsigned)wParam, current_doc.is_loaded, current_doc.total_pages);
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
            DBG_LOG("WM_PAINT enter loaded=%d page=%d dirty=%d cache_dc=%p cache_bmp=%p",
                    current_doc.is_loaded, current_doc.current_page, cache_dirty, (void*)cache_dc, (void*)cache_bmp);
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (!hdc) {
                DBG_LOG("BeginPaint returned NULL");
                return 0;
            }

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
                DBG_LOG("compute_view scale=%.4f pw=%d ph=%d ox=%d oy=%d", scale, pw, ph, ox, oy);

                BOOL painted = FALSE;
                if (pw > 0 && ph > 0 && pw <= 8000 && ph <= 8000) {
                    if (cache_dirty || !cache_dc || cache_page != current_doc.current_page ||
                        cache_w != pw || cache_h != ph || fabs(cache_scale - scale) > 1e-9) {
                        if (cache_dc && (cache_w != pw || cache_h != ph)) {
                            DBG_LOG("recreating cache bmp w=%d->%d h=%d->%d", cache_w, pw, cache_h, ph);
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
                                DBG_LOG("rendering page to cache...");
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
                    DBG_LOG("direct pdf_render_page_stub fallback...");
                    pdf_render_page_stub(hdc, &current_doc, ox, oy, pw, ph);
                }
                DBG_LOG("calling render_text_annots...");
                render_text_annots(hdc);
                DBG_LOG("calling ann_draw_selection...");
                ann_draw_selection(hdc);
            } else {
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, RGB(120, 120, 120));
                SetTextAlign(hdc, TA_CENTER | TA_BASELINE);
                HFONT font = CreateFontA(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Arial");
                if (font) {
                    HGDIOBJ oldFont = SelectObject(hdc, font);
                    TextOutA(hdc, win_width / 2, win_height / 2, "No PDF Loaded. Click 'Open PDF' to begin.", 41);
                    if (oldFont) SelectObject(hdc, oldFont);
                    DeleteObject(font);
                }
            }

            EndPaint(hwnd, &ps);
            DBG_LOG("WM_PAINT exit");
            return 0;
        }
        case WM_SIZE:
            win_width = (short)LOWORD(lParam);
            win_height = (short)HIWORD(lParam);
            DBG_LOG("WM_SIZE w=%d h=%d", win_width, win_height);
            if (hwndToolbar) MoveWindow(hwndToolbar, 0, 0, win_width, 60, TRUE);
            update_ui_state();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_DESTROY:
            DBG_LOG("WM_DESTROY enter");
            if (GetCapture() == hwnd) ReleaseCapture();
            is_drawing = FALSE;
            dragging_text = FALSE;
            is_panning = FALSE;
            pending_ann_def_idx = -1;
            DBG_LOG("calling save_ini_file...");
            save_ini_file(hwnd);
            if (hwndAnnEdit) { ann_editor_close(hwndAnnEdit); }
            if (hwndProps) { props_close(hwndProps); }
            if (hCbAnnot && IsWindow(hCbAnnot)) SendMessageA(hCbAnnot, CB_RESETCONTENT, 0, 0);
            if (hCbFontSize && IsWindow(hCbFontSize)) SendMessageA(hCbFontSize, CB_RESETCONTENT, 0, 0);
            DBG_LOG("calling render_cache_reset...");
            render_cache_reset();
            DBG_LOG("calling pdf_close_document...");
            pdf_close_document(&current_doc);
            DBG_LOG("posting quit message");
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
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
        MoveWindow(hwndToolbar, 0, 0, win_width, TOOLBAR_H, TRUE);
        ShowWindow(hwndToolbar, show_toolbar ? SW_SHOW : SW_HIDE);
    }

    SetFocus(hwnd);
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessage(hwndToolbar, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }
}
#endif
/* =========================================
   ENTRY POINT
   ========================================= */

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
