/* ============================================================================
 * pdf.h - Lightweight Single-Header PDF Parser, GDI Renderer, Text Search,
 * Embedded Fonts, Vector Path Graphics, Images, Vector Sidecar Annotations 
 * (.001, .002, etc.), Sidecar PNG Overlays, and PDF Flattening / Baking for Win32.
 * 
 * Requires: miniz.h, stb_truetype.h, stb_image.h
 * This file is placed into the public domain.
 * ============================================================================ */

#ifndef PDF_H
#define PDF_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#pragma comment(lib, "msimg32.lib")
#endif
#include "miniz.h"
#include "stb_truetype.h"
#include "stb_image.h"
#ifndef PDF_MAX_PAGES
#define PDF_MAX_PAGES 256
#endif
#ifndef PDF_MAX_OBJS
#define PDF_MAX_OBJS 2048
#endif
#ifndef PDF_MAX_OBJSTM
#define PDF_MAX_OBJSTM 32
#endif
#ifndef PDF_OBJSTM_OBJECTS
#define PDF_OBJSTM_OBJECTS 1024
#endif
#ifndef PDF_MAX_MATCHES
#define PDF_MAX_MATCHES 512
#endif
#ifndef PDF_ANN_MAX_POINTS
#define PDF_ANN_MAX_POINTS 64
#endif
#ifndef PDF_ANN_MAX_SHAPES
#define PDF_ANN_MAX_SHAPES 40
#endif
#ifndef PDF_ANN_MAX_DIMS
#define PDF_ANN_MAX_DIMS 32
#endif
#ifndef PI
#define PI 3.14159265358979323846
#endif
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#define PDF_MAX_OPERANDS 32
#define PDF_MAX_PATH_PTS 2048
#define PDF_GSTATE_STACK 32
#define PDF_MAX_RES_ENTRIES 32
#define PDF_TOUNI_MAX 160
#define PDF_TOUNI_UNITS 4
#define PDF_MAX_GLYPH_PX 2000
#define PDF_TOK_EOF        0
#define PDF_TOK_NUM        1
#define PDF_TOK_STR        2
#define PDF_TOK_NAME       3
#define PDF_TOK_OP         4
#define PDF_TOK_ARR_OPEN   5
#define PDF_TOK_ARR_CLOSE  6
#define PDF_TOK_DICT_OPEN  7
#define PDF_TOK_DICT_CLOSE 8
#define DBG_LOG(fmt, ...) do { \
    printf("[WNDPROC] " fmt "\n", ##__VA_ARGS__); \
    fflush(stdout); \
} while (0)
/* ================= Struct Definitions ================= */

typedef struct {
    const char* p;
    const char* end;
} PdfScanner;

typedef struct {
    int predictor;          /* 1 = none, 2 = TIFF2, 10..15 = PNG */
    int colors;             /* components per sample (default 1) */
    int bits_per_component; /* 1, 2, 4, 8, 16 (default 8) */
    int columns;            /* samples per row (default 1) */
} PdfDecodeParms;

typedef struct {
    int id;
    int gen;
    size_t offset;
    const char* ptr;     /* when set: object text inside an ObjStm buffer */
} PdfXRefEntry;

typedef struct {
    char text[256];
    int page_idx;
    double x, y;
} PdfMatch;

/* A run of text extracted from a page, with its baseline origin in PDF
   user-space coordinates (y grows upward) and the active font size. */
typedef struct {
    char text[256];
    double x, y;
    double font_size;
} PdfTextItem;

typedef struct {
    PdfMatch matches[PDF_MAX_MATCHES];
    int match_count;
    int current_match_idx;
} PdfSearchIndex;

typedef struct {
    int font_obj_id;
    unsigned char* font_data;
    size_t font_size;
    stbtt_fontinfo font_info;
    int is_loaded;
} PdfEmbeddedFont;

typedef struct {
    int type;
    double ptsX[PDF_ANN_MAX_POINTS];
    double ptsY[PDF_ANN_MAX_POINTS];
    int ptCount;
    COLORREF fill;
    COLORREF stroke;
    int useFill;
    int useStroke;
    int strokeWidth;
    int fontSize;
    char text[128];
    char tagData[128];
    double rot;
} PdfAnnShape;

typedef struct {
    int s1, p1, s2, p2;
    double offset;
    double textPos;
    int mode;
} PdfAnnDimension;

typedef struct {
    int page_idx;
    PdfAnnShape* shapes;
    int shape_count;
    PdfAnnDimension dims[PDF_ANN_MAX_DIMS];
    int dim_count;
    char unitName[32];
} PdfVectorAnnotation;

typedef struct {
    char* data;
    size_t size;
    char filepath[260];
    PdfXRefEntry xref[PDF_MAX_OBJS];
    int xref_count;
    int page_obj_ids[PDF_MAX_PAGES];
    int page_count;
    double page_width;
    double page_height;
    PdfSearchIndex search_index;
    PdfEmbeddedFont embedded_fonts[16];
    int embedded_font_count;
    PdfVectorAnnotation annotations[PDF_MAX_PAGES];
    int annotation_count;
    int root_obj_id;
    int info_obj_id;
    int encrypted;
    char* objstm_buf[8];
    int objstm_id[8];
    int objstm_n[8];
    int objstm_off[8][256];
    int objstm_count;
} PdfDoc;

typedef struct {
    char title[256];
    char author[256];
    char subject[256];
    char keywords[1024];
    char creator[256];
    char producer[256];
    char creation_date[64];
    char mod_date[64];
} PdfInfoFields;

typedef struct {
    int lo, hi;
    unsigned short uni[PDF_TOUNI_UNITS];
    int n_units;
} PdfToUniEntry;

typedef enum {
    PDF_OPND_NUM = 1,
    PDF_OPND_STR,
    PDF_OPND_NAME
} PdfOperandType;

typedef struct {
    PdfOperandType type;
    double num;
    char str[512];
    int str_len;
} PdfOperand;

typedef struct {
    char name[32];
    int obj_id;
} PdfResEntry;

typedef struct {
    double fill[3];
    double stroke[3];
    double lw;
    double ctm[6];
    double tm[6];
    double tl;
    double font_size;
    int font_bold;
    double alpha;
    int two_byte;
    void* embedded;
    double tc;
    double tw;
    double tz;
    double tlm[6];
    char face[32];
    int tr;
} PdfGState;

typedef struct {
    double px[PDF_MAX_PATH_PTS];
    double py[PDF_MAX_PATH_PTS];
    unsigned char sub_break[PDF_MAX_PATH_PTS];
    unsigned char sub_closed[PDF_MAX_PATH_PTS];
    int count;
    int closed;
} PdfPath;

typedef struct {
    PdfDoc* doc;
    int page_idx;
    int dev_x, dev_y, dev_w, dev_h;
    double scale_x, scale_y;
    HDC hdc;
    int collect;
    PdfTextItem* items;
    int item_count, item_max;
    const PdfMatch* active_match;
    PdfResEntry fonts[PDF_MAX_RES_ENTRIES];
    int font_count;
    PdfResEntry xobjs[PDF_MAX_RES_ENTRIES];
    int xobj_count;
    PdfResEntry egs[PDF_MAX_RES_ENTRIES];
    int egs_count;
    PdfResEntry shadings[PDF_MAX_RES_ENTRIES];
    int shading_count;
    double base_ctm[6];
    int use_base;
} PdfRendCtx;
typedef struct {
    PdfRendCtx* ctx;
    PdfGState gs[PDF_GSTATE_STACK];
    int gs_top;
    PdfPath path;
    double last_x, last_y;
    PdfOperand ops[PDF_MAX_OPERANDS];
    int nops;
    int arr_begin, arr_end;
    int dict_depth;
    PdfToUniEntry touni[PDF_TOUNI_MAX];
    int touni_count;
} PdfInterp;


/* ================= Public API Declarations ================= */

int pdf_load_file(PdfDoc* doc, const char* filepath);
void pdf_close(PdfDoc* doc);
int pdf_get_page_count(PdfDoc* doc);
void pdf_render_page(HDC hdc, PdfDoc* doc, int page_idx, int x, int y, int width, int height);
static int pdf_search_text(PdfDoc* doc, const char* query, int direction);
int pdf_save_flattened(PdfDoc* doc, const char* out_filepath);
int pdf_get_info_fields(PdfDoc* doc, PdfInfoFields* out);
int pdf_save_with_info(PdfDoc* doc, const char* out_filepath, const PdfInfoFields* fields);
PdfAnnShape* pdf_ann_begin_ink(PdfDoc* doc, int page_idx, COLORREF color, int stroke_width);
PdfAnnShape* pdf_ann_begin_text(PdfDoc* doc, int page_idx, double x, double y,
                                COLORREF color, const char* text, int font_size);
int pdf_ann_save_page(PdfDoc* doc, int page_idx);
int pdf_ann_clear_page(PdfDoc* doc, int page_idx);
int pdf_get_page_text(PdfDoc* doc, int page_idx, char* out, int out_size);
int pdf_get_page_text_items(PdfDoc* doc, int page_idx, PdfTextItem* items, int max_items);
int pdf_ann_save_doc_file(PdfDoc* doc, const char* ann_path);

#ifdef PDF_IMPLEMENTATION
/* Needed because pdf_exec_do handles Form XObjects recursively via pdf_interpret_stream. */
static void pdf_interpret_stream(PdfRendCtx* ctx, const char* data, size_t len, int depth);

/* ================= XRef & Object Lookup ================= */

static const char* pdf_get_object_data(PdfDoc* doc, int id);
static int pdf_page_rotate(const char* page_obj);
static void pdf_ctm_apply(const double* m, double x, double y, double* ox, double* oy);

static int pdf_get_content_ids(const char* page_obj, int* ids, int max);
static void pdf_extract_stream_doc(PdfDoc* doc, const char* obj_ptr,
                                   char** out_stream, size_t* out_len);
static int pdf_is_active_match_run(const PdfRendCtx* ctx, const PdfGState* gs,
                                   const char* run_text);
