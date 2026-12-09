/* ============================================================================
 *
 * PDF Viewer
 * Lightweight Win32 GDI PDF Viewer Shell with pdf.h Integration
 * Compile:
 * gcc -Os -s -static -static-libgcc -o pdfviewer.exe pdfviewer.c miniz.c -lgdi32 -luser32 -lcomdlg32 -lmsimg32
 * gcc -g -O0 -static -static-libgcc -o pdfviewer.exe pdfviewer.c miniz.c -lgdi32 -luser32 -lcomdlg32 -lmsimg32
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
#endif
#define MINIZ_IMPLEMENTATION
#include "miniz.h"
#define STB_TRUETYPE_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define PDF_IMPLEMENTATION
#include "pdf.h"
#define DPI         72.0
#define MIN(a, b)   ((a) < (b) ? (a) : (b))
#define MAX(a, b)   ((a) > (b) ? (a) : (b))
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

/* =========================================
   PDF ENGINE INTEGRATION FUNCTIONS
   ========================================= */

static void pdf_init_document(PdfDocument* doc) {
    memset(doc, 0, sizeof(PdfDocument));
    doc->page_width = 612.0;   // Default US Letter Width (8.5 in * 72 DPI)
    doc->page_height = 792.0;  // Default US Letter Height (11 in * 72 DPI)
}

static void pdf_close_document(PdfDocument* doc);

static int pdf_load_file_wrapper(PdfDocument* doc, const char* filepath) {
    pdf_close_document(doc);

    if (!pdf_load_file(&doc->doc, filepath)) {
        pdf_close(&doc->doc);        /* release partial state from a failed load */
        pdf_init_document(doc);
        return 0;
    }

    strncpy(doc->filepath, filepath, MAX_PATH - 1);
    doc->filepath[MAX_PATH - 1] = '\0';
    doc->is_loaded = 1;
    doc->total_pages = pdf_get_page_count(&doc->doc);
    if (doc->total_pages <= 0) doc->total_pages = 1;
    doc->current_page = 0;
    doc->page_width = doc->doc.page_width;
    doc->page_height = doc->doc.page_height;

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
enum ZoomMode { ZOOM_FIT_PAGE, ZOOM_FIT_WIDTH, ZOOM_CUSTOM };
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

static BOOL show_toolbar = FALSE;
static int win_width = 800, win_height = 800;

/* ---- Render cache: page bitmap keyed on page+scale+size so panning and
   toolbar interaction never re-render or flicker. ---- */
static HDC cache_dc = NULL;
static HBITMAP cache_bmp = NULL;
static int cache_page = -1, cache_w = 0, cache_h = 0;
static double cache_scale = -1.0;
static int cache_dirty = 1;

static void render_cache_reset(void) {
    if (cache_dc) { DeleteDC(cache_dc); cache_dc = NULL; }
    if (cache_bmp) { DeleteObject(cache_bmp); cache_bmp = NULL; }
    cache_page = -1;
    cache_w = cache_h = 0;
    cache_scale = -1.0;
    cache_dirty = 1;
}

/* View geometry shared by painting, UI state and mouse mapping. */
static void compute_view(double* scale_out, int* pw_out, int* ph_out, int* ox_out, int* oy_out) {
    double pw_doc = current_doc.page_width > 0 ? current_doc.page_width : 612.0;
    double ph_doc = current_doc.page_height > 0 ? current_doc.page_height : 792.0;
    double scale = custom_zoom;
    if (zoom_mode == ZOOM_FIT_PAGE) {
        scale = min((double)(win_width - 40) / pw_doc, (double)(win_height - 40) / ph_doc);
    } else if (zoom_mode == ZOOM_FIT_WIDTH) {
        scale = (double)(win_width - 40) / pw_doc;
    }
    if (scale <= 0) scale = 0.1;
    int pw = (int)(pw_doc * scale);
    int ph = (int)(ph_doc * scale);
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

    if (current_doc.is_loaded && current_doc.total_pages > 0) {
        snprintf(buf, sizeof(buf), "PDF Viewer - Page %d of %d", current_doc.current_page + 1, current_doc.total_pages);
    } else {
        snprintf(buf, sizeof(buf), "PDF Viewer - Empty");
    }
    SetWindowTextA(hwndMain, buf);
}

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

static WNDPROC oldEditProc;
static LRESULT CALLBACK EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        SendMessage(GetParent(GetParent(hwnd)), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(hwnd), 0), (LPARAM)hwnd);
        return 0;
    }
    return CallWindowProc(oldEditProc, hwnd, msg, wp, lp);
}

static WNDPROC oldToolbarProc;
static LRESULT CALLBACK ToolbarProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COMMAND) {
        SendMessage(GetParent(hwnd), msg, wp, lp);
        return 0;
    }
    return CallWindowProc(oldToolbarProc, hwnd, msg, wp, lp);
}

/* =========================================
   PROPERTIES WINDOW (PDF Info dictionary)
   ========================================= */

static HWND hwndProps = NULL;
static HWND hEdTitle, hEdAuthor, hEdSubject, hEdKeywords, hEdCreator, hEdProducer, hEdCDate, hEdMDate;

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

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            hwndMain = hwnd;
            hwndToolbar = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, win_width, 60, hwnd, (HMENU)IDT_TOOLBAR, GetModuleHandle(NULL), NULL);
            oldToolbarProc = (WNDPROC)SetWindowLongPtr(hwndToolbar, GWLP_WNDPROC, (LONG_PTR)ToolbarProc);

            // Row 1: File & Page Navigation & Search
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

            // Row 2: Zoom, Pan, Edit/Annotations and Properties
            hBtnFitW    = CreateWindowA("BUTTON", "Fit Width", WS_CHILD|WS_VISIBLE, 5, 32, 80, 22, hwndToolbar, (HMENU)ID_BTN_FIT_W, NULL, NULL);
            hBtnFitP    = CreateWindowA("BUTTON", "Fit Page", WS_CHILD|WS_VISIBLE, 90, 32, 80, 22, hwndToolbar, (HMENU)ID_BTN_FIT_P, NULL, NULL);
            hBtnResize  = CreateWindowA("BUTTON", "Reset View", WS_CHILD|WS_VISIBLE, 175, 32, 100, 22, hwndToolbar, (HMENU)ID_BTN_RESIZE, NULL, NULL);
            hBtnZoomOut = CreateWindowA("BUTTON", "-", WS_CHILD|WS_VISIBLE, 280, 32, 30, 22, hwndToolbar, (HMENU)ID_BTN_ZOOM_OUT, NULL, NULL);
            hTxtZoom    = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "100%", WS_CHILD|WS_VISIBLE|ES_CENTER, 315, 32, 50, 22, hwndToolbar, (HMENU)ID_TXT_ZOOM, NULL, NULL);
            hBtnZoomIn  = CreateWindowA("BUTTON", "+", WS_CHILD|WS_VISIBLE, 370, 32, 30, 22, hwndToolbar, (HMENU)ID_BTN_ZOOM_IN, NULL, NULL);
            hBtnPan     = CreateWindowA("BUTTON", "Pan: ON", WS_CHILD|WS_VISIBLE, 405, 32, 70, 22, hwndToolbar, (HMENU)ID_BTN_PAN, NULL, NULL);
            hChkEdit    = CreateWindowA("BUTTON", "Edit", WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX, 480, 32, 50, 22, hwndToolbar, (HMENU)ID_CHK_EDIT, NULL, NULL);
            hBtnInk     = CreateWindowA("BUTTON", "Ink: Red", WS_CHILD|WS_VISIBLE, 535, 32, 70, 22, hwndToolbar, (HMENU)ID_BTN_INK, NULL, NULL);
            hBtnErase   = CreateWindowA("BUTTON", "Erase", WS_CHILD|WS_VISIBLE, 610, 32, 50, 22, hwndToolbar, (HMENU)ID_BTN_ERASE, NULL, NULL);
            hBtnProps   = CreateWindowA("BUTTON", "Properties", WS_CHILD|WS_VISIBLE, 665, 32, 80, 22, hwndToolbar, (HMENU)ID_BTN_PROPS, NULL, NULL);

            oldEditProc = (WNDPROC)SetWindowLongPtr(hTxtPage, GWLP_WNDPROC, (LONG_PTR)EditProc);
            SetWindowLongPtr(hTxtZoom, GWLP_WNDPROC, (LONG_PTR)EditProc);
            SetWindowLongPtr(hTxtSearch, GWLP_WNDPROC, (LONG_PTR)EditProc);

            update_ui_state();
            return 0;
        }
        case WM_COMMAND: {
            int wmId = LOWORD(wParam);
            switch (wmId) {
                case ID_BTN_OPEN: {
                    OPENFILENAMEA ofn = {0};
                    char szFile[MAX_PATH] = {0};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFile = szFile;
                    ofn.nMaxFile = sizeof(szFile);
                    ofn.lpstrFilter = "PDF Files\0*.pdf\0All Files\0*.*\0";
                    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
                    if (GetOpenFileNameA(&ofn)) {
                        if (pdf_load_file_wrapper(&current_doc, szFile)) {
                            pan_x = pan_y = 0;
                            zoom_mode = ZOOM_FIT_PAGE;
                            update_ui_state();
                            InvalidateRect(hwnd, NULL, FALSE);
                        }
                    }
                    SetFocus(hwnd);
                    break;
                }
                case ID_BTN_CLOSE:
                    reset_viewer();
                    InvalidateRect(hwnd, NULL, FALSE);
                    update_ui_state();
                    SetFocus(hwnd);
                    break;
                case ID_BTN_FIRST:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) current_doc.current_page = 0;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_PREV:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) {
                        current_doc.current_page = (current_doc.current_page - 1 + current_doc.total_pages) % current_doc.total_pages;
                    }
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_NEXT:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) {
                        current_doc.current_page = (current_doc.current_page + 1) % current_doc.total_pages;
                    }
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_LAST:
                    if (current_doc.is_loaded && current_doc.total_pages > 0) current_doc.current_page = current_doc.total_pages - 1;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_TXT_PAGE: {
                    if (HIWORD(wParam) != 0 || !current_doc.is_loaded) break;
                    char buf[32]; GetWindowTextA(hTxtPage, buf, 32);
                    int p = atoi(buf) - 1;
                    if (p >= 0 && p < current_doc.total_pages) {
                        current_doc.current_page = p;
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
                    if (zoom_mode != ZOOM_CUSTOM) {
                        custom_zoom = min((double)(win_width - 40) / current_doc.page_width, (double)(win_height - 40) / current_doc.page_height);
                        zoom_mode = ZOOM_CUSTOM;
                    }
                    custom_zoom *= 1.25;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                case ID_BTN_ZOOM_OUT: {
                    double min_zoom = min((double)(win_width - 40) / current_doc.page_width, (double)(win_height - 40) / current_doc.page_height);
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
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE); SetFocus(hwnd);
                    break;
                }
                case ID_TXT_ZOOM: {
                    if (HIWORD(wParam) != 0) break;
                    char buf[32]; GetWindowTextA(hTxtZoom, buf, 32);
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
                    pan_mode_active = !pan_mode_active;
                    SetWindowTextA(hBtnPan, pan_mode_active ? "Pan: ON" : "Pan: OFF");
                    SetFocus(hwnd);
                    break;
                case ID_CHK_EDIT:
                    edit_mode = (SendMessageA(hChkEdit, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    if (!edit_mode && is_drawing) ann_end_stroke(hwnd);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_INK:
                    ink_color_idx = (ink_color_idx + 1) % 5;
                    {
                        char lbl[32];
                        snprintf(lbl, sizeof(lbl), "Ink: %s", ink_names[ink_color_idx]);
                        SetWindowTextA(hBtnInk, lbl);
                    }
                    SetFocus(hwnd);
                    break;
                case ID_BTN_ERASE:
                    if (current_doc.is_loaded && current_doc.current_page >= 0) {
                        is_drawing = FALSE;
                        cur_stroke = NULL;
                        pdf_ann_clear_page(&current_doc.doc, current_doc.current_page);
                        cache_dirty = 1;
                        InvalidateRect(hwnd, NULL, FALSE);
                    }
                    SetFocus(hwnd);
                    break;
                case ID_BTN_PROPS:
                    open_properties(hwnd);
                    SetFocus(hwnd);
                    break;
                case ID_BTN_SCH_PREV: do_search(-1); SetFocus(hwnd); break;
                case ID_BTN_SCH_NEXT: do_search(1); SetFocus(hwnd); break;
                case ID_TXT_SEARCH:
                    if (HIWORD(wParam) == 0) { do_search(1); SetFocus(hwnd); }
                    break;
            }
            return 0;
        }
        case WM_LBUTTONDOWN:
            drag_start_x = LOWORD(lParam);
            drag_start_y = HIWORD(lParam);
            if (edit_mode && current_doc.is_loaded && !is_panning) {
                is_click = FALSE;
                ann_begin_stroke(hwnd, drag_start_x, drag_start_y);
                return 0;
            }
            is_click = TRUE;
            if (pan_mode_active) {
                is_panning = TRUE;
                SetCapture(hwnd);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (is_drawing) {
                ann_extend_stroke(hwnd, LOWORD(lParam), HIWORD(lParam));
                return 0;
            }
            if (is_panning) {
                int nx = LOWORD(lParam);
                int ny = HIWORD(lParam);
                if (abs(nx - drag_start_x) > 3 || abs(ny - drag_start_y) > 3) is_click = FALSE;
                pan_x += nx - drag_start_x;
                pan_y += ny - drag_start_y;
                drag_start_x = nx;
                drag_start_y = ny;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (is_drawing) {
                ann_end_stroke(hwnd);
                return 0;
            }
            if (is_panning) ReleaseCapture();
            is_panning = FALSE;
            if (is_click && !edit_mode) {
                show_toolbar = !show_toolbar;
                ShowWindow(hwndToolbar, show_toolbar ? SW_SHOW : SW_HIDE);
            }
            return 0;
        case WM_SETCURSOR:
            if (edit_mode && LOWORD(lParam) == HTCLIENT) {
                SetCursor(LoadCursor(NULL, IDC_CROSS));
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
            if (current_doc.is_loaded && current_doc.total_pages > 0) {
                if (wParam == VK_RIGHT || wParam == VK_DOWN || wParam == VK_NEXT || wParam == VK_SPACE) {
                    current_doc.current_page = (current_doc.current_page + 1) % current_doc.total_pages;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE);
                } else if (wParam == VK_LEFT || wParam == VK_UP || wParam == VK_PRIOR) {
                    current_doc.current_page = (current_doc.current_page - 1 + current_doc.total_pages) % current_doc.total_pages;
                    update_ui_state(); InvalidateRect(hwnd, NULL, FALSE);
                }
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;   /* all painting is done in WM_PAINT: no erase flicker */
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);

            /* Fill the window background directly (no mem-DC round trip and
               no background erase); the page itself comes from the cache. */
            HBRUSH winBg = CreateSolidBrush(RGB(230, 230, 230));
            FillRect(hdc, &rc, winBg);
            DeleteObject(winBg);

            if (current_doc.is_loaded) {
                double scale;
                int pw, ph, ox, oy;
                compute_view(&scale, &pw, &ph, &ox, &oy);

                BOOL painted = FALSE;
                if (pw <= 8000 && ph <= 8000) {
                    if (cache_dirty || !cache_dc || cache_page != current_doc.current_page ||
                        cache_w != pw || cache_h != ph || fabs(cache_scale - scale) > 1e-9) {
                        if (cache_dc && (cache_w != pw || cache_h != ph)) {
                            /* size changed: rebuild the cache bitmap */
                            if (cache_bmp) { DeleteObject(cache_bmp); cache_bmp = NULL; }
                            DeleteDC(cache_dc);
                            cache_dc = NULL;
                        }
                        if (!cache_dc) cache_dc = CreateCompatibleDC(hdc);
                        if (cache_dc) {
                            if (!cache_bmp) {
                                cache_bmp = CreateCompatibleBitmap(hdc, pw, ph);
                                if (cache_bmp) SelectObject(cache_dc, cache_bmp);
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
            } else {
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, RGB(120, 120, 120));
                SetTextAlign(hdc, TA_CENTER | TA_BASELINE);
                HFONT font = CreateFontA(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Arial");
                HGDIOBJ oldFont = SelectObject(hdc, font);
                TextOutA(hdc, win_width / 2, win_height / 2, "No PDF Loaded. Click 'Open PDF' to begin.", 41);
                SelectObject(hdc, oldFont);
                DeleteObject(font);
            }

            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_SIZE:
            win_width = LOWORD(lParam);
            win_height = HIWORD(lParam);
            if (hwndToolbar) MoveWindow(hwndToolbar, 0, 0, win_width, 60, TRUE);
            update_ui_state();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_DESTROY:
            if (hwndProps) { props_close(hwndProps); }
            render_cache_reset();
            pdf_close_document(&current_doc);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

void show_pdf_viewer_window(void) {
    WNDCLASSEXA wc = {0};
    wc.cbSize = sizeof(WNDCLASSEXA);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;   /* WM_PAINT fills everything: no erase flicker */
    wc.lpszClassName = "PdfViewerGDIClass";
    RegisterClassExA(&wc);

    HWND hwnd = CreateWindowExA(0, "PdfViewerGDIClass", "PDF Viewer",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, win_width, win_height,
        NULL, NULL, wc.hInstance, NULL);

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