static int pdf_extract_page_stream_buf(PdfDoc* doc, int page_idx,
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
static void pdf_str_to_lower_copy(char* dst, const char* src, size_t dst_size) {
    if (!dst || dst_size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t i = 0;
    while (src[i] != '\0' && i + 1 < dst_size) {
        unsigned char c = (unsigned char)src[i];
        dst[i] = (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : (char)c;
        i++;
    }
    dst[i] = '\0';
}

static int pdf_resolve_page_box_and_rot(PdfDoc* doc, int page_id,
                                        double* out_w, double* out_h, int* out_rot) {
    double w = (doc && doc->page_width > 0.0) ? doc->page_width : 612.0;
    double h = (doc && doc->page_height > 0.0) ? doc->page_height : 792.0;
    int got_box = 0;
    int rot = 0;
    int got_rot = 0;

    int cur_id = page_id;
    for (int depth = 0; depth < 16 && cur_id > 0; depth++) {
        const char* obj = pdf_get_object_data(doc, cur_id);
        if (!obj) break;

        if (!got_box) {
            const char* mb = strstr(obj, "/MediaBox");
            if (mb) {
                const char* lb = strchr(mb, '[');
                double m[4];
                if (lb && sscanf(lb, "[%lf %lf %lf %lf", &m[0], &m[1], &m[2], &m[3]) == 4 &&
                    m[2] > m[0] && m[3] > m[1]) {
                    w = m[2] - m[0];
                    h = m[3] - m[1];
                    got_box = 1;
                }
            }
        }

        if (!got_rot) {
            const char* r_key = strstr(obj, "/Rotate");
            if (r_key) {
                int r = atoi(r_key + 7) % 360;
                if (r < 0) r += 360;
                if (r == 0 || r == 90 || r == 180 || r == 270) {
                    rot = r;
                    got_rot = 1;
                }
            }
        }

        if (got_box && got_rot) break;

        const char* par = strstr(obj, "/Parent");
        if (!par) break;
        const char* pr = par + 7;
        while (*pr && !isdigit((unsigned char)*pr)) pr++;
        cur_id = isdigit((unsigned char)*pr) ? atoi(pr) : 0;
    }

    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    if (out_rot) *out_rot = rot;
    return 1;
}
void pdf_page_media_size(PdfDoc* doc, int page_idx, double* out_w, double* out_h) {
    double w = (doc && doc->page_width > 0.0) ? doc->page_width : 612.0;
    double h = (doc && doc->page_height > 0.0) ? doc->page_height : 792.0;

    if (doc && page_idx >= 0 && page_idx < doc->page_count) {
        int rot = 0;
        pdf_resolve_page_box_and_rot(doc, doc->page_obj_ids[page_idx], &w, &h, &rot);
        if (rot == 90 || rot == 270) {
            double tmp = w;
            w = h;
            h = tmp;
        }
    }

    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}
static void pdf_path_add_point_ex(PdfPath* path, const double* ctm, double x, double y,
                                  unsigned char is_break, unsigned char is_closed) {
    if (!path || !ctm || path->count >= PDF_MAX_PATH_PTS) return;
    double tx, ty;
    pdf_ctm_apply(ctm, x, y, &tx, &ty);
    int idx = path->count++;
    path->px[idx] = tx;
    path->py[idx] = ty;
    path->sub_break[idx] = is_break;
    path->sub_closed[idx] = is_closed;
}
/* ================= Token / Low-Level Helpers ================= */

static int pdf_tok_is_ws(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\0';
}

static int pdf_tok_is_delim(char c) {
    return pdf_tok_is_ws(c) || c == '(' || c == ')' || c == '<' || c == '>' ||
           c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%';
}

static int pdf_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int pdf_hex_to_units(const char* s, const char* end, unsigned short* out, int max_units) {
    int n = 0;
    const char* p = s;
    while (p + 3 < end && n < max_units) {
        int h0 = pdf_hex_val((unsigned char)p[0]);
        int h1 = pdf_hex_val((unsigned char)p[1]);
        int h2 = pdf_hex_val((unsigned char)p[2]);
        int h3 = pdf_hex_val((unsigned char)p[3]);
        if (h0 < 0 || h1 < 0 || h2 < 0 || h3 < 0) break;
        out[n++] = (unsigned short)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
        p += 4;
    }
    return n;
}

static void pdf_ctm_apply(const double* m, double x, double y, double* ox, double* oy) {
    *ox = m[0] * x + m[2] * y + m[4];
    *oy = m[1] * x + m[3] * y + m[5];
}

static double pdf_clamp01(double v) {
    if (v < 0.0) return 0.0;
    if (v > 1.0) return 1.0;
    return v;
}

static COLORREF pdf_color_to_ref(const double* c) {
    int r = (int)(pdf_clamp01(c[0]) * 255.0 + 0.5);
    int g = (int)(pdf_clamp01(c[1]) * 255.0 + 0.5);
    int b = (int)(pdf_clamp01(c[2]) * 255.0 + 0.5);
    return RGB(r, g, b);
}

static COLORREF pdf_color_alpha(COLORREF c, double a) {
    if (a < 0.0) a = 0.0;
    if (a > 1.0) a = 1.0;
    int r = (int)(GetRValue(c) * a + 255.0 * (1.0 - a) + 0.5);
    int g = (int)(GetGValue(c) * a + 255.0 * (1.0 - a) + 0.5);
    int b = (int)(GetBValue(c) * a + 255.0 * (1.0 - a) + 0.5);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return RGB(r, g, b);
}

static COLORREF pdf_rgb_to_colorref(double r, double g, double b) {
    int ir = (int)(pdf_clamp01(r) * 255.0 + 0.5);
    int ig = (int)(pdf_clamp01(g) * 255.0 + 0.5);
    int ib = (int)(pdf_clamp01(b) * 255.0 + 0.5);
    return RGB(ir, ig, ib);
}

static void pdf_mat_mul(const double* a, const double* b, double* out) {
    double r0 = a[0] * b[0] + a[1] * b[2];
    double r1 = a[0] * b[1] + a[1] * b[3];
    double r2 = a[2] * b[0] + a[3] * b[2];
    double r3 = a[2] * b[1] + a[3] * b[3];
    double r4 = a[4] * b[0] + a[5] * b[2] + b[4];
    double r5 = a[4] * b[1] + a[5] * b[3] + b[5];
    out[0] = r0; out[1] = r1; out[2] = r2; out[3] = r3; out[4] = r4; out[5] = r5;
}

static int pdf_has_type_token(const char* obj, const char* type_name) {
    const char* p = obj;
    size_t tlen = strlen(type_name);
    if (!obj || !type_name) return 0;
    while (p && *p) {
        const char* hit = strstr(p, "/Type");
        if (!hit) return 0;
        const char* q = hit + 5;
        while (*q && pdf_tok_is_ws(*q)) q++;
        if (*q == '/' && strncmp(q + 1, type_name, tlen) == 0 &&
            pdf_tok_is_delim(q[1 + tlen])) {
            return 1;
        }
        p = hit + 5;
    }
    return 0;
}

static void pdf_ann_unescape_c_string(const char* in, char* out, int maxLen) {
    int len = 0;
    if (!in || !out) return;
    while (*in && len < maxLen - 2) {
        if (*in == '\\' && *(in + 1) == 'n') { *out++ = '\n'; in += 2; len++; }
        else if (*in == '\\' && *(in + 1) == '"') { *out++ = '"'; in += 2; len++; }
        else if (*in == '\\' && *(in + 1) == '\\') { *out++ = '\\'; in += 2; len++; }
        else { *out++ = *in++; len++; }
    }
    *out = '\0';
}

static char* pdf_ann_find_quote(char* start) {
    char* p = start;
    while (*p) {
        if (*p == '\\' && *(p + 1) == '"') { p += 2; continue; }
        if (*p == '"') return p;
        p++;
    }
    return NULL;
}

static void pdf_ann_escape_c_string(const char* in, char* out, int maxLen) {
    int len = 0;
    if (!out || maxLen <= 0) return;
    out[0] = '\0';
    if (!in) return;
    while (*in && len < maxLen - 3) {
        if (*in == '\r' && *(in + 1) == '\n') {
            out[len++] = '\\'; out[len++] = 'n';
            in += 2;
        } else if (*in == '\n' || *in == '\r') {
            out[len++] = '\\'; out[len++] = 'n';
            in++;
        } else if (*in == '"' || *in == '\\') {
            out[len++] = '\\'; out[len++] = *in++;
        } else {
            out[len++] = *in++;
        }
    }
    out[len] = '\0';
}

static void pdf_ann_parse_block(char* d, PdfVectorAnnotation* ann) {
    if (!d || !ann) return;
    char* cur = strstr(d, "case ");
    if (!cur) cur = d;

    char* endBlock = strstr(cur, "break;");
    char* st = cur;
    if (!endBlock) endBlock = cur + strlen(cur);

    while (st < endBlock && ann->shape_count < PDF_ANN_MAX_SHAPES) {
        char *pt = strstr(st, "POINT "), *lStr = strstr(st, "L(");
        char *ext = strstr(st, "EXT_REF(");
        char *tag = strstr(st, "TAG_TEXT(");
        char *tagRot = strstr(st, "TAG_TEXT_ROT(");
        char *dim = strstr(st, "DIMENSION(");
        char *pgDef = strstr(st, "PAGE_DEF(");
        char *dTxt = strstr(st, "DRAW_TEXT(");
        char *colorSearch, *next = pt ? pt : lStr;
        PdfAnnShape* s;

        if (tagRot && (!tag || tagRot < tag)) tag = tagRot;

        if (lStr && (!next || lStr < next)) next = lStr;
        if (ext && (!next || ext < next)) next = ext;
        if (tag && (!next || tag < next)) next = tag;
        if (dTxt && (!next || dTxt < next)) next = dTxt;
        if (dim && (!next || dim < next)) next = dim;
        if (pgDef && (!next || pgDef < next)) next = pgDef;
        if (!next || next >= endBlock) break;

        if (next == pgDef) {
            char* pOpen = strchr(next, '(');
            char* q1 = pOpen ? pdf_ann_find_quote(pOpen) : NULL;
            char* q2 = q1 ? pdf_ann_find_quote(q1 + 1) : NULL;
            char* comma1 = q2 ? strchr(q2 + 1, ',') : NULL;
            char* comma2 = comma1 ? strchr(comma1 + 1, ',') : NULL;
            char* q3 = comma2 ? pdf_ann_find_quote(comma2 + 1) : NULL;
            char* q4 = q3 ? pdf_ann_find_quote(q3 + 1) : NULL;
            char* q5 = q4 ? pdf_ann_find_quote(q4 + 1) : NULL;
            char* q6 = q5 ? pdf_ann_find_quote(q5 + 1) : NULL;

            if (q5 && q6) {
                int l2 = (int)(q6 - (q5 + 1));
                if (l2 > 31) l2 = 31;
                strncpy(ann->unitName, q5 + 1, l2);
                ann->unitName[l2] = '\0';
            }
            st = strchr(next, ';'); if (!st) st = next + 1; continue;
        }

        if (next == dim) {
            int s1, p1, s2, p2, md; double off, tp;
            if (sscanf(next, "DIMENSION(%d , %d , %d , %d , %lf , %lf , %d)", &s1, &p1, &s2, &p2, &off, &tp, &md) == 7) {
                if (ann->dim_count < PDF_ANN_MAX_DIMS) {
                    ann->dims[ann->dim_count].s1 = s1; ann->dims[ann->dim_count].p1 = p1;
                    ann->dims[ann->dim_count].s2 = s2; ann->dims[ann->dim_count].p2 = p2;
                    ann->dims[ann->dim_count].offset = off; ann->dims[ann->dim_count].textPos = tp;
                    ann->dims[ann->dim_count].mode = md; ann->dim_count++;
                }
            }
            st = strchr(next, ';'); if (!st) st = next + 1; continue;
        }

        s = &ann->shapes[ann->shape_count];
        memset(s, 0, sizeof(PdfAnnShape));
        s->useFill = 0; s->useStroke = 1; s->fill = RGB(128, 128, 128); s->stroke = RGB(0, 0, 0);
        s->strokeWidth = 1; s->fontSize = 24; s->rot = 0.0;

        colorSearch = st;
        while (colorSearch < next) {
            int cr, cg, cb, sw;
            if (sscanf(colorSearch, "CreateSolidBrush(RGB(%d,%d,%d))", &cr, &cg, &cb) == 3) { s->fill = RGB(cr, cg, cb); s->useFill = 1; }
            if (sscanf(colorSearch, "CreatePen(PS_SOLID, %d, RGB(%d,%d,%d))", &sw, &cr, &cg, &cb) == 4) { s->stroke = RGB(cr, cg, cb); s->useStroke = 1; s->strokeWidth = sw; }
            else if (sscanf(colorSearch, "CreatePen(PS_SOLID, 1, RGB(%d,%d,%d))", &cr, &cg, &cb) == 3) { s->stroke = RGB(cr, cg, cb); s->useStroke = 1; s->strokeWidth = 1; }
            colorSearch++;
        }

        if (next == pt) {
            char *pC = next, *bracket = strchr(next, '}');
            char *polyChk = strstr(next, "Polyline(");
            char *polyGon = strstr(next, "POLY(");
            s->type = (polyChk && (!polyGon || polyChk < polyGon)) ? 2 : 0;

            while (bracket && (pC = strstr(pC, "PT(")) != NULL && pC < bracket) {
                char* comma = strchr(pC + 3, ',');
                if (comma && comma < bracket && s->ptCount < PDF_ANN_MAX_POINTS) {
                    s->ptsX[s->ptCount] = atof(pC + 3); s->ptsY[s->ptCount] = atof(comma + 1); s->ptCount++;
                }
                pC += 3;
            }
            if (s->ptCount > 0) ann->shape_count++;
        } else if (next == lStr) {
            s->type = 1; s->ptCount = 2;
            if (sscanf(next, "L(%lf,%lf,%lf,%lf)", &s->ptsX[0], &s->ptsY[0], &s->ptsX[1], &s->ptsY[1]) == 4) ann->shape_count++;
        } else if (next == ext) {
            static char refStr[128]; static char tagStr[256]; tagStr[0] = '\0';
            char* pOpen = strchr(next, '(');
            char* q1 = pOpen ? pdf_ann_find_quote(pOpen) : NULL;
            char* q2 = q1 ? pdf_ann_find_quote(q1 + 1) : NULL;
            if (pOpen && q1 && q2) {
                char* comma1 = strchr(pOpen + 1, ',');
                int rLen = (int)(q2 - (q1 + 1)); if (rLen > 127) rLen = 127;
                strncpy(refStr, q1 + 1, rLen); refStr[rLen] = '\0';

                char* comma3 = q2 ? strchr(q2 + 1, ',') : NULL;
                if (comma3) {
                    char* q3 = pdf_ann_find_quote(comma3); char* q4 = q3 ? pdf_ann_find_quote(q3 + 1) : NULL;
                    if (q3 && q4) {
                        int tLen = (int)(q4 - (q3 + 1)); if (tLen > 255) tLen = 255;
                        strncpy(tagStr, q3 + 1, tLen); tagStr[tLen] = '\0';
                    }
                }
                s->type = 3; s->ptsX[0] = atof(pOpen + 1); s->ptsY[0] = comma1 ? atof(comma1 + 1) : 0.0;
                s->ptCount = 1; strcpy(s->text, refStr);
                pdf_ann_unescape_c_string(tagStr, s->tagData, 128);
                ann->shape_count++;
            }
        } else if (next == dTxt) {
            char* pOpen = strchr(next, '('); char* q1 = pOpen ? pdf_ann_find_quote(pOpen) : NULL; char* q2 = q1 ? pdf_ann_find_quote(q1 + 1) : NULL;
            if (pOpen) {
                char* c1 = strchr(pOpen, ','); char* c2 = c1 ? strchr(c1 + 1, ',') : NULL;
                char* c3 = c2 ? strchr(c2 + 1, ',') : NULL; char* c4 = c3 ? strchr(c3 + 1, ',') : NULL;
                if (c4 && (!q1 || c4 < q1)) {
                    s->type = 5; s->ptsX[0] = atof(pOpen + 1); s->ptsY[0] = atof(c1 + 1);
                    s->ptsX[1] = atof(c2 + 1); s->ptsY[1] = atof(c3 + 1); s->ptCount = 2;
                    char* pClose = strrchr(next, ')');
                    if (q1 && q2 && q1 < pClose) {
                        int tLen = (int)(q2 - (q1 + 1)); if (tLen > 127) tLen = 127;
                        static char rawTag[256]; strncpy(rawTag, q1 + 1, tLen); rawTag[tLen] = '\0';
                        pdf_ann_unescape_c_string(rawTag, s->text, 128);
                        char* commaAfter = strchr(q2, ',');
                        if (commaAfter && commaAfter < pClose) {
                            char jChar = 'L'; char* jPtr = commaAfter + 1;
                            while (*jPtr && isspace((unsigned char)*jPtr)) jPtr++; jChar = toupper((unsigned char)*jPtr);
                            if (jChar == 'C') s->useFill = 1; else if (jChar == 'R') s->useFill = 2; else s->useFill = 0;
                            char* comma4 = strchr(commaAfter + 1, ',');
                            if (comma4 && comma4 < pClose) s->fontSize = atoi(comma4 + 1);
                        } else s->useFill = 0;
                    }
                    ann->shape_count++;
                }
            }
        } else if (next == tag) {
            char* pOpen = strchr(next, '(');
            char* q1 = pOpen ? pdf_ann_find_quote(pOpen) : NULL;
            char* q2 = q1 ? pdf_ann_find_quote(q1 + 1) : NULL;

            if (pOpen) {
                char* comma1 = strchr(pOpen, ',');
                if (comma1 && (!q1 || comma1 < q1)) {
                    s->type = 4; s->ptsX[0] = atof(pOpen + 1); s->ptsY[0] = atof(comma1 + 1); s->ptCount = 1;
                    char* comma2 = strchr(comma1 + 1, ',');
                    char* pClose = strchr(comma2 ? comma2 : pOpen, ')');

                    if (q1 && q2 && q1 < pClose) {
                        int tLen = (int)(q2 - (q1 + 1)); if (tLen > 127) tLen = 127;
                        static char rawTag[256]; strncpy(rawTag, q1 + 1, tLen); rawTag[tLen] = '\0';
                        pdf_ann_unescape_c_string(rawTag, s->text, 128);

                        char* commaAfter = strchr(q2, ',');
                        if (commaAfter && commaAfter < pClose) {
                            char jChar = 'L'; char* jPtr = commaAfter + 1;
                            while (*jPtr && isspace((unsigned char)*jPtr)) jPtr++;
                            jChar = toupper((unsigned char)*jPtr);
                            if (jChar == 'C') s->useFill = 1; else if (jChar == 'R') s->useFill = 2; else s->useFill = 0;
                            char* comma4 = strchr(commaAfter + 1, ',');
                            if (comma4 && comma4 < pClose) {
                                s->fontSize = atoi(comma4 + 1);
                                char* comma5 = strchr(comma4 + 1, ',');
                                if (comma5 && comma5 < pClose) s->rot = atof(comma5 + 1);
                            }
                        } else s->useFill = 0;
                    } else if (comma2) {
                        char* comma3 = strchr(comma2 + 1, ',');
                        char* endMarker = comma3 ? comma3 : pClose;
                        if (endMarker) {
                            int tLen = (int)(endMarker - (comma2 + 1)); if (tLen > 127) tLen = 127;
                            static char rawTag[256]; strncpy(rawTag, comma2 + 1, tLen); rawTag[tLen] = '\0';
                            char* start = rawTag; while (*start && isspace((unsigned char)*start)) start++;
                            char* end = start + strlen(start) - 1; while (end > start && isspace((unsigned char)*end)) *end-- = '\0';
                            pdf_ann_unescape_c_string(start, s->text, 128);

                            if (comma3) {
                                char jChar = 'L'; char* jPtr = comma3 + 1;
                                while (*jPtr && isspace((unsigned char)*jPtr)) jPtr++;
                                jChar = toupper((unsigned char)*jPtr);
                                if (jChar == 'C') s->useFill = 1; else if (jChar == 'R') s->useFill = 2; else s->useFill = 0;
                                char* comma4 = strchr(comma3 + 1, ',');
                                if (comma4 && comma4 < pClose) {
                                    s->fontSize = atoi(comma4 + 1);
                                    char* comma5 = strchr(comma4 + 1, ',');
                                    if (comma5 && comma5 < pClose) s->rot = atof(comma5 + 1);
                                }
                            } else s->useFill = 0;
                        }
                    }
                    ann->shape_count++;
                }
            }
        }
        st = strchr(next, ';'); if (!st) st = next + 1;
    }
}

static int pdf_parse_int_after_key(const char* dict, const char* end, const char* key, int def_val) {
    if (!dict || !end || !key) return def_val;
    const char* p = dict;
    size_t klen = strlen(key);
    while (p + klen < end) {
        const char* hit = strstr(p, key);
        if (!hit || hit >= end) break;
        const char* after = hit + klen;
        if (after < end && !pdf_tok_is_delim(*after)) {
            p = after;
            continue;
        }
        while (after < end && pdf_tok_is_ws(*after)) after++;
        if (after < end && (*after == '-' || (*after >= '0' && *after <= '9'))) {
            return atoi(after);
        }
        p = after;
    }
    return def_val;
}

static int pdf_dict_num_array(const char* obj, const char* end, const char* key,
                              double* out, int max) {
    if (!obj || !end || !key || !out || max <= 0) return 0;
    const char* k = strstr(obj, key);
    if (!k || k >= end) return 0;
    const char* p = k + strlen(key);
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    if (p >= end || *p != '[') return 0;
    p++;
    int n = 0;
    while (p < end && n < max) {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',')) p++;
        if (p >= end || *p == ']') break;
        char* endp;
        double v = strtod(p, &endp);
        if (endp == p) break;
        out[n++] = v;
        p = endp;
    }
    return n;
}

static int pdf_dict_has_name(const char* obj_ptr, size_t dict_len, const char* name) {
    size_t n = strlen(name);
    size_t i;
    if (dict_len < n) return 0;
    for (i = 0; i + n <= dict_len; i++) {
        if (memcmp(obj_ptr + i, name, n) == 0) return 1;
    }
    return 0;
}

/* ================= XRef & Object Lookup ================= */

static const char* pdf_get_object_data(PdfDoc* doc, int id) {
    if (!doc) return NULL;
    for (int i = 0; i < doc->xref_count; i++) {
        if (doc->xref[i].id == id) {
            if (doc->xref[i].ptr) return doc->xref[i].ptr;
            size_t offset = doc->xref[i].offset;
            if (!offset || offset >= doc->size) return NULL;
            return doc->data + offset;
        }
    }
    return NULL;
}

static void pdf_load_page_annotations(PdfDoc* doc, int page_idx, PdfVectorAnnotation* ann) {
    if (!doc || !doc->filepath[0] || page_idx < 0 || page_idx >= PDF_MAX_PAGES || !ann) return;

    ann->page_idx = page_idx;
    ann->shape_count = 0;
    ann->dim_count = 0;
    strcpy(ann->unitName, "mm");
    ann->shapes = (PdfAnnShape*)calloc(PDF_ANN_MAX_SHAPES, sizeof(PdfAnnShape));
    if (!ann->shapes) return;

    char annot_path[300];
    snprintf(annot_path, sizeof(annot_path), "%s.ann", doc->filepath);
    FILE* f = fopen(annot_path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (sz > 0 && sz <= 4194304L) {
            char* d = (char*)calloc(1, (size_t)sz + 1);
            if (d) {
                if (fread(d, 1, (size_t)sz, f) == (size_t)sz) {
                    d[sz] = '\0';
                    char marker[32];
                    snprintf(marker, sizeof(marker), "[PAGE %d]", page_idx + 1);
                    char* m = d;
                    while ((m = strstr(m, marker)) != NULL) {
                        char* section = m + strlen(marker);
                        char* nextm = strstr(section, "[PAGE");
                        if (nextm) *nextm = '\0';
                        pdf_ann_parse_block(section, ann);
                        break;
                    }
                }
                free(d);
            }
        }
        fclose(f);
        if (ann->shape_count > 0 || ann->dim_count > 0) return;
    }

    snprintf(annot_path, sizeof(annot_path), "%s.%03d", doc->filepath, page_idx + 1);
    f = fopen(annot_path, "rb");
    if (!f) {
        snprintf(annot_path, sizeof(annot_path), "%s.%d", doc->filepath, page_idx + 1);
        f = fopen(annot_path, "rb");
        if (!f) return;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 60000L) {
        fclose(f);
        return;
    }
    char* d = (char*)calloc(1, (size_t)sz + 1);
    if (!d) {
        fclose(f);
        return;
    }
    if (fread(d, 1, (size_t)sz, f) != (size_t)sz) {
        free(d);
        fclose(f);
        return;
    }
    fclose(f);
    pdf_ann_parse_block(d, ann);
    free(d);
}

static const char* pdf_find_endstream(const char* stream_data, const char* limit) {
    if (!stream_data || !limit || stream_data >= limit) return NULL;
    const char* p = stream_data;
    while (p + 9 <= limit) {
        const char* hit = strstr(p, "endstream");
        if (!hit || hit + 9 > limit) return NULL;
        int prev_ok = (hit > stream_data && (hit[-1] == '\n' || hit[-1] == '\r'));
        char after = (hit + 9 < limit) ? hit[9] : '\0';
        int next_ok = (after == '\0' || pdf_tok_is_delim(after));
        if (prev_ok && next_ok) return hit;
        p = hit + 9;
    }
    return NULL;
}

static long pdf_resolve_stream_length(PdfDoc* doc, const char* dict_start, const char* dict_end) {
    if (!dict_start || !dict_end || dict_start >= dict_end) return -1;
    const char* p = dict_start;
    while (p + 7 < dict_end) {
        const char* hit = strstr(p, "/Length");
        if (!hit || hit >= dict_end) break;
        const char* after = hit + 7;
        if (after < dict_end && !pdf_tok_is_delim(*after)) {
            p = after;
            continue;
        }
        while (after < dict_end && pdf_tok_is_ws(*after)) after++;
        if (after >= dict_end || !isdigit((unsigned char)*after)) {
            p = after;
            continue;
        }
        char* endp;
        long v1 = strtol(after, &endp, 10);
        if (endp == after) { p = after; continue; }
        const char* q = endp;
        while (q < dict_end && pdf_tok_is_ws(*q)) q++;
        if (q < dict_end && isdigit((unsigned char)*q)) {
            long v2 = strtol(q, &endp, 10);
            const char* r = endp;
            while (r < dict_end && pdf_tok_is_ws(*r)) r++;
            if (r < dict_end && *r == 'R' && (r + 1 >= dict_end || pdf_tok_is_delim(r[1])) && doc) {
                (void)v2;
                const char* lobj = pdf_get_object_data(doc, (int)v1);
                if (lobj) {
                    const char* eo = strstr(lobj, "endobj");
                    const char* lp = lobj;
                    while (lp < (eo ? eo : lobj + strlen(lobj))) {
                        while (*lp && !isdigit((unsigned char)*lp) && *lp != '-') lp++;
                        if (!*lp) break;
                        long len_val = strtol(lp, &endp, 10);
                        if (endp > lp) return len_val;
                        lp++;
                    }
                }
                return -1;
            }
        }
        return v1;
    }
    return -1;
}

static const char* pdf_find_stream_keyword(const char* obj_ptr, const char* limit) {
    if (!obj_ptr || !limit || obj_ptr >= limit) return NULL;
    const char* p = obj_ptr;
    while (p + 6 <= limit) {
        const char* hit = strstr(p, "stream");
        if (!hit || hit + 6 > limit) return NULL;
        int left_ok = (hit == obj_ptr) || pdf_tok_is_delim(hit[-1]);
        char after = (hit + 6 < limit) ? hit[6] : '\0';
        int right_ok = (after == '\r' || after == '\n');
        if (left_ok && right_ok) return hit;
        p = hit + 6;
    }
    return NULL;
}

/* ================= Stream Filters & Predictors ================= */

static unsigned char pdf_paeth_predictor(int a, int b, int c) {
    int p = a + b - c;
    int pa = abs(p - a);
    int pb = abs(p - b);
    int pc = abs(p - c);
    if (pa <= pb && pa <= pc) return (unsigned char)a;
    if (pb <= pc) return (unsigned char)b;
    return (unsigned char)c;
}

static unsigned char* pdf_apply_predictor(const unsigned char* src, size_t len,
                                          const PdfDecodeParms* parms, size_t* out_len) {
    *out_len = 0;
    if (!src || len == 0 || !parms) return NULL;
    if (parms->predictor <= 1) {
        unsigned char* copy = (unsigned char*)malloc(len + 1);
        if (!copy) return NULL;
        memcpy(copy, src, len);
        copy[len] = 0;
        *out_len = len;
        return copy;
    }

    int bpp = (parms->colors * parms->bits_per_component + 7) / 8;
    if (bpp < 1) bpp = 1;

    if (parms->predictor == 2) {
        int samples_per_row = parms->columns * parms->colors;
        if (samples_per_row <= 0) samples_per_row = 1;
        size_t row_bytes = (size_t)samples_per_row * ((size_t)parms->bits_per_component / 8);
        if (row_bytes == 0 || parms->bits_per_component != 8) {
            unsigned char* copy = (unsigned char*)malloc(len + 1);
            if (!copy) return NULL;
            memcpy(copy, src, len);
            copy[len] = 0;
            *out_len = len;
            return copy;
        }
        size_t rows = len / row_bytes;
        size_t total = rows * row_bytes;
        unsigned char* dst = (unsigned char*)malloc(total + 1);
        if (!dst) return NULL;
        for (size_t r = 0; r < rows; r++) {
            const unsigned char* srow = src + r * row_bytes;
            unsigned char* drow = dst + r * row_bytes;
            for (size_t i = 0; i < row_bytes; i++) {
                unsigned char prev = (i >= (size_t)bpp) ? drow[i - (size_t)bpp] : 0;
                drow[i] = (unsigned char)((srow[i] + prev) & 0xFF);
            }
        }
        dst[total] = 0;
        *out_len = total;
        return dst;
    }

    if (parms->predictor >= 10 && parms->predictor <= 15) {
        size_t row_bytes = ((size_t)parms->columns * (size_t)parms->colors * (size_t)parms->bits_per_component + 7) / 8;
        if (row_bytes == 0) return NULL;
        size_t stride = row_bytes + 1;
        size_t rows = len / stride;
        if (rows == 0) return NULL;

        size_t total = rows * row_bytes;
        unsigned char* dst = (unsigned char*)malloc(total + 1);
        unsigned char* prev_row = (unsigned char*)calloc(row_bytes ? row_bytes : 1, 1);
        if (!dst || !prev_row) {
            free(dst);
            free(prev_row);
            return NULL;
        }

        for (size_t r = 0; r < rows; r++) {
            const unsigned char* in_row = src + r * stride;
            int ftype = in_row[0];
            if (parms->predictor != 15) {
                ftype = parms->predictor - 10;
            }
            const unsigned char* raw = in_row + 1;
            unsigned char* out_row = dst + r * row_bytes;

            for (size_t i = 0; i < row_bytes; i++) {
                int x = raw[i];
                int a = (i >= (size_t)bpp) ? out_row[i - (size_t)bpp] : 0;
                int b = prev_row[i];
                int c = (i >= (size_t)bpp) ? prev_row[i - (size_t)bpp] : 0;
                unsigned char val = 0;

                switch (ftype) {
                    case 0: val = (unsigned char)x; break;
                    case 1: val = (unsigned char)((x + a) & 0xFF); break;
                    case 2: val = (unsigned char)((x + b) & 0xFF); break;
                    case 3: val = (unsigned char)((x + (a + b) / 2) & 0xFF); break;
                    case 4: val = pdf_paeth_predictor(a, b, c);
                            val = (unsigned char)((x + val) & 0xFF); break;
                    default: val = (unsigned char)x; break;
                }
                out_row[i] = val;
            }
            memcpy(prev_row, out_row, row_bytes);
        }

        free(prev_row);
        dst[total] = 0;
        *out_len = total;
        return dst;
    }

    return NULL;
}

static unsigned char* pdf_apply_single_filter(PdfDoc* doc, const char* dict_start,
                                             const char* dict_end, const char* filter_name,
                                             const unsigned char* in, size_t in_len,
                                             size_t* out_len) {
    if (out_len) *out_len = 0;
    if (!in || in_len == 0 || !filter_name || !filter_name[0]) return NULL;

    if (strcmp(filter_name, "FlateDecode") == 0 || strcmp(filter_name, "Fl") == 0) {
        size_t dec_sz = 0;
        void* dec = tinfl_decompress_mem_to_heap(in, in_len, &dec_sz, TINFL_FLAG_PARSE_ZLIB_HEADER);

        /* Fallback: if zlib header parse fails on a stream starting with 0x78,
           try raw deflate after skipping the 2-byte header (and optional 4-byte Adler32). */
        if (!dec && in_len > 2 && in[0] == 0x78) {
            dec = tinfl_decompress_mem_to_heap(in + 2, in_len - 2, &dec_sz, 0);
            if (!dec && in_len > 6) {
                dec = tinfl_decompress_mem_to_heap(in + 2, in_len - 6, &dec_sz, 0);
            }
        }

        if (!dec) {
            DBG_LOG("pdf_apply_single_filter: FlateDecode failed (in_len=%zu, b0=0x%02X, b1=0x%02X)",
                    in_len, (unsigned)in[0], in_len > 1 ? (unsigned)in[1] : 0U);
            return NULL;
        }

        unsigned char* res = (unsigned char*)malloc(dec_sz + 1);
        if (!res) {
            mz_free(dec);
            return NULL;
        }
        memcpy(res, dec, dec_sz);
        res[dec_sz] = '\0';
        mz_free(dec);

        /* Optional PNG predictor (Predictor >= 10) if DecodeParms specifies it */
        if (dict_start && dict_end && strstr(dict_start, "/Predictor")) {
            const char* pred_k = strstr(dict_start, "/Predictor");
            if (pred_k && pred_k < dict_end) {
                int pred = atoi(pred_k + 10);
                if (pred >= 10) {
                    int cols = 1, colors = 1, bpc = 8;
                    const char* ck = strstr(dict_start, "/Columns");
                    if (ck && ck < dict_end) cols = atoi(ck + 8);
                    const char* nck = strstr(dict_start, "/Colors");
                    if (nck && nck < dict_end) colors = atoi(nck + 7);
                    const char* bpk = strstr(dict_start, "/BitsPerComponent");
                    if (bpk && bpk < dict_end) bpc = atoi(bpk + 18);
                    if (cols < 1) cols = 1;
                    if (colors < 1) colors = 1;
                    if (bpc < 1) bpc = 8;

                    size_t stride = ((size_t)cols * (size_t)colors * (size_t)bpc + 7) / 8;
                    size_t bpp = ((size_t)colors * (size_t)bpc + 7) / 8;
                    if (bpp < 1) bpp = 1;
                    if (stride > 0 && dec_sz > stride) {
                        size_t row_span = stride + 1;
                        size_t rows = dec_sz / row_span;
                        unsigned char* unpred = (unsigned char*)malloc(rows * stride + 1);
                        if (unpred) {
                            size_t u_pos = 0;
                            for (size_t r = 0; r < rows; r++) {
                                const unsigned char* srow = res + r * row_span;
                                unsigned char ftype = srow[0];
                                const unsigned char* data_in = srow + 1;
                                unsigned char* data_out = unpred + u_pos;
                                const unsigned char* prev_out = (r > 0) ? (unpred + (r - 1) * stride) : NULL;
                                for (size_t i = 0; i < stride; i++) {
                                    unsigned char a = (i >= bpp) ? data_out[i - bpp] : 0;
                                    unsigned char b = prev_out ? prev_out[i] : 0;
                                    unsigned char c = (prev_out && i >= bpp) ? prev_out[i - bpp] : 0;
                                    unsigned char x = data_in[i];
                                    if (ftype == 1) x = (unsigned char)(x + a);
                                    else if (ftype == 2) x = (unsigned char)(x + b);
                                    else if (ftype == 3) x = (unsigned char)(x + ((a + b) >> 1));
                                    else if (ftype == 4) {
                                        int p = (int)a + (int)b - (int)c;
                                        int pa = abs(p - (int)a), pb = abs(p - (int)b), pc = abs(p - (int)c);
                                        unsigned char pr = (pa <= pb && pa <= pc) ? a : ((pb <= pc) ? b : c);
                                        x = (unsigned char)(x + pr);
                                    }
                                    data_out[i] = x;
                                }
                                u_pos += stride;
                            }
                            unpred[u_pos] = '\0';
                            free(res);
                            res = unpred;
                            dec_sz = u_pos;
                        }
                    }
                }
            }
        }

        if (out_len) *out_len = dec_sz;
        DBG_LOG("pdf_apply_single_filter: FlateDecode ok -> %zu bytes", dec_sz);
        return res;
    }

    if (strcmp(filter_name, "ASCII85Decode") == 0 || strcmp(filter_name, "A85") == 0) {
        unsigned char* tmp = (unsigned char*)malloc(in_len + 1);
        if (!tmp) return NULL;
        size_t pos = 0;
        uint32_t tuple = 0;
        int count = 0;
        for (size_t i = 0; i < in_len; i++) {
            unsigned char ch = in[i];
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f' || ch == '\v') continue;
            if (ch == '~' && i + 1 < in_len && in[i + 1] == '>') break;
            if (ch == 'z' && count == 0) {
                for (int k = 0; k < 4; k++) tmp[pos++] = 0;
                continue;
            }
            if (ch < '!' || ch > 'u') continue;
            tuple = tuple * 85U + (uint32_t)(ch - '!');
            count++;
            if (count == 5) {
                for (int k = 3; k >= 0; k--) {
                    tmp[pos + (size_t)k] = (unsigned char)(tuple & 0xFFU);
                    tuple >>= 8;
                }
                pos += 4;
                tuple = 0;
                count = 0;
            }
        }
        if (count > 1) {
            for (int k = count; k < 5; k++) tuple = tuple * 85U + 84U;
            for (int k = 3; k >= 0; k--) {
                if (k < count - 1) tmp[pos + (size_t)k] = (unsigned char)(tuple & 0xFFU);
                tuple >>= 8;
            }
            pos += (size_t)(count - 1);
        }
        tmp[pos] = '\0';
        if (out_len) *out_len = pos;
        return tmp;
    }

    if (strcmp(filter_name, "ASCIIHexDecode") == 0 || strcmp(filter_name, "AHx") == 0) {
        unsigned char* tmp = (unsigned char*)malloc(in_len / 2 + 2);
        if (!tmp) return NULL;
        size_t pos = 0;
        int hi = -1;
        for (size_t i = 0; i < in_len; i++) {
            unsigned char ch = in[i];
            if (ch == '>') break;
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f' || ch == '\v') continue;
            int v = -1;
            if (ch >= '0' && ch <= '9') v = ch - '0';
            else if (ch >= 'a' && ch <= 'f') v = 10 + (ch - 'a');
            else if (ch >= 'A' && ch <= 'F') v = 10 + (ch - 'A');
            if (v < 0) continue;
            if (hi < 0) {
                hi = v;
            } else {
                tmp[pos++] = (unsigned char)((hi << 4) | v);
                hi = -1;
            }
        }
        if (hi >= 0) tmp[pos++] = (unsigned char)(hi << 4);
        tmp[pos] = '\0';
        if (out_len) *out_len = pos;
        return tmp;
    }

    /* Pass-through for DCTDecode / JPXDecode / RunLengthDecode / etc. */
    (void)doc;
    unsigned char* copy = (unsigned char*)malloc(in_len + 1);
    if (!copy) return NULL;
    memcpy(copy, in, in_len);
    copy[in_len] = '\0';
    if (out_len) *out_len = in_len;
    return copy;
}

static void pdf_parse_decode_parms(PdfDoc* doc, const char* dict_start, const char* dict_end,
                                   PdfDecodeParms* parms) {
    parms->predictor = 1;
    parms->colors = 1;
    parms->bits_per_component = 8;
    parms->columns = 1;

    if (!dict_start || !dict_end || dict_start >= dict_end) return;

    const char* p = dict_start;
    while (p + 11 < dict_end) {
        const char* hit = strstr(p, "/DecodeParms");
        if (!hit || hit >= dict_end) break;
        const char* after = hit + 12;
        if (after < dict_end && !pdf_tok_is_delim(*after)) {
            p = after;
            continue;
        }
        while (after < dict_end && pdf_tok_is_ws(*after)) after++;
        if (after >= dict_end) break;

        const char* target_start = after;
        const char* target_end = dict_end;
        char* owned = NULL;

        if (*after == '[') {
            const char* q = after + 1;
            while (q < dict_end && *q != ']') {
                while (q < dict_end && (pdf_tok_is_ws(*q) || *q == '/')) {
                    if (*q == '/') {
                        while (q < dict_end && !pdf_tok_is_delim(*q)) q++;
                    } else {
                        q++;
                    }
                }
                if (q >= dict_end || *q == ']') break;
                if (*q == '<' && q + 1 < dict_end && q[1] == '<') {
                    target_start = q;
                    break;
                }
                if (isdigit((unsigned char)*q) && doc) {
                    int oid = atoi(q);
                    const char* o = pdf_get_object_data(doc, oid);
                    if (o) {
                        size_t olen = strlen(o);
                        owned = (char*)malloc(olen + 1);
                        if (owned) {
                            memcpy(owned, o, olen + 1);
                            target_start = owned;
                            target_end = owned + olen;
                        }
                    }
                    break;
                }
                q++;
            }
        } else if (isdigit((unsigned char)*after) && doc) {
            int oid = atoi(after);
            const char* o = pdf_get_object_data(doc, oid);
            if (o) {
                size_t olen = strlen(o);
                owned = (char*)malloc(olen + 1);
                if (owned) {
                    memcpy(owned, o, olen + 1);
                    target_start = owned;
                    target_end = owned + olen;
                }
            }
        }

        parms->predictor = pdf_parse_int_after_key(target_start, target_end, "/Predictor", parms->predictor);
        parms->colors = pdf_parse_int_after_key(target_start, target_end, "/Colors", parms->colors);
        parms->bits_per_component = pdf_parse_int_after_key(target_start, target_end, "/BitsPerComponent", parms->bits_per_component);
        parms->columns = pdf_parse_int_after_key(target_start, target_end, "/Columns", parms->columns);

        free(owned);
        break;
    }

    if (parms->colors < 1 || parms->colors > 16) parms->colors = 1;
    if (parms->bits_per_component != 1 && parms->bits_per_component != 2 &&
        parms->bits_per_component != 4 && parms->bits_per_component != 8 &&
        parms->bits_per_component != 16) {
        parms->bits_per_component = 8;
    }
    if (parms->columns < 1 || parms->columns > 65536) parms->columns = 1;
}

static int pdf_extract_filter_names(const char* dict_start, const char* dict_end,
                                    char names[][32], int max_names) {
    if (!dict_start || !dict_end || dict_start >= dict_end || !names || max_names <= 0) return 0;
    const char* hit = strstr(dict_start, "/Filter");
    if (!hit || hit >= dict_end) return 0;
    const char* p = hit + 7;
    if (p < dict_end && !pdf_tok_is_delim(*p)) return 0;
    while (p < dict_end && pdf_tok_is_ws(*p)) p++;
    if (p >= dict_end) return 0;

    int count = 0;
    if (*p == '/') {
        p++;
        int n = 0;
        while (p < dict_end && !pdf_tok_is_delim(*p) && n < 31) names[0][n++] = *p++;
        names[0][n] = '\0';
        if (n > 0) count = 1;
    } else if (*p == '[') {
        p++;
        while (p < dict_end && *p != ']' && count < max_names) {
            if (*p == '/') {
                p++;
                int n = 0;
                while (p < dict_end && !pdf_tok_is_delim(*p) && n < 31) names[count][n++] = *p++;
                names[count][n] = '\0';
                if (n > 0) count++;
            } else {
                p++;
            }
        }
    }
    return count;
}

static void pdf_ann_ensure_page_loaded(PdfDoc* doc, int page_idx) {
    if (!doc || page_idx < 0 || page_idx >= doc->page_count || page_idx >= PDF_MAX_PAGES) return;
    if (doc->annotations[page_idx].shapes) return;
    pdf_load_page_annotations(doc, page_idx, &doc->annotations[page_idx]);
}
static char* pdf_decode_stream_pipeline(PdfDoc* doc, const char* dict_start, const char* dict_end,
                                        const char* raw, size_t raw_len, size_t* out_len) {
    *out_len = 0;
    if (!raw || raw_len == 0) return NULL;

    char filters[8][32];
    int nfilters = pdf_extract_filter_names(dict_start, dict_end, filters, 8);
    PdfDecodeParms parms;
    pdf_parse_decode_parms(doc, dict_start, dict_end, &parms);

    unsigned char* cur = (unsigned char*)malloc(raw_len + 1);
    if (!cur) return NULL;
    memcpy(cur, raw, raw_len);
    cur[raw_len] = 0;
    size_t cur_len = raw_len;

    for (int i = 0; i < nfilters; i++) {
        size_t next_len = 0;
        unsigned char* next_buf = pdf_apply_single_filter(doc, dict_start, dict_end,
                                                          filters[i], cur, cur_len, &next_len);
        free(cur);
        if (!next_buf) {
            return NULL;
        }
        cur = next_buf;
        cur_len = next_len;

        if (parms.predictor > 1 &&
            (!strcmp(filters[i], "FlateDecode") || !strcmp(filters[i], "Fl") ||
             !strcmp(filters[i], "RunLengthDecode") || !strcmp(filters[i], "RL"))) {
            size_t pred_len = 0;
            unsigned char* unpred = pdf_apply_predictor(cur, cur_len, &parms, &pred_len);
            if (unpred && pred_len > 0) {
                free(cur);
                cur = unpred;
                cur_len = pred_len;
            } else {
                free(unpred);
            }
        }
    }

    if (nfilters == 0 && parms.predictor > 1) {
        size_t pred_len = 0;
        unsigned char* unpred = pdf_apply_predictor(cur, cur_len, &parms, &pred_len);
        if (unpred && pred_len > 0) {
            free(cur);
            cur = unpred;
            cur_len = pred_len;
        } else {
            free(unpred);
        }
    }

    *out_len = cur_len;
    return (char*)cur;
}

static void pdf_extract_stream_doc(PdfDoc* doc, const char* obj_ptr,
                                   char** out_stream, size_t* out_len) {
    *out_stream = NULL;
    *out_len = 0;
    if (!obj_ptr) {
        DBG_LOG("pdf_extract_stream_doc: obj_ptr is NULL");
        return;
    }
    const char* obj_end = strstr(obj_ptr, "endobj");
    if (!obj_end) obj_end = (doc && doc->data && obj_ptr >= doc->data && obj_ptr < doc->data + doc->size)
                                ? (doc->data + doc->size)
                                : (obj_ptr + strlen(obj_ptr));

    const char* stream_kw = pdf_find_stream_keyword(obj_ptr, obj_end);
    if (!stream_kw) {
        DBG_LOG("pdf_extract_stream_doc: 'stream' keyword not found");
        return;
    }
    size_t dict_len = (size_t)(stream_kw - obj_ptr);

    const char* sdata = stream_kw + 6;
    if (sdata < obj_end && *sdata == '\r') sdata++;
    if (sdata < obj_end && *sdata == '\n') sdata++;
    if (sdata >= obj_end) {
        DBG_LOG("pdf_extract_stream_doc: no stream payload after header");
        return;
    }

    const char* end_stream = NULL;
    long decl_len = pdf_resolve_stream_length(doc, obj_ptr, stream_kw);
    if (decl_len > 0 && (size_t)decl_len <= (size_t)(obj_end - sdata)) {
        const char* cand = sdata + (size_t)decl_len;
        const char* check = cand;
        while (check < obj_end && (*check == '\r' || *check == '\n' || *check == ' ')) check++;
        if (check + 9 <= obj_end && memcmp(check, "endstream", 9) == 0) {
            end_stream = cand;
        }
    }
    if (!end_stream) end_stream = pdf_find_endstream(sdata, obj_end);
    if (!end_stream || end_stream <= sdata) {
        DBG_LOG("pdf_extract_stream_doc: 'endstream' not found (decl_len=%ld)", decl_len);
        return;
    }

    size_t raw_len = (size_t)(end_stream - sdata);
    *out_stream = pdf_decode_stream_pipeline(doc, obj_ptr, obj_ptr + dict_len,
                                           sdata, raw_len, out_len);
    DBG_LOG("pdf_extract_stream_doc: raw_len=%zu -> decoded_len=%zu (out_stream=%p)",
            raw_len, *out_len, (void*)*out_stream);
}

static void pdf_extract_stream(const char* obj_ptr, char** out_stream, size_t* out_len) {
    pdf_extract_stream_doc(NULL, obj_ptr, out_stream, out_len);
}

/* ================= Trailer, XRef, Pages & Resource Parsing ================= */

static size_t pdf_find_trailer(const char* data, size_t size) {
    if (!data || size < 7) return 0;
    const char* p = data + size - 7;
    const char* limit = data + 10;
    while (p > limit) {
        if (memcmp(p, "trailer", 7) == 0) return (size_t)(p - data);
        p--;
    }
    return 0;
}

static size_t pdf_find_startxref(const char* data, size_t size) {
    if (!data || size < 9) return 0;
    const char* p = data + size - 9;
    while (p >= data) {
        if (memcmp(p, "startxref", 9) == 0) return (size_t)(p - data);
        p--;
    }
    return 0;
}

static void pdf_xref_set(PdfDoc* doc, int id, int gen, size_t offset,
                         const char* ptr, int overwrite) {
    if (!doc || id <= 0) return;
    for (int i = 0; i < doc->xref_count; i++) {
        if (doc->xref[i].id == id) {
            if (!overwrite) return;
            doc->xref[i].gen = gen;
            doc->xref[i].offset = offset;
            doc->xref[i].ptr = ptr;
            return;
        }
    }
    if (doc->xref_count < PDF_MAX_OBJS) {
        doc->xref[doc->xref_count].id = id;
        doc->xref[doc->xref_count].gen = gen;
        doc->xref[doc->xref_count].offset = offset;
        doc->xref[doc->xref_count].ptr = ptr;
        doc->xref_count++;
    }
}

static const char* pdf_objstm_object(PdfDoc* doc, int slot, int index) {
    if (!doc || slot < 0 || slot >= doc->objstm_count) return NULL;
    if (index < 0 || index >= doc->objstm_n[slot]) return NULL;
    return doc->objstm_buf[slot] + doc->objstm_off[slot][index];
}

static int pdf_load_objstm(PdfDoc* doc, int objstm_id) {
    if (!doc) {
        DBG_LOG("pdf_load_objstm: doc is NULL");
        return -1;
    }
    for (int i = 0; i < doc->objstm_count; i++) {
        if (doc->objstm_id[i] == objstm_id) return i;
    }
    if (doc->objstm_count >= 8) {
        DBG_LOG("pdf_load_objstm: objstm_count cap (8) reached for objstm %d", objstm_id);
        return -1;
    }
    const char* obj = pdf_get_object_data(doc, objstm_id);
    if (!obj || !strstr(obj, "/ObjStm")) {
        DBG_LOG("pdf_load_objstm: objstm %d not found or missing /ObjStm", objstm_id);
        return -1;
    }
    const char* n_k = strstr(obj, "/N");
    const char* f_k = strstr(obj, "/First");
    if (!n_k || !f_k) {
        DBG_LOG("pdf_load_objstm: objstm %d missing /N or /First", objstm_id);
        return -1;
    }
    int n = atoi(n_k + 2);
    int first = atoi(f_k + 6);
    if (n <= 0 || first < 0 || n > 4096) {
        DBG_LOG("pdf_load_objstm: invalid N=%d or First=%d in objstm %d", n, first, objstm_id);
        return -1;
    }
    char* buf = NULL;
    size_t len = 0;
    pdf_extract_stream_doc(doc, obj, &buf, &len);
    if (!buf || len == 0 || (size_t)first > len) {
        DBG_LOG("pdf_load_objstm: failed extracting stream for objstm %d (len=%zu, first=%d)",
                objstm_id, len, first);
        free(buf);
        return -1;
    }
    buf[len] = '\0';

    int slot = doc->objstm_count;
    int stored = 0;
    int count = n < 256 ? n : 256;
    if (n > 256) {
        DBG_LOG("pdf_load_objstm: objstm %d has N=%d > 256, truncating header scan to 256",
                objstm_id, n);
    }
    const char* hp = buf;
    const char* hend = buf + first;
    for (int k = 0; k < count && hp < hend; k++) {
        char* endp;
        long objnum = strtol(hp, &endp, 10);
        if (endp == hp) break;
        hp = endp;
        long relofs = strtol(hp, &endp, 10);
        if (endp == hp) break;
        hp = endp;
        (void)objnum;
        size_t start = (size_t)first + (size_t)relofs;
        if (start >= len) continue;
        doc->objstm_off[slot][stored] = (int)start;
        stored++;
    }
    for (int k = 0; k < stored; k++) {
        size_t start = (size_t)doc->objstm_off[slot][k];
        size_t end = (k + 1 < stored) ? (size_t)doc->objstm_off[slot][k + 1] : len;
        if (end > start && end <= len && pdf_tok_is_ws(buf[end - 1])) {
            buf[end - 1] = '\0';
        }
    }
    if (stored == 0) {
        DBG_LOG("pdf_load_objstm: 0 objects parsed in objstm %d", objstm_id);
        free(buf);
        return -1;
    }
    doc->objstm_buf[slot] = buf;
    doc->objstm_id[slot] = objstm_id;
    doc->objstm_n[slot] = stored;
    doc->objstm_count++;
    DBG_LOG("pdf_load_objstm: loaded objstm %d into slot %d (%d/%d objects)",
            objstm_id, slot, stored, n);
    return slot;
}

static void pdf_parse_xref_stream(PdfDoc* doc, size_t offset) {
    if (!doc || !doc->data || offset == 0 || offset >= doc->size) {
        DBG_LOG("pdf_parse_xref_stream: invalid offset=%zu (doc->size=%zu)",
                offset, doc ? doc->size : 0);
        return;
    }
    size_t pos = offset;
    for (int hop = 0; hop < 8 && pos > 0 && pos < doc->size; hop++) {
        const char* obj = doc->data + pos;
        const char* dict = strchr(obj, '<');
        if (!dict || !strstr(obj, "obj")) {
            DBG_LOG("pdf_parse_xref_stream: no valid object at offset=%zu (hop=%d)", pos, hop);
            break;
        }
        const char* stream_kw = pdf_find_stream_keyword(obj, doc->data + doc->size);
        const char* dict_end = stream_kw ? stream_kw
                                         : (strstr(obj, "endobj") ? strstr(obj, "endobj")
                                                                  : obj + strlen(obj));
        if (pdf_dict_has_name(dict, (size_t)(dict_end - dict), "/Encrypt")) doc->encrypted = 1;
        const char* rt = strstr(dict, "/Root");
        if (rt && rt < dict_end && doc->root_obj_id <= 0) {
            const char* r = rt + 5;
            while (r < dict_end && !isdigit((unsigned char)*r)) r++;
            if (r < dict_end && isdigit((unsigned char)*r)) doc->root_obj_id = atoi(r);
        }
        const char* it = strstr(dict, "/Info");
        if (it && it < dict_end && doc->info_obj_id <= 0) {
            const char* r = it + 5;
            while (r < dict_end && !isdigit((unsigned char)*r)) r++;
            if (r < dict_end && isdigit((unsigned char)*r)) doc->info_obj_id = atoi(r);
        }
        const char* w_k = strstr(dict, "/W");
        if (!w_k || w_k >= dict_end) {
            DBG_LOG("pdf_parse_xref_stream: missing /W at offset=%zu", pos);
            break;
        }
        const char* br = strchr(w_k, '[');
        if (!br || br >= dict_end) {
            DBG_LOG("pdf_parse_xref_stream: missing '[' for /W at offset=%zu", pos);
            break;
        }
        int w[3] = { 0, 0, 0 };
        if (sscanf(br + 1, "%d %d %d", &w[0], &w[1], &w[2]) != 3) {
            DBG_LOG("pdf_parse_xref_stream: failed parsing /W array at offset=%zu", pos);
            break;
        }
        if (w[1] <= 0 || w[1] > 8 || w[0] > 8 || w[2] > 8) {
            DBG_LOG("pdf_parse_xref_stream: unsupported /W widths [%d %d %d] at offset=%zu",
                    w[0], w[1], w[2], pos);
            break;
        }

        int index[64];
        int npairs = 0;
        const char* i_k = strstr(dict, "/Index");
        if (i_k && i_k < dict_end) {
            const char* ib = strchr(i_k, '[');
            if (ib && ib < dict_end) {
                const char* q = ib + 1;
                while (npairs < 64 && q < dict_end && *q && *q != ']') {
                    char* endp;
                    long v = strtol(q, &endp, 10);
                    if (endp == q) break;
                    index[npairs++] = (int)v;
                    q = endp;
                }
            }
        }

        long prev = 0;
        const char* p_k = strstr(dict, "/Prev");
        if (p_k && p_k < dict_end) {
            const char* r = p_k + 5;
            while (r < dict_end && !isdigit((unsigned char)*r) && *r != '-') r++;
            if (r < dict_end) prev = atol(r);
        }

        char* data = NULL;
        size_t dlen = 0;
        pdf_extract_stream_doc(doc, obj, &data, &dlen);
        if (!data || dlen == 0) {
            DBG_LOG("pdf_parse_xref_stream: failed extracting xref stream at offset=%zu", pos);
            free(data);
            break;
        }
        size_t rowlen = (size_t)(w[0] + w[1] + w[2]);
        if (rowlen == 0) {
            DBG_LOG("pdf_parse_xref_stream: rowlen is 0 at offset=%zu", pos);
            free(data);
            break;
        }
        size_t rows = dlen / rowlen;

        if (npairs < 2) {
            int size_val = pdf_parse_int_after_key(dict, dict_end, "/Size", 0);
            int total_entries = size_val > 0 ? size_val : (int)rows;
            if (total_entries < 0) total_entries = 0;
            index[0] = 0;
            index[1] = total_entries;
            npairs = 2;
        }

        struct { int obj_id; int stm_id; int idx; } pend[1024];
        int npend = 0;
        size_t entry_no = 0;
        int sec = 0;
        for (size_t r = 0; r < rows; r++) {
            while (sec + 1 < npairs && entry_no >= (size_t)index[sec] + (size_t)index[sec + 1]) sec += 2;
            if (sec + 1 >= npairs) break;
            int obj_id = index[sec] + (int)(entry_no - (size_t)index[sec]);
            entry_no++;

            const unsigned char* row = (const unsigned char*)data + r * rowlen;
            unsigned long long f[3] = { 0, 0, 0 };
            int c = 0;
            for (int wi = 0; wi < 3; wi++) {
                for (int b = 0; b < w[wi]; b++) f[wi] = (f[wi] << 8) | row[c++];
            }
            int type = w[0] ? (int)f[0] : 1;
            if (type == 1) {
                size_t off = (size_t)f[1];
                if (off > 0 && off < doc->size) {
                    pdf_xref_set(doc, obj_id, 0, off, NULL, 0);
                }
            } else if (type == 2) {
                if (npend < 1024) {
                    pend[npend].obj_id = obj_id;
                    pend[npend].stm_id = (int)f[1];
                    pend[npend].idx = (int)f[2];
                    npend++;
                } else {
                    DBG_LOG("pdf_parse_xref_stream: pending ObjStm cap (1024) hit at obj %d", obj_id);
                }
            }
        }
        free(data);

        for (int k = 0; k < npend; k++) {
            int slot = pdf_load_objstm(doc, pend[k].stm_id);
            if (slot < 0) continue;
            const char* text = pdf_objstm_object(doc, slot, pend[k].idx);
            if (text) pdf_xref_set(doc, pend[k].obj_id, 0, 0, text, 0);
        }
        DBG_LOG("pdf_parse_xref_stream: offset=%zu rows=%zu npend=%d xref_count=%d root=%d",
                pos, rows, npend, doc->xref_count, doc->root_obj_id);
        pos = (prev > 0) ? (size_t)prev : 0;
    }
}

static void pdf_rebuild_xref(PdfDoc* doc) {
    if (!doc || !doc->data || doc->size < 8) return;
    const char* p = doc->data;
    const char* end = doc->data + doc->size;
    while (p + 4 < end) {
        if (*p >= '0' && *p <= '9') {
            char* endp;
            long id = strtol(p, &endp, 10);
            if (endp > p && endp < end &&
                (*endp == ' ' || *endp == '\t' || *endp == '\r' || *endp == '\n')) {
                const char* q = endp;
                long gen = strtol(q, &endp, 10);
                if (endp > q) {
                    q = endp;
                    while (q < end && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++;
                    if (q + 3 <= end && memcmp(q, "obj", 3) == 0 &&
                        (q + 3 == end || q[3] == '\r' || q[3] == '\n' || q[3] == ' ')) {
                        if (id > 0 && gen >= 0) {
                            pdf_xref_set(doc, (int)id, (int)gen, (size_t)(p - doc->data), NULL, 1);
                        }
                    }
                }
            }
            while (p < end && *p >= '0' && *p <= '9') p++;
        } else {
            p++;
        }
    }
}

static void pdf_parse_xref(PdfDoc* doc) {
    if (!doc || !doc->data || doc->size == 0) {
        DBG_LOG("pdf_parse_xref: empty or NULL doc data");
        return;
    }
    size_t trailer_pos = pdf_find_trailer(doc->data, doc->size);
    if (trailer_pos && strstr(doc->data + trailer_pos, "/Encrypt")) doc->encrypted = 1;
    if (trailer_pos && doc->info_obj_id <= 0) {
        const char* ip = strstr(doc->data + trailer_pos, "/Info");
        if (ip) {
            ip += 5;
            while (*ip && !isdigit((unsigned char)*ip)) ip++;
            if (isdigit((unsigned char)*ip)) doc->info_obj_id = atoi(ip);
        }
    }

    size_t sx_pos = pdf_find_startxref(doc->data, doc->size);
    if (!sx_pos) {
        DBG_LOG("pdf_parse_xref: startxref not found");
        return;
    }
    const char* num_p = doc->data + sx_pos + 9;
    while (*num_p && !isdigit((unsigned char)*num_p)) num_p++;
    if (!isdigit((unsigned char)*num_p)) {
        DBG_LOG("pdf_parse_xref: no offset after startxref");
        return;
    }
    size_t xref_offset = (size_t)atol(num_p);
    if (xref_offset == 0 || xref_offset >= doc->size) {
        DBG_LOG("pdf_parse_xref: invalid xref_offset=%zu (size=%zu)", xref_offset, doc->size);
        return;
    }

    const char* xref_ptr = doc->data + xref_offset;
    if (strncmp(xref_ptr, "xref", 4) == 0) {
        xref_ptr += 4;
        while (*xref_ptr && *xref_ptr != 't') {
            while (*xref_ptr && (*xref_ptr == '\r' || *xref_ptr == '\n' || *xref_ptr == ' ')) xref_ptr++;
            if (!isdigit((unsigned char)*xref_ptr)) break;
            int start_obj = atoi(xref_ptr);
            while (*xref_ptr && isdigit((unsigned char)*xref_ptr)) xref_ptr++;
            while (*xref_ptr && (*xref_ptr == '\r' || *xref_ptr == '\n' || *xref_ptr == ' ')) xref_ptr++;
            int count = atoi(xref_ptr);
            while (*xref_ptr && isdigit((unsigned char)*xref_ptr)) xref_ptr++;

            for (int i = 0; i < count; i++) {
                while (*xref_ptr && (*xref_ptr == '\r' || *xref_ptr == '\n' || *xref_ptr == ' ')) xref_ptr++;
                if (!isdigit((unsigned char)*xref_ptr)) break;
                size_t offset = (size_t)atol(xref_ptr);
                while (*xref_ptr && isdigit((unsigned char)*xref_ptr)) xref_ptr++;
                while (*xref_ptr && (*xref_ptr == '\r' || *xref_ptr == '\n' || *xref_ptr == ' ')) xref_ptr++;
                int gen = atoi(xref_ptr);
                while (*xref_ptr && isdigit((unsigned char)*xref_ptr)) xref_ptr++;
                while (*xref_ptr && *xref_ptr != '\n' && *xref_ptr != '\r') xref_ptr++;

                pdf_xref_set(doc, start_obj + i, gen, offset, NULL, 1);
            }
        }
        DBG_LOG("pdf_parse_xref: table parsed at offset=%zu, xref_count=%d, encrypted=%d",
                xref_offset, doc->xref_count, doc->encrypted);
    } else {
        DBG_LOG("pdf_parse_xref: non-table xref at offset=%zu, trying xref stream", xref_offset);
        pdf_parse_xref_stream(doc, xref_offset);
    }
}

static void pdf_parse_pages_tree_impl(PdfDoc* doc, const char* obj_ptr, int depth) {
    if (!doc || !obj_ptr || depth > 16) {
        DBG_LOG("pdf_parse_pages_tree_impl: bail (obj_ptr=%p, depth=%d)", (const void*)obj_ptr, depth);
        return;
    }

    const char* kids = strstr(obj_ptr, "/Kids");
    if (!kids) {
        DBG_LOG("pdf_parse_pages_tree_impl: no /Kids at depth=%d", depth);
        return;
    }
    kids = strchr(kids, '[');
    if (!kids) {
        DBG_LOG("pdf_parse_pages_tree_impl: no '[' after /Kids at depth=%d", depth);
        return;
    }
    kids++;
    while (*kids && *kids != ']') {
        while (*kids && !isdigit((unsigned char)*kids) && *kids != ']') kids++;
        if (*kids == ']') break;
        int child_id = atoi(kids);
        while (*kids && isdigit((unsigned char)*kids)) kids++;
        const char* after_id = kids;
        while (*after_id && pdf_tok_is_ws(*after_id)) after_id++;
        if (isdigit((unsigned char)*after_id)) {
            while (*after_id && isdigit((unsigned char)*after_id)) after_id++;
            const char* after_gen = after_id;
            while (*after_gen && pdf_tok_is_ws(*after_gen)) after_gen++;
            if (*after_gen == 'R' && (!after_gen[1] || pdf_tok_is_delim(after_gen[1]))) {
                kids = after_gen + 1;
            }
        }

        if (child_id <= 0) {
            DBG_LOG("pdf_parse_pages_tree_impl: skipping non-positive child_id=%d", child_id);
            continue;
        }
        const char* child_obj = pdf_get_object_data(doc, child_id);
        if (!child_obj) {
            DBG_LOG("pdf_parse_pages_tree_impl: child_id=%d not found in xref", child_id);
            continue;
        }
        if (pdf_has_type_token(child_obj, "Page")) {
            if (doc->page_count < PDF_MAX_PAGES) {
                doc->page_obj_ids[doc->page_count++] = child_id;
                DBG_LOG("pdf_parse_pages_tree_impl: added page_id=%d (total=%d)", child_id, doc->page_count);
            } else {
                DBG_LOG("pdf_parse_pages_tree_impl: PDF_MAX_PAGES (%d) reached", PDF_MAX_PAGES);
            }
        } else if (pdf_has_type_token(child_obj, "Pages")) {
            pdf_parse_pages_tree_impl(doc, child_obj, depth + 1);
        } else {
            DBG_LOG("pdf_parse_pages_tree_impl: child_id=%d has unknown /Type", child_id);
        }
    }
}

static void pdf_parse_pages_tree(PdfDoc* doc, const char* obj_ptr) {
    pdf_parse_pages_tree_impl(doc, obj_ptr, 0);
}

static const char* pdf_page_resources_obj(PdfDoc* doc, int page_id) {
    if (!doc || page_id <= 0) return NULL;
    int id = page_id;
    for (int depth = 0; depth < 16 && id > 0; depth++) {
        const char* obj = pdf_get_object_data(doc, id);
        if (!obj) return NULL;
        const char* limit = (doc->data && obj >= doc->data && obj < doc->data + doc->size)
                                ? (doc->data + doc->size)
                                : (obj + strlen(obj));
        const char* endobj = strstr(obj, "endobj");
        if (endobj && endobj < limit) limit = endobj;

        const char* p = obj;
        while (p + 10 < limit) {
            const char* res = strstr(p, "/Resources");
            if (!res || res >= limit) break;
            const char* after = res + 10;
            if (after < limit && !pdf_tok_is_delim(*after)) {
                p = after;
                continue;
            }
            const char* r = after;
            while (r < limit && pdf_tok_is_ws(*r)) r++;
            if (r < limit && *r == '<') {
                return res;
            }
            if (r < limit && isdigit((unsigned char)*r)) {
                int rid = atoi(r);
                const char* robj = pdf_get_object_data(doc, rid);
                if (robj) return robj;
            }
            p = after;
        }

        const char* par = strstr(obj, "/Parent");
        if (!par || par >= limit) return NULL;
        const char* pr = par + 7;
        while (pr < limit && !isdigit((unsigned char)*pr)) pr++;
        if (pr >= limit || !isdigit((unsigned char)*pr)) return NULL;
        id = atoi(pr);
    }
    return NULL;
}

static int pdf_page_rotate(const char* page_obj) {
    if (!page_obj) return 0;
    const char* rot = strstr(page_obj, "/Rotate");
    if (!rot) return 0;
    int r = atoi(rot + 7) % 360;
    if (r < 0) r += 360;
    if (r != 90 && r != 180 && r != 270) return 0;
    return r;
}

static void pdf_page_base_ctm(const char* page_obj, double p_w, double p_h, double* b) {
    if (!b) return;
    b[0] = 1; b[1] = 0; b[2] = 0; b[3] = 1; b[4] = 0; b[5] = 0;
    int r = pdf_page_rotate(page_obj);
    if (r == 90) {
        b[0] = 0;  b[1] = -1; b[2] = 1;  b[3] = 0;  b[4] = 0;   b[5] = p_w;
    } else if (r == 180) {
        b[0] = -1; b[1] = 0;  b[2] = 0;  b[3] = -1; b[4] = p_w; b[5] = p_h;
    } else if (r == 270) {
        b[0] = 0;  b[1] = 1;  b[2] = -1; b[3] = 0;  b[4] = p_h; b[5] = 0;
    }
}

static int pdf_find_res(const PdfResEntry* entries, int count, const char* name) {
    int i;
    if (!entries || !name) return 0;
    for (i = 0; i < count; i++) {
        if (strcmp(entries[i].name, name) == 0) return entries[i].obj_id;
    }
    return 0;
}

static int pdf_get_content_ids(const char* page_obj, int* ids, int max) {
    if (!page_obj || !ids || max <= 0) {
        DBG_LOG("pdf_get_content_ids: bad args (page_obj=%p, ids=%p, max=%d)",
                (const void*)page_obj, (void*)ids, max);
        return 0;
    }
    const char* contents = strstr(page_obj, "/Contents");
    if (!contents) {
        DBG_LOG("pdf_get_content_ids: no /Contents in page_obj");
        return 0;
    }
    contents += 9;
    while (*contents && pdf_tok_is_ws(*contents)) contents++;
    int n = 0;
    if (*contents == '[') {
        contents++;
        while (*contents && *contents != ']' && n < max) {
            while (*contents && !isdigit((unsigned char)*contents) && *contents != ']') contents++;
            if (*contents == ']') break;
            int id = atoi(contents);
            while (*contents && isdigit((unsigned char)*contents)) contents++;
            const char* g = contents;
            while (*g && pdf_tok_is_ws(*g)) g++;
            if (isdigit((unsigned char)*g)) {
                while (*g && isdigit((unsigned char)*g)) g++;
                while (*g && pdf_tok_is_ws(*g)) g++;
                if (*g == 'R') contents = g + 1;
            }
            if (id > 0) ids[n++] = id;
        }
    } else {
        int id = atoi(contents);
        if (id > 0) ids[n++] = id;
    }
    DBG_LOG("pdf_get_content_ids: found %d content stream id(s) (first=%d)", n, n > 0 ? ids[0] : -1);
    return n;
}

static void pdf_parse_res_map(PdfDoc* doc, const char* page_obj, const char* key,
                              PdfResEntry* entries, int* count, int max) {
    if (count) *count = 0;
    if (!page_obj || !entries || !count || max <= 0) return;

    const char* limit = (doc && doc->data && page_obj >= doc->data && page_obj < doc->data + doc->size)
                            ? (doc->data + doc->size)
                            : (page_obj + strlen(page_obj));
    const char* endobj = strstr(page_obj, "endobj");
    if (endobj && endobj < limit) limit = endobj;

    const char* search_start = page_obj;
    const char* search_end = limit;
    char* owned = NULL;

    if (key && key[0]) {
        const char* p = page_obj;
        size_t klen = strlen(key);
        const char* hit = NULL;
        while (p + klen < limit) {
            const char* found = strstr(p, key);
            if (!found || found >= limit) break;
            const char* after = found + klen;
            if (after < limit && !pdf_tok_is_delim(*after)) {
                p = after;
                continue;
            }
            hit = found;
            break;
        }
        if (!hit) return;

        const char* v = hit + klen;
        while (v < limit && pdf_tok_is_ws(*v)) v++;
        if (v < limit && isdigit((unsigned char)*v) && doc) {
            int oid = atoi(v);
            const char* robj = pdf_get_object_data(doc, oid);
            if (robj) {
                size_t rlen = strlen(robj);
                owned = (char*)malloc(rlen + 1);
                if (owned) {
                    memcpy(owned, robj, rlen + 1);
                    search_start = owned;
                    search_end = owned + rlen;
                    const char* reo = strstr(owned, "endobj");
                    if (reo) search_end = reo;
                }
            }
        } else {
            search_start = v;
        }
    }

    const char* brace = search_start;
    while (brace + 1 < search_end) {
        if (brace[0] == '<' && brace[1] == '<') break;
        brace++;
    }
    if (brace + 1 >= search_end || brace[0] != '<' || brace[1] != '<') {
        free(owned);
        return;
    }
    brace += 2;

    int dict_depth = 1;
    const char* end = search_end;
    const char* scan = brace;
    while (scan + 1 < search_end) {
        if (scan[0] == '<' && scan[1] == '<') {
            dict_depth++;
            scan += 2;
        } else if (scan[0] == '>' && scan[1] == '>') {
            dict_depth--;
            if (dict_depth == 0) {
                end = scan;
                break;
            }
            scan += 2;
        } else {
            scan++;
        }
    }

    char last_name[32] = "";
    const char* p = brace;
    while (p < end && *count < max) {
        if (*p == '/') {
            p++;
            int len = 0;
            while (p < end && !pdf_tok_is_delim(*p) && len < 31) last_name[len++] = *p++;
            last_name[len] = '\0';
        } else if (isdigit((unsigned char)*p)) {
            int id = atoi(p);
            while (p < end && isdigit((unsigned char)*p)) p++;
            const char* g = p;
            while (g < end && pdf_tok_is_ws(*g)) g++;
            if (g < end && isdigit((unsigned char)*g)) {
                while (g < end && isdigit((unsigned char)*g)) g++;
                while (g < end && pdf_tok_is_ws(*g)) g++;
                if (g < end && *g == 'R' && (g + 1 >= end || pdf_tok_is_delim(g[1]))) {
                    if (last_name[0] && id > 0) {
                        strncpy(entries[*count].name, last_name, sizeof(entries[*count].name) - 1);
                        entries[*count].name[sizeof(entries[*count].name) - 1] = '\0';
                        entries[*count].obj_id = id;
                        DBG_LOG("pdf_parse_res_map: key='%s' name='%s' -> obj %d",
                                key ? key : "", entries[*count].name, id);
                        (*count)++;
                    }
                    p = g + 1;
                    continue;
                }
            }
        } else {
            p++;
        }
    }

    free(owned);
}

static int pdf_parse_touni(PdfDoc* doc, int font_obj_id, PdfToUniEntry* entries, int max) {
    if (!doc || font_obj_id <= 0 || !entries || max <= 0) return 0;
    const char* obj = pdf_get_object_data(doc, font_obj_id);
    if (!obj) return 0;
    const char* tu = strstr(obj, "/ToUnicode");
    if (!tu) return 0;
    tu += 10;
    while (*tu && !isdigit((unsigned char)*tu)) tu++;
    if (!isdigit((unsigned char)*tu)) return 0;
    int tu_id = atoi(tu);
    if (tu_id <= 0) return 0;
    const char* tu_obj = pdf_get_object_data(doc, tu_id);
    if (!tu_obj) return 0;
    char* data = NULL;
    size_t len = 0;
    pdf_extract_stream_doc(doc, tu_obj, &data, &len);
    if (!data) return 0;

    int count = 0;
    const char* dend = data + len;
    const char* p = data;

    while (count < max && (p = strstr(p, "beginbfchar")) != NULL) {
        p += 11;
        const char* end = strstr(p, "endbfchar");
        if (!end || end > dend) end = dend;
        while (p < end && count < max) {
            const char* lt1 = strchr(p, '<');
            if (!lt1 || lt1 >= end) break;
            const char* gt1 = strchr(lt1, '>');
            if (!gt1 || gt1 >= end) break;
            const char* lt2 = strchr(gt1 + 1, '<');
            if (!lt2 || lt2 >= end) break;
            const char* gt2 = strchr(lt2, '>');
            if (!gt2) break;
            unsigned short code = 0;
            if (pdf_hex_to_units(lt1 + 1, gt1, &code, 1) == 1) {
                unsigned short units[PDF_TOUNI_UNITS];
                int nu = pdf_hex_to_units(lt2 + 1, gt2, units, PDF_TOUNI_UNITS);
                if (nu > 0) {
                    entries[count].lo = code;
                    entries[count].hi = code;
                    memcpy(entries[count].uni, units, sizeof(units));
                    entries[count].n_units = nu;
                    count++;
                }
            }
            p = gt2 + 1;
        }
        p = (end + 9 <= dend) ? end + 9 : dend;
    }

    p = data;
    while (count < max && (p = strstr(p, "beginbfrange")) != NULL) {
        p += 12;
        const char* end = strstr(p, "endbfrange");
        if (!end || end > dend) end = dend;
        while (p < end && count < max) {
            const char* lt1 = strchr(p, '<');
            if (!lt1 || lt1 >= end) break;
            const char* gt1 = strchr(lt1, '>');
            if (!gt1 || gt1 >= end) break;
            const char* lt2 = strchr(gt1 + 1, '<');
            if (!lt2 || lt2 >= end) break;
            const char* gt2 = strchr(lt2, '>');
            if (!gt2 || gt2 >= end) break;
            unsigned short lo = 0, hi = 0;
            if (pdf_hex_to_units(lt1 + 1, gt1, &lo, 1) != 1 ||
                pdf_hex_to_units(lt2 + 1, gt2, &hi, 1) != 1 || hi < lo) {
                p = gt2 + 1;
                continue;
            }
            const char* q = gt2 + 1;
            while (q < end && isspace((unsigned char)*q)) q++;
            if (q < end && *q == '[') {
                const char* rb = memchr(q, ']', (size_t)(end - q));
                if (!rb) rb = end;
                const char* h = q + 1;
                int k = 0;
                while (count < max && lo + k <= hi) {
                    const char* lt3 = strchr(h, '<');
                    if (!lt3 || lt3 >= rb) break;
                    const char* gt3 = strchr(lt3, '>');
                    if (!gt3) break;
                    unsigned short units[PDF_TOUNI_UNITS];
                    int nu = pdf_hex_to_units(lt3 + 1, gt3, units, PDF_TOUNI_UNITS);
                    if (nu > 0 && lo + k <= 0xFFFF) {
                        entries[count].lo = lo + k;
                        entries[count].hi = lo + k;
                        memcpy(entries[count].uni, units, sizeof(units));
                        entries[count].n_units = nu;
                        count++;
                    }
                    h = gt3 + 1;
                    k++;
                }
                p = (rb + 1 <= dend) ? rb + 1 : dend;
            } else {
                const char* lt3 = strchr(q, '<');
                if (!lt3 || lt3 >= end) break;
                const char* gt3 = strchr(lt3, '>');
                if (!gt3) break;
                unsigned short base = 0;
                if (pdf_hex_to_units(lt3 + 1, gt3, &base, 1) == 1) {
                    int k;
                    for (k = 0; k <= (int)(hi - lo) && count < max; k++) {
                        unsigned v = (unsigned)base + (unsigned)k;
                        if (v > 0xFFFF || lo + k > 0xFFFF) break;
                        entries[count].lo = lo + k;
                        entries[count].hi = lo + k;
                        entries[count].uni[0] = (unsigned short)v;
                        entries[count].n_units = 1;
                        count++;
                    }
                }
                p = gt3 + 1;
            }
        }
        p = (end + 10 <= dend) ? end + 10 : dend;
    }

    free(data);
    return count;
}

static int pdf_touni_lookup(const PdfToUniEntry* entries, int count, unsigned short cid,
                            unsigned short* out) {
    if (!entries || count <= 0 || !out) return 0;
    int i;
    for (i = 0; i < count; i++) {
        if (cid >= (unsigned short)entries[i].lo && cid <= (unsigned short)entries[i].hi) {
            int n = entries[i].n_units;
            if (n < 1) n = 1;
            if (n > PDF_TOUNI_UNITS) n = PDF_TOUNI_UNITS;
            int u;
            for (u = 0; u < n; u++) out[u] = entries[i].uni[u];
            return n;
        }
    }
    return 0;
}

static int pdf_utf16_to_utf8(const unsigned short* u, int n, char* out, int out_max) {
    int o = 0, i;
    if (!u || !out || out_max <= 0) return 0;
    for (i = 0; i < n && o + 4 < out_max; i++) {
        unsigned c = u[i];
        if (c == 0xFEFF && i == 0) continue;
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n &&
            u[i + 1] >= 0xDC00 && u[i + 1] <= 0xDFFF) {
            c = 0x10000 + ((c - 0xD800) << 10) + (unsigned)(u[i + 1] - 0xDC00);
            i++;
        }
        if (c < 0x80) {
            out[o++] = (char)c;
        } else if (c < 0x800) {
            out[o++] = (char)(0xC0 | (c >> 6));
            out[o++] = (char)(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out[o++] = (char)(0xE0 | (c >> 12));
            out[o++] = (char)(0x80 | ((c >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (c & 0x3F));
        } else {
            out[o++] = (char)(0xF0 | (c >> 18));
            out[o++] = (char)(0x80 | ((c >> 12) & 0x3F));
            out[o++] = (char)(0x80 | ((c >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (c & 0x3F));
        }
    }
    out[o] = '\0';
    return o;
}

static void pdf_font_info_from_obj(PdfDoc* doc, int obj_id, int* bold) {
    *bold = 0;
    const char* obj = pdf_get_object_data(doc, obj_id);
    if (!obj) return;
    const char* bf = strstr(obj, "/BaseFont");
    if (!bf) return;
    bf = strchr(bf + 1, '/');
    if (!bf) return;
    bf++;
    char name[64];
    int i = 0;
    while (bf[i] && !pdf_tok_is_delim(bf[i]) && i < 63) { name[i] = bf[i]; i++; }
    name[i] = '\0';
    if (strstr(name, "Bold")) *bold = 1;
}

static int pdf_font_file2_id(PdfDoc* doc, int font_obj_id) {
    if (!doc || font_obj_id <= 0) return 0;
    const char* obj = pdf_get_object_data(doc, font_obj_id);
    if (!obj) return 0;
    int desc_id = font_obj_id;
    const char* df = strstr(obj, "/DescendantFonts");
    if (df) {
        const char* br = strchr(df, '[');
        if (br) {
            const char* r = br + 1;
            while (*r && !isdigit((unsigned char)*r)) r++;
            if (isdigit((unsigned char)*r)) desc_id = atoi(r);
        }
    }
    int fd_id = desc_id;
    const char* desc = pdf_get_object_data(doc, desc_id);
    if (!desc) return 0;
    const char* fd = strstr(desc, "/FontDescriptor");
    if (fd) {
        const char* r = fd + 15;
        while (*r && !isdigit((unsigned char)*r)) r++;
        if (isdigit((unsigned char)*r)) fd_id = atoi(r);
    }
    if (fd_id <= 0) return 0;
    const char* fdesc = pdf_get_object_data(doc, fd_id);
    if (!fdesc) return 0;
    const char* ff2 = strstr(fdesc, "/FontFile2");
    if (!ff2) return 0;
    const char* r = ff2 + 10;
    while (*r && !isdigit((unsigned char)*r)) r++;
    if (!isdigit((unsigned char)*r)) return 0;
    return atoi(r);
}

static PdfEmbeddedFont* pdf_find_embedded_font(PdfDoc* doc, int ff2_obj_id) {
    if (!doc || ff2_obj_id <= 0) return NULL;
    int i;
    for (i = 0; i < doc->embedded_font_count && i < 16; i++) {
        if (doc->embedded_fonts[i].font_obj_id == ff2_obj_id &&
            doc->embedded_fonts[i].is_loaded) {
            return &doc->embedded_fonts[i];
        }
    }
    return NULL;
}

static double pdf_embedded_text_width(const PdfGState* gs, const char* s, int len) {
    const PdfEmbeddedFont* ef = (const PdfEmbeddedFont*)gs->embedded;
    if (!ef || !ef->is_loaded || !s || len <= 0 || gs->font_size <= 0) return 0.0;
    float inv_upem = stbtt_ScaleForMappingEmToPixels(&ef->font_info, 1.0f);
    if (inv_upem <= 0.0f) inv_upem = 0.001f;
    double units = 0.0;
    int i;
    if (gs->two_byte) {
        for (i = 0; i + 1 < len; i += 2) {
            int gid = ((unsigned char)s[i] << 8) | (unsigned char)s[i + 1];
            int adv = 0, lsb = 0;
            stbtt_GetGlyphHMetrics(&ef->font_info, gid, &adv, &lsb);
            units += adv;
        }
    } else {
        for (i = 0; i < len; i++) {
            int gid = stbtt_FindGlyphIndex(&ef->font_info, (unsigned char)s[i]);
            int adv = 0, lsb = 0;
            stbtt_GetGlyphHMetrics(&ef->font_info, gid, &adv, &lsb);
            units += adv;
        }
    }
    return units * gs->font_size * (double)inv_upem;
}

static void pdf_font_face_name(const char* obj_data, char* out, int out_max) {
    if (!out || out_max <= 0) return;
    out[0] = '\0';
    if (!obj_data) return;
    const char* bf = strstr(obj_data, "/BaseFont");
    if (!bf) return;
    bf += 9;
    while (*bf == ' ' || *bf == '\n' || *bf == '\r' || *bf == '\t') bf++;
    if (*bf == '/') bf++;
    char name[64];
    int n = 0;
    while (*bf && *bf != '/' && *bf != '>' && *bf != ' ' && *bf != '\n' &&
           *bf != '\r' && n < 63) {
        name[n++] = *bf++;
    }
    name[n] = '\0';
    if (n >= 7 && name[6] == '+') memmove(name, name + 7, (size_t)(n - 6));
    if (strstr(name, "Times")) {
        snprintf(out, (size_t)out_max, "Times New Roman");
    } else if (strstr(name, "Courier")) {
        snprintf(out, (size_t)out_max, "Courier New");
    } else if (strstr(name, "Symbol")) {
        snprintf(out, (size_t)out_max, "Symbol");
    } else if (strstr(name, "ZapfDingbats")) {
        snprintf(out, (size_t)out_max, "Wingdings");
    } else {
        snprintf(out, (size_t)out_max, "Arial");
    }
}

static void pdf_draw_glyphs(PdfRendCtx* ctx, PdfEmbeddedFont* ef, const char* s, int len,
                            double em_px, double alpha, int dx, int dy, COLORREF col) {
    if (!ctx->hdc || !ef || !ef->is_loaded || !s || len < 2) return;
    if (em_px < 1.0 || em_px > 500.0) return;
    float scale = stbtt_ScaleForMappingEmToPixels(&ef->font_info, (float)em_px);
    if (scale <= 0.0f || scale > 20.0f) return;
    if (alpha < 0.0) alpha = 0.0;
    if (alpha > 1.0) alpha = 1.0;
    int a_scale = (int)(alpha * 255.0 + 0.5);
    if (a_scale <= 0) return;
    int cr = GetRValue(col), cg = GetGValue(col), cb = GetBValue(col);

    int pen_x = 0;
    int i;
    for (i = 0; i + 1 < len; i += 2) {
        int gid = ((unsigned char)s[i] << 8) | (unsigned char)s[i + 1];
        int advance = 0, lsb = 0;
        stbtt_GetGlyphHMetrics(&ef->font_info, gid, &advance, &lsb);
        int ix0 = 0, iy0 = 0, ix1 = 0, iy1 = 0;
        stbtt_GetGlyphBitmapBox(&ef->font_info, gid, scale, scale, &ix0, &iy0, &ix1, &iy1);
        int gw = ix1 - ix0, gh = iy1 - iy0;
        if (gw > 0 && gh > 0 && gw <= PDF_MAX_GLYPH_PX && gh <= PDF_MAX_GLYPH_PX) {
            unsigned char* cov = (unsigned char*)malloc((size_t)gw * (size_t)gh);
            if (cov) {
                memset(cov, 0, (size_t)gw * (size_t)gh);
                stbtt_MakeGlyphBitmap(&ef->font_info, cov, gw, gh, gw, scale, scale, gid);
                DWORD* px = (DWORD*)malloc((size_t)gw * (size_t)gh * 4);
                if (px) {
                    int npx = gw * gh, k, nonzero = 0;
                    for (k = 0; k < npx; k++) {
                        int a = (cov[k] * a_scale) / 255;
                        if (a > 255) a = 255;
                        if (a > 0) nonzero = 1;
                        px[k] = ((DWORD)a << 24) | ((DWORD)(cr * a / 255) << 16) |
                                ((DWORD)(cg * a / 255) << 8) | (DWORD)(cb * a / 255);
                    }
                    if (nonzero) {
                        BITMAPINFO bmi;
                        memset(&bmi, 0, sizeof(bmi));
                        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                        bmi.bmiHeader.biWidth = gw;
                        bmi.bmiHeader.biHeight = -gh;
                        bmi.bmiHeader.biPlanes = 1;
                        bmi.bmiHeader.biBitCount = 32;
                        bmi.bmiHeader.biCompression = BI_RGB;
                        void* bits = NULL;
                        HBITMAP bmp = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
                        if (bmp && bits) {
                            memcpy(bits, px, (size_t)npx * 4);
                            HDC mdc = CreateCompatibleDC(ctx->hdc);
                            if (mdc) {
                                HGDIOBJ old = SelectObject(mdc, bmp);
                                BLENDFUNCTION bf;
                                bf.BlendOp = AC_SRC_OVER;
                                bf.BlendFlags = 0;
                                bf.SourceConstantAlpha = 255;
                                bf.AlphaFormat = AC_SRC_ALPHA;
                                AlphaBlend(ctx->hdc, dx + pen_x + ix0, dy - iy1, gw, gh,
                                           mdc, 0, 0, gw, gh, bf);
                                SelectObject(mdc, old);
                                DeleteDC(mdc);
                            }
                        }
                        if (bmp) DeleteObject(bmp);
                    }
                    free(px);
                }
                free(cov);
            }
        }
        pen_x += (int)(advance * scale + 0.5);
    }
}

/* ================= Shading, Path, Text & Image Rendering ================= */

static void pdf_fill_poly4(HDC hdc, double x0, double y0, double x1, double y1,
                           double x2, double y2, double x3, double y3, COLORREF cr) {
    POINT pts[4];
    HBRUSH br = CreateSolidBrush(cr), ob;
    pts[0].x = (int)(x0 + 0.5); pts[0].y = (int)(y0 + 0.5);
    pts[1].x = (int)(x1 + 0.5); pts[1].y = (int)(y1 + 0.5);
    pts[2].x = (int)(x2 + 0.5); pts[2].y = (int)(y2 + 0.5);
    pts[3].x = (int)(x3 + 0.5); pts[3].y = (int)(y3 + 0.5);
    ob = (HBRUSH)SelectObject(hdc, br);
    Polygon(hdc, pts, 4);
    SelectObject(hdc, ob);
    DeleteObject(br);
}

static void pdf_fill_circle(HDC hdc, double cx, double cy, double r, COLORREF cr) {
    HBRUSH br = CreateSolidBrush(cr), ob;
    ob = (HBRUSH)SelectObject(hdc, br);
    Ellipse(hdc, (int)(cx - r + 0.5), (int)(cy - r + 0.5), (int)(cx + r + 0.5), (int)(cy + r + 0.5));
    SelectObject(hdc, ob);
    DeleteObject(br);
}

static void pdf_function_components_to_rgb(const double* comps, int n, double* rgb) {
    if (n >= 3) { rgb[0] = pdf_clamp01(comps[0]); rgb[1] = pdf_clamp01(comps[1]); rgb[2] = pdf_clamp01(comps[2]); }
    else if (n == 1) { double v = pdf_clamp01(comps[0]); rgb[0] = rgb[1] = rgb[2] = v; }
    else { rgb[0] = rgb[1] = rgb[2] = 0.0; }
}

static void pdf_function_eval(PdfDoc* doc, int fobj, double u, double* rgb, int depth) {
    char fbuf[4096];
    double c0[16], c1[16];
    int ncomps = 1;
    const char* src;
    if (depth > 16 || fobj <= 0) { rgb[0] = rgb[1] = rgb[2] = 0.0; return; }
    src = pdf_get_object_data(doc, fobj);
    if (!src) { rgb[0] = rgb[1] = rgb[2] = 0.0; return; }
    strncpy(fbuf, src, sizeof(fbuf) - 1);
    fbuf[sizeof(fbuf) - 1] = '\0';
    if (strstr(fbuf, "/FunctionType 3")) {
        int ids[16];
        double bounds[16], lo = 0, hi = 1;
        int nf = 0, nb = 0, seg = 0;
        const char* q;
        const char* fe = fbuf + strlen(fbuf);
        q = strstr(fbuf, "/Functions");
        if (q && (q = strchr(q, '['))) {
            q++;
            while (nf < 16 && q < fe && *q && *q != ']') { ids[nf++] = atoi(q);
                while (q < fe && *q && *q != ' ' && *q != ']' && *q != '\n' && *q != '\r' && *q != '\t') q++;
                while (q < fe && (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t')) q++; }
        }
        nb = pdf_dict_num_array(fbuf, fe, "/Bounds", bounds, 15);
        {
            double dom[2];
            if (pdf_dict_num_array(fbuf, fe, "/Domain", dom, 2) == 2) { lo = dom[0]; hi = dom[1]; }
        }
        if (nf > 0) {
            if (u < lo) u = lo;
            if (u > hi) u = hi;
            seg = 0;
            while (seg < nb && seg < nf - 1 && u > bounds[seg]) seg++;
            pdf_function_eval(doc, ids[seg], pdf_clamp01(u), rgb, depth + 1);
            return;
        }
    }
    {
        const char* fe = fbuf + strlen(fbuf);
        double dom[2];
        if (pdf_dict_num_array(fbuf, fe, "/C0", c0, 8) > 0) ncomps = pdf_dict_num_array(fbuf, fe, "/C0", c0, 8);
        else { c0[0] = 0.0; ncomps = 1; }
        if (pdf_dict_num_array(fbuf, fe, "/C1", c1, 8) <= 0) { int k; for (k = 0; k < 8; k++) c1[k] = 1.0; }
        if (pdf_dict_num_array(fbuf, fe, "/Domain", dom, 2) == 2) { u = (u - dom[0]) / (dom[1] - dom[0]); }
    }
    {
        double comps[16];
        int k;
        for (k = 0; k < ncomps && k < 16; k++) comps[k] = c0[k] + (c1[k] - c0[k]) * pdf_clamp01(u);
        pdf_function_components_to_rgb(comps, ncomps, rgb);
    }
}

static void pdf_paint_shading(PdfRendCtx* ctx, const PdfGState* gs, const char* sobj) {
    int stype = 2;
    double coords[6];
    int nc = 0;
    long long fobj = 0;
    const char* q;
    const char* send;
    HDC hdc;
    double x0, y0, x1, y1;
    int i, steps = 64;
    if (!ctx || !ctx->hdc || !sobj) return;
    if (strstr(sobj, "/ShadingType 3")) stype = 3;
    send = sobj + strlen(sobj);
    nc = pdf_dict_num_array(sobj, send, "/Coords", coords, 6);
    q = sobj;
    while ((q = strstr(q, "/Function")) != NULL) {
        const char* d = q + 9;
        while (*d == ' ') d++;
        if (*d >= '0' && *d <= '9') { fobj = strtoll(d, NULL, 10); break; }
        q += 9;
    }
    if (fobj <= 0 || nc < 4) return;
    hdc = ctx->hdc;
    {
        double ux, uy;
        pdf_ctm_apply(gs->ctm, coords[0], coords[1], &ux, &uy);
        x0 = ctx->dev_x + ux * ctx->scale_x;
        y0 = ctx->dev_y + ctx->dev_h - uy * ctx->scale_y;
        pdf_ctm_apply(gs->ctm, coords[2], coords[3], &ux, &uy);
        x1 = ctx->dev_x + ux * ctx->scale_x;
        y1 = ctx->dev_y + ctx->dev_h - uy * ctx->scale_y;
    }
    if (stype == 3 && nc >= 6) {
        double r0 = coords[4], r1 = coords[5];
        double t;
        if (r1 < r0) { double tt = r0; r0 = r1; r1 = tt; }
        r0 *= ctx->scale_x;
        r1 *= ctx->scale_x;
        if (r1 <= 0) return;
        for (i = steps; i >= 0; i--) {
            double cc[3];
            t = (double)i / steps;
            pdf_function_eval(ctx->doc, (int)fobj, t, cc, 0);
            pdf_fill_circle(hdc, x0, y0, r0 + (r1 - r0) * t, pdf_rgb_to_colorref(cc[0], cc[1], cc[2]));
        }
        return;
    }
    {
        double dx = x1 - x0, dy = y1 - y0;
        double len = sqrt(dx * dx + dy * dy);
        double nx, ny, diag, t;
        if (len <= 0.0001) len = 0.0001;
        nx = -dy / len; ny = dx / len;
        diag = sqrt((double)ctx->dev_w * ctx->dev_w + (double)ctx->dev_h * ctx->dev_h) + 4;
        for (i = 0; i <= steps; i++) {
            double cc[3];
            double px, py, hx, hy, qx, qy, half;
            t = (double)i / steps;
            half = diag / steps;
            px = x0 + dx * t; py = y0 + dy * t;
            hx = px + nx * diag; hy = py + ny * diag;
            qx = px - nx * diag; qy = py - ny * diag;
            pdf_function_eval(ctx->doc, (int)fobj, t, cc, 0);
            pdf_fill_poly4(hdc,
                qx + nx * half, qy + ny * half,
                hx + nx * half, hy + ny * half,
                hx - nx * half, hy - ny * half,
                qx - nx * half, qy - ny * half,
                pdf_rgb_to_colorref(cc[0], cc[1], cc[2]));
        }
    }
}

static void pdf_collect_text(PdfRendCtx* ctx, const PdfGState* gs, const char* s, int len,
                             const PdfToUniEntry* touni, int touni_count) {
    if (!ctx->items || ctx->item_count >= ctx->item_max || len <= 0) return;
    double ux, uy;
    pdf_ctm_apply(gs->ctm, gs->tm[4], gs->tm[5], &ux, &uy);
    PdfTextItem* it = &ctx->items[ctx->item_count];
    char text[256];
    int n = 0;
    if (gs->two_byte) {
        unsigned short units[512];
        int nu = 0, i;
        for (i = 0; i + 1 < len && nu < 512; i += 2) {
            unsigned short cid = (unsigned short)(((unsigned char)s[i] << 8) | (unsigned char)s[i + 1]);
            unsigned short u[PDF_TOUNI_UNITS];
            int m = pdf_touni_lookup(touni, touni_count, cid, u);
            if (m > 0 && nu + m <= 512) {
                int k;
                for (k = 0; k < m; k++) units[nu++] = u[k];
            } else if (nu < 512) {
                units[nu++] = (cid == 0x0003 || cid == 0x0020) ? 0x0020 : 0xFFFD;
            }
        }
        n = pdf_utf16_to_utf8(units, nu, text, (int)sizeof(text));
    } else if (len >= 2 && (unsigned char)s[0] == 0xFE && (unsigned char)s[1] == 0xFF) {
        unsigned short units[256];
        int nu = 0, i;
        for (i = 2; i + 1 < len && nu < 256; i += 2) {
            units[nu++] = (unsigned short)(((unsigned char)s[i] << 8) | (unsigned char)s[i + 1]);
        }
        n = pdf_utf16_to_utf8(units, nu, text, (int)sizeof(text));
    } else {
        n = len < 255 ? len : 255;
        if (n < 0) n = 0;
        memcpy(text, s, (size_t)n);
        text[n] = '\0';
    }
    if (n <= 0 || text[0] == '\0') return;
    strncpy(it->text, text, sizeof(it->text) - 1);
    it->text[sizeof(it->text) - 1] = '\0';
    it->x = ux;
    it->y = uy;
    it->font_size = gs->font_size;
    ctx->item_count++;
}

static double pdf_draw_text(PdfRendCtx* ctx, const PdfGState* gs, const char* s, int len,
                            const PdfToUniEntry* touni, int touni_count) {
    if (len <= 0) return 0.0;
    if (ctx->collect) {
        pdf_collect_text(ctx, gs, s, len, touni, touni_count);
        return pdf_embedded_text_width(gs, s, len);
    }
    if (!ctx->hdc) return 0.0;

    int tr_visible = (gs->tr != 3 && gs->tr != 7);
    int tr_stroke = (gs->tr == 1 || gs->tr == 5 || gs->tr == 6);

    double ux, uy;
    pdf_ctm_apply(gs->ctm, gs->tm[4], gs->tm[5], &ux, &uy);
    int dx = (int)(ctx->dev_x + ux * ctx->scale_x + 0.5);
    int dy = (int)(ctx->dev_y + ctx->dev_h - uy * ctx->scale_y + 0.5);

    double tm_sx = sqrt(gs->tm[0] * gs->tm[0] + gs->tm[1] * gs->tm[1]);
    double tm_sy = sqrt(gs->tm[2] * gs->tm[2] + gs->tm[3] * gs->tm[3]);
    double ctm_sx = sqrt(gs->ctm[0] * gs->ctm[0] + gs->ctm[1] * gs->ctm[1]);
    double ctm_sy = sqrt(gs->ctm[2] * gs->ctm[2] + gs->ctm[3] * gs->ctm[3]);
    if (tm_sx < 1e-6) tm_sx = 1.0;
    if (tm_sy < 1e-6) tm_sy = 1.0;
    if (ctm_sx < 1e-6) ctm_sx = 1.0;
    if (ctm_sy < 1e-6) ctm_sy = 1.0;

    double em_px = gs->font_size * tm_sy * ctm_sy * ctx->scale_y;
    int h = (int)(em_px + 0.5);
    if (h < 4) h = 4;
    if (h > 400) h = 400;

    if (gs->embedded && gs->two_byte && em_px >= 1.0 && em_px <= 500.0) {
        if (tr_visible) {
            COLORREF col = pdf_color_to_ref(tr_stroke ? gs->stroke : gs->fill);
            pdf_draw_glyphs(ctx, (PdfEmbeddedFont*)gs->embedded, s, len, em_px,
                            gs->alpha, dx, dy, col);
        }
        return pdf_embedded_text_width(gs, s, len);
    }

    COLORREF text_col = pdf_color_alpha(pdf_color_to_ref(tr_stroke ? gs->stroke : gs->fill),
                                        gs->alpha);

    if (gs->two_byte && touni_count > 0) {
        WCHAR wunits[256];
        int nu = 0, i;
        for (i = 0; i + 1 < len && nu < 255; i += 2) {
            unsigned short cid = (unsigned short)(((unsigned char)s[i] << 8) | (unsigned char)s[i + 1]);
            unsigned short u[PDF_TOUNI_UNITS];
            int m = pdf_touni_lookup(touni, touni_count, cid, u);
            if (m > 0) {
                int k;
                for (k = 0; k < m && nu < 255; k++) wunits[nu++] = (WCHAR)u[k];
            } else {
                wunits[nu++] = (WCHAR)((cid == 0x0003 || cid == 0x0020) ? 0x0020 : 0xFFFD);
            }
        }
        wunits[nu] = L'\0';

        WCHAR wface[32] = L"Arial";
        if (gs->face[0]) {
            MultiByteToWideChar(CP_ACP, 0, gs->face, -1, wface, 32);
        }
        HFONT wfont = CreateFontW(-h, 0, 0, 0, gs->font_bold ? FW_BOLD : FW_NORMAL,
                               FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, wface);
        if (!wfont) return 0.0;
        HGDIOBJ old_f = SelectObject(ctx->hdc, wfont);
        SetTextColor(ctx->hdc, text_col);
        SetBkMode(ctx->hdc, TRANSPARENT);
        SetTextAlign(ctx->hdc, TA_LEFT | TA_BASELINE);
        if (tr_visible && nu > 0) {
            char u8[512];
            int u8_len = WideCharToMultiByte(CP_UTF8, 0, wunits, nu, u8, (int)sizeof(u8) - 1, NULL, NULL);
            if (u8_len > 0) {
                u8[u8_len] = '\0';
                if (pdf_is_active_match_run(ctx, gs, u8)) {
                    SIZE ext;
                    if (GetTextExtentPoint32W(ctx->hdc, wunits, nu, &ext)) {
                        HBRUSH hb = CreateSolidBrush(RGB(255, 255, 0));
                        RECT rc = { dx - 2, dy - h, dx + ext.cx + 2, dy + 3 };
                        FillRect(ctx->hdc, &rc, hb);
                        DeleteObject(hb);
                    }
                }
            }
            TextOutW(ctx->hdc, dx, dy, wunits, nu);
        }
        double adv_px = 0.0;
        SIZE adv_ext;
        if (nu > 0 && GetTextExtentPoint32W(ctx->hdc, wunits, nu, &adv_ext) && adv_ext.cx > 0) {
            adv_px = (double)adv_ext.cx;
        }
        SelectObject(ctx->hdc, old_f);
        DeleteObject(wfont);

        double denom = ctx->scale_x * ctm_sx * tm_sx;
        if (denom < 1e-6) return 0.0;
        return adv_px / denom;
    }

    HFONT font = CreateFontA(-h, 0, 0, 0, gs->font_bold ? FW_BOLD : FW_NORMAL,
                             FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                             gs->face[0] ? gs->face : "Arial");
    if (!font) return 0.0;
    HGDIOBJ old_f = SelectObject(ctx->hdc, font);
    SetTextColor(ctx->hdc, text_col);
    SetBkMode(ctx->hdc, TRANSPARENT);
    SetTextAlign(ctx->hdc, TA_LEFT | TA_BASELINE);

    if (tr_visible) {
        int slen = len < 511 ? len : 511;
        char run_buf[512];
        memcpy(run_buf, s, (size_t)slen);
        run_buf[slen] = '\0';

        if (pdf_is_active_match_run(ctx, gs, run_buf)) {
            char s_low[512], q_low[256];
            pdf_str_to_lower_copy(s_low, run_buf, sizeof(s_low));
            pdf_str_to_lower_copy(q_low, ctx->active_match->text, sizeof(q_low));

            const char* hit = q_low[0] ? strstr(s_low, q_low) : NULL;
            int match_off = hit ? (int)(hit - s_low) : 0;
            int match_len = hit ? (int)strlen(q_low) : slen;
            if (match_off < 0) match_off = 0;
            if (match_off > slen) match_off = slen;
            if (match_off + match_len > slen) match_len = slen - match_off;

            int hx = dx, hw = 0;
            SIZE ext;
            if (match_off > 0 && GetTextExtentPoint32A(ctx->hdc, run_buf, match_off, &ext)) {
                hx = dx + ext.cx;
            }
            if (match_len > 0 && GetTextExtentPoint32A(ctx->hdc, run_buf + match_off, match_len, &ext)) {
                hw = ext.cx;
            }
            if (hw > 0) {
                HBRUSH hb = CreateSolidBrush(RGB(255, 255, 0));
                RECT rc = { hx - 1, dy - h, hx + hw + 1, dy + 3 };
                FillRect(ctx->hdc, &rc, hb);
                DeleteObject(hb);
            }
        }
        TextOutA(ctx->hdc, dx, dy, s, len);
    }
    double adv_px = 0.0;
    SIZE adv_ext;
    if (GetTextExtentPoint32A(ctx->hdc, s, len, &adv_ext) && adv_ext.cx > 0) {
        adv_px = (double)adv_ext.cx;
    }
    SelectObject(ctx->hdc, old_f);
    DeleteObject(font);

    double denom = ctx->scale_x * ctm_sx * tm_sx;
    if (denom < 1e-6) return 0.0;
    return adv_px / denom;
}
static void pdf_path_add_point(PdfPath* path, const double* ctm, double x, double y) {
    pdf_path_add_point_ex(path, ctm, x, y, 0, path ? path->closed : 0);
}

static void pdf_paint_path(PdfRendCtx* ctx, const PdfGState* gs, const PdfPath* path,
                           int do_fill, int do_stroke, int even_odd) {
    if (!ctx || !ctx->hdc || !gs || !path || path->count < 2) return;

    POINT pts[PDF_MAX_PATH_PTS];
    int i, n = path->count;
    for (i = 0; i < n; i++) {
        pts[i].x = (int)(ctx->dev_x + path->px[i] * ctx->scale_x + 0.5);
        pts[i].y = (int)(ctx->dev_y + ctx->dev_h - path->py[i] * ctx->scale_y + 0.5);
    }

    int seg_start = 0;
    for (i = 1; i <= n; i++) {
        int break_seg = (i == n) || (path->sub_break[i] != 0);
        if (!break_seg) continue;

        int seg_len = i - seg_start;
        int seg_closed = path->closed ? 1 : 0;
        for (int k = seg_start; k < i; k++) {
            if (path->sub_closed[k]) {
                seg_closed = 1;
                break;
            }
        }

        if (seg_len >= 2) {
            if (do_fill && seg_len >= 3) {
                HBRUSH b = CreateSolidBrush(pdf_color_alpha(pdf_color_to_ref(gs->fill), gs->alpha));
                HGDIOBJ ob = SelectObject(ctx->hdc, b);
                SetPolyFillMode(ctx->hdc, even_odd ? ALTERNATE : WINDING);
                Polygon(ctx->hdc, &pts[seg_start], seg_len);
                SelectObject(ctx->hdc, ob);
                DeleteObject(b);
            }
            if (do_stroke) {
                int wpx = (int)(gs->lw * (ctx->scale_x + ctx->scale_y) * 0.5 + 0.5);
                if (wpx < 1) wpx = 1;
                HPEN p = CreatePen(PS_SOLID, wpx, pdf_color_alpha(pdf_color_to_ref(gs->stroke), gs->alpha));
                HGDIOBJ op = SelectObject(ctx->hdc, p);
                Polyline(ctx->hdc, &pts[seg_start], seg_len);
                if (seg_closed) {
                    MoveToEx(ctx->hdc, pts[i - 1].x, pts[i - 1].y, NULL);
                    LineTo(ctx->hdc, pts[seg_start].x, pts[seg_start].y);
                }
                SelectObject(ctx->hdc, op);
                DeleteObject(p);
            }
        }
        seg_start = i;
    }
}

static int pdf_is_active_match_run(const PdfRendCtx* ctx, const PdfGState* gs,
                                   const char* run_text) {
    if (!ctx || !gs || !run_text || !run_text[0]) return 0;
    const PdfMatch* m = ctx->active_match;
    if (!m || m->page_idx != ctx->page_idx || !m->text[0]) return 0;

    double ux = 0.0, uy = 0.0;
    pdf_ctm_apply(gs->ctm, gs->tm[4], gs->tm[5], &ux, &uy);
    if (fabs(ux - m->x) > 1.5 || fabs(uy - m->y) > 1.5) return 0;

    char run_low[512];
    char match_low[256];
    pdf_str_to_lower_copy(run_low, run_text, sizeof(run_low));
    pdf_str_to_lower_copy(match_low, m->text, sizeof(match_low));

    return (strstr(run_low, match_low) != NULL || strstr(match_low, run_low) != NULL);
}
static int pdf_img_sample(const unsigned char* row, size_t bit_off, int bpc) {
    int v = 0, b;
    for (b = 0; b < bpc; b++) {
        size_t bit = bit_off + (size_t)b;
        v = (v << 1) | ((row[bit >> 3] >> (7 - (int)(bit & 7))) & 1);
    }
    return v;
}

static unsigned char* pdf_load_smask(PdfDoc* doc, const char* xobj, int* out_w, int* out_h) {
    *out_w = 0;
    *out_h = 0;
    const char* smk = strstr(xobj, "/SMask");
    if (!smk || !doc) return NULL;
    const char* r = smk + 6;
    while (*r && !isdigit((unsigned char)*r)) r++;
    if (!isdigit((unsigned char)*r)) return NULL;
    const char* sobj = pdf_get_object_data(doc, atoi(r));
    if (!sobj) return NULL;
    char* sd = NULL;
    size_t sl = 0;
    pdf_extract_stream_doc(doc, sobj, &sd, &sl);
    if (!sd) return NULL;
    int w = 0, h = 0, bpc = 8;
    const char* k = strstr(sobj, "/Width");
    if (k) w = atoi(k + 6);
    k = strstr(sobj, "/Height");
    if (k) h = atoi(k + 7);
    k = strstr(sobj, "/BitsPerComponent");
    if (k) {
        int b = atoi(k + 17);
        if (b == 1 || b == 2 || b == 4 || b == 8) bpc = b;
    }
    if (w <= 0 || h <= 0 || w > 8192 || h > 8192 ||
        (size_t)w * (size_t)h > sl * 8 / (size_t)bpc) {
        free(sd);
        return NULL;
    }
    unsigned char* alpha = (unsigned char*)malloc((size_t)w * (size_t)h);
    if (!alpha) {
        free(sd);
        return NULL;
    }
    int maxv = (1 << bpc) - 1;
    size_t row_bytes = (((size_t)w * bpc) + 7) / 8;
    int x, y;
    for (y = 0; y < h; y++) {
        const unsigned char* row = (const unsigned char*)sd + (size_t)y * row_bytes;
        for (x = 0; x < w; x++) {
            int v = pdf_img_sample(row, (size_t)x * bpc, bpc);
            alpha[(size_t)y * w + x] = (unsigned char)(v * 255 / maxv);
        }
    }
    free(sd);
    *out_w = w;
    *out_h = h;
    return alpha;
}

static unsigned char* pdf_decode_image_samples(const unsigned char* data, size_t len,
                                               int w, int h, int bpc, int ncomp,
                                               int indexed,
                                               const unsigned char* palette, int pal_n,
                                               const double* decode) {
    if (!data || len == 0 || w <= 0 || h <= 0 || w > 8192 || h > 8192 ||
        (bpc != 1 && bpc != 2 && bpc != 4 && bpc != 8) ||
        ncomp < 1 || ncomp > 4) {
        DBG_LOG("pdf_decode_image_samples: invalid params w=%d h=%d bpc=%d ncomp=%d len=%zu",
                w, h, bpc, ncomp, len);
        return NULL;
    }

    size_t comps = indexed ? 1 : (size_t)ncomp;
    size_t row_bytes = ((size_t)w * comps * (size_t)bpc + 7) / 8;
    if (row_bytes == 0) return NULL;

    size_t avail_rows = len / row_bytes;
    if (avail_rows == 0) {
        DBG_LOG("pdf_decode_image_samples: insufficient bytes len=%zu for row_bytes=%zu",
                len, row_bytes);
        return NULL;
    }
    int eff_h = (avail_rows < (size_t)h) ? (int)avail_rows : h;

    unsigned char* rgba = (unsigned char*)malloc((size_t)w * (size_t)eff_h * 4 + 1);
    if (!rgba) return NULL;

    int maxv = (1 << bpc) - 1;
    if (maxv < 1) maxv = 1;

    for (size_t y = 0; y < (size_t)eff_h; y++) {
        const unsigned char* row = data + y * row_bytes;
        for (size_t x = 0; x < (size_t)w; x++) {
            int comp[4] = { 0, 0, 0, 0 };
            for (int ci = 0; ci < (indexed ? 1 : ncomp) && ci < 4; ci++) {
                comp[ci] = pdf_img_sample(row,
                        x * comps * (size_t)bpc + (size_t)ci * bpc, bpc);
            }
            double fn[4] = { 0.0, 0.0, 0.0, 0.0 };
            for (int ci = 0; ci < (indexed ? 1 : ncomp) && ci < 4; ci++) {
                double v = (double)comp[ci] / (double)maxv;
                if (decode && !indexed) {
                    double dmin = decode[ci * 2];
                    double dmax = decode[ci * 2 + 1];
                    v = dmin + v * (dmax - dmin);
                }
                fn[ci] = pdf_clamp01(v);
            }
            unsigned char r, g, b;
            if (indexed) {
                int idx8 = comp[0];
                if (palette && idx8 * 3 + 2 < pal_n) {
                    r = palette[idx8 * 3];
                    g = palette[idx8 * 3 + 1];
                    b = palette[idx8 * 3 + 2];
                } else {
                    r = g = b = 0;
                }
            } else if (ncomp == 1) {
                r = g = b = (unsigned char)(fn[0] * 255.0 + 0.5);
            } else if (ncomp == 3) {
                r = (unsigned char)(fn[0] * 255.0 + 0.5);
                g = (unsigned char)(fn[1] * 255.0 + 0.5);
                b = (unsigned char)(fn[2] * 255.0 + 0.5);
            } else {
                double one_minus_k = 1.0 - fn[3];
                r = (unsigned char)((1.0 - fn[0]) * one_minus_k * 255.0 + 0.5);
                g = (unsigned char)((1.0 - fn[1]) * one_minus_k * 255.0 + 0.5);
                b = (unsigned char)((1.0 - fn[2]) * one_minus_k * 255.0 + 0.5);
            }
            unsigned char* px = rgba + (y * (size_t)w + x) * 4;
            px[0] = b;
            px[1] = g;
            px[2] = r;
            px[3] = 255;
        }
    }
    return rgba;
}

static void pdf_blit_image(PdfRendCtx* ctx, const PdfGState* gs,
                           unsigned char* rgba, int iw, int ih) {
    if (!ctx || !ctx->hdc || !rgba || iw <= 0 || ih <= 0) {
        free(rgba);
        return;
    }

    double cxs[4] = { 0.0, 1.0, 1.0, 0.0 };
    double cys[4] = { 0.0, 0.0, 1.0, 1.0 };
    double minx = 1e18, miny = 1e18, maxx = -1e18, maxy = -1e18;
    for (int i = 0; i < 4; i++) {
        double ux, uy;
        pdf_ctm_apply(gs->ctm, cxs[i], cys[i], &ux, &uy);
        double dx = ctx->dev_x + ux * ctx->scale_x;
        double dy = ctx->dev_y + ctx->dev_h - uy * ctx->scale_y;
        if (dx < minx) minx = dx;
        if (dx > maxx) maxx = dx;
        if (dy < miny) miny = dy;
        if (dy > maxy) maxy = dy;
    }

    int bx = (int)floor(minx + 0.5);
    int by = (int)floor(miny + 0.5);
    int bw = (int)ceil(maxx - minx);
    int bh = (int)ceil(maxy - miny);
    if (bw < 1 && maxx > minx) bw = 1;
    if (bh < 1 && maxy > miny) bh = 1;

    DBG_LOG("pdf_blit_image: src=(%dx%d) dst=(%d,%d,%d,%d) alpha=%.2f",
            iw, ih, bx, by, bw, bh, gs->alpha);

    if (bw >= 1 && bh >= 1) {
        BITMAPINFO bmi;
        memset(&bmi, 0, sizeof(bmi));
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = iw;
        bmi.bmiHeader.biHeight = -ih;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        double opa = pdf_clamp01(gs->alpha);
        int has_alpha = (opa < 0.999);
        size_t npix = (size_t)iw * (size_t)ih;
        if (!has_alpha) {
            for (size_t p = 0; p < npix; p++) {
                if (rgba[p * 4 + 3] != 255) {
                    has_alpha = 1;
                    break;
                }
            }
        }

        SetStretchBltMode(ctx->hdc, COLORONCOLOR);
        if (has_alpha) {
            unsigned char* pm = (unsigned char*)malloc(npix * 4 + 1);
            if (pm) {
                int ca = (int)(opa * 255.0 + 0.5);
                for (size_t p = 0; p < npix; p++) {
                    int a = (rgba[p * 4 + 3] * ca) / 255;
                    pm[p * 4 + 3] = (unsigned char)a;
                    pm[p * 4 + 0] = (unsigned char)(rgba[p * 4 + 0] * a / 255);
                    pm[p * 4 + 1] = (unsigned char)(rgba[p * 4 + 1] * a / 255);
                    pm[p * 4 + 2] = (unsigned char)(rgba[p * 4 + 2] * a / 255);
                }
                HDC mdc = CreateCompatibleDC(ctx->hdc);
                if (mdc) {
                    void* bits = NULL;
                    HBITMAP bmp = CreateDIBSection(ctx->hdc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
                    if (bmp && bits) {
                        memcpy(bits, pm, npix * 4);
                        HGDIOBJ old = SelectObject(mdc, bmp);
                        BLENDFUNCTION bf;
                        bf.BlendOp = AC_SRC_OVER;
                        bf.BlendFlags = 0;
                        bf.SourceConstantAlpha = 255;
                        bf.AlphaFormat = AC_SRC_ALPHA;
                        BOOL ok = AlphaBlend(ctx->hdc, bx, by, bw, bh, mdc, 0, 0, iw, ih, bf);
                        if (!ok) DBG_LOG("pdf_blit_image: AlphaBlend failed (err=%lu)", GetLastError());
                        SelectObject(mdc, old);
                        DeleteObject(bmp);
                    }
                    DeleteDC(mdc);
                }
                free(pm);
            }
        } else {
            int lines = StretchDIBits(ctx->hdc, bx, by, bw, bh, 0, 0, iw, ih, rgba, &bmi,
                                      DIB_RGB_COLORS, SRCCOPY);
            if (lines == 0 || lines == GDI_ERROR) {
                DBG_LOG("pdf_blit_image: StretchDIBits failed (lines=%d, err=%lu)",
                        lines, GetLastError());
            }
        }
    }
    free(rgba);
}

static void pdf_draw_image_object(PdfRendCtx* ctx, const PdfGState* gs, const char* xobj) {
    if (!ctx || !ctx->hdc || !xobj) return;

    char* img_stream = NULL;
    size_t img_len = 0;
    pdf_extract_stream_doc(ctx->doc, xobj, &img_stream, &img_len);
    if (!img_stream || img_len == 0) {
        DBG_LOG("pdf_draw_image_object: empty or failed stream extraction");
        free(img_stream);
        return;
    }

    const char* limit = (ctx->doc && ctx->doc->data &&
                         xobj >= ctx->doc->data && xobj < ctx->doc->data + ctx->doc->size)
                            ? (ctx->doc->data + ctx->doc->size)
                            : (xobj + strlen(xobj));
    const char* skw = pdf_find_stream_keyword(xobj, limit);
    const char* dict_end = skw ? skw : (strstr(xobj, "endobj") ? strstr(xobj, "endobj") : limit);

    double decode[8];
    int ndec = pdf_dict_num_array(xobj, dict_end, "/Decode", decode, 8);

    if (strstr(xobj, "/ImageMask")) {
        int w = pdf_parse_int_after_key(xobj, dict_end, "/Width", 0);
        int h = pdf_parse_int_after_key(xobj, dict_end, "/Height", 0);
        if (w > 0 && h > 0 && w <= 8192 && h <= 8192) {
            size_t row_bytes = ((size_t)w + 7) / 8;
            size_t avail_rows = img_len / row_bytes;
            int eff_h = (avail_rows < (size_t)h) ? (int)avail_rows : h;
            if (row_bytes > 0 && eff_h > 0) {
                int invert = (ndec >= 2 && decode[0] > decode[1]);
                COLORREF fc = pdf_color_to_ref(gs->fill);
                int dr = GetRValue(fc), dg = GetGValue(fc), db = GetBValue(fc);
                unsigned char* rgba = (unsigned char*)malloc((size_t)w * (size_t)eff_h * 4 + 1);
                if (rgba) {
                    DBG_LOG("pdf_draw_image_object: ImageMask (%dx%d) invert=%d", w, eff_h, invert);
                    for (int y = 0; y < eff_h; y++) {
                        const unsigned char* row = (const unsigned char*)img_stream + (size_t)y * row_bytes;
                        for (int x = 0; x < w; x++) {
                            int bit = (row[x >> 3] >> (7 - (x & 7))) & 1;
                            int paint = invert ? (bit == 1) : (bit == 0);
                            unsigned char* px = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4;
                            if (paint) {
                                px[0] = (unsigned char)db;
                                px[1] = (unsigned char)dg;
                                px[2] = (unsigned char)dr;
                                px[3] = 255;
                            } else {
                                px[0] = px[1] = px[2] = px[3] = 0;
                            }
                        }
                    }
                    free(img_stream);
                    pdf_blit_image(ctx, gs, rgba, w, eff_h);
                    return;
                }
            }
        }
        free(img_stream);
        return;
    }

    int iw = 0, ih = 0;
    unsigned char* rgba = NULL;

    int ic = 0;
    unsigned char* pixels = stbi_load_from_memory((const unsigned char*)img_stream,
                                                  (int)img_len, &iw, &ih, &ic, 4);
    if (pixels) {
        if (iw > 0 && ih > 0 && iw <= 8192 && ih <= 8192) {
            rgba = (unsigned char*)malloc((size_t)iw * (size_t)ih * 4 + 1);
            if (rgba) {
                DBG_LOG("pdf_draw_image_object: stbi_load (%dx%d) ic=%d", iw, ih, ic);
                for (size_t p = 0; p < (size_t)iw * (size_t)ih; p++) {
                    rgba[p * 4 + 0] = pixels[p * 4 + 2];
                    rgba[p * 4 + 1] = pixels[p * 4 + 1];
                    rgba[p * 4 + 2] = pixels[p * 4 + 0];
                    rgba[p * 4 + 3] = pixels[p * 4 + 3];
                }
            }
        }
        stbi_image_free(pixels);
    }

    if (!rgba) {
        int w = pdf_parse_int_after_key(xobj, dict_end, "/Width", 0);
        int h = pdf_parse_int_after_key(xobj, dict_end, "/Height", 0);
        int bpc = pdf_parse_int_after_key(xobj, dict_end, "/BitsPerComponent", 8);
        if (bpc != 1 && bpc != 2 && bpc != 4 && bpc != 8) bpc = 8;

        int ncomp = 0;
        int indexed = 0;
        unsigned char palette[768];
        int pal_n = 0;
        memset(palette, 0, sizeof(palette));

        const char* cs = strstr(xobj, "/ColorSpace");
        if (cs && cs < dict_end) {
            const char* cval = cs + 11;
            while (cval < dict_end && pdf_tok_is_ws(*cval)) cval++;
            const char* cs_src = cval;
            const char* cs_end = dict_end;
            char* owned_cs = NULL;
            if (cval < dict_end && isdigit((unsigned char)*cval) && ctx->doc) {
                const char* cobj = pdf_get_object_data(ctx->doc, atoi(cval));
                if (cobj) {
                    size_t clen = strlen(cobj);
                    owned_cs = (char*)malloc(clen + 1);
                    if (owned_cs) {
                        memcpy(owned_cs, cobj, clen + 1);
                        cs_src = owned_cs;
                        cs_end = owned_cs + clen;
                    }
                }
            }

            if (strstr(cs_src, "/DeviceGray") || strstr(cs_src, "/CalGray")) {
                ncomp = 1;
            } else if (strstr(cs_src, "/DeviceCMYK")) {
                ncomp = 4;
            } else if (strstr(cs_src, "/DeviceRGB") || strstr(cs_src, "/CalRGB") ||
                       strstr(cs_src, "/Lab")) {
                ncomp = 3;
            } else if (strstr(cs_src, "/ICCBased")) {
                const char* icc_k = strstr(cs_src, "/ICCBased") + 9;
                while (icc_k < cs_end && pdf_tok_is_ws(*icc_k)) icc_k++;
                int n_ = 3;
                if (icc_k < cs_end && isdigit((unsigned char)*icc_k) && ctx->doc) {
                    const char* icc = pdf_get_object_data(ctx->doc, atoi(icc_k));
                    if (icc) n_ = pdf_parse_int_after_key(icc, icc + strlen(icc), "/N", 3);
                }
                ncomp = (n_ == 1) ? 1 : (n_ == 4 ? 4 : 3);
            } else if (strstr(cs_src, "/Indexed")) {
                indexed = 1;
                ncomp = 1;
                const char* q = strstr(cs_src, "/Indexed") + 8;
                for (int tok = 0; tok < 2 && q < cs_end; tok++) {
                    while (q < cs_end && pdf_tok_is_ws(*q)) q++;
                    if (q < cs_end && *q == '[') { q++; tok--; continue; }
                    if (q < cs_end && *q == '/') {
                        while (q < cs_end && !pdf_tok_is_delim(*q)) q++;
                    } else if (q < cs_end && isdigit((unsigned char)*q)) {
                        while (q < cs_end && isdigit((unsigned char)*q)) q++;
                        const char* g = q;
                        while (g < cs_end && pdf_tok_is_ws(*g)) g++;
                        if (g < cs_end && isdigit((unsigned char)*g)) {
                            while (g < cs_end && isdigit((unsigned char)*g)) g++;
                            while (g < cs_end && pdf_tok_is_ws(*g)) g++;
                            if (g < cs_end && *g == 'R') q = g + 1;
                        }
                    } else {
                        q++;
                    }
                }
                while (q < cs_end && pdf_tok_is_ws(*q)) q++;
                if (q < cs_end && *q == '<') {
                    q++;
                    while (q < cs_end && *q != '>' && pal_n + 3 <= 768) {
                        int hi = pdf_hex_val(*q);
                        if (hi < 0) break;
                        int lo = (q + 1 < cs_end) ? pdf_hex_val(q[1]) : -1;
                        palette[pal_n++] = (unsigned char)((hi << 4) | (lo < 0 ? 0 : lo));
                        q += (lo < 0) ? 1 : 2;
                    }
                } else if (q < cs_end && isdigit((unsigned char)*q) && ctx->doc) {
                    const char* pobj = pdf_get_object_data(ctx->doc, atoi(q));
                    if (pobj) {
                        char* pd = NULL;
                        size_t pl = 0;
                        pdf_extract_stream_doc(ctx->doc, pobj, &pd, &pl);
                        if (pd && pl > 0) {
                            size_t take = pl > 768 ? 768 : pl;
                            memcpy(palette, pd, take);
                            pal_n = (int)take;
                        }
                        free(pd);
                    }
                }
            }
            free(owned_cs);
        }

        if (ncomp == 0) {
            size_t row3 = (((size_t)w * 3 * (size_t)bpc) + 7) / 8;
            size_t row1 = (((size_t)w * 1 * (size_t)bpc) + 7) / 8;
            size_t row4 = (((size_t)w * 4 * (size_t)bpc) + 7) / 8;
            if (row1 > 0 && img_len >= row1 * (size_t)h && img_len < row3 * (size_t)h) {
                ncomp = 1;
            } else if (row4 > 0 && img_len >= row4 * (size_t)h) {
                ncomp = 4;
            } else {
                ncomp = 3;
            }
        }

        DBG_LOG("pdf_draw_image_object: samples (%dx%d) bpc=%d ncomp=%d indexed=%d pal_n=%d ndec=%d d0=%.2f d1=%.2f",
                w, h, bpc, ncomp, indexed, pal_n, ndec,
                ndec >= 1 ? decode[0] : 0.0, ndec >= 2 ? decode[1] : 1.0);

        if (w > 0 && h > 0) {
            rgba = pdf_decode_image_samples((const unsigned char*)img_stream, img_len,
                                            w, h, bpc, ncomp, indexed, palette, pal_n,
                                            ndec > 0 ? decode : NULL);
            if (rgba) {
                iw = w;
                ih = h;
            }
        }
    }

    free(img_stream);
    if (!rgba || iw <= 0 || ih <= 0) {
        DBG_LOG("pdf_draw_image_object: failed to produce RGBA pixels");
        free(rgba);
        return;
    }

    int sw = 0, sh = 0;
    unsigned char* alpha = pdf_load_smask(ctx->doc, xobj, &sw, &sh);
    if (alpha && sw > 0 && sh > 0) {
        for (int y = 0; y < ih; y++) {
            int sy = y * sh / ih;
            if (sy >= sh) sy = sh - 1;
            for (int x = 0; x < iw; x++) {
                int sx = x * sw / iw;
                if (sx >= sw) sx = sw - 1;
                rgba[((size_t)y * (size_t)iw + (size_t)x) * 4 + 3] =
                    alpha[(size_t)sy * (size_t)sw + (size_t)sx];
            }
        }
    }
    free(alpha);

    pdf_blit_image(ctx, gs, rgba, iw, ih);
}
/* ================= Scanner & Content Stream Interpreter ================= */

static void pdf_scanner_skip_ws(PdfScanner* sc) {
    while (sc->p < sc->end) {
        char c = *sc->p;
        if (c == '%') {
            while (sc->p < sc->end && *sc->p != '\n' && *sc->p != '\r') sc->p++;
        } else if (pdf_tok_is_ws(c)) {
            sc->p++;
        } else {
            break;
        }
    }
}

static int pdf_scan_token(PdfScanner* sc, PdfOperand* op, char* opname, int opname_max) {
    op->type = (PdfOperandType)0;
    op->num = 0.0;
    op->str[0] = '\0';
    op->str_len = 0;
    opname[0] = '\0';
    pdf_scanner_skip_ws(sc);
    if (sc->p >= sc->end) return PDF_TOK_EOF;
    char c = *sc->p;

    if (c == '(') {
        sc->p++;
        int len = 0, depth = 1;
        while (sc->p < sc->end && len < (int)sizeof(op->str) - 1) {
            char ch = *sc->p++;
            if (ch == '\\' && sc->p < sc->end) {
                char e = *sc->p++;
                if (e == 'n') op->str[len++] = '\n';
                else if (e == 'r') op->str[len++] = '\r';
                else if (e == 't') op->str[len++] = '\t';
                else if (e == 'b' || e == 'f') op->str[len++] = ' ';
                else if (e >= '0' && e <= '7') {
                    int v = e - '0', k = 0;
                    while (k < 2 && sc->p < sc->end && *sc->p >= '0' && *sc->p <= '7') {
                        v = v * 8 + (*sc->p - '0');
                        sc->p++;
                        k++;
                    }
                    op->str[len++] = (char)(v & 0xFF);
                } else op->str[len++] = e;
            } else if (ch == '(') {
                depth++;
                op->str[len++] = ch;
            } else if (ch == ')') {
                depth--;
                if (depth == 0) break;
                op->str[len++] = ch;
            } else op->str[len++] = ch;
        }
        op->str[len] = '\0';
        op->str_len = len;
        op->type = PDF_OPND_STR;
        return PDF_TOK_STR;
    }

    if (c == '<' && sc->p + 1 < sc->end && sc->p[1] == '<') { sc->p += 2; return PDF_TOK_DICT_OPEN; }
    if (c == '>' && sc->p + 1 < sc->end && sc->p[1] == '>') { sc->p += 2; return PDF_TOK_DICT_CLOSE; }
    if (c == '<') {
        sc->p++;
        int len = 0, hi = -1;
        while (sc->p < sc->end && len < (int)sizeof(op->str) - 1) {
            char ch = *sc->p++;
            if (ch == '>') break;
            int v = pdf_hex_val(ch);
            if (v < 0) continue;
            if (hi < 0) hi = v;
            else { op->str[len++] = (char)((hi << 4) | v); hi = -1; }
        }
        if (hi >= 0 && len < (int)sizeof(op->str) - 1) op->str[len++] = (char)(hi << 4);
        op->str[len] = '\0';
        op->str_len = len;
        op->type = PDF_OPND_STR;
        return PDF_TOK_STR;
    }
    if (c == '>') { sc->p++; return PDF_TOK_DICT_CLOSE; }
    if (c == '[') { sc->p++; return PDF_TOK_ARR_OPEN; }
    if (c == ']') { sc->p++; return PDF_TOK_ARR_CLOSE; }
    if (c == '{' || c == '}') { sc->p++; return PDF_TOK_OP; }

    if (c == '/') {
        sc->p++;
        int len = 0;
        while (sc->p < sc->end && !pdf_tok_is_delim(*sc->p) && len < (int)sizeof(op->str) - 1) {
            if (*sc->p == '#' && sc->p + 2 < sc->end) {
                int h1 = pdf_hex_val(sc->p[1]), h2 = pdf_hex_val(sc->p[2]);
                if (h1 >= 0 && h2 >= 0) { op->str[len++] = (char)((h1 << 4) | h2); sc->p += 3; continue; }
            }
            op->str[len++] = *sc->p++;
        }
        op->str[len] = '\0';
        op->str_len = len;
        op->type = PDF_OPND_NAME;
        return PDF_TOK_NAME;
    }

    if ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.') {
        char buf[64];
        int len = 0;
        while (sc->p < sc->end && len < 63 &&
               ((*sc->p >= '0' && *sc->p <= '9') || *sc->p == '+' || *sc->p == '-' ||
                *sc->p == '.' || *sc->p == 'e' || *sc->p == 'E')) {
            buf[len++] = *sc->p++;
        }
        buf[len] = '\0';
        op->num = atof(buf);
        op->type = PDF_OPND_NUM;
        return PDF_TOK_NUM;
    }

    {
        int len = 0;
        while (sc->p < sc->end && !pdf_tok_is_delim(*sc->p) && len < opname_max - 1) {
            opname[len++] = *sc->p++;
        }
        opname[len] = '\0';
        return PDF_TOK_OP;
    }
}

static char* pdf_inline_filter_data(const char* filters, const char* data, size_t len,
                                    size_t* out_len) {
    *out_len = 0;
    if (!data || len == 0) return NULL;

    unsigned char* cur = (unsigned char*)malloc(len + 1);
    if (!cur) return NULL;
    memcpy(cur, data, len);
    cur[len] = 0;
    size_t cur_len = len;

    if (filters && filters[0]) {
        char fcopy[256];
        snprintf(fcopy, sizeof(fcopy), "%s", filters);
        char* p = fcopy;
        while (*p) {
            while (*p == '|' || *p == ' ' || *p == '\t' || *p == '/') p++;
            if (!*p) break;
            char* start = p;
            while (*p && *p != '|' && *p != ' ' && *p != '\t' && *p != '/') p++;
            char saved = *p;
            *p = '\0';
            if (start[0] && strncmp(start, "CS:", 3) != 0) {
                size_t next_len = 0;
                unsigned char* next_buf = pdf_apply_single_filter(NULL, NULL, NULL,
                                                                  start, cur, cur_len, &next_len);
                free(cur);
                if (!next_buf) {
                    return NULL;
                }
                cur = next_buf;
                cur_len = next_len;
            }
            *p = saved;
            if (!saved) break;
            p++;
        }
    } else {
        size_t uncomp_len = 0;
        void* uncomp = tinfl_decompress_mem_to_heap(cur, cur_len, &uncomp_len, 0);
        if (uncomp && uncomp_len > 0) {
            unsigned char* buf = (unsigned char*)realloc(uncomp, uncomp_len + 1);
            if (buf) {
                buf[uncomp_len] = 0;
                free(cur);
                *out_len = uncomp_len;
                return (char*)buf;
            }
            free(uncomp);
        } else if (uncomp) {
            free(uncomp);
        }
    }

    *out_len = cur_len;
    return (char*)cur;
}

static void pdf_draw_inline_image(PdfRendCtx* ctx, PdfGState* gs, PdfScanner* sc) {
    if (!ctx->hdc) return;

    char cur_key[32] = "";
    int is_key = 1;
    int iw = 0, ih = 0, ibpc = 8, ncomp = 0;
    char filters[128] = "";
    double img_dec[8];
    int ndec = 0;
    int done = 0;

    while (!done) {
        PdfOperand bop;
        char bopname[32];
        int tok = pdf_scan_token(sc, &bop, bopname, (int)sizeof(bopname));
        if (tok == PDF_TOK_OP) {
            if (!strcmp(bopname, "ID") || !strcmp(bopname, "EI")) break;
            if (bopname[0] == '\0') continue;
            break;
        }
        if (tok == PDF_TOK_ARR_OPEN) {
            char first_name[32] = "";
            double nums[16];
            int nnum = 0;
            for (;;) {
                PdfOperand aop;
                char aname[32];
                int at = pdf_scan_token(sc, &aop, aname, (int)sizeof(aname));
                if (at == PDF_TOK_ARR_CLOSE) break;
                if (at == PDF_TOK_EOF) { done = 1; break; }
                if (at == PDF_TOK_NAME && first_name[0] == '\0') {
                    snprintf(first_name, sizeof(first_name), "%s", aop.str);
                }
                if (at == PDF_TOK_NUM && nnum < 16) nums[nnum++] = aop.num;
            }
            if (!is_key && !strcmp(cur_key, "F") && first_name[0]) {
                snprintf(filters, sizeof(filters), "%s", first_name);
            } else if (!is_key && !strcmp(cur_key, "CS") && first_name[0]) {
                snprintf(filters + strlen(filters), sizeof(filters) - strlen(filters),
                         "|CS:%s", first_name);
            } else if (!is_key && !strcmp(cur_key, "D") && nnum > 0) {
                int take = nnum < 8 ? nnum : 8;
                memcpy(img_dec, nums, (size_t)take * sizeof(double));
                ndec = take;
            }
            is_key = 1;
            if (done) break;
            continue;
        }
        if (tok != PDF_TOK_NAME && tok != PDF_TOK_NUM && tok != PDF_TOK_STR) {
            break;
        }
        if (is_key) {
            if (tok == PDF_TOK_NAME) {
                snprintf(cur_key, sizeof(cur_key), "%s", bop.str);
            } else {
                cur_key[0] = '\0';
            }
        } else if (cur_key[0]) {
            if (!strcmp(cur_key, "W") && tok == PDF_TOK_NUM) {
                iw = (int)bop.num;
            } else if (!strcmp(cur_key, "H") && tok == PDF_TOK_NUM) {
                ih = (int)bop.num;
            } else if (!strcmp(cur_key, "BPC") && tok == PDF_TOK_NUM) {
                ibpc = (int)bop.num;
            } else if (!strcmp(cur_key, "F") && tok == PDF_TOK_NAME) {
                snprintf(filters, sizeof(filters), "%s", bop.str);
            } else if (!strcmp(cur_key, "CS") && tok == PDF_TOK_NAME) {
                snprintf(filters + strlen(filters), sizeof(filters) - strlen(filters),
                         "|CS:%s", bop.str);
            }
        }
        is_key = !is_key;
    }
    if (iw <= 0 || ih <= 0 || iw > 8192 || ih > 8192) return;

    const char* dstart = sc->p;
    if (dstart < sc->end &&
        (*dstart == '\r' || *dstart == '\n' || *dstart == ' ' ||
         *dstart == '\t' || *dstart == '\f' || *dstart == '\0')) dstart++;
    const char* q = dstart;
    const char* dend = sc->end;
    while (q + 1 < dend) {
        if (q[0] == 'E' && q[1] == 'I' &&
            (q == dstart || (q[-1] == '\n' || q[-1] == '\r' || q[-1] == ' ')) &&
            (q + 2 >= dend || q[2] == '\n' || q[2] == '\r' || q[2] == ' ')) {
            dend = q;
            break;
        }
        q++;
    }
    sc->p = (q + 2 <= sc->end) ? q + 2 : sc->end;

    size_t raw_len = 0;
    char* raw = pdf_inline_filter_data(filters, dstart, (size_t)(dend - dstart), &raw_len);
    if (!raw || raw_len == 0) {
        free(raw);
        return;
    }

    int use_stbi = (strstr(filters, "DCT") != NULL || strstr(filters, "JPX") != NULL ||
                    strstr(filters, "JBIG") != NULL);
    int n = 0, ic;
    unsigned char* rgba = NULL;
    if (use_stbi) {
        unsigned char* dec = stbi_load_from_memory((const unsigned char*)raw, (int)raw_len,
                                                   &iw, &ih, &ic, 4);
        if (dec && (iw <= 0 || ih <= 0 || iw > 8192 || ih > 8192)) {
            stbi_image_free(dec);
            dec = NULL;
            iw = 0;
            ih = 0;
        }
        if (dec) {
            unsigned char* copy = (unsigned char*)malloc((size_t)iw * (size_t)ih * 4 + 1);
            if (copy) {
                memcpy(copy, dec, (size_t)iw * (size_t)ih * 4);
                rgba = copy;
            }
            stbi_image_free(dec);
        }
    }
    if (!rgba) {
        if (strstr(filters, "CS:G") || strstr(filters, "DeviceGray")) n = 1;
        else if (strstr(filters, "CS:CMYK") || strstr(filters, "DeviceCMYK")) n = 4;
        else if (strstr(filters, "CS:RGB") || strstr(filters, "DeviceRGB")) n = 3;
        else n = 3;
        if (ibpc != 1 && ibpc != 2 && ibpc != 4 && ibpc != 8) ibpc = 8;
        rgba = pdf_decode_image_samples((const unsigned char*)raw, raw_len,
                                        iw, ih, ibpc, n, 0, NULL, 0,
                                        ndec ? img_dec : NULL);
    }
    free(raw);
    if (rgba) pdf_blit_image(ctx, gs, rgba, iw, ih);
}

static void pdf_exec_do(PdfRendCtx* ctx, PdfInterp* in, const char* xobj_name, int depth) {
    if (!ctx || !in || !xobj_name || !xobj_name[0] || depth > 8) return;

    PdfGState* gs = &in->gs[in->gs_top];
    int xobj_id = 0;
    for (int i = 0; i < ctx->xobj_count; i++) {
        if (strcmp(ctx->xobjs[i].name, xobj_name) == 0) {
            xobj_id = ctx->xobjs[i].obj_id;
            break;
        }
    }
    if (xobj_id <= 0) {
        DBG_LOG("pdf_exec_do: name='%s' not found in ctx->xobjs (count=%d)",
                xobj_name, ctx->xobj_count);
        return;
    }

    const char* xobj = pdf_get_object_data(ctx->doc, xobj_id);
    if (!xobj) {
        DBG_LOG("pdf_exec_do: obj %d not found", xobj_id);
        return;
    }

    DBG_LOG("pdf_exec_do: name='%s' -> obj %d depth=%d", xobj_name, xobj_id, depth);

    if (strstr(xobj, "/Subtype /Form") || strstr(xobj, "/Subtype/Form")) {
        char* form_stream = NULL;
        size_t form_len = 0;
        pdf_extract_stream_doc(ctx->doc, xobj, &form_stream, &form_len);
        if (!form_stream || form_len == 0) {
            free(form_stream);
            return;
        }

        int pushed = 0;
        if (in->gs_top < PDF_GSTATE_STACK - 1) {
            in->gs[in->gs_top + 1] = in->gs[in->gs_top];
            in->gs_top++;
            pushed = 1;
        }
        int saved_dc = ctx->hdc ? SaveDC(ctx->hdc) : 0;

        const char* mtx = strstr(xobj, "/Matrix");
        if (mtx) {
            const char* lb = strchr(mtx, '[');
            if (lb) {
                double fm[6];
                if (sscanf(lb, "[%lf %lf %lf %lf %lf %lf",
                           &fm[0], &fm[1], &fm[2], &fm[3],
                           &fm[4], &fm[5]) == 6) {
                    PdfGState* fgs = &in->gs[in->gs_top];
                    double outm[6];
                    pdf_mat_mul(fm, fgs->ctm, outm);
                    memcpy(fgs->ctm, outm, sizeof(outm));
                }
            }
        }
        const char* bb = strstr(xobj, "/BBox");
        if (bb && ctx->hdc) {
            const char* lb = strchr(bb, '[');
            if (lb) {
                double bx[4];
                if (sscanf(lb, "[%lf %lf %lf %lf",
                           &bx[0], &bx[1], &bx[2], &bx[3]) == 4) {
                    double minx = 1e18, miny = 1e18, maxx = -1e18, maxy = -1e18;
                    for (int ci = 0; ci < 4; ci++) {
                        double cx = (ci & 1) ? bx[2] : bx[0];
                        double cy = (ci & 2) ? bx[3] : bx[1];
                        double ux, uy;
                        pdf_ctm_apply(in->gs[in->gs_top].ctm, cx, cy, &ux, &uy);
                        if (ux < minx) minx = ux;
                        if (ux > maxx) maxx = ux;
                        if (uy < miny) miny = uy;
                        if (uy > maxy) maxy = uy;
                    }
                    int cl = (int)(ctx->dev_x + minx * ctx->scale_x + 0.5);
                    int cr = (int)(ctx->dev_x + maxx * ctx->scale_x + 0.5);
                    int ct = (int)(ctx->dev_y + ctx->dev_h - maxy * ctx->scale_y + 0.5);
                    int cb = (int)(ctx->dev_y + ctx->dev_h - miny * ctx->scale_y + 0.5);
                    if (cr > cl && cb > ct) {
                        IntersectClipRect(ctx->hdc, cl, ct, cr, cb);
                    }
                }
            }
        }

        PdfRendCtx sub = *ctx;
        PdfResEntry local_xobjs[PDF_MAX_RES_ENTRIES];
        int local_count = 0;
        pdf_parse_res_map(ctx->doc, xobj, "/XObject", local_xobjs, &local_count, PDF_MAX_RES_ENTRIES);
        if (local_count > 0) {
            int merged = 0;
            for (int i = 0; i < local_count && merged < PDF_MAX_RES_ENTRIES; i++) {
                sub.xobjs[merged++] = local_xobjs[i];
            }
            for (int i = 0; i < ctx->xobj_count && merged < PDF_MAX_RES_ENTRIES; i++) {
                int dup = 0;
                for (int j = 0; j < local_count; j++) {
                    if (strcmp(sub.xobjs[j].name, ctx->xobjs[i].name) == 0) {
                        dup = 1;
                        break;
                    }
                }
                if (!dup) sub.xobjs[merged++] = ctx->xobjs[i];
            }
            sub.xobj_count = merged;
        }

        PdfResEntry local_fonts[PDF_MAX_RES_ENTRIES];
        int local_font_count = 0;
        pdf_parse_res_map(ctx->doc, xobj, "/Font", local_fonts, &local_font_count, PDF_MAX_RES_ENTRIES);
        if (local_font_count > 0) {
            memcpy(sub.fonts, local_fonts, (size_t)local_font_count * sizeof(PdfResEntry));
            sub.font_count = local_font_count;
        }

        PdfResEntry local_egs[PDF_MAX_RES_ENTRIES];
        int local_eg_count = 0;
        pdf_parse_res_map(ctx->doc, xobj, "/ExtGState", local_egs, &local_eg_count, PDF_MAX_RES_ENTRIES);
        if (local_eg_count > 0) {
            memcpy(sub.egs, local_egs, (size_t)local_eg_count * sizeof(PdfResEntry));
            sub.egs_count = local_eg_count;
        }

        PdfResEntry local_sh[PDF_MAX_RES_ENTRIES];
        int local_sh_count = 0;
        pdf_parse_res_map(ctx->doc, xobj, "/Shading", local_sh, &local_sh_count, PDF_MAX_RES_ENTRIES);
        if (local_sh_count > 0) {
            memcpy(sub.shadings, local_sh, (size_t)local_sh_count * sizeof(PdfResEntry));
            sub.shading_count = local_sh_count;
        }

        pdf_interpret_stream(&sub, form_stream, form_len, depth + 1);

        if (saved_dc && ctx->hdc) RestoreDC(ctx->hdc, saved_dc);
        if (pushed) in->gs_top--;
        free(form_stream);
        return;
    }

    if (strstr(xobj, "/Subtype /Image") || strstr(xobj, "/Subtype/Image") ||
        strstr(xobj, "/DCTDecode") || strstr(xobj, "/JPXDecode")) {
        pdf_draw_image_object(ctx, gs, xobj);
    }
}

static void pdf_exec_op(PdfRendCtx* ctx, PdfInterp* in, const char* op, int depth) {
    PdfGState* gs = &in->gs[in->gs_top];
    PdfOperand* ops = in->ops;
    int nops = in->nops;

    if (!strcmp(op, "q")) {
        if (ctx->hdc) SaveDC(ctx->hdc);
        if (in->gs_top < PDF_GSTATE_STACK - 1) {
            in->gs[in->gs_top + 1] = in->gs[in->gs_top];
            in->gs_top++;
        }
    } else if (!strcmp(op, "Q")) {
        if (in->gs_top > 0) in->gs_top--;
        if (ctx->hdc) RestoreDC(ctx->hdc, -1);
    } else if (!strcmp(op, "cm")) {
        if (nops >= 6) {
            double m[6], outm[6];
            m[0] = ops[nops - 6].num; m[1] = ops[nops - 5].num;
            m[2] = ops[nops - 4].num; m[3] = ops[nops - 3].num;
            m[4] = ops[nops - 2].num; m[5] = ops[nops - 1].num;
            pdf_mat_mul(m, gs->ctm, outm);
            memcpy(gs->ctm, outm, sizeof(outm));
        }
    } else if (!strcmp(op, "w")) {
        if (nops >= 1) gs->lw = ops[nops - 1].num;
    } else if (!strcmp(op, "rg")) {
        if (nops >= 3) {
            gs->fill[0] = pdf_clamp01(ops[nops - 3].num);
            gs->fill[1] = pdf_clamp01(ops[nops - 2].num);
            gs->fill[2] = pdf_clamp01(ops[nops - 1].num);
        }
    } else if (!strcmp(op, "RG")) {
        if (nops >= 3) {
            gs->stroke[0] = pdf_clamp01(ops[nops - 3].num);
            gs->stroke[1] = pdf_clamp01(ops[nops - 2].num);
            gs->stroke[2] = pdf_clamp01(ops[nops - 1].num);
        }
    } else if (!strcmp(op, "g")) {
        if (nops >= 1) {
            double v = pdf_clamp01(ops[nops - 1].num);
            gs->fill[0] = gs->fill[1] = gs->fill[2] = v;
        }
    } else if (!strcmp(op, "G")) {
        if (nops >= 1) {
            double v = pdf_clamp01(ops[nops - 1].num);
            gs->stroke[0] = gs->stroke[1] = gs->stroke[2] = v;
        }
    } else if (!strcmp(op, "k")) {
        if (nops >= 4) {
            double c = pdf_clamp01(ops[nops - 4].num), m2 = pdf_clamp01(ops[nops - 3].num);
            double y = pdf_clamp01(ops[nops - 2].num), k = pdf_clamp01(ops[nops - 1].num);
            gs->fill[0] = pdf_clamp01((1.0 - c) * (1.0 - k));
            gs->fill[1] = pdf_clamp01((1.0 - m2) * (1.0 - k));
            gs->fill[2] = pdf_clamp01((1.0 - y) * (1.0 - k));
        }
    } else if (!strcmp(op, "K")) {
        if (nops >= 4) {
            double c = pdf_clamp01(ops[nops - 4].num), m2 = pdf_clamp01(ops[nops - 3].num);
            double y = pdf_clamp01(ops[nops - 2].num), k = pdf_clamp01(ops[nops - 1].num);
            gs->stroke[0] = pdf_clamp01((1.0 - c) * (1.0 - k));
            gs->stroke[1] = pdf_clamp01((1.0 - m2) * (1.0 - k));
            gs->stroke[2] = pdf_clamp01((1.0 - y) * (1.0 - k));
        }
    } else if (!strcmp(op, "sc") || !strcmp(op, "scn")) {
        if (nops >= 3) {
            gs->fill[0] = pdf_clamp01(ops[nops - 3].num);
            gs->fill[1] = pdf_clamp01(ops[nops - 2].num);
            gs->fill[2] = pdf_clamp01(ops[nops - 1].num);
        } else if (nops >= 1) {
            double v = pdf_clamp01(ops[nops - 1].num);
            gs->fill[0] = gs->fill[1] = gs->fill[2] = v;
        }
    } else if (!strcmp(op, "SC") || !strcmp(op, "SCN")) {
        if (nops >= 3) {
            gs->stroke[0] = pdf_clamp01(ops[nops - 3].num);
            gs->stroke[1] = pdf_clamp01(ops[nops - 2].num);
            gs->stroke[2] = pdf_clamp01(ops[nops - 1].num);
        } else if (nops >= 1) {
            double v = pdf_clamp01(ops[nops - 1].num);
            gs->stroke[0] = gs->stroke[1] = gs->stroke[2] = v;
        }
    } else if (!strcmp(op, "gs")) {
        if (nops >= 1 && ops[nops - 1].type == PDF_OPND_NAME) {
            int gid = pdf_find_res(ctx->egs, ctx->egs_count, ops[nops - 1].str);
            if (gid > 0) {
                const char* gobj = pdf_get_object_data(ctx->doc, gid);
                if (gobj) {
                    const char* ca = strstr(gobj, "/ca");
                    if (ca && (ca[3] == ' ' || ca[3] == '\t' || ca[3] == '\n' ||
                               ca[3] == '\r')) {
                        gs->alpha = pdf_clamp01(atof(ca + 3));
                    }
                }
            }
        }
    } else if (!strcmp(op, "Tc")) {
        if (nops >= 1) gs->tc = ops[nops - 1].num;
    } else if (!strcmp(op, "Tr")) {
        if (nops >= 1) {
            int m = (int)ops[nops - 1].num;
            if (m >= 0 && m <= 7) gs->tr = m;
        }
    } else if (!strcmp(op, "Tw")) {
        if (nops >= 1) gs->tw = ops[nops - 1].num;
    } else if (!strcmp(op, "Tz")) {
        if (nops >= 1 && ops[nops - 1].num != 0.0) gs->tz = ops[nops - 1].num;
    } else if (!strcmp(op, "J") || !strcmp(op, "j") || !strcmp(op, "M") || !strcmp(op, "ri") ||
               !strcmp(op, "i") || !strcmp(op, "Ts")) {
    } else if (!strcmp(op, "m")) {
        if (nops >= 2) {
            in->path.closed = 0;
            in->last_x = ops[nops - 2].num;
            in->last_y = ops[nops - 1].num;
            pdf_path_add_point_ex(&in->path, gs->ctm, in->last_x, in->last_y, 1, 0);
        }
    } else if (!strcmp(op, "l")) {
        if (nops >= 2) {
            in->last_x = ops[nops - 2].num;
            in->last_y = ops[nops - 1].num;
            pdf_path_add_point_ex(&in->path, gs->ctm, in->last_x, in->last_y, 0, 0);
        }
    } else if (!strcmp(op, "c")) {
        if (nops >= 6) {
            double x1 = ops[nops - 6].num, y1 = ops[nops - 5].num;
            double x2 = ops[nops - 4].num, y2 = ops[nops - 3].num;
            double x3 = ops[nops - 2].num, y3 = ops[nops - 1].num;
            double x0 = in->last_x, y0 = in->last_y;
            int step;
            for (step = 1; step <= 8; step++) {
                double t = step / 8.0, mt = 1.0 - t;
                double bx = mt * mt * mt * x0 + 3.0 * mt * mt * t * x1 + 3.0 * mt * t * t * x2 + t * t * t * x3;
                double by = mt * mt * mt * y0 + 3.0 * mt * mt * t * y1 + 3.0 * mt * t * t * y2 + t * t * t * y3;
                pdf_path_add_point_ex(&in->path, gs->ctm, bx, by, 0, 0);
            }
            in->last_x = x3;
            in->last_y = y3;
        }
    } else if (!strcmp(op, "y")) {
        if (nops >= 4) {
            double x2 = ops[nops - 4].num, y2 = ops[nops - 3].num;
            double x3 = ops[nops - 2].num, y3 = ops[nops - 1].num;
            double x0 = in->last_x, y0 = in->last_y;
            int step;
            for (step = 1; step <= 8; step++) {
                double t = step / 8.0, mt = 1.0 - t;
                double bx = mt * mt * mt * x0 + 3.0 * mt * mt * t * x0 +
                            3.0 * mt * t * t * x2 + t * t * t * x3;
                double by = mt * mt * mt * y0 + 3.0 * mt * mt * t * y0 +
                            3.0 * mt * t * t * y2 + t * t * t * y3;
                pdf_path_add_point_ex(&in->path, gs->ctm, bx, by, 0, 0);
            }
            in->last_x = x3;
            in->last_y = y3;
        }
    } else if (!strcmp(op, "re")) {
        if (nops >= 4) {
            double rx = ops[nops - 4].num, ry = ops[nops - 3].num;
            double rw = ops[nops - 2].num, rh = ops[nops - 1].num;
            in->path.closed = 1;
            pdf_path_add_point_ex(&in->path, gs->ctm, rx, ry, 1, 1);
            pdf_path_add_point_ex(&in->path, gs->ctm, rx + rw, ry, 0, 1);
            pdf_path_add_point_ex(&in->path, gs->ctm, rx + rw, ry + rh, 0, 1);
            pdf_path_add_point_ex(&in->path, gs->ctm, rx, ry + rh, 0, 1);
            in->last_x = rx;
            in->last_y = ry;
        }
    } else if (!strcmp(op, "h")) {
        in->path.closed = 1;
        for (int k = in->path.count - 1; k >= 0; k--) {
            in->path.sub_closed[k] = 1;
            if (in->path.sub_break[k]) break;
        }
    } else if (!strcmp(op, "S") || !strcmp(op, "s")) {
        if (op[0] == 's') {
            in->path.closed = 1;
            for (int k = in->path.count - 1; k >= 0; k--) {
                in->path.sub_closed[k] = 1;
                if (in->path.sub_break[k]) break;
            }
        }
        pdf_paint_path(ctx, gs, &in->path, 0, 1, 0);
        memset(&in->path, 0, sizeof(in->path));
    } else if (!strcmp(op, "f") || !strcmp(op, "F") || !strcmp(op, "f*")) {
        pdf_paint_path(ctx, gs, &in->path, 1, 0, op[1] == '*');
        memset(&in->path, 0, sizeof(in->path));
    } else if (!strcmp(op, "B") || !strcmp(op, "B*")) {
        pdf_paint_path(ctx, gs, &in->path, 1, 1, op[1] == '*');
        memset(&in->path, 0, sizeof(in->path));
    } else if (!strcmp(op, "b") || !strcmp(op, "b*")) {
        in->path.closed = 1;
        for (int k = in->path.count - 1; k >= 0; k--) {
            in->path.sub_closed[k] = 1;
            if (in->path.sub_break[k]) break;
        }
        pdf_paint_path(ctx, gs, &in->path, 1, 1, op[1] == '*');
        memset(&in->path, 0, sizeof(in->path));
    } else if (!strcmp(op, "n")) {
        memset(&in->path, 0, sizeof(in->path));
    } else if (!strcmp(op, "W") || !strcmp(op, "W*")) {
        if (ctx->hdc && in->path.count == 4) {
            double minx = 1e18, miny = 1e18, maxx = -1e18, maxy = -1e18;
            int i, axis = 1;
            for (i = 0; i < 4; i++) {
                if (in->path.px[i] < minx) minx = in->path.px[i];
                if (in->path.px[i] > maxx) maxx = in->path.px[i];
                if (in->path.py[i] < miny) miny = in->path.py[i];
                if (in->path.py[i] > maxy) maxy = in->path.py[i];
            }
            for (i = 0; i < 4 && axis; i++) {
                if ((in->path.px[i] != minx && in->path.px[i] != maxx) ||
                    (in->path.py[i] != miny && in->path.py[i] != maxy)) axis = 0;
            }
            if (axis && maxx > minx && maxy > miny) {
                int l = (int)(ctx->dev_x + minx * ctx->scale_x + 0.5);
                int r = (int)(ctx->dev_x + maxx * ctx->scale_x + 0.5);
                int t = (int)(ctx->dev_y + ctx->dev_h - maxy * ctx->scale_y + 0.5);
                int b = (int)(ctx->dev_y + ctx->dev_h - miny * ctx->scale_y + 0.5);
                if (r > l && b > t) IntersectClipRect(ctx->hdc, l, t, r, b);
            }
        } else if (ctx->hdc && in->path.count >= 3) {
            POINT cpts[64];
            int cn = in->path.count < 64 ? in->path.count : 64;
            int i;
            for (i = 0; i < cn; i++) {
                cpts[i].x = (int)(ctx->dev_x + in->path.px[i] * ctx->scale_x + 0.5);
                cpts[i].y = (int)(ctx->dev_y + ctx->dev_h - in->path.py[i] * ctx->scale_y + 0.5);
            }
            HRGN rgn = CreatePolygonRgn(cpts, cn, WINDING);
            if (rgn) {
                ExtSelectClipRgn(ctx->hdc, rgn, RGN_AND);
                DeleteObject(rgn);
            }
        }
    } else if (!strcmp(op, "BT")) {
        memset(gs->tm, 0, sizeof(gs->tm));
        gs->tm[0] = gs->tm[3] = 1.0;
        memcpy(gs->tlm, gs->tm, sizeof(gs->tm));
    } else if (!strcmp(op, "ET")) {
    } else if (!strcmp(op, "Tf")) {
        if (nops >= 2) {
            gs->font_size = ops[nops - 1].num;
            gs->font_bold = 0;
            gs->two_byte = 0;
            gs->embedded = NULL;
            in->touni_count = 0;
            if (ops[nops - 2].type == PDF_OPND_NAME) {
                int fid = pdf_find_res(ctx->fonts, ctx->font_count, ops[nops - 2].str);
                if (fid > 0) {
                    int bold = 0;
                    pdf_font_info_from_obj(ctx->doc, fid, &bold);
                    gs->font_bold = bold;
                    const char* fobj = pdf_get_object_data(ctx->doc, fid);
                    if (fobj) {
                        pdf_font_face_name(fobj, gs->face, (int)sizeof(gs->face));
                        if (strstr(fobj, "/Type0") || strstr(fobj, "/Identity-H") ||
                            strstr(fobj, "/Identity-UCS2")) {
                            gs->two_byte = 1;
                        }
                    }
                    int ff2 = pdf_font_file2_id(ctx->doc, fid);
                    if (ff2 > 0) gs->embedded = pdf_find_embedded_font(ctx->doc, ff2);
                    in->touni_count = pdf_parse_touni(ctx->doc, fid, in->touni, PDF_TOUNI_MAX);
                }
            }
        }
    } else if (!strcmp(op, "Td")) {
        if (nops >= 2) {
            gs->tlm[4] += ops[nops - 2].num;
            gs->tlm[5] += ops[nops - 1].num;
            memcpy(gs->tm, gs->tlm, sizeof(gs->tm));
        }
    } else if (!strcmp(op, "TD")) {
        if (nops >= 2) {
            gs->tl = -ops[nops - 1].num;
            gs->tlm[4] += ops[nops - 2].num;
            gs->tlm[5] += ops[nops - 1].num;
            memcpy(gs->tm, gs->tlm, sizeof(gs->tm));
        }
    } else if (!strcmp(op, "Tm")) {
        if (nops >= 6) {
            gs->tm[0] = ops[nops - 6].num;
            gs->tm[1] = ops[nops - 5].num;
            gs->tm[2] = ops[nops - 4].num;
            gs->tm[3] = ops[nops - 3].num;
            gs->tm[4] = ops[nops - 2].num;
            gs->tm[5] = ops[nops - 1].num;
            memcpy(gs->tlm, gs->tm, sizeof(gs->tm));
        }
    } else if (!strcmp(op, "TL")) {
        if (nops >= 1) gs->tl = ops[nops - 1].num;
    } else if (!strcmp(op, "T*")) {
        gs->tlm[5] -= gs->tl;
        memcpy(gs->tm, gs->tlm, sizeof(gs->tm));
    } else if (!strcmp(op, "Tj") || !strcmp(op, "'") || !strcmp(op, "\"")) {
        if (op[0] != 'T') {
            gs->tlm[5] -= gs->tl;
            memcpy(gs->tm, gs->tlm, sizeof(gs->tm));
        }
        if (op[0] == '"' && nops >= 3) {
            gs->tw = ops[nops - 3].num;
            gs->tc = ops[nops - 2].num;
        }
        int i;
        for (i = nops - 1; i >= 0; i--) {
            if (ops[i].type == PDF_OPND_STR) {
                double adv = pdf_draw_text(ctx, gs, ops[i].str, ops[i].str_len,
                                           in->touni, in->touni_count);
                adv += gs->tc * (gs->two_byte ? (ops[i].str_len / 2) : ops[i].str_len);
                if (!gs->two_byte) {
                    int k;
                    for (k = 0; k < ops[i].str_len; k++) {
                        if (ops[i].str[k] == 32) adv += gs->tw;
                    }
                }
                gs->tm[4] += adv * (gs->tz / 100.0);
                break;
            }
        }
    } else if (!strcmp(op, "TJ")) {
        int i;
        for (i = in->arr_begin; i < in->arr_end && i < in->nops; i++) {
            if (in->ops[i].type == PDF_OPND_STR) {
                double adv = pdf_draw_text(ctx, gs, in->ops[i].str, in->ops[i].str_len,
                                           in->touni, in->touni_count);
                adv += gs->tc * (gs->two_byte ? (in->ops[i].str_len / 2) : in->ops[i].str_len);
                if (!gs->two_byte) {
                    int k;
                    for (k = 0; k < in->ops[i].str_len; k++) {
                        if (in->ops[i].str[k] == 32) adv += gs->tw;
                    }
                }
                gs->tm[4] += adv * (gs->tz / 100.0);
            } else if (in->ops[i].type == PDF_OPND_NUM) {
                gs->tm[4] -= in->ops[i].num / 1000.0 * gs->font_size * (gs->tz / 100.0);
            }
        }
    } else if (!strcmp(op, "sh")) {
        if (nops >= 1 && ops[nops - 1].type == PDF_OPND_NAME) {
            int sid = pdf_find_res(ctx->shadings, ctx->shading_count, ops[nops - 1].str);
            if (sid > 0) {
                const char* sobj = pdf_get_object_data(ctx->doc, sid);
                if (sobj) pdf_paint_shading(ctx, gs, sobj);
            }
        }
    } else if (!strcmp(op, "Do")) {
        if (nops >= 1 && ops[nops - 1].type == PDF_OPND_NAME) {
            pdf_exec_do(ctx, in, ops[nops - 1].str, depth);
        }
    }
}
static void pdf_interpret_stream(PdfRendCtx* ctx, const char* data, size_t len, int depth) {
    if (!ctx || !data || len == 0 || depth > 8) {
        DBG_LOG("pdf_interpret_stream: skip (ctx=%p, data=%p, len=%zu, depth=%d)",
                (void*)ctx, (const void*)data, len, depth);
        return;
    }

    PdfInterp in;
    memset(&in, 0, sizeof(in));
    in.ctx = ctx;
    in.gs_top = 0;
    memset(&in.gs[0], 0, sizeof(PdfGState));
    in.gs[0].fill[0] = in.gs[0].fill[1] = in.gs[0].fill[2] = 0.0;
    in.gs[0].stroke[0] = in.gs[0].stroke[1] = in.gs[0].stroke[2] = 0.0;
    in.gs[0].lw = 1.0;
    in.gs[0].ctm[0] = in.gs[0].ctm[3] = 1.0;
    if (ctx->use_base) memcpy(in.gs[0].ctm, ctx->base_ctm, sizeof(in.gs[0].ctm));
    in.gs[0].tm[0] = in.gs[0].tm[3] = 1.0;
    in.gs[0].tlm[0] = in.gs[0].tlm[3] = 1.0;
    in.gs[0].font_size = 10.0;
    in.gs[0].alpha = 1.0;
    in.gs[0].tz = 100.0;

    PdfScanner sc;
    sc.p = data;
    sc.end = data + len;

    char opname[64];
    PdfOperand op;
    int running = 1;
    int op_count = 0;

    while (running) {
        int tok = pdf_scan_token(&sc, &op, opname, (int)sizeof(opname));
        switch (tok) {
            case PDF_TOK_NUM:
            case PDF_TOK_STR:
            case PDF_TOK_NAME:
                if (in.dict_depth == 0 && in.nops < PDF_MAX_OPERANDS) in.ops[in.nops++] = op;
                break;
            case PDF_TOK_ARR_OPEN:
                in.arr_begin = in.nops;
                break;
            case PDF_TOK_ARR_CLOSE:
                in.arr_end = in.nops;
                break;
            case PDF_TOK_DICT_OPEN:
                in.dict_depth++;
                break;
            case PDF_TOK_DICT_CLOSE:
                if (in.dict_depth > 0) in.dict_depth--;
                break;
            case PDF_TOK_OP:
                if (opname[0] == '\0') break;
                if (!strcmp(opname, "BI")) {
                    pdf_draw_inline_image(ctx, &in.gs[in.gs_top], &sc);
                    in.nops = 0;
                    op_count++;
                    break;
                }
                if (in.dict_depth > 0) break;
                pdf_exec_op(ctx, &in, opname, depth);
                op_count++;
                in.nops = 0;
                in.arr_begin = in.arr_end = 0;
                break;
            default:
                running = 0;
                break;
        }
    }
    DBG_LOG("pdf_interpret_stream: depth=%d len=%zu executed %d ops", depth, len, op_count);
}

static void pdf_ann_write_page_body(FILE* f, const PdfVectorAnnotation* ann) {
    if (!f || !ann || !ann->shapes) return;
    for (int i = 0; i < ann->shape_count; i++) {
        const PdfAnnShape* s = &ann->shapes[i];
        if (s->ptCount < 1) continue;
        if (s->type == 2) {
            int n = s->ptCount < PDF_ANN_MAX_POINTS ? s->ptCount : PDF_ANN_MAX_POINTS;
            fprintf(f, "  CreatePen(PS_SOLID, %d, RGB(%d,%d,%d));\n",
                    s->strokeWidth > 0 ? s->strokeWidth : 1,
                    (int)GetRValue(s->stroke), (int)GetGValue(s->stroke), (int)GetBValue(s->stroke));
            fputs("  POINT pts[] = { ", f);
            for (int j = 0; j < n; j++) {
                fprintf(f, "%sPT(%.2f,%.2f)", j ? ", " : "", s->ptsX[j], s->ptsY[j]);
            }
            fprintf(f, " };\n  Polyline(NULL, pts, %d);\n", n);
        } else if (s->type == 4) {
            char esc[256];
            pdf_ann_escape_c_string(s->text, esc, (int)sizeof(esc));
            const char* just = (s->useFill == 1) ? "C" : ((s->useFill == 2) ? "R" : "L");
            int fsz = s->fontSize > 0 ? s->fontSize : 24;
            fprintf(f, "  CreatePen(PS_SOLID, 1, RGB(%d,%d,%d));\n",
                    (int)GetRValue(s->stroke), (int)GetGValue(s->stroke), (int)GetBValue(s->stroke));
            fprintf(f, "  TAG_TEXT(%.2f, %.2f, \"%s\", %s, %d, %.2f);\n",
                    s->ptsX[0], s->ptsY[0], esc, just, fsz, s->rot);
        }
    }
}

static void pdf_ann_write_doc(FILE* f, PdfDoc* doc) {
    if (!f || !doc) return;
    for (int p = 0; p < doc->page_count && p < PDF_MAX_PAGES; p++) {
        pdf_ann_ensure_page_loaded(doc, p);
    }
    fputs("; PDFVIEWER ANNOTATIONS V1\n", f);
    fputs("; Single sidecar for all pages: one [PAGE n] section per page.\n", f);
    for (int p = 0; p < doc->page_count && p < PDF_MAX_PAGES; p++) {
        PdfVectorAnnotation* ann = &doc->annotations[p];
        if (!ann->shapes || (ann->shape_count <= 0 && ann->dim_count <= 0)) continue;
        fprintf(f, "[PAGE %d]\n", p + 1);
        fputs("case 1:\n{\n", f);
        pdf_ann_write_page_body(f, ann);
        fputs("}\nbreak;\n", f);
    }
}

int pdf_ann_save_doc_file(PdfDoc* doc, const char* ann_path) {
    if (!doc || !ann_path || !ann_path[0]) return 0;
    FILE* f = fopen(ann_path, "wb");
    if (!f) return 0;
    pdf_ann_write_doc(f, doc);
    if (ferror(f)) {
        fclose(f);
        return 0;
    }
    fclose(f);
    return 1;
}

static void pdf_ann_format_dimension(double val, const char* unit, char* outBuf) {
    if (!outBuf) return;
    if (!unit) unit = "";
    if (_stricmp(unit, "feet-inches") == 0) {
        int feet = (int)(val / 12.0);
        double inches = val - (feet * 12.0);
        double r_in = (double)((long)(inches + (inches >= 0 ? 0.5 : -0.5)));
        double r_in10 = (double)((long)(inches * 10.0 + (inches * 10.0 >= 0 ? 0.5 : -0.5)));
        if (fabs(inches - r_in) < 0.001) {
            snprintf(outBuf, 64, "%d'-%d\"", feet, (int)r_in);
        } else if (fabs(inches * 10.0 - r_in10) < 0.001) {
            snprintf(outBuf, 64, "%d'-%.1f\"", feet, inches);
        } else {
            snprintf(outBuf, 64, "%d'-%.2f\"", feet, inches);
        }
    } else if (_stricmp(unit, "inches") == 0) {
        double r_val = (double)((long)(val + (val >= 0 ? 0.5 : -0.5)));
        if (fabs(val - r_val) < 0.001) snprintf(outBuf, 64, "%d\"", (int)r_val);
        else snprintf(outBuf, 64, "%.2f\"", val);
    } else if (_stricmp(unit, "None") == 0 || unit[0] == '\0') {
        double r_val = (double)((long)(val + (val >= 0 ? 0.5 : -0.5)));
        if (fabs(val - r_val) < 0.001) snprintf(outBuf, 64, "%d", (int)r_val);
        else snprintf(outBuf, 64, "%.2f", val);
    } else {
        double r_val = (double)((long)(val + (val >= 0 ? 0.5 : -0.5)));
        if (fabs(val - r_val) < 0.001) snprintf(outBuf, 64, "%d %s", (int)r_val, unit);
        else snprintf(outBuf, 64, "%.2f %s", val, unit);
    }
}

static void pdf_render_vector_annotations(HDC dc, PdfVectorAnnotation* ann, double scX, double scY, int offX, int offY) {
    if (!ann || !ann->shapes) return;

    int i, j;
    char dispT[256];
    POINT pA[PDF_ANN_MAX_POINTS];

    for (i = 0; i < ann->shape_count; i++) {
        PdfAnnShape* s = &ann->shapes[i];
        if (s->ptCount == 0 && s->type != 4) continue;

        for (j = 0; j < s->ptCount && j < PDF_ANN_MAX_POINTS; j++) {
            pA[j].x = offX + (int)(s->ptsX[j] * scX + 0.5);
            pA[j].y = offY + (int)(s->ptsY[j] * scY + 0.5);
        }

        if (s->type == 4 || s->type == 5) {
            if (s->text[0] == '{' && s->text[1] == '{') {
                strcpy(dispT, s->text + 2);
                char* pEnd = strstr(dispT, "}}");
                if (pEnd) *pEnd = '\0';
            } else {
                strcpy(dispT, s->text);
            }

            int fSize = s->fontSize > 0 ? s->fontSize : 24;
            if (fSize > 400) fSize = 400;
            int fH = (int)(fSize * (scY / 10.0));
            if (fH < 4) fH = 4;
            if (fH > 2000) fH = 2000;

            double angleDeg = s->rot;
            if (s->type == 5 && s->ptCount >= 2) {
                angleDeg = atan2(-(pA[1].y - pA[0].y), pA[1].x - pA[0].x) * 180.0 / PI;
            }
            angleDeg = fmod(angleDeg, 360.0);
            if (angleDeg < 0) angleDeg += 360.0;
            int escapement = (int)(angleDeg * 10.0);

            HFONT hFont = CreateFontA(fH, 0, escapement, escapement, FW_NORMAL, 0, 0, 0, ANSI_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                      DEFAULT_PITCH | FF_SWISS, "Arial");
            HGDIOBJ oldFont = SelectObject(dc, hFont);

            int tx = pA[0].x, ty = pA[0].y;
            double rad = angleDeg * PI / 180.0;
            double cosR = cos(rad), sinR = -sin(rad);

            char* line = dispT;
            char* nextLine;
            int lineNum = 0;

            SetTextColor(dc, s->stroke);
            SetBkMode(dc, TRANSPARENT);

            while (line) {
                nextLine = strchr(line, '\n');
                if (nextLine) *nextLine = '\0';

                SIZE ext;
                GetTextExtentPoint32A(dc, line, (int)strlen(line), &ext);
                int lw = ext.cx;
                int lh = ext.cy;

                int dx = 0;
                if (s->useFill == 1) dx = -lw / 2;
                else if (s->useFill == 2) dx = -lw;

                int dy = lineNum * lh;
                int rx = (int)(dx * cosR - dy * sinR);
                int ry = (int)(dx * sinR + dy * cosR);

                TextOutA(dc, tx + rx, ty + ry, line, (int)strlen(line));

                if (nextLine) { *nextLine = '\n'; line = nextLine + 1; }
                else line = NULL;
                lineNum++;
            }
            SelectObject(dc, oldFont);
            DeleteObject(hFont);
            continue;
        }

        HBRUSH b = s->useFill ? CreateSolidBrush(s->fill) : (HBRUSH)GetStockObject(NULL_BRUSH);
        HPEN p = s->useStroke ? CreatePen(PS_SOLID, s->strokeWidth > 0 ? s->strokeWidth : 1, s->stroke) : (HPEN)GetStockObject(NULL_PEN);
        HGDIOBJ ob = SelectObject(dc, b);
        HGDIOBJ op = SelectObject(dc, p);

        if (s->type == 0) {
            SetPolyFillMode(dc, ALTERNATE);
            Polygon(dc, pA, MIN(s->ptCount, PDF_ANN_MAX_POINTS));
        } else {
            Polyline(dc, pA, MIN(s->ptCount, PDF_ANN_MAX_POINTS));
        }

        SelectObject(dc, ob);
        SelectObject(dc, op);
        if (s->useFill) DeleteObject(b);
        if (s->useStroke) DeleteObject(p);
    }

    if (ann->dim_count > 0) {
        HPEN hPen = CreatePen(PS_SOLID, 1, RGB(0, 128, 255));
        HBRUSH hBr = CreateSolidBrush(RGB(0, 128, 255));
        HFONT hFont = CreateFontA(14, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, "Arial");
        HGDIOBJ oldPen = SelectObject(dc, hPen);
        HGDIOBJ oldBr = SelectObject(dc, hBr);
        HGDIOBJ oldFont = SelectObject(dc, hFont);

        SetTextColor(dc, RGB(0, 128, 255));
        SetBkMode(dc, TRANSPARENT);

        for (i = 0; i < ann->dim_count; i++) {
            PdfAnnDimension* d = &ann->dims[i];
            if (d->s1 < 0 || d->s1 >= ann->shape_count || d->s2 < 0 || d->s2 >= ann->shape_count) continue;
            if (d->p1 < 0 || d->p1 >= ann->shapes[d->s1].ptCount ||
                d->p2 < 0 || d->p2 >= ann->shapes[d->s2].ptCount) continue;

            double A1x = ann->shapes[d->s1].ptsX[d->p1] * scX + offX;
            double A1y = ann->shapes[d->s1].ptsY[d->p1] * scY + offY;
            double A2x = ann->shapes[d->s2].ptsX[d->p2] * scX + offX;
            double A2y = ann->shapes[d->s2].ptsY[d->p2] * scY + offY;

            double D1x, D1y, D2x, D2y, val;
            double dx = A2x - A1x, dy = A2y - A1y;
            double scOffset = d->offset * scY;

            if (d->mode == 0) {
                double ang = atan2(dy, dx);
                double nx = -sin(ang), ny = cos(ang);
                D1x = A1x + nx * scOffset; D1y = A1y + ny * scOffset;
                D2x = A2x + nx * scOffset; D2y = A2y + ny * scOffset;
                val = sqrt(pow(ann->shapes[d->s2].ptsX[d->p2] - ann->shapes[d->s1].ptsX[d->p1], 2) +
                           pow(ann->shapes[d->s2].ptsY[d->p2] - ann->shapes[d->s1].ptsY[d->p1], 2));
            } else if (d->mode == 1) {
                D1x = A1x; D1y = A1y + scOffset;
                D2x = A2x; D2y = A1y + scOffset;
                val = fabs(ann->shapes[d->s2].ptsX[d->p2] - ann->shapes[d->s1].ptsX[d->p1]);
            } else {
                D1x = A1x + scOffset; D1y = A1y;
                D2x = A1x + scOffset; D2y = A2y;
                val = fabs(ann->shapes[d->s2].ptsY[d->p2] - ann->shapes[d->s1].ptsY[d->p1]);
            }

            char buf[64];
            pdf_ann_format_dimension(val, ann->unitName, buf);

            MoveToEx(dc, (int)A1x, (int)A1y, NULL); LineTo(dc, (int)D1x, (int)D1y);
            MoveToEx(dc, (int)A2x, (int)A2y, NULL); LineTo(dc, (int)D2x, (int)D2y);
            MoveToEx(dc, (int)D1x, (int)D1y, NULL); LineTo(dc, (int)D2x, (int)D2y);

            double midX = D1x + (D2x - D1x) * d->textPos;
            double midY = D1y + (D2y - D1y) * d->textPos;
            SIZE ext;
            GetTextExtentPoint32A(dc, buf, (int)strlen(buf), &ext);
            int tx = (int)(midX - ext.cx / 2.0);
            int ty = (int)(midY - ext.cy / 2.0);

            RECT tR = { tx - 2, ty - 2, tx + ext.cx + 2, ty + ext.cy + 2 };
            FillRect(dc, &tR, (HBRUSH)GetStockObject(WHITE_BRUSH));
            TextOutA(dc, tx, ty, buf, (int)strlen(buf));
        }

        SelectObject(dc, oldPen); DeleteObject(hPen);
        SelectObject(dc, oldBr); DeleteObject(hBr);
        SelectObject(dc, oldFont); DeleteObject(hFont);
    }
}

PdfAnnShape* pdf_ann_begin_ink(PdfDoc* doc, int page_idx, COLORREF color, int stroke_width) {
    if (!doc || page_idx < 0 || page_idx >= doc->page_count || page_idx >= PDF_MAX_PAGES) return NULL;
    pdf_ann_ensure_page_loaded(doc, page_idx);
    PdfVectorAnnotation* ann = &doc->annotations[page_idx];
    if (!ann->shapes) {
        ann->shapes = (PdfAnnShape*)calloc(PDF_ANN_MAX_SHAPES, sizeof(PdfAnnShape));
        if (!ann->shapes) return NULL;
        ann->page_idx = page_idx;
    }
    if (ann->shape_count >= PDF_ANN_MAX_SHAPES) return NULL;
    PdfAnnShape* s = &ann->shapes[ann->shape_count++];
    memset(s, 0, sizeof(PdfAnnShape));
    s->type = 2;
    s->stroke = color;
    s->useStroke = 1;
    s->strokeWidth = stroke_width > 0 ? stroke_width : 1;
    return s;
}

PdfAnnShape* pdf_ann_begin_text(PdfDoc* doc, int page_idx, double x, double y,
                                COLORREF color, const char* text, int font_size) {
    if (!doc || page_idx < 0 || page_idx >= doc->page_count || page_idx >= PDF_MAX_PAGES) return NULL;
    pdf_ann_ensure_page_loaded(doc, page_idx);
    PdfVectorAnnotation* ann = &doc->annotations[page_idx];
    if (!ann->shapes) {
        ann->shapes = (PdfAnnShape*)calloc(PDF_ANN_MAX_SHAPES, sizeof(PdfAnnShape));
        if (!ann->shapes) return NULL;
        ann->page_idx = page_idx;
    }
    if (ann->shape_count >= PDF_ANN_MAX_SHAPES) return NULL;
    PdfAnnShape* s = &ann->shapes[ann->shape_count++];
    memset(s, 0, sizeof(PdfAnnShape));
    s->type = 4;
    s->stroke = color;
    s->useStroke = 1;
    s->fontSize = font_size > 0 ? font_size : 24;
    s->ptsX[0] = x;
    s->ptsY[0] = y;
    s->ptCount = 1;
    if (text) {
        strncpy(s->text, text, sizeof(s->text) - 1);
        s->text[sizeof(s->text) - 1] = '\0';
    }
    return s;
}
int pdf_ann_save_page(PdfDoc* doc, int page_idx) {
    if (!doc || page_idx < 0 || page_idx >= doc->page_count || page_idx >= PDF_MAX_PAGES) return 0;
    if (!doc->filepath[0]) return 1;
    char annot_path[300];
    snprintf(annot_path, sizeof(annot_path), "%s.ann", doc->filepath);
    return pdf_ann_save_doc_file(doc, annot_path);
}

int pdf_ann_clear_page(PdfDoc* doc, int page_idx) {
    if (!doc || page_idx < 0 || page_idx >= doc->page_count || page_idx >= PDF_MAX_PAGES) return 0;
    if (doc->annotations[page_idx].shapes) {
        free(doc->annotations[page_idx].shapes);
        doc->annotations[page_idx].shapes = NULL;
    }
    doc->annotations[page_idx].shape_count = 0;
    return 1;
}

static int pdf_collect_page_text(PdfDoc* doc, int page_idx, PdfTextItem* items, int max_items) {
    if (!doc || page_idx < 0 || page_idx >= doc->page_count || !items || max_items <= 0) return 0;
    int page_id = doc->page_obj_ids[page_idx];
    const char* page_obj = pdf_get_object_data(doc, page_id);
    if (!page_obj) return 0;

    PdfRendCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.doc = doc;
    ctx.page_idx = page_idx;
    ctx.collect = 1;
    ctx.items = items;
    ctx.item_max = max_items;
    ctx.item_count = 0;
    {
        const char* res_obj = pdf_page_resources_obj(doc, page_id);
        if (!res_obj) res_obj = page_obj;
        pdf_parse_res_map(doc, res_obj, "/Font", ctx.fonts, &ctx.font_count, PDF_MAX_RES_ENTRIES);
    }
    if (pdf_page_rotate(page_obj)) {
        double p_w = doc->page_width, p_h = doc->page_height;
        const char* mb = strstr(page_obj, "/MediaBox");
        if (mb) {
            const char* lb = strchr(mb, '[');
            double m[4];
            if (lb && sscanf(lb, "[%lf %lf %lf %lf", &m[0], &m[1], &m[2], &m[3]) == 4 &&
                m[2] > m[0] && m[3] > m[1]) {
                p_w = m[2] - m[0];
                p_h = m[3] - m[1];
            }
        }
        pdf_page_base_ctm(page_obj, p_w, p_h, ctx.base_ctm);
        ctx.use_base = 1;
    }

    {
        int content_ids[16];
        int n = pdf_get_content_ids(page_obj, content_ids, 16);
        int s;
        for (s = 0; s < n; s++) {
            const char* content_obj = pdf_get_object_data(doc, content_ids[s]);
            if (!content_obj) continue;
            char* stream_data = NULL;
            size_t stream_len = 0;
            pdf_extract_stream_doc(doc, content_obj, &stream_data, &stream_len);
            if (!stream_data) continue;
            pdf_interpret_stream(&ctx, stream_data, stream_len, 0);
            free(stream_data);
        }
    }
    return ctx.item_count;
}

static void pdf_load_embedded_fonts(PdfDoc* doc) {
    if (!doc) return;
    for (int i = 0; i < doc->xref_count && doc->embedded_font_count < 16; i++) {
        if (doc->xref[i].offset == 0 || doc->xref[i].offset >= doc->size) continue;
        const char* obj_ptr = doc->data + doc->xref[i].offset;
        if (!strstr(obj_ptr, "/FontFile2")) continue;
        const char* ref = strstr(obj_ptr, "/FontFile2") + 10;
        while (*ref && !isdigit((unsigned char)*ref)) ref++;
        if (!isdigit((unsigned char)*ref)) continue;
        int ff2_id = atoi(ref);
        if (ff2_id <= 0) continue;
        int dup = 0;
        for (int d = 0; d < doc->embedded_font_count; d++) {
            if (doc->embedded_fonts[d].font_obj_id == ff2_id) { dup = 1; break; }
        }
        if (dup) continue;
        const char* ff2_obj = pdf_get_object_data(doc, ff2_id);
        if (!ff2_obj) continue;
        char* font_stream = NULL;
        size_t font_len = 0;
        pdf_extract_stream(ff2_obj, &font_stream, &font_len);
        if (font_stream && font_len > 0) {
            PdfEmbeddedFont* ef = &doc->embedded_fonts[doc->embedded_font_count++];
            ef->font_obj_id = ff2_id;
            ef->font_data = (unsigned char*)font_stream;
            ef->font_size = font_len;
            ef->is_loaded = stbtt_InitFont(&ef->font_info, ef->font_data, 0);
            if (!ef->is_loaded) {
                free(font_stream);
                ef->font_data = NULL;
                ef->font_size = 0;
                doc->embedded_font_count--;
            }
        } else if (font_stream) {
            free(font_stream);
        }
    }
}

static void pdf_build_search_index(PdfDoc* doc) {
    if (!doc) return;

    doc->search_index.match_count = 0;
    doc->search_index.current_match_idx = -1;

    if (doc->page_count <= 0 || PDF_MAX_MATCHES <= 0) return;

    int cap = 4096;
    PdfTextItem* items = (PdfTextItem*)malloc((size_t)cap * sizeof(PdfTextItem));
    if (!items) return;

    for (int p = 0; p < doc->page_count; p++) {
        int n = pdf_collect_page_text(doc, p, items, cap);
        if (n <= 0) continue;
        if (n > cap) n = cap;

        for (int i = 0; i < n; i++) {
            if (items[i].text[0] == '\0') continue;
            if (doc->search_index.match_count >= PDF_MAX_MATCHES) {
                free(items);
                return;
            }
            PdfMatch* m = &doc->search_index.matches[doc->search_index.match_count++];
            strncpy(m->text, items[i].text, sizeof(m->text) - 1);
            m->text[sizeof(m->text) - 1] = '\0';
            m->page_idx = p;
            m->x = items[i].x;
            m->y = items[i].y;
        }
    }

    char dbg[256];
    wsprintfA(dbg, "[search-idx] pages=%d matches=%d first_page=%d last_page=%d\n",
              doc->page_count,
              doc->search_index.match_count,
              doc->search_index.match_count > 0 ? doc->search_index.matches[0].page_idx : -1,
              doc->search_index.match_count > 0 ? doc->search_index.matches[doc->search_index.match_count - 1].page_idx : -1);
    OutputDebugStringA(dbg);

    free(items);
}

void pdf_close(PdfDoc* doc) {
    if (!doc) return;
    for (int i = 0; i < doc->embedded_font_count; i++) {
        if (doc->embedded_fonts[i].font_data) {
            free(doc->embedded_fonts[i].font_data);
        }
    }
    for (int i = 0; i < PDF_MAX_PAGES; i++) {
        if (doc->annotations[i].shapes) {
            free(doc->annotations[i].shapes);
            doc->annotations[i].shapes = NULL;
        }
    }
    if (doc->data) {
        free(doc->data);
        doc->data = NULL;
    }
    for (int i = 0; i < 8; i++) {
        free(doc->objstm_buf[i]);
        doc->objstm_buf[i] = NULL;
    }
    memset(doc, 0, sizeof(PdfDoc));
}

int pdf_load_file(PdfDoc* doc, const char* filepath) {
    if (!doc || !filepath || !filepath[0]) {
        DBG_LOG("pdf_load_file: invalid args (doc=%p, filepath=%s)",
                (void*)doc, filepath ? filepath : "(null)");
        return 0;
    }
    pdf_close(doc);
    doc->page_width = 612.0;
    doc->page_height = 792.0;
    strncpy(doc->filepath, filepath, sizeof(doc->filepath) - 1);
    doc->filepath[sizeof(doc->filepath) - 1] = '\0';

    FILE* fp = fopen(filepath, "rb");
    if (!fp) {
        DBG_LOG("pdf_load_file: fopen failed for '%s'", filepath);
        return 0;
    }

    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsize <= 0) {
        DBG_LOG("pdf_load_file: invalid file size %ld for '%s'", fsize, filepath);
        fclose(fp);
        return 0;
    }
    doc->size = (size_t)fsize;

    doc->data = (char*)malloc(doc->size + 1);
    if (!doc->data) {
        DBG_LOG("pdf_load_file: malloc failed for %zu bytes", doc->size + 1);
        fclose(fp);
        return 0;
    }

    if (fread(doc->data, 1, doc->size, fp) != doc->size) {
        DBG_LOG("pdf_load_file: fread short read on '%s'", filepath);
        free(doc->data);
        doc->data = NULL;
        doc->size = 0;
        fclose(fp);
        return 0;
    }
    doc->data[doc->size] = '\0';
    fclose(fp);
    DBG_LOG("pdf_load_file: read '%s' (%zu bytes)", filepath, doc->size);

    pdf_parse_xref(doc);
    if (doc->encrypted) {
        DBG_LOG("pdf_load_file: '%s' is encrypted; aborting", filepath);
        pdf_close(doc);
        return 0;
    }
    pdf_load_embedded_fonts(doc);

    int attempt;
    for (attempt = 0; attempt < 2 && doc->page_count == 0; attempt++) {
        if (attempt == 1) {
            DBG_LOG("pdf_load_file: attempt 1 rebuilding xref for '%s'", filepath);
            doc->xref_count = 0;
            pdf_rebuild_xref(doc);
            pdf_parse_xref(doc);
            pdf_load_embedded_fonts(doc);
        }
        int catalog_id = 0;
        size_t trailer_pos = pdf_find_trailer(doc->data, doc->size);
        if (trailer_pos) {
            const char* root_str = strstr(doc->data + trailer_pos, "/Root");
            if (root_str) {
                root_str += 5;
                while (*root_str && !isdigit((unsigned char)*root_str)) root_str++;
                if (isdigit((unsigned char)*root_str)) catalog_id = atoi(root_str);
            }
        }
        if (catalog_id <= 0) catalog_id = doc->root_obj_id;
        if (catalog_id <= 0) {
            for (int xi = 0; xi < doc->xref_count && catalog_id <= 0; xi++) {
                const char* o = pdf_get_object_data(doc, doc->xref[xi].id);
                if (o && strstr(o, "/Catalog")) catalog_id = doc->xref[xi].id;
            }
        }
        DBG_LOG("pdf_load_file: attempt=%d catalog_id=%d xref_count=%d",
                attempt, catalog_id, doc->xref_count);
        if (catalog_id > 0) {
            const char* catalog_obj = pdf_get_object_data(doc, catalog_id);
            if (!catalog_obj) {
                DBG_LOG("pdf_load_file: catalog_obj %d not found", catalog_id);
            } else {
                const char* pages_str = strstr(catalog_obj, "/Pages");
                if (!pages_str) {
                    DBG_LOG("pdf_load_file: /Pages missing in catalog %d", catalog_id);
                } else {
                    pages_str += 6;
                    while (*pages_str && !isdigit((unsigned char)*pages_str)) pages_str++;
                    int pages_id = atoi(pages_str);
                    const char* pages_obj = pdf_get_object_data(doc, pages_id);
                    DBG_LOG("pdf_load_file: pages_id=%d pages_obj=%p",
                            pages_id, (const void*)pages_obj);
                    if (pages_obj) {
                        pdf_parse_pages_tree(doc, pages_obj);
                    }
                }
            }
        }
    }

    if (doc->page_count > 0) {
        pdf_build_search_index(doc);
        DBG_LOG("pdf_load_file: loaded '%s' with %d page(s), %d search match(es)",
                filepath, doc->page_count, doc->search_index.match_count);
    } else {
        DBG_LOG("pdf_load_file: failed to find any pages in '%s'", filepath);
    }

    return doc->page_count > 0;
}

int pdf_get_page_count(PdfDoc* doc) {
    return doc ? doc->page_count : 0;
}


void pdf_render_page(HDC hdc, PdfDoc* doc, int page_idx, int x, int y, int width, int height) {
    if (!hdc || !doc || page_idx < 0 || page_idx >= doc->page_count || width <= 0 || height <= 0) {
        DBG_LOG("pdf_render_page: invalid args (hdc=%p, doc=%p, page_idx=%d, w=%d, h=%d)",
                (void*)hdc, (void*)doc, page_idx, width, height);
        return;
    }

    int page_id = doc->page_obj_ids[page_idx];
    const char* page_obj = pdf_get_object_data(doc, page_id);
    if (!page_obj) {
        DBG_LOG("pdf_render_page: page_obj not found for page_idx=%d (page_id=%d)", page_idx, page_id);
        return;
    }

    double p_w = doc->page_width, p_h = doc->page_height;
    const char* mb = strstr(page_obj, "/MediaBox");
    if (mb) {
        const char* lb = strchr(mb, '[');
        double m[4];
        if (lb && sscanf(lb, "[%lf %lf %lf %lf", &m[0], &m[1], &m[2], &m[3]) == 4 &&
            m[2] > m[0] && m[3] > m[1]) {
            p_w = m[2] - m[0];
            p_h = m[3] - m[1];
        }
    }
    int rot = pdf_page_rotate(page_obj);
    double r_w = (rot == 90 || rot == 270) ? p_h : p_w;
    double r_h = (rot == 90 || rot == 270) ? p_w : p_h;
    DBG_LOG("pdf_render_page: page=%d/%d (id=%d) box=(%.1fx%.1f) rot=%d dst=(%d,%d,%d,%d)",
            page_idx + 1, doc->page_count, page_id, p_w, p_h, rot, x, y, width, height);

    double fit_s = MIN((double)width / r_w, (double)height / r_h);
    double draw_w = r_w * fit_s;
    double draw_h = r_h * fit_s;
    double ox = (double)x + ((double)width - draw_w) * 0.5;
    double oy = (double)y + ((double)height - draw_h) * 0.5;

    HBRUSH white_br = CreateSolidBrush(RGB(255, 255, 255));
    RECT page_rc = { (int)(ox + 0.5), (int)(oy + 0.5),
                     (int)(ox + draw_w + 0.5), (int)(oy + draw_h + 0.5) };
    FillRect(hdc, &page_rc, white_br);
    DeleteObject(white_br);

    PdfRendCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.doc = doc;
    ctx.page_idx = page_idx;
    ctx.dev_x = (int)(ox + 0.5);
    ctx.dev_y = (int)(oy + 0.5);
    ctx.dev_w = (int)(draw_w + 0.5);
    ctx.dev_h = (int)(draw_h + 0.5);
    ctx.scale_x = fit_s;
    ctx.scale_y = fit_s;
    ctx.hdc = hdc;
    pdf_page_base_ctm(page_obj, p_w, p_h, ctx.base_ctm);
    ctx.use_base = 1;

    if (doc->search_index.current_match_idx >= 0 &&
        doc->search_index.current_match_idx < doc->search_index.match_count) {
        PdfMatch* m = &doc->search_index.matches[doc->search_index.current_match_idx];
        if (m->page_idx == page_idx) {
            ctx.active_match = m;
        }
    }

    const char* res_obj = pdf_page_resources_obj(doc, page_id);
    if (!res_obj) res_obj = page_obj;
    pdf_parse_res_map(doc, res_obj, "/Font", ctx.fonts, &ctx.font_count, PDF_MAX_RES_ENTRIES);
    pdf_parse_res_map(doc, res_obj, "/XObject", ctx.xobjs, &ctx.xobj_count, PDF_MAX_RES_ENTRIES);
    pdf_parse_res_map(doc, res_obj, "/ExtGState", ctx.egs, &ctx.egs_count, PDF_MAX_RES_ENTRIES);
    pdf_parse_res_map(doc, res_obj, "/Shading", ctx.shadings, &ctx.shading_count, PDF_MAX_RES_ENTRIES);
    DBG_LOG("pdf_render_page: res counts fonts=%d xobjs=%d egs=%d shadings=%d",
            ctx.font_count, ctx.xobj_count, ctx.egs_count, ctx.shading_count);

    int saved_dc = SaveDC(hdc);
    IntersectClipRect(hdc, page_rc.left, page_rc.top, page_rc.right, page_rc.bottom);

    int content_ids[16];
    int n = pdf_get_content_ids(page_obj, content_ids, 16);
    for (int s = 0; s < n; s++) {
        const char* content_obj = pdf_get_object_data(doc, content_ids[s]);
        if (!content_obj) {
            DBG_LOG("pdf_render_page: content_obj %d not found", content_ids[s]);
            continue;
        }
        char* stream_data = NULL;
        size_t stream_len = 0;
        pdf_extract_stream_doc(doc, content_obj, &stream_data, &stream_len);
        if (!stream_data) {
            DBG_LOG("pdf_render_page: stream extract failed for content_obj %d", content_ids[s]);
            continue;
        }
        pdf_interpret_stream(&ctx, stream_data, stream_len, 0);
        free(stream_data);
    }

    RestoreDC(hdc, saved_dc);

    PdfVectorAnnotation ann;
    memset(&ann, 0, sizeof(ann));
    pdf_load_page_annotations(doc, page_idx, &ann);
    if (ann.shape_count > 0 || ann.dim_count > 0) {
        pdf_render_vector_annotations(hdc, &ann, fit_s, fit_s, ctx.dev_x, ctx.dev_y);
    }
    if (ann.shapes) {
        free(ann.shapes);
        ann.shapes = NULL;
    }

    if (doc->filepath[0]) {
        char png_path[300];
        snprintf(png_path, sizeof(png_path), "%s.p%d.png", doc->filepath, page_idx + 1);
        int pw = 0, ph = 0, pc = 0;
        unsigned char* png_px = stbi_load(png_path, &pw, &ph, &pc, 4);
        if (!png_px) {
            snprintf(png_path, sizeof(png_path), "%s.png", doc->filepath);
            png_px = stbi_load(png_path, &pw, &ph, &pc, 4);
        }
        if (png_px && pw > 0 && ph > 0) {
            for (size_t k = 0; k < (size_t)pw * (size_t)ph; k++) {
                unsigned char a = png_px[k * 4 + 3];
                png_px[k * 4 + 0] = (unsigned char)(png_px[k * 4 + 0] * a / 255);
                png_px[k * 4 + 1] = (unsigned char)(png_px[k * 4 + 1] * a / 255);
                png_px[k * 4 + 2] = (unsigned char)(png_px[k * 4 + 2] * a / 255);
            }
            BITMAPINFO bmi;
            memset(&bmi, 0, sizeof(bmi));
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = pw;
            bmi.bmiHeader.biHeight = -ph;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            void* bits = NULL;
            HBITMAP bmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
            if (bmp && bits) {
                memcpy(bits, png_px, (size_t)pw * (size_t)ph * 4);
                HDC mdc = CreateCompatibleDC(hdc);
                if (mdc) {
                    HGDIOBJ old = SelectObject(mdc, bmp);
                    BLENDFUNCTION bf;
                    bf.BlendOp = AC_SRC_OVER;
                    bf.BlendFlags = 0;
                    bf.SourceConstantAlpha = 255;
                    bf.AlphaFormat = AC_SRC_ALPHA;
                    AlphaBlend(hdc, (int)(ox + 0.5), (int)(oy + 0.5),
                               (int)(draw_w + 0.5), (int)(draw_h + 0.5),
                               mdc, 0, 0, pw, ph, bf);
                    SelectObject(mdc, old);
                    DeleteDC(mdc);
                }
            }
            if (bmp) DeleteObject(bmp);
        }
        if (png_px) stbi_image_free(png_px);
    }
}

static int pdf_search_text(PdfDoc* doc, const char* query, int direction) {
    if (!doc || !query || query[0] == '\0') return -1;
    PdfSearchIndex* idx = &doc->search_index;
    if (idx->match_count <= 0) {
        idx->current_match_idx = -1;
        return -1;
    }

    char q_low[256];
    pdf_str_to_lower_copy(q_low, query, sizeof(q_low));

    int step = (direction < 0) ? -1 : 1;
    int start = idx->current_match_idx;
    if (start < 0 || start >= idx->match_count) {
        start = (step > 0) ? (idx->match_count - 1) : 0;
    }

    for (int k = 1; k <= idx->match_count; k++) {
        int pos = (start + k * step) % idx->match_count;
        if (pos < 0) pos += idx->match_count;

        char item_low[512];
        pdf_str_to_lower_copy(item_low, idx->matches[pos].text, sizeof(item_low));
        if (strstr(item_low, q_low) != NULL) {
            idx->current_match_idx = pos;
            return idx->matches[pos].page_idx;
        }
    }

    idx->current_match_idx = -1;
    return -1;
}
int pdf_save_flattened(PdfDoc* doc, const char* out_filepath) {
    if (!doc || !out_filepath || !out_filepath[0] || doc->page_count <= 0) return 0;

    int dpi = 150;
    int px_w = (int)(doc->page_width * dpi / 72.0 + 0.5);
    int px_h = (int)(doc->page_height * dpi / 72.0 + 0.5);
    if (px_w < 100) px_w = 100;
    if (px_h < 100) px_h = 100;
    if (px_w > 4096) px_w = 4096;
    if (px_h > 4096) px_h = 4096;

    HDC screen_dc = GetDC(NULL);
    HDC mem_dc = CreateCompatibleDC(screen_dc);
    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = px_w;
    bmi.bmiHeader.biHeight = -px_h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* dib_bits = NULL;
    HBITMAP dib = CreateDIBSection(screen_dc, &bmi, DIB_RGB_COLORS, &dib_bits, NULL, 0);
    HGDIOBJ old_bmp = SelectObject(mem_dc, dib);

    FILE* fp = fopen(out_filepath, "wb");
    if (!fp) {
        SelectObject(mem_dc, old_bmp);
        DeleteObject(dib);
        DeleteDC(mem_dc);
        ReleaseDC(NULL, screen_dc);
        return 0;
    }

    size_t row_bytes = (((size_t)px_w * 3) + 3) & ~(size_t)3;
    size_t img_bytes = row_bytes * (size_t)px_h;
    unsigned char* page_rgb = (unsigned char*)malloc(img_bytes);
    unsigned char* compressed = (unsigned char*)malloc(img_bytes + 4096);
    if (!page_rgb || !compressed) {
        free(page_rgb);
        free(compressed);
        fclose(fp);
        SelectObject(mem_dc, old_bmp);
        DeleteObject(dib);
        DeleteDC(mem_dc);
        ReleaseDC(NULL, screen_dc);
        return 0;
    }

    long* offsets = (long*)calloc((size_t)(doc->page_count * 3 + 16), sizeof(long));
    int obj_count = 0;

    fprintf(fp, "%%PDF-1.4\n");

    int catalog_id = ++obj_count;
    int pages_id = ++obj_count;

    int* page_ids = (int*)calloc((size_t)doc->page_count, sizeof(int));
    int* img_ids = (int*)calloc((size_t)doc->page_count, sizeof(int));
    int* content_ids = (int*)calloc((size_t)doc->page_count, sizeof(int));

    for (int p = 0; p < doc->page_count; p++) {
        page_ids[p] = ++obj_count;
        img_ids[p] = ++obj_count;
        content_ids[p] = ++obj_count;
    }

    offsets[catalog_id] = ftell(fp);
    fprintf(fp, "%d 0 obj\n<< /Type /Catalog /Pages %d 0 R >>\nendobj\n", catalog_id, pages_id);

    offsets[pages_id] = ftell(fp);
    fprintf(fp, "%d 0 obj\n<< /Type /Pages /Kids [", pages_id);
    for (int p = 0; p < doc->page_count; p++) {
        fprintf(fp, "%d 0 R%s", page_ids[p], (p + 1 < doc->page_count) ? " " : "");
    }
    fprintf(fp, "] /Count %d >>\nendobj\n", doc->page_count);

    for (int p = 0; p < doc->page_count; p++) {
        RECT full_rc = { 0, 0, px_w, px_h };
        HBRUSH wb = CreateSolidBrush(RGB(255, 255, 255));
        FillRect(mem_dc, &full_rc, wb);
        DeleteObject(wb);

        pdf_render_page(mem_dc, doc, p, 0, 0, px_w, px_h);
        GdiFlush();

        for (int y = 0; y < px_h; y++) {
            const unsigned char* src_row = (const unsigned char*)dib_bits + (size_t)y * row_bytes;
            unsigned char* dst_row = page_rgb + (size_t)y * (size_t)px_w * 3;
            for (int x = 0; x < px_w; x++) {
                dst_row[x * 3 + 0] = src_row[x * 3 + 2];
                dst_row[x * 3 + 1] = src_row[x * 3 + 1];
                dst_row[x * 3 + 2] = src_row[x * 3 + 0];
            }
        }

        mz_ulong comp_len = (mz_ulong)(img_bytes + 4096);
        int zres = compress2(compressed, &comp_len, page_rgb, (mz_ulong)((size_t)px_w * (size_t)px_h * 3), MZ_BEST_SPEED);
        if (zres != Z_OK) {
            comp_len = 0;
        }

        offsets[img_ids[p]] = ftell(fp);
        fprintf(fp, "%d 0 obj\n<< /Type /XObject /Subtype /Image /Width %d /Height %d "
                    "/ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode /Length %lu >>\nstream\n",
                img_ids[p], px_w, px_h, (unsigned long)comp_len);
        if (comp_len > 0) {
            fwrite(compressed, 1, (size_t)comp_len, fp);
        }
        fprintf(fp, "\nendstream\nendobj\n");

        char cmd[128];
        int cmd_len = snprintf(cmd, sizeof(cmd), "q %.2f 0 0 %.2f 0 0 cm /Im%d Do Q\n",
                               doc->page_width, doc->page_height, p + 1);
        offsets[content_ids[p]] = ftell(fp);
        fprintf(fp, "%d 0 obj\n<< /Length %d >>\nstream\n%sendstream\nendobj\n",
                content_ids[p], cmd_len, cmd);

        offsets[page_ids[p]] = ftell(fp);
        fprintf(fp, "%d 0 obj\n<< /Type /Page /Parent %d 0 R /MediaBox [0 0 %.2f %.2f] "
                    "/Resources << /XObject << /Im%d %d 0 R >> >> /Contents %d 0 R >>\nendobj\n",
                page_ids[p], pages_id, doc->page_width, doc->page_height,
                p + 1, img_ids[p], content_ids[p]);
    }

    long xref_pos = ftell(fp);
    fprintf(fp, "xref\n0 %d\n0000000000 65535 f \n", obj_count + 1);
    for (int i = 1; i <= obj_count; i++) {
        fprintf(fp, "%010ld 00000 n \n", offsets[i]);
    }
    fprintf(fp, "trailer\n<< /Size %d /Root %d 0 R >>\nstartxref\n%ld\n%%%%EOF\n",
            obj_count + 1, catalog_id, xref_pos);

    free(page_ids);
    free(img_ids);
    free(content_ids);
    free(offsets);
    free(page_rgb);
    free(compressed);
    fclose(fp);

    SelectObject(mem_dc, old_bmp);
    DeleteObject(dib);
    DeleteDC(mem_dc);
    ReleaseDC(NULL, screen_dc);
    return 1;
}

static void pdf_extract_info_string(const char* dict, const char* key, char* out, int out_max) {
    if (!out || out_max <= 0) return;
    out[0] = '\0';
    if (!dict || !key) return;
    const char* p = strstr(dict, key);
    if (!p) return;
    p += strlen(key);
    while (*p && isspace((unsigned char)*p)) p++;

    char raw[1024];
    int rlen = 0;

    if (*p == '(') {
        p++;
        int depth = 1;
        while (*p && rlen < (int)sizeof(raw) - 1) {
            if (*p == '\\' && p[1]) {
                p++;
                if (*p == 'n') raw[rlen++] = '\n';
                else if (*p == 'r') raw[rlen++] = '\r';
                else if (*p == 't') raw[rlen++] = '\t';
                else raw[rlen++] = *p;
                p++;
            } else if (*p == '(') {
                depth++;
                raw[rlen++] = *p++;
            } else if (*p == ')') {
                depth--;
                if (depth == 0) break;
                raw[rlen++] = *p++;
            } else {
                raw[rlen++] = *p++;
            }
        }
    } else if (*p == '<') {
        p++;
        int hi = -1;
        while (*p && *p != '>' && rlen < (int)sizeof(raw) - 1) {
            int v = pdf_hex_val(*p++);
            if (v < 0) continue;
            if (hi < 0) hi = v;
            else { raw[rlen++] = (char)((hi << 4) | v); hi = -1; }
        }
        if (hi >= 0 && rlen < (int)sizeof(raw) - 1) raw[rlen++] = (char)(hi << 4);
    } else {
        return;
    }
    raw[rlen] = '\0';

    if (rlen >= 2 && (unsigned char)raw[0] == 0xFE && (unsigned char)raw[1] == 0xFF) {
        unsigned short wbuf[512];
        int nw = 0;
        for (int i = 2; i + 1 < rlen && nw < 512; i += 2) {
            wbuf[nw++] = (unsigned short)(((unsigned char)raw[i] << 8) | (unsigned char)raw[i + 1]);
        }
        pdf_utf16_to_utf8(wbuf, nw, out, out_max);
    } else {
        int copy_len = rlen < out_max - 1 ? rlen : out_max - 1;
        memcpy(out, raw, (size_t)copy_len);
        out[copy_len] = '\0';
    }
}


int pdf_get_info_fields(PdfDoc* doc, PdfInfoFields* out) {
    if (!out) return 0;
    memset(out, 0, sizeof(PdfInfoFields));
    if (!doc || !doc->data || doc->size == 0) return 0;

    const char* info_dict = NULL;
    if (doc->info_obj_id > 0) {
        info_dict = pdf_get_object_data(doc, doc->info_obj_id);
    }
    if (!info_dict) {
        size_t tr = pdf_find_trailer(doc->data, doc->size);
        if (tr > 0) info_dict = doc->data + tr;
    }
    if (!info_dict) return 0;

    pdf_extract_info_string(info_dict, "/Title", out->title, (int)sizeof(out->title));
    pdf_extract_info_string(info_dict, "/Author", out->author, (int)sizeof(out->author));
    pdf_extract_info_string(info_dict, "/Subject", out->subject, (int)sizeof(out->subject));
    pdf_extract_info_string(info_dict, "/Keywords", out->keywords, (int)sizeof(out->keywords));
    pdf_extract_info_string(info_dict, "/Creator", out->creator, (int)sizeof(out->creator));
    pdf_extract_info_string(info_dict, "/Producer", out->producer, (int)sizeof(out->producer));
    pdf_extract_info_string(info_dict, "/CreationDate", out->creation_date, (int)sizeof(out->creation_date));
    pdf_extract_info_string(info_dict, "/ModDate", out->mod_date, (int)sizeof(out->mod_date));
    return 1;
}

static void pdf_write_escaped_pdf_string(FILE* fp, const char* s) {
    fputc('(', fp);
    if (s) {
        for (const char* p = s; *p; p++) {
            if (*p == '(' || *p == ')' || *p == '\\') fputc('\\', fp);
            fputc(*p, fp);
        }
    }
    fputc(')', fp);
}

int pdf_save_with_info(PdfDoc* doc, const char* out_filepath, const PdfInfoFields* fields) {
    if (!doc || !doc->data || doc->size == 0 || !out_filepath || !out_filepath[0] || !fields) return 0;

    FILE* fp = fopen(out_filepath, "wb");
    if (!fp) return 0;

    fwrite(doc->data, 1, doc->size, fp);
    if (doc->size > 0 && doc->data[doc->size - 1] != '\n') fputc('\n', fp);

    int max_id = 0;
    for (int i = 0; i < doc->xref_count; i++) {
        if (doc->xref[i].id > max_id) max_id = doc->xref[i].id;
    }
    int info_id = (doc->info_obj_id > 0) ? doc->info_obj_id : (max_id + 1);
    int root_id = doc->root_obj_id;
    if (root_id <= 0) {
        size_t tr = pdf_find_trailer(doc->data, doc->size);
        if (tr > 0) {
            const char* rp = strstr(doc->data + tr, "/Root");
            if (rp) {
                rp += 5;
                while (*rp && !isdigit((unsigned char)*rp)) rp++;
                if (isdigit((unsigned char)*rp)) root_id = atoi(rp);
            }
        }
    }

    long info_offset = ftell(fp);
    fprintf(fp, "%d 0 obj\n<<\n", info_id);
    if (fields->title[0]) { fprintf(fp, "  /Title "); pdf_write_escaped_pdf_string(fp, fields->title); fputc('\n', fp); }
    if (fields->author[0]) { fprintf(fp, "  /Author "); pdf_write_escaped_pdf_string(fp, fields->author); fputc('\n', fp); }
    if (fields->subject[0]) { fprintf(fp, "  /Subject "); pdf_write_escaped_pdf_string(fp, fields->subject); fputc('\n', fp); }
    if (fields->keywords[0]) { fprintf(fp, "  /Keywords "); pdf_write_escaped_pdf_string(fp, fields->keywords); fputc('\n', fp); }
    if (fields->creator[0]) { fprintf(fp, "  /Creator "); pdf_write_escaped_pdf_string(fp, fields->creator); fputc('\n', fp); }
    if (fields->producer[0]) { fprintf(fp, "  /Producer "); pdf_write_escaped_pdf_string(fp, fields->producer); fputc('\n', fp); }
    if (fields->creation_date[0]) { fprintf(fp, "  /CreationDate "); pdf_write_escaped_pdf_string(fp, fields->creation_date); fputc('\n', fp); }
    if (fields->mod_date[0]) { fprintf(fp, "  /ModDate "); pdf_write_escaped_pdf_string(fp, fields->mod_date); fputc('\n', fp); }
    fprintf(fp, ">>\nendobj\n");

    long xref_offset = ftell(fp);
    fprintf(fp, "xref\n%d 1\n%010ld 00000 n \ntrailer\n<< /Size %d /Info %d 0 R",
            info_id, info_offset, (info_id >= max_id ? info_id + 1 : max_id + 1), info_id);
    if (root_id > 0) fprintf(fp, " /Root %d 0 R", root_id);
    fprintf(fp, " >>\nstartxref\n%ld\n%%%%EOF\n", xref_offset);

    fclose(fp);
    return 1;
}

int pdf_get_page_text_items(PdfDoc* doc, int page_idx, PdfTextItem* items, int max_items) {
    return pdf_collect_page_text(doc, page_idx, items, max_items);
}

static int scratch_reset_and_append(ScratchText *s, const char *add, size_t add_len) {
    if (s->len + add_len + 1 > s->cap) {
        size_t next_cap = s->cap ? s->cap * 2 : 4096;
        while (next_cap < s->len + add_len + 1) next_cap *= 2;
        char *nb = (char *)realloc(s->buf, next_cap);
        if (!nb) return -1;
        s->buf = nb;
        s->cap = next_cap;
    }
    if (add_len > 0) {
        memcpy(s->buf + s->len, add, add_len);
        s->len += add_len;
    }
    s->buf[s->len] = '\0';
    return 0;
}

int pdf_get_page_text(PdfDoc* doc, int page_idx, char* out, int out_size) {
    if (!out || out_size <= 0) return 0;
    out[0] = '\0';
    if (!doc || page_idx < 0 || page_idx >= doc->page_count) return 0;

    PdfTextItem items[256];
    int n = pdf_collect_page_text(doc, page_idx, items, 256);
    int pos = 0;
    int have_prev = 0;
    double prev_y = 0.0;
    double prev_fs = 10.0;

    for (int i = 0; i < n && pos < out_size - 1; i++) {
        if (items[i].text[0] == '\0') continue;
        double fs = items[i].font_size > 0.0 ? items[i].font_size : prev_fs;
        if (have_prev && pos < out_size - 1) {
            double dy = fabs(items[i].y - prev_y);
            double line_thresh = 0.45 * (prev_fs > 0.0 ? prev_fs : fs);
            if (line_thresh < 3.0) line_thresh = 3.0;
            out[pos++] = (dy > line_thresh) ? '\n' : ' ';
        }
        int tlen = (int)strlen(items[i].text);
        if (pos + tlen >= out_size) tlen = out_size - 1 - pos;
        if (tlen > 0) {
            memcpy(out + pos, items[i].text, (size_t)tlen);
            pos += tlen;
        }
        prev_y = items[i].y;
        prev_fs = fs;
        have_prev = 1;
    }
    out[pos] = '\0';
    return pos;
}

#endif /* PDF_IMPLEMENTATION */
#endif /* PDF_H */
