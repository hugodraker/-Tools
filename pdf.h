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

#include "miniz.h"

#ifndef PDF_MAX_PAGES
#define PDF_MAX_PAGES 256
#endif

#ifndef PDF_MAX_OBJS
#define PDF_MAX_OBJS 2048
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
    int root_obj_id;                     /* /Root from an xref stream (no trailer) */
    int info_obj_id;                     /* /Info document-information object */
    int encrypted;                       /* /Encrypt found: cannot render */
    char* objstm_buf[8];                 /* decompressed object streams */
    int objstm_id[8];
    int objstm_n[8];
    int objstm_off[8][256];              /* byte offset of each object in buf */
    int objstm_count;
} PdfDoc;

/* Forward declarations */
int pdf_load_file(PdfDoc* doc, const char* filepath);
void pdf_close(PdfDoc* doc);
int pdf_get_page_count(PdfDoc* doc);
void pdf_render_page(HDC hdc, PdfDoc* doc, int page_idx, int x, int y, int width, int height);
int pdf_search_text(PdfDoc* doc, const char* query, int direction);
int pdf_save_flattened(PdfDoc* doc, const char* out_filepath);

/* Document properties (Info dictionary): read all standard tags, and save an
   updated Info dictionary as an incremental update (original file bytes are
   preserved; only the new Info object, xref section and trailer are appended).
   Encrypted documents are rejected. */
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
int pdf_get_info_fields(PdfDoc* doc, PdfInfoFields* out);
int pdf_save_with_info(PdfDoc* doc, const char* out_filepath, const PdfInfoFields* fields);

/* Sidecar ink-annotation editing (uses the built-in PdfVectorAnnotation
   shapes, rendered on top of page content by pdf_render_page). Coordinates
   are page units with a top-left origin, matching the sidecar renderer. */
PdfAnnShape* pdf_ann_begin_ink(PdfDoc* doc, int page_idx, COLORREF color, int stroke_width);
int pdf_ann_save_page(PdfDoc* doc, int page_idx);
int pdf_ann_clear_page(PdfDoc* doc, int page_idx);

/* Extract all text runs on a page. pdf_get_page_text joins runs with newlines
   into out (NUL-terminated, out_size bytes) and returns the characters written
   (0 on failure). pdf_get_page_text_items fills items (up to max_items) with
   per-run text and PDF user-space positions, returning the run count. */
int pdf_get_page_text(PdfDoc* doc, int page_idx, char* out, int out_size);
int pdf_get_page_text_items(PdfDoc* doc, int page_idx, PdfTextItem* items, int max_items);

#ifdef PDF_IMPLEMENTATION

static char* pdf_ann_find_quote(char* start) {
    char* p = start;
    while (*p) {
        if (*p == '\\' && *(p + 1) == '"') { p += 2; continue; }
        if (*p == '"') return p;
        p++;
    }
    return NULL;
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

static void pdf_ann_format_dimension(double val, const char* unit, char* outBuf) {
    /* Callers pass a 64-byte buffer; use snprintf everywhere so a long unit
       name can never overflow it. */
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

static void pdf_load_page_annotations(PdfDoc* doc, int page_idx, PdfVectorAnnotation* ann) {
    char annot_path[300];
    snprintf(annot_path, sizeof(annot_path), "%s.%03d", doc->filepath, page_idx + 1);

    FILE* f = fopen(annot_path, "rb");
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
    fread(d, 1, (size_t)sz, f);
    d[sz] = '\0';
    fclose(f);

    ann->page_idx = page_idx;
    ann->shape_count = 0;
    ann->dim_count = 0;
    strcpy(ann->unitName, "mm");
    ann->shapes = (PdfAnnShape*)calloc(PDF_ANN_MAX_SHAPES, sizeof(PdfAnnShape));
    if (!ann->shapes) {
        free(d);
        return;
    }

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
    free(d);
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
            int fH = (int)(fSize * (scY / 10.0));
            if (fH < 4) fH = 4;

            double angleDeg = s->rot;
            if (s->type == 5 && s->ptCount >= 2) {
                angleDeg = atan2(-(pA[1].y - pA[0].y), pA[1].x - pA[0].x) * 180.0 / PI;
            }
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
            if (d->p1 >= ann->shapes[d->s1].ptCount || d->p2 >= ann->shapes[d->s2].ptCount) continue;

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

static size_t pdf_find_trailer(const char* data, size_t size) {
    if (!data || size < 7) return 0;
    /* Start at the last position where a full 7-byte "trailer" token fits,
       so memcmp never reads past the end of the buffer. */
    const char* p = data + size - 7;
    const char* limit = data + 10;
    while (p > limit) {
        if (memcmp(p, "trailer", 7) == 0) return (size_t)(p - data);
        p--;
    }
    return 0;
}

static void pdf_extract_stream(const char* obj_ptr, char** out_stream, size_t* out_len);
static const char* pdf_get_object_data(PdfDoc* doc, int id);

/* Find "startxref" by scanning backwards (xref-stream PDFs have no trailer
   keyword for the forward search to anchor on). */
static size_t pdf_find_startxref(const char* data, size_t size) {
    if (!data || size < 9) return 0;
    const char* p = data + size - 9;
    while (p >= data) {
        if (memcmp(p, "startxref", 9) == 0) return (size_t)(p - data);
        p--;
    }
    return 0;
}

/* Insert or update an xref entry. overwrite=0 keeps the first (newest, for
   /Prev chains); overwrite=1 lets a rebuild scan prefer the last occurrence. */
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

/* Decompress an ObjStm container and index the objects inside it. Each
   object is NUL-terminated in place so downstream strstr scanning is safe. */
static int pdf_load_objstm(PdfDoc* doc, int objstm_id) {
    if (!doc) return -1;
    for (int i = 0; i < doc->objstm_count; i++) {
        if (doc->objstm_id[i] == objstm_id) return i;
    }
    if (doc->objstm_count >= 8) return -1;
    const char* obj = pdf_get_object_data(doc, objstm_id);
    if (!obj || !strstr(obj, "/ObjStm")) return -1;
    const char* n_k = strstr(obj, "/N");
    const char* f_k = strstr(obj, "/First");
    if (!n_k || !f_k) return -1;
    int n = atoi(n_k + 2);
    int first = atoi(f_k + 6);
    if (n <= 0 || first < 0 || n > 4096) return -1;
    char* buf = NULL;
    size_t len = 0;
    pdf_extract_stream(obj, &buf, &len);
    if (!buf || len == 0 || (size_t)first > len) {
        free(buf);
        return -1;
    }

    int slot = doc->objstm_count;
    int stored = 0;
    int count = n < 256 ? n : 256;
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
    /* NUL-terminate each object's text inside the shared buffer. The byte
       just before the next object is separator whitespace; the last object
       ends at the buffer's own NUL. */
    for (int k = 0; k < stored; k++) {
        size_t start = (size_t)doc->objstm_off[slot][k];
        size_t end = (k + 1 < stored) ? (size_t)doc->objstm_off[slot][k + 1] : len;
        if (end > start && end <= len) buf[end - 1] = '\0';
    }
    if (stored == 0) {
        free(buf);
        return -1;
    }
    doc->objstm_buf[slot] = buf;
    doc->objstm_id[slot] = objstm_id;
    doc->objstm_n[slot] = stored;
    doc->objstm_count++;
    return slot;
}

/* Parse a cross-reference stream (PDF 1.5+), following /Prev chains. Also
   picks up /Root and /Encrypt from the stream dictionaries. */
static void pdf_parse_xref_stream(PdfDoc* doc, size_t offset) {
    if (!doc || !doc->data || offset == 0 || offset >= doc->size) return;
    size_t pos = offset;
    for (int hop = 0; hop < 8 && pos > 0 && pos < doc->size; hop++) {
        const char* obj = doc->data + pos;
        const char* dict = strchr(obj, '<');
        if (!dict || !strstr(obj, "obj")) break;
        if (strstr(dict, "/Encrypt")) doc->encrypted = 1;
        const char* rt = strstr(dict, "/Root");
        if (rt && doc->root_obj_id <= 0) {
            const char* r = rt + 5;
            while (*r && !isdigit((unsigned char)*r)) r++;
            if (isdigit((unsigned char)*r)) doc->root_obj_id = atoi(r);
        }
        const char* it = strstr(dict, "/Info");
        if (it && doc->info_obj_id <= 0) {
            const char* r = it + 5;
            while (*r && !isdigit((unsigned char)*r)) r++;
            if (isdigit((unsigned char)*r)) doc->info_obj_id = atoi(r);
        }
        const char* w_k = strstr(dict, "/W");
        if (!w_k) break;
        const char* br = strchr(w_k, '[');
        if (!br) break;
        int w[3] = { 0, 0, 0 };
        if (sscanf(br, " [%d %d %d", &w[0], &w[1], &w[2]) != 3 &&
            sscanf(br, "[%d %d %d", &w[0], &w[1], &w[2]) != 3) break;
        if (w[1] <= 0 || w[1] > 8 || w[0] > 8 || w[2] > 8) break;

        int index[64];
        int npairs = 0;
        const char* i_k = strstr(dict, "/Index");
        if (i_k) {
            const char* ib = strchr(i_k, '[');
            if (ib) {
                const char* q = ib + 1;
                while (npairs < 62 && *q && *q != ']') {
                    char* endp;
                    long v = strtol(q, &endp, 10);
                    if (endp == q) break;
                    index[npairs++] = (int)v;
                    q = endp;
                }
            }
        }
        if (npairs < 2) { index[0] = 0; index[1] = 0; npairs = 2; }

        long prev = 0;
        const char* p_k = strstr(dict, "/Prev");
        if (p_k) {
            const char* r = p_k + 5;
            while (*r && !isdigit((unsigned char)*r) && *r != '-') r++;
            prev = atol(r);
        }

        char* data = NULL;
        size_t dlen = 0;
        pdf_extract_stream(obj, &data, &dlen);
        if (!data || dlen == 0) {
            free(data);
            break;
        }
        size_t rowlen = (size_t)(w[0] + w[1] + w[2]);
        if (rowlen == 0) {
            free(data);
            break;
        }
        size_t rows = dlen / rowlen;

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
            } else if (type == 2 && npend < 1024) {
                pend[npend].obj_id = obj_id;
                pend[npend].stm_id = (int)f[1];
                pend[npend].idx = (int)f[2];
                npend++;
            }
        }
        free(data);

        for (int k = 0; k < npend; k++) {
            int slot = pdf_load_objstm(doc, pend[k].stm_id);
            if (slot < 0) continue;
            const char* text = pdf_objstm_object(doc, slot, pend[k].idx);
            if (text) pdf_xref_set(doc, pend[k].obj_id, 0, 0, text, 0);
        }
        pos = (size_t)prev;
    }
}

/* Last-resort recovery: scan the whole file for "N G obj" headers and index
   every object found (the last occurrence wins, matching incremental
   updates). Used when the xref table/stream is missing or corrupt. */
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
    if (!doc || !doc->data || doc->size == 0) return;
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
    if (!sx_pos) return;
    const char* num_p = doc->data + sx_pos + 9;
    while (*num_p && !isdigit((unsigned char)*num_p)) num_p++;
    if (!isdigit((unsigned char)*num_p)) return;
    size_t xref_offset = (size_t)atol(num_p);
    if (xref_offset == 0 || xref_offset >= doc->size) return;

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
    } else {
        /* PDF 1.5+ cross-reference stream */
        pdf_parse_xref_stream(doc, xref_offset);
    }
}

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

static void pdf_parse_pages_tree(PdfDoc* doc, const char* obj_ptr) {
    /* Depth limit: a malformed or self-referencing /Pages tree must not
       recurse until the stack overflows. */
    static int depth = 0;
    if (depth > 16) return;
    depth++;

    const char* kids = strstr(obj_ptr, "/Kids");
    if (kids) {
        kids = strchr(kids, '[');
        if (kids) {
            kids++;
            while (*kids && *kids != ']') {
                while (*kids && !isdigit((unsigned char)*kids) && *kids != ']') kids++;
                if (*kids == ']') break;
                int child_id = atoi(kids);
                while (*kids && isdigit((unsigned char)*kids)) kids++;
                
                const char* child_obj = pdf_get_object_data(doc, child_id);
                if (child_obj) {
                    if (strstr(child_obj, "/Type /Page")) {
                        if (doc->page_count < PDF_MAX_PAGES) {
                            doc->page_obj_ids[doc->page_count++] = child_id;
                        }
                    } else if (strstr(child_obj, "/Type /Pages")) {
                        pdf_parse_pages_tree(doc, child_obj);
                    }
                }
            }
        }
    }
    depth--;
}

static void pdf_extract_stream(const char* obj_ptr, char** out_stream, size_t* out_len) {
    const char* stream_kw = strstr(obj_ptr, "stream");
    if (!stream_kw) return;
    stream_kw += 6;
    if (*stream_kw == '\r') stream_kw++;
    if (*stream_kw == '\n') stream_kw++;

    const char* end_stream = strstr(stream_kw, "endstream");
    if (!end_stream) return;

    size_t raw_len = (size_t)(end_stream - stream_kw);
    int is_flate = (strstr(obj_ptr, "/FlateDecode") != NULL || strstr(obj_ptr, "/Flate") != NULL);

    if (is_flate) {
        size_t uncomp_len = 0;
        void* uncomp_buf = tinfl_decompress_mem_to_heap(stream_kw, raw_len, &uncomp_len, 0);
        if (uncomp_buf && uncomp_len > 0) {
            char* buf = (char*)realloc(uncomp_buf, uncomp_len + 1);
            if (buf) {
                buf[uncomp_len] = '\0';
                *out_stream = buf;
                *out_len = uncomp_len;
                return;
            }
            /* realloc failed: release the buffer and fall through to the raw
               copy below instead of writing past the end of the allocation. */
            free(uncomp_buf);
        } else if (uncomp_buf) {
            free(uncomp_buf);
        }
    }

    char* buf = (char*)malloc(raw_len + 1);
    if (buf) {
        memcpy(buf, stream_kw, raw_len);
        buf[raw_len] = '\0';
        *out_stream = buf;
        *out_len = raw_len;
    }
}

/* ============================================================================
   CONTENT-STREAM INTERPRETER
   Tokenizes a page's content stream and executes the common PDF operators:
     - graphics state: q Q cm w J j
     - colors: rg RG g G k K sc scn SC SCN
     - paths: m l c re h, painting: S s f F f* B B* b b* n (W/W* ignored)
     - text: BT ET Tf Td TD Tm T* TL Tj TJ ' "
     - XObjects: Do (DCTDecode images and Form XObjects)
   Unknown operators, inline images (BI...EI) and clipping are skipped safely.
   The same interpreter runs in "collect" mode (hdc == NULL / collect == 1) to
   extract text with positions for pdf_get_page_text* and the search index.
   ============================================================================ */

#define PDF_MAX_OPERANDS 32
#define PDF_MAX_PATH_PTS 2048
#define PDF_GSTATE_STACK 32
#define PDF_MAX_RES_ENTRIES 32
#define PDF_TOUNI_MAX 160
#define PDF_TOUNI_UNITS 4
#define PDF_MAX_GLYPH_PX 2000

/* One mapping from a 2-byte CID (or 1-byte code) to up to 4 UTF-16 code units.
   bfchar entries have lo == hi; bfrange entries are expanded to one entry per
   code so n_units stays meaningful. */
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
    double fill[3];      /* fill color, 0..1 */
    double stroke[3];    /* stroke color, 0..1 */
    double lw;           /* line width in PDF units */
    double ctm[6];       /* current transformation matrix */
    double tm[6];        /* text line matrix (text space) */
    double tl;           /* text leading */
    double font_size;
    int font_bold;
    double alpha;        /* /ca from ExtGState: 1.0 opaque, 0.0 invisible */
    int two_byte;        /* Type0 / Identity-H font: codes are 2-byte CIDs */
    void* embedded;      /* PdfEmbeddedFont* when the font file is embedded */
    double tc;           /* Tc character spacing, text space units */
    double tw;           /* Tw word spacing, text space units */
    double tz;           /* Tz horizontal scaling, percent (100 = normal) */
    double tlm[6];       /* text line matrix (Td/TD/T* operate on this) */
    char face[32];       /* GDI face name for the fallback font path */
    int tr;              /* text render mode Tr: 0 fill, 1 stroke, 3/7 invisible */
} PdfGState;

typedef struct {
    double px[PDF_MAX_PATH_PTS];   /* path points, PDF user space (CTM applied) */
    double py[PDF_MAX_PATH_PTS];
    int count;
    int closed;
} PdfPath;

typedef struct {
    PdfDoc* doc;
    int page_idx;
    int dev_x, dev_y, dev_w, dev_h;      /* device target rect */
    double scale_x, scale_y;             /* PDF units -> device pixels */
    HDC hdc;                             /* NULL in collect mode */
    int collect;                         /* record text instead of drawing */
    PdfTextItem* items;
    int item_count, item_max;
    const char* highlight_text;          /* active search match text, or NULL */
    PdfResEntry fonts[PDF_MAX_RES_ENTRIES];
    int font_count;
    PdfResEntry xobjs[PDF_MAX_RES_ENTRIES];
    int xobj_count;
    PdfResEntry egs[PDF_MAX_RES_ENTRIES];  /* /ExtGState resources */
    int egs_count;
    double base_ctm[6];                  /* page /Rotate transform */
    int use_base;
} PdfRendCtx;

typedef struct {
    PdfRendCtx* ctx;
    PdfGState gs[PDF_GSTATE_STACK];
    int gs_top;
    PdfPath path;
    double last_x, last_y;               /* current point, untransformed */
    PdfOperand ops[PDF_MAX_OPERANDS];
    int nops;
    int arr_begin, arr_end;
    int dict_depth;
    PdfToUniEntry touni[PDF_TOUNI_MAX];  /* ToUnicode CMap of the active font */
    int touni_count;
} PdfInterp;

static void pdf_interpret_stream(PdfRendCtx* ctx, const char* data, size_t len, int depth);


/* ---------- scanner ---------- */

typedef struct {
    const char* p;
    const char* end;
} PdfScanner;

static int pdf_tok_is_ws(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\0';
}

static int pdf_tok_is_delim(char c) {
    return pdf_tok_is_ws(c) || c == '(' || c == ')' || c == '<' || c == '>' ||
           c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%';
}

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

static int pdf_hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

#define PDF_TOK_EOF        0
#define PDF_TOK_NUM        1
#define PDF_TOK_STR        2
#define PDF_TOK_NAME       3
#define PDF_TOK_OP         4
#define PDF_TOK_ARR_OPEN   5
#define PDF_TOK_ARR_CLOSE  6
#define PDF_TOK_DICT_OPEN  7
#define PDF_TOK_DICT_CLOSE 8

static int pdf_scan_token(PdfScanner* sc, PdfOperand* op, char* opname, int opname_max) {
    op->type = (PdfOperandType)0;
    op->num = 0.0;
    op->str[0] = '\0';
    op->str_len = 0;
    opname[0] = '\0';
    pdf_scanner_skip_ws(sc);
    if (sc->p >= sc->end) return PDF_TOK_EOF;
    char c = *sc->p;

    if (c == '(') {                                   /* literal string */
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
                else if (e >= '0' && e <= '7') {      /* octal escape */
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
    if (c == '<') {                                   /* hex string */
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
    if (c == '>') { sc->p++; return PDF_TOK_DICT_CLOSE; }   /* stray */
    if (c == '[') { sc->p++; return PDF_TOK_ARR_OPEN; }
    if (c == ']') { sc->p++; return PDF_TOK_ARR_CLOSE; }
    if (c == '{' || c == '}') { sc->p++; return PDF_TOK_OP; }  /* ignored empty op */

    if (c == '/') {                                   /* name */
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

    if ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.') {   /* number */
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

    {                                                 /* operator */
        int len = 0;
        while (sc->p < sc->end && !pdf_tok_is_delim(*sc->p) && len < opname_max - 1) {
            opname[len++] = *sc->p++;
        }
        opname[len] = '\0';
        return PDF_TOK_OP;
    }
}

/* ---------- helpers ---------- */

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

static void pdf_mat_mul(const double* a, const double* b, double* out) {
    double r0 = a[0] * b[0] + a[1] * b[2];
    double r1 = a[0] * b[1] + a[1] * b[3];
    double r2 = a[2] * b[0] + a[3] * b[2];
    double r3 = a[2] * b[1] + a[3] * b[3];
    double r4 = a[4] * b[0] + a[5] * b[2] + b[4];
    double r5 = a[4] * b[1] + a[5] * b[3] + b[5];
    out[0] = r0; out[1] = r1; out[2] = r2; out[3] = r3; out[4] = r4; out[5] = r5;
}

static void pdf_ctm_apply(const double* m, double x, double y, double* ox, double* oy) {
    *ox = m[0] * x + m[2] * y + m[4];
    *oy = m[1] * x + m[3] * y + m[5];
}

/* Parse an inline resource dictionary such as /Font << /F1 4 0 R /F2 5 0 R >>
   from an object, mapping resource names to object ids. */
/* Return the object that holds a page's resource maps: the page itself, an
   indirect /Resources reference, or the nearest ancestor in the /Pages tree
   (resource inheritance). */
static const char* pdf_page_resources_obj(PdfDoc* doc, int page_id) {
    if (!doc || page_id <= 0) return NULL;
    int id = page_id;
    int depth;
    for (depth = 0; depth < 16 && id > 0; depth++) {
        const char* obj = pdf_get_object_data(doc, id);
        if (!obj) return NULL;
        const char* res = strstr(obj, "/Resources");
        if (res) {
            const char* r = res + 10;
            while (*r == ' ' || *r == '\r' || *r == '\n' || *r == '\t') r++;
            if (*r == '<') return obj;              /* inline dictionary */
            if (isdigit((unsigned char)*r)) {       /* indirect reference */
                const char* robj = pdf_get_object_data(doc, atoi(r));
                if (robj) return robj;
            }
            return obj;
        }
        const char* par = strstr(obj, "/Parent");
        if (!par) return NULL;
        const char* r = par + 7;
        while (*r && !isdigit((unsigned char)*r)) r++;
        if (!isdigit((unsigned char)*r)) return NULL;
        id = atoi(r);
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

/* Page /Rotate baked into the initial CTM so all rendering (text, paths,
   images, collected text positions) shares one consistent transform. */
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

static void pdf_parse_res_map(const char* page_obj, const char* key, PdfResEntry* entries, int* count, int max) {
    *count = 0;
    if (!page_obj || !entries || max <= 0) return;
    const char* k = strstr(page_obj, key);
    if (!k) return;
    const char* brace = strchr(k, '<');
    if (!brace || brace[1] != '<') return;
    brace += 2;
    const char* end = strstr(brace, ">>");
    if (!end) end = brace + strlen(brace);

    char last_name[32] = "";
    const char* p = brace;
    while (p < end && *count < max) {
        if (*p == '/') {
            p++;
            int len = 0;
            while (p < end && !pdf_tok_is_delim(*p) && len < 31) last_name[len++] = *p++;
            last_name[len] = '\0';
        } else if (*p >= '0' && *p <= '9') {
            int id = atoi(p);
            while (p < end && *p >= '0' && *p <= '9') p++;
            while (p < end && pdf_tok_is_ws(*p)) p++;
            if (p < end && *p == 'R' && (p + 1 >= end || pdf_tok_is_ws(p[1]))) {
                if (last_name[0] && id > 0) {
                    strncpy(entries[*count].name, last_name, sizeof(entries[*count].name) - 1);
                    entries[*count].name[sizeof(entries[*count].name) - 1] = '\0';
                    entries[*count].obj_id = id;
                    (*count)++;
                }
                p++;
            }
        } else {
            p++;
        }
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

/* Collect the object ids of a page's content stream(s), /Contents either as a
   single indirect reference or an array of them. */
static int pdf_get_content_ids(const char* page_obj, int* ids, int max) {
    if (!page_obj || !ids || max <= 0) return 0;
    const char* contents = strstr(page_obj, "/Contents");
    if (!contents) return 0;
    contents += 9;
    while (*contents && *contents != ' ' && *contents != '\n' && *contents != '\r' && *contents != '[') contents++;
    int n = 0;
    if (*contents == '[') {
        contents++;
        while (*contents && *contents != ']' && n < max) {
            while (*contents && !isdigit((unsigned char)*contents) && *contents != ']') contents++;
            if (*contents == ']') break;
            int id = atoi(contents);
            if (id > 0) ids[n++] = id;
            while (*contents && isdigit((unsigned char)*contents)) contents++;
        }
    } else {
        int id = atoi(contents);
        if (id > 0) ids[n++] = id;
    }
    return n;
}

/* ---------- text output / collection ---------- */

/* Follow /DescendantFonts -> /FontDescriptor -> /FontFile2 and return the
   object id of the embedded font program (0 when not embedded). */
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

/* Parse up to max_units UTF-16BE code units from a hex string <...>. */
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

/* Parse a font's /ToUnicode CMap into entries. Returns the entry count. */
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
    pdf_extract_stream(tu_obj, &data, &len);
    if (!data) return 0;

    int count = 0;
    const char* dend = data + len;
    const char* p = data;

    /* beginbfchar blocks: <code> <utf16be> */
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
                if (nu <= 0) { units[0] = '?'; nu = 1; }
                entries[count].lo = code;
                entries[count].hi = code;
                memcpy(entries[count].uni, units, sizeof(units));
                entries[count].n_units = nu;
                count++;
            }
            p = gt2 + 1;
        }
        p = (end + 9 <= dend) ? end + 9 : dend;
    }

    /* beginbfrange blocks: <lo> <hi> <base> or <lo> <hi> [<u1> <u2> ...] */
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
                pdf_hex_to_units(lt2 + 1, gt2, &hi, 1) != 1) {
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
                while (count < max) {
                    const char* lt3 = strchr(h, '<');
                    if (!lt3 || lt3 >= rb) break;
                    const char* gt3 = strchr(lt3, '>');
                    if (!gt3) break;
                    unsigned short u = 0;
                    if (pdf_hex_to_units(lt3 + 1, gt3, &u, 1) == 1 && lo + k <= 0xFFFF) {
                        entries[count].lo = lo + k;
                        entries[count].hi = lo + k;
                        entries[count].uni[0] = u;
                        entries[count].n_units = 1;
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

/* Approximate GDI-only alpha: blend a color toward white by opacity. */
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

/* Advance width of a string in text-space units for the embedded font
   (stbtt metrics are font units; ScaleForMappingEmToPixels(1) = 1/upem). */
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

/* Map a /BaseFont name (with subset prefix stripped) to a Windows font. */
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
    if (n >= 7 && name[6] == '+') memmove(name, name + 7, (size_t)(n - 6)); /* subset prefix */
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

/* Render 2-byte CID glyphs with the embedded TrueType font via stb_truetype,
   compositing each glyph bitmap with per-pixel alpha. */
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

static void pdf_collect_text(PdfRendCtx* ctx, const PdfGState* gs, const char* s, int len,
                             const PdfToUniEntry* touni, int touni_count) {
    if (!ctx->items || ctx->item_count >= ctx->item_max || len <= 0) return;
    double ux, uy;
    pdf_ctm_apply(gs->ctm, gs->tm[4], gs->tm[5], &ux, &uy);
    PdfTextItem* it = &ctx->items[ctx->item_count];
    char text[256];
    int n = 0;
    if (gs->two_byte) {
        /* Map 2-byte CIDs to Unicode through the font's ToUnicode CMap. */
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
                units[nu++] = 0x20;     /* unmapped code: emit a space */
            }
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

    /* Text render mode: 3 (invisible) and 7 (clip-only) draw nothing but
       still advance; stroking modes (1/5/6) are approximated by drawing in
       the stroke color (GDI cannot stroke glyph outlines directly). */
    int tr_visible = (gs->tr != 3 && gs->tr != 7);
    int tr_stroke = (gs->tr == 1 || gs->tr == 5 || gs->tr == 6);

    double ux, uy;
    pdf_ctm_apply(gs->ctm, gs->tm[4], gs->tm[5], &ux, &uy);
    int dx = (int)(ctx->dev_x + ux * ctx->scale_x + 0.5);
    int dy = (int)(ctx->dev_y + ctx->dev_h - uy * ctx->scale_y + 0.5);

    /* Effective size in device pixels: Tf size scaled by the text matrix,
       the CTM, and the page-to-device scale. */
    double tm_det = gs->tm[0] * gs->tm[3] - gs->tm[1] * gs->tm[2];
    double ctm_det = gs->ctm[0] * gs->ctm[3] - gs->ctm[1] * gs->ctm[2];
    if (tm_det < 0) tm_det = -tm_det;
    if (ctm_det < 0) ctm_det = -ctm_det;
    if (tm_det < 1e-9) tm_det = 1e-9;
    if (ctm_det < 1e-9) ctm_det = 1e-9;
    double em_px = gs->font_size * sqrt(tm_det) * sqrt(ctm_det) * ctx->scale_y;
    int h = (int)(em_px + 0.5);
    if (h < 4) h = 4;
    if (h > 400) h = 400;

    /* Preferred path: the font program is embedded, so render the real
       glyph outlines with stb_truetype (correct for Type0/CID fonts). */
    if (gs->embedded && gs->two_byte && em_px >= 1.0 && em_px <= 500.0) {
        if (tr_visible) {
            COLORREF col = pdf_color_to_ref(tr_stroke ? gs->stroke : gs->fill);
            pdf_draw_glyphs(ctx, (PdfEmbeddedFont*)gs->embedded, s, len, em_px,
                            gs->alpha, dx, dy, col);
        }
        return pdf_embedded_text_width(gs, s, len);
    }

    /* Fallback: system font, CIDs mapped through ToUnicode to ANSI. */
    const char* out = s;
    int out_len = len;
    char conv[512];
    if (gs->two_byte) {
        unsigned short units[256];
        int nu = 0, i;
        for (i = 0; i + 1 < len && nu < 256; i += 2) {
            unsigned short cid = (unsigned short)(((unsigned char)s[i] << 8) | (unsigned char)s[i + 1]);
            unsigned short u[PDF_TOUNI_UNITS];
            int m = pdf_touni_lookup(touni, touni_count, cid, u);
            if (m > 0) {
                int k;
                for (k = 0; k < m && nu < 256; k++) units[nu++] = u[k];
            } else if (nu < 256) {
                units[nu++] = '?';
            }
        }
        if (nu > 0) {
            char ansi[512];
            int an = WideCharToMultiByte(CP_ACP, 0, (const WCHAR*)units, nu,
                                         ansi, (int)sizeof(ansi) - 1, "?", NULL);
            if (an > 0 && an < (int)sizeof(conv)) {
                memcpy(conv, ansi, (size_t)an);
                conv[an] = '\0';
                out = conv;
                out_len = an;
            }
        }
    }

    HFONT font = CreateFontA(-h, 0, 0, 0, gs->font_bold ? FW_BOLD : FW_NORMAL,
                             FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                             gs->face[0] ? gs->face : "Arial");
    if (!font) return 0.0;
    HGDIOBJ old_f = SelectObject(ctx->hdc, font);
    SetTextColor(ctx->hdc, pdf_color_alpha(pdf_color_to_ref(tr_stroke ? gs->stroke : gs->fill),
                                           gs->alpha));
    SetBkMode(ctx->hdc, TRANSPARENT);
    SetTextAlign(ctx->hdc, TA_LEFT | TA_BASELINE);

    if (tr_visible) {
        if (ctx->highlight_text && ctx->highlight_text[0] && strcmp(ctx->highlight_text, out) == 0) {
            SIZE ext;
            if (GetTextExtentPoint32A(ctx->hdc, out, out_len, &ext)) {
                HBRUSH hb = CreateSolidBrush(RGB(255, 255, 0));
                RECT rc = { dx - 2, dy - h, dx + ext.cx + 2, dy + 3 };
                FillRect(ctx->hdc, &rc, hb);
                DeleteObject(hb);
            }
        }

        TextOutA(ctx->hdc, dx, dy, out, out_len);
    }
    double adv_px = 0.0;
    SIZE adv_ext;
    if (GetTextExtentPoint32A(ctx->hdc, out, out_len, &adv_ext) && adv_ext.cx > 0) {
        adv_px = (double)adv_ext.cx;
    }
    SelectObject(ctx->hdc, old_f);
    DeleteObject(font);

    /* Convert the device-pixel advance back to text-space units. */
    double ctm_s = sqrt(fabs(gs->ctm[0] * gs->ctm[3] - gs->ctm[1] * gs->ctm[2]));
    if (ctm_s < 1e-6) ctm_s = 1.0;
    if (ctx->scale_x <= 0) return 0.0;
    return adv_px / (ctx->scale_x * ctm_s);
}

/* ---------- path painting ---------- */

static void pdf_path_add_point(PdfPath* path, const double* ctm, double x, double y) {
    if (path->count >= PDF_MAX_PATH_PTS) return;
    pdf_ctm_apply(ctm, x, y, &path->px[path->count], &path->py[path->count]);
    path->count++;
}

static void pdf_paint_path(PdfRendCtx* ctx, const PdfGState* gs, const PdfPath* path,
                           int do_fill, int do_stroke, int even_odd) {
    if (!ctx->hdc || path->count < 2) return;

    POINT pts[PDF_MAX_PATH_PTS];
    int i, n = path->count;
    for (i = 0; i < n; i++) {
        pts[i].x = (int)(ctx->dev_x + path->px[i] * ctx->scale_x + 0.5);
        pts[i].y = (int)(ctx->dev_y + ctx->dev_h - path->py[i] * ctx->scale_y + 0.5);
    }

    if (do_fill && n >= 3) {
        HBRUSH b = CreateSolidBrush(pdf_color_alpha(pdf_color_to_ref(gs->fill), gs->alpha));
        HGDIOBJ ob = SelectObject(ctx->hdc, b);
        SetPolyFillMode(ctx->hdc, even_odd ? ALTERNATE : WINDING);
        Polygon(ctx->hdc, pts, n);
        SelectObject(ctx->hdc, ob);
        DeleteObject(b);
    }

    if (do_stroke && n >= 2) {
        int wpx = (int)(gs->lw * (ctx->scale_x + ctx->scale_y) * 0.5 + 0.5);
        if (wpx < 1) wpx = 1;
        HPEN p = CreatePen(PS_SOLID, wpx, pdf_color_alpha(pdf_color_to_ref(gs->stroke), gs->alpha));
        HGDIOBJ op = SelectObject(ctx->hdc, p);
        Polyline(ctx->hdc, pts, n);
        if (path->closed) LineTo(ctx->hdc, pts[0].x, pts[0].y);
        SelectObject(ctx->hdc, op);
        DeleteObject(p);
    }
}

/* ---------- XObject images ---------- */

static int pdf_img_sample(const unsigned char* row, size_t bit_off, int bpc) {
    int v = 0, b;
    for (b = 0; b < bpc; b++) {
        size_t bit = bit_off + (size_t)b;
        v = (v << 1) | ((row[bit >> 3] >> (7 - (int)(bit & 7))) & 1);
    }
    return v;
}

/* Load a /SMask (soft mask) image as an 8-bit alpha plane. */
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
    pdf_extract_stream(sobj, &sd, &sl);   /* inflates when /FlateDecode */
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

/* Decode raw (already-inflated) image samples into a malloc'd RGBA buffer.
   Supports 1/2/4/8 bits per component, Gray/RGB/CMYK and an optional
   RGB palette (for /Indexed color spaces). Returns NULL on failure. */
static unsigned char* pdf_decode_image_samples(const unsigned char* data, size_t len,
                                               int w, int h, int bpc, int ncomp,
                                               int indexed,
                                               const unsigned char* palette, int pal_n) {
    if (!data || w <= 0 || h <= 0 || w > 8192 || h > 8192 ||
        (bpc != 1 && bpc != 2 && bpc != 4 && bpc != 8) ||
        ncomp < 1 || ncomp > 4) {
        return NULL;
    }
    size_t comps = indexed ? 1 : (size_t)ncomp;
    size_t row_bytes = ((size_t)w * comps * (size_t)bpc + 7) / 8;
    if (row_bytes * (size_t)h > len) return NULL;
    unsigned char* rgba = (unsigned char*)malloc((size_t)w * (size_t)h * 4 + 1);
    if (!rgba) return NULL;
    int maxv = (1 << bpc) - 1;
    int x, y, ci;
    for (y = 0; y < h; y++) {
        const unsigned char* row = data + (size_t)y * row_bytes;
        for (x = 0; x < w; x++) {
            int comp[4];
            for (ci = 0; ci < (indexed ? 1 : ncomp) && ci < 4; ci++) {
                comp[ci] = pdf_img_sample(row,
                        (size_t)x * comps * (size_t)bpc + (size_t)ci * bpc, bpc);
            }
            unsigned char r, g, b;
            if (indexed) {
                int idx8 = comp[0];
                if (idx8 * 3 + 2 < pal_n) {
                    r = palette[idx8 * 3];
                    g = palette[idx8 * 3 + 1];
                    b = palette[idx8 * 3 + 2];
                } else {
                    r = g = b = 0;
                }
            } else if (ncomp == 1) {
                r = g = b = (unsigned char)(comp[0] * 255 / maxv);
            } else if (ncomp == 3) {
                r = (unsigned char)(comp[0] * 255 / maxv);
                g = (unsigned char)(comp[1] * 255 / maxv);
                b = (unsigned char)(comp[2] * 255 / maxv);
            } else {                       /* DeviceCMYK */
                double c_ = 1.0 - comp[0] / (double)maxv;
                double m_ = 1.0 - comp[1] / (double)maxv;
                double y_ = 1.0 - comp[2] / (double)maxv;
                double kk = 1.0 - comp[3] / (double)maxv;
                r = (unsigned char)(((1.0 - c_) * (1.0 - kk)) * 255.0 + 0.5);
                g = (unsigned char)(((1.0 - m_) * (1.0 - kk)) * 255.0 + 0.5);
                b = (unsigned char)(((1.0 - y_) * (1.0 - kk)) * 255.0 + 0.5);
            }
            unsigned char* px = rgba + ((size_t)y * w + x) * 4;
            px[0] = r;
            px[1] = g;
            px[2] = b;
            px[3] = 255;
        }
    }
    return rgba;
}

/* Blit an RGBA image (malloc'd; ownership taken) through the current CTM. */
static void pdf_blit_image(PdfRendCtx* ctx, const PdfGState* gs,
                           unsigned char* rgba, int iw, int ih) {
    if (!ctx->hdc || !rgba || iw <= 0 || ih <= 0) {
        free(rgba);
        return;
    }

    /* Map the image's unit square through the CTM to find the target rect. */
    double cxs[4] = { 0.0, 1.0, 1.0, 0.0 }, cys[4] = { 0.0, 0.0, 1.0, 1.0 };
    double minx = 1e18, miny = 1e18, maxx = -1e18, maxy = -1e18;
    int i;
    for (i = 0; i < 4; i++) {
        double ux, uy;
        pdf_ctm_apply(gs->ctm, cxs[i], cys[i], &ux, &uy);
        double dx = ctx->dev_x + ux * ctx->scale_x;
        double dy = ctx->dev_y + ctx->dev_h - uy * ctx->scale_y;
        if (dx < minx) minx = dx;
        if (dx > maxx) maxx = dx;
        if (dy < miny) miny = dy;
        if (dy > maxy) maxy = dy;
    }
    int bx = (int)(minx + 0.5), by = (int)(miny + 0.5);
    int bw = (int)(maxx - minx + 0.5), bh = (int)(maxy - miny + 0.5);
    if (bw >= 1 && bh >= 1) {
        BITMAPINFO bmi;
        memset(&bmi, 0, sizeof(bmi));
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = iw;
        bmi.bmiHeader.biHeight = -ih;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        double opa = gs->alpha;
        if (opa < 0.0) opa = 0.0;
        if (opa > 1.0) opa = 1.0;
        int has_alpha = (opa < 0.999);
        size_t npix = (size_t)iw * ih;
        if (!has_alpha) {
            size_t p;
            for (p = 0; p < npix; p++) {
                if (rgba[p * 4 + 3] != 255) { has_alpha = 1; break; }
            }
        }
        SetStretchBltMode(ctx->hdc, COLORONCOLOR);
        if (has_alpha) {
            unsigned char* pm = (unsigned char*)malloc(npix * 4 + 1);
            if (pm) {
                size_t p;
                int ca = (int)(opa * 255.0 + 0.5);
                for (p = 0; p < npix; p++) {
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
                        AlphaBlend(ctx->hdc, bx, by, bw, bh, mdc, 0, 0, iw, ih, bf);
                        SelectObject(mdc, old);
                        DeleteObject(bmp);
                    }
                    DeleteDC(mdc);
                }
                free(pm);
            }
        } else {
            StretchDIBits(ctx->hdc, bx, by, bw, bh, 0, 0, iw, ih, rgba, &bmi,
                          DIB_RGB_COLORS, SRCCOPY);
        }
    }
    free(rgba);
}

static void pdf_draw_image_object(PdfRendCtx* ctx, const PdfGState* gs, const char* xobj) {
    if (!ctx->hdc) return;
    char* img_stream = NULL;
    size_t img_len = 0;
    pdf_extract_stream(xobj, &img_stream, &img_len);
    if (!img_stream || img_len == 0) {
        free(img_stream);
        return;
    }

    int iw = 0, ih = 0;
    unsigned char* rgba = NULL;

    int ic;
    unsigned char* pixels = stbi_load_from_memory((const unsigned char*)img_stream,
                                                  (int)img_len, &iw, &ih, &ic, 4);
    if (pixels) {
        /* Copy to a malloc'd buffer so ownership is uniform. */
        rgba = (unsigned char*)malloc((size_t)iw * (size_t)ih * 4 + 1);
        if (rgba) memcpy(rgba, pixels, (size_t)iw * (size_t)ih * 4);
        stbi_image_free(pixels);
        if (!rgba) {
            free(img_stream);
            return;
        }
    } else if (strstr(xobj, "/FlateDecode") || strstr(xobj, "/Flate")) {
        /* Raw sample data: pdf_extract_stream already inflated the stream. */
        int w = 0, h = 0, bpc = 8, ncomp = 0;
        const char* k = strstr(xobj, "/Width");
        if (k) w = atoi(k + 6);
        k = strstr(xobj, "/Height");
        if (k) h = atoi(k + 7);
        k = strstr(xobj, "/BitsPerComponent");
        if (k) {
            int b = atoi(k + 17);
            if (b == 1 || b == 2 || b == 4 || b == 8) bpc = b;
        }
        const char* cs = strstr(xobj, "/ColorSpace");
        int indexed = 0;
        unsigned char palette[768];
        int pal_n = 0;
        if (cs) {
            if (strstr(cs, "/DeviceGray")) {
                ncomp = 1;
            } else if (strstr(cs, "/DeviceRGB")) {
                ncomp = 3;
            } else if (strstr(cs, "/DeviceCMYK")) {
                ncomp = 4;
            } else if (strstr(cs, "/ICCBased")) {
                const char* r = cs + 9;
                while (*r && !isdigit((unsigned char)*r)) r++;
                int n_ = 3;
                if (isdigit((unsigned char)*r)) {
                    const char* icc = pdf_get_object_data(ctx->doc, atoi(r));
                    if (icc) {
                        const char* nn = strstr(icc, "/N");
                        if (nn) n_ = atoi(nn + 2);
                    }
                }
                ncomp = (n_ == 1) ? 1 : (n_ == 4 ? 4 : 3);
            } else if (strstr(cs, "/Indexed")) {
                indexed = 1;
                ncomp = 1;
                const char* q = cs + 9;
                int tok;
                for (tok = 0; tok < 2; tok++) {       /* skip base name + hival */
                    while (*q && (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t' || *q == '[')) q++;
                    while (*q && *q != ' ' && *q != '\n' && *q != '\r' && *q != ']' && *q != '>') q++;
                }
                while (*q && (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t')) q++;
                memset(palette, 0, sizeof(palette));
                if (*q == '<') {
                    q++;
                    while (*q && *q != '>' && pal_n + 3 <= 768) {
                        int hi = pdf_hex_val((unsigned char)q[0]);
                        if (hi < 0) break;
                        int lo = pdf_hex_val((unsigned char)q[1]);
                        palette[pal_n++] = (unsigned char)((hi << 4) | (lo < 0 ? 0 : lo));
                        q += (lo < 0) ? 1 : 2;
                    }
                } else if (isdigit((unsigned char)*q)) {
                    const char* pobj = pdf_get_object_data(ctx->doc, atoi(q));
                    if (pobj) {
                        char* pd = NULL;
                        size_t pl = 0;
                        pdf_extract_stream(pobj, &pd, &pl);
                        if (pd) {
                            size_t i2;
                            size_t take = pl > 768 ? 768 : pl;
                            for (i2 = 0; i2 < take; i2++) palette[i2] = (unsigned char)pd[i2];
                            pal_n = (int)take;
                            free(pd);
                        }
                    }
                }
            }
        }
        if (ncomp == 0) ncomp = 3;
        if (w > 0 && h > 0) {
            rgba = pdf_decode_image_samples((const unsigned char*)img_stream, img_len,
                                            w, h, bpc, ncomp, indexed, palette, pal_n);
            if (rgba) {
                iw = w;
                ih = h;
            }
        }
    }
    free(img_stream);
    if (!rgba || iw <= 0 || ih <= 0) {
        free(rgba);
        return;
    }

    /* /SMask replaces the alpha plane (nearest-neighbour resample). */
    {
        int sw = 0, sh = 0;
        unsigned char* alpha = pdf_load_smask(ctx->doc, xobj, &sw, &sh);
        if (alpha) {
            int x, y;
            for (y = 0; y < ih; y++) {
                for (x = 0; x < iw; x++) {
                    int sx = x * sw / iw;
                    int sy = y * sh / ih;
                    rgba[((size_t)y * iw + x) * 4 + 3] = alpha[(size_t)sy * sw + sx];
                }
            }
            free(alpha);
        }
    }

    pdf_blit_image(ctx, gs, rgba, iw, ih);
}

/* ---------- operator dispatch ---------- */

static void pdf_exec_op(PdfRendCtx* ctx, PdfInterp* in, const char* op, int depth) {
    PdfGState* gs = &in->gs[in->gs_top];
    PdfOperand* ops = in->ops;
    int nops = in->nops;

    if (!strcmp(op, "q")) {
        /* Save the DC unconditionally so clipping set inside one content
           stream (e.g. "q ... re W* n") is still undone by a Q in a later
           stream of the same page. */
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
        /* accepted and ignored */
    } else if (!strcmp(op, "m")) {
        if (nops >= 2) {
            in->path.closed = 0;
            in->last_x = ops[nops - 2].num;
            in->last_y = ops[nops - 1].num;
            pdf_path_add_point(&in->path, gs->ctm, in->last_x, in->last_y);
        }
    } else if (!strcmp(op, "l")) {
        if (nops >= 2) {
            in->last_x = ops[nops - 2].num;
            in->last_y = ops[nops - 1].num;
            pdf_path_add_point(&in->path, gs->ctm, in->last_x, in->last_y);
        }
    } else if (!strcmp(op, "c")) {
        if (nops >= 6) {
            double x1 = ops[nops - 6].num, y1 = ops[nops - 5].num;
            double x2 = ops[nops - 4].num, y2 = ops[nops - 3].num;
            double x3 = ops[nops - 2].num, y3 = ops[nops - 1].num;
            double x0 = in->last_x, y0 = in->last_y;
            int step;
            for (step = 1; step <= 8; step++) {          /* sample the Bezier */
                double t = step / 8.0, mt = 1.0 - t;
                double bx = mt * mt * mt * x0 + 3.0 * mt * mt * t * x1 + 3.0 * mt * t * t * x2 + t * t * t * x3;
                double by = mt * mt * mt * y0 + 3.0 * mt * mt * t * y1 + 3.0 * mt * t * t * y2 + t * t * t * y3;
                pdf_path_add_point(&in->path, gs->ctm, bx, by);
            }
            in->last_x = x3;
            in->last_y = y3;
        }
    } else if (!strcmp(op, "y")) {
        if (nops >= 4) {
            double x2 = ops[nops - 4].num, y2 = ops[nops - 3].num;
            double x3 = ops[nops - 2].num, y3 = ops[nops - 1].num;
            double x0 = in->last_x, y0 = in->last_y;   /* first control = current point */
            int step;
            for (step = 1; step <= 8; step++) {
                double t = step / 8.0, mt = 1.0 - t;
                double bx = mt * mt * mt * x0 + 3.0 * mt * mt * t * x0 +
                            3.0 * mt * t * t * x2 + t * t * t * x3;
                double by = mt * mt * mt * y0 + 3.0 * mt * mt * t * y0 +
                            3.0 * mt * t * t * y2 + t * t * t * y3;
                pdf_path_add_point(&in->path, gs->ctm, bx, by);
            }
            in->last_x = x3;
            in->last_y = y3;
        }
    } else if (!strcmp(op, "re")) {
        if (nops >= 4) {
            double rx = ops[nops - 4].num, ry = ops[nops - 3].num;
            double rw = ops[nops - 2].num, rh = ops[nops - 1].num;
            in->path.closed = 1;
            pdf_path_add_point(&in->path, gs->ctm, rx, ry);
            pdf_path_add_point(&in->path, gs->ctm, rx + rw, ry);
            pdf_path_add_point(&in->path, gs->ctm, rx + rw, ry + rh);
            pdf_path_add_point(&in->path, gs->ctm, rx, ry + rh);
            in->last_x = rx;
            in->last_y = ry;
        }
    } else if (!strcmp(op, "h")) {
        in->path.closed = 1;
    } else if (!strcmp(op, "S") || !strcmp(op, "s")) {
        if (op[0] == 's') in->path.closed = 1;
        pdf_paint_path(ctx, gs, &in->path, 0, 1, 0);
        in->path.count = 0;
    } else if (!strcmp(op, "f") || !strcmp(op, "F") || !strcmp(op, "f*")) {
        pdf_paint_path(ctx, gs, &in->path, 1, 0, op[1] == '*');
        in->path.count = 0;
    } else if (!strcmp(op, "B") || !strcmp(op, "B*")) {
        pdf_paint_path(ctx, gs, &in->path, 1, 1, op[1] == '*');
        in->path.count = 0;
    } else if (!strcmp(op, "b") || !strcmp(op, "b*")) {
        in->path.closed = 1;
        pdf_paint_path(ctx, gs, &in->path, 1, 1, op[1] == '*');
        in->path.count = 0;
    } else if (!strcmp(op, "n")) {
        in->path.count = 0;
    } else if (!strcmp(op, "W") || !strcmp(op, "W*")) {
        /* Support axis-aligned rectangular clips ("re W* n"), which is what
           nearly all generated PDFs emit. The q/Q pair around it restores the
           clip via SaveDC/RestoreDC. Non-rectangular clips are ignored. */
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
            /* Non-rectangular clip: intersect with a polygon region built
               from the (already CTM-transformed) path points. */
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
        /* nothing to do */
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
            /* Td/TD/T* move the line matrix, then Tm := Tlm (PDF spec). */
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
        gs->tlm[4] = 0.0;
        gs->tlm[5] -= gs->tl;
        memcpy(gs->tm, gs->tlm, sizeof(gs->tm));
    } else if (!strcmp(op, "Tj") || !strcmp(op, "'") || !strcmp(op, "\"")) {
        if (op[0] != 'T') {                             /* ' and " imply T* */
            gs->tlm[4] = 0.0;
            gs->tlm[5] -= gs->tl;
            memcpy(gs->tm, gs->tlm, sizeof(gs->tm));
        }
        if (op[0] == '"' && nops >= 3) {                /* " aw ac string */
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
                /* kerning adjustment in thousandths of em (negative = left) */
                gs->tm[4] -= in->ops[i].num / 1000.0 * gs->font_size * (gs->tz / 100.0);
            }
        }
    } else if (!strcmp(op, "Do")) {
        if (nops >= 1 && ops[nops - 1].type == PDF_OPND_NAME) {
            int xid = pdf_find_res(ctx->xobjs, ctx->xobj_count, ops[nops - 1].str);
            if (xid > 0) {
                const char* xobj = pdf_get_object_data(ctx->doc, xid);
                if (xobj) {
                    if (strstr(xobj, "/Subtype /Image") || strstr(xobj, "/Subtype/Image") ||
                        strstr(xobj, "/DCTDecode")) {
                        pdf_draw_image_object(ctx, gs, xobj);
                    } else if (strstr(xobj, "/Subtype /Form") || strstr(xobj, "/BBox")) {
                        /* Forms execute with an implicit q/Q and their own resources. */
                        if (in->gs_top < PDF_GSTATE_STACK - 1) {
                            in->gs[in->gs_top + 1] = in->gs[in->gs_top];
                            in->gs_top++;
                        }
                        if (ctx->hdc) SaveDC(ctx->hdc);
                        {
                            /* /Matrix maps form space into the current CTM. */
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
                            /* /BBox clips the form's output. */
                            const char* bb = strstr(xobj, "/BBox");
                            if (bb && ctx->hdc) {
                                const char* lb = strchr(bb, '[');
                                if (lb) {
                                    double bx[4];
                                    if (sscanf(lb, "[%lf %lf %lf %lf",
                                               &bx[0], &bx[1], &bx[2], &bx[3]) == 4) {
                                        double minx = 1e18, miny = 1e18, maxx = -1e18, maxy = -1e18;
                                        int ci;
                                        for (ci = 0; ci < 4; ci++) {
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
                        }
                        if (depth < 8) {
                            char* fstream = NULL;
                            size_t flen = 0;
                            pdf_extract_stream(xobj, &fstream, &flen);
                            if (fstream) {
                                PdfRendCtx sub = *ctx;
                                pdf_parse_res_map(xobj, "/Font", sub.fonts, &sub.font_count, PDF_MAX_RES_ENTRIES);
                                if (sub.font_count == 0) sub.font_count = ctx->font_count;
                                pdf_parse_res_map(xobj, "/XObject", sub.xobjs, &sub.xobj_count, PDF_MAX_RES_ENTRIES);
                                if (sub.xobj_count == 0) sub.xobj_count = ctx->xobj_count;
                                pdf_parse_res_map(xobj, "/ExtGState", sub.egs, &sub.egs_count, PDF_MAX_RES_ENTRIES);
                                if (sub.egs_count == 0) sub.egs_count = ctx->egs_count;
                                pdf_interpret_stream(&sub, fstream, flen, depth + 1);
                                free(fstream);
                            }
                        }
                        if (ctx->hdc) RestoreDC(ctx->hdc, -1);
                        in->gs_top--;
                    }
                }
            }
        }
    }
    /* unknown operators are ignored */
}

/* Decode one inline-image filter's payload into raw sample bytes.
   Supports DCTDecode (pass-through for stb_image), ASCIIHexDecode and
   FlateDecode; anything else is passed through untouched. */
static char* pdf_inline_filter_data(const char* filters, const char* data, size_t len,
                                    size_t* out_len) {
    *out_len = 0;
    if (!data || len == 0) return NULL;
    if (filters && (strstr(filters, "DCT") || strstr(filters, "JPX") ||
                    strstr(filters, "JBIG"))) {
        /* Encoded image formats: hand the bytes to stb_image as-is. */
        char* copy = (char*)malloc(len + 1);
        if (copy) {
            memcpy(copy, data, len);
            *out_len = len;
        }
        return copy;
    }
    if (filters && (strstr(filters, "AHx") || strstr(filters, "ASCIIHexDecode"))) {
        char* out = (char*)malloc(len / 2 + 2);
        if (!out) return NULL;
        size_t o = 0;
        const char* p = data;
        int hi = -1;
        while (p < data + len) {
            int v = pdf_hex_val(*p);
            p++;
            if (v < 0) {
                if (*p == '>' || o > 0) {
                    /* '>' ends the data; other whitespace is skipped */
                }
                continue;
            }
            if (hi < 0) {
                hi = v;
            } else {
                out[o++] = (char)((hi << 4) | v);
                hi = -1;
            }
        }
        if (hi >= 0 && o < len / 2 + 1) out[o++] = (char)(hi << 4);
        *out_len = o;
        return out;
    }
    if (!filters || strstr(filters, "FlateDecode") || strstr(filters, "Fl")) {
        /* Default per spec is actually raw; only inflate when Flate named. */
        if (filters && (strstr(filters, "FlateDecode") || strstr(filters, "Fl"))) {
            size_t uncomp_len = 0;
            void* uncomp = tinfl_decompress_mem_to_heap(data, len, &uncomp_len, 0);
            if (uncomp && uncomp_len > 0) {
                char* buf = (char*)realloc(uncomp, uncomp_len + 1);
                if (buf) {
                    *out_len = uncomp_len;
                    return buf;
                }
                free(uncomp);
            }
            return NULL;
        }
    }
    /* No filter (or unsupported single filter): raw copy. */
    {
        char* copy = (char*)malloc(len + 1);
        if (copy) {
            memcpy(copy, data, len);
            *out_len = len;
        }
        return copy;
    }
}

/* Render an inline image (BI ... ID <binary> EI). Parses the image dictionary
   with the normal scanner, decodes the data and blits it through the CTM. */
static void pdf_draw_inline_image(PdfRendCtx* ctx, PdfGState* gs, PdfScanner* sc) {
    if (!ctx->hdc) return;

    char cur_key[32] = "";
    int is_key = 1;
    int iw = 0, ih = 0, ibpc = 8, ncomp = 0;
    char filters[128] = "";
    int done = 0;

    while (!done) {
        PdfOperand bop;
        char bopname[32];
        int tok = pdf_scan_token(sc, &bop, bopname, (int)sizeof(bopname));
        if (tok == PDF_TOK_OP) {
            if (!strcmp(bopname, "ID") || !strcmp(bopname, "EI")) break;
            if (bopname[0] == '\0') continue;
            break;                       /* unexpected operator: malformed */
        }
        if (tok == PDF_TOK_ARR_OPEN) {
            /* Array value (e.g. [/FlateDecode] or [/Indexed /DeviceRGB ...]). */
            char first_name[32] = "";
            for (;;) {
                PdfOperand aop;
                char aname[32];
                int at = pdf_scan_token(sc, &aop, aname, (int)sizeof(aname));
                if (at == PDF_TOK_ARR_CLOSE) break;
                if (at == PDF_TOK_EOF) { done = 1; break; }
                if (at == PDF_TOK_NAME && first_name[0] == '\0') {
                    snprintf(first_name, sizeof(first_name), "%s", aop.str);
                }
            }
            if (is_key) {
                /* key with no value; ignore */
            } else if (!strcmp(cur_key, "F") && first_name[0]) {
                snprintf(filters, sizeof(filters), "%s", first_name);
            } else if (!strcmp(cur_key, "CS") && first_name[0]) {
                snprintf(filters + strlen(filters), sizeof(filters) - strlen(filters),
                         "|CS:%s", first_name);
            }
            is_key = 1;
            if (done) break;
            continue;
        }
        if (tok != PDF_TOK_NAME && tok != PDF_TOK_NUM && tok != PDF_TOK_STR) {
            break;                       /* EOF or unhandled token */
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
            /* IM (image mask), D (decode), DP: accepted and ignored */
        }
        is_key = !is_key;
    }
    if (iw <= 0 || ih <= 0 || iw > 8192 || ih > 8192) return;

    /* Data starts after ID plus a single separator byte (spec: one character,
     * usually EOL, is not part of the image data); it ends at the "EI" token. */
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
        /* Map the CS name to component count (abbreviated inline names). */
        if (strstr(filters, "CS:G") || strstr(filters, "DeviceGray")) n = 1;
        else if (strstr(filters, "CS:CMYK") || strstr(filters, "DeviceCMYK")) n = 4;
        else if (strstr(filters, "CS:RGB") || strstr(filters, "DeviceRGB")) n = 3;
        else n = 3;
        if (ibpc != 1 && ibpc != 2 && ibpc != 4 && ibpc != 8) ibpc = 8;
        rgba = pdf_decode_image_samples((const unsigned char*)raw, raw_len,
                                        iw, ih, ibpc, n, 0, NULL, 0);
    }
    free(raw);
    if (rgba) pdf_blit_image(ctx, gs, rgba, iw, ih);
}


/* ---------- scanner ---------- */
static void pdf_interpret_stream(PdfRendCtx* ctx, const char* data, size_t len, int depth) {
    if (!ctx || !data || len == 0 || depth > 8) return;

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
                if (!strcmp(opname, "BI")) {           /* inline image */
                    pdf_draw_inline_image(ctx, &in.gs[in.gs_top], &sc);
                    in.nops = 0;
                    break;
                }
                if (in.dict_depth > 0) break;
                pdf_exec_op(ctx, &in, opname, depth);
                in.nops = 0;
                in.arr_begin = in.arr_end = 0;
                break;
            default:
                running = 0;
                break;
        }
    }
}

/* Collect every text run on a page (with positions) using the interpreter in
   collect mode. Returns the number of items written. */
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
        pdf_parse_res_map(res_obj, "/Font", ctx.fonts, &ctx.font_count, PDF_MAX_RES_ENTRIES);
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
            pdf_extract_stream(content_obj, &stream_data, &stream_len);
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
        /* Objects referencing /FontFile2 point at the actual font program
           with "N 0 R"; resolve it instead of extracting this object's own
           (font descriptor) stream. */
        const char* ref = strstr(obj_ptr, "/FontFile2") + 10;
        while (*ref && !isdigit((unsigned char)*ref)) ref++;
        if (!isdigit((unsigned char)*ref)) continue;
        int ff2_id = atoi(ref);
        if (ff2_id <= 0) continue;
        int d, dup = 0;
        for (d = 0; d < doc->embedded_font_count; d++) {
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
    doc->search_index.match_count = 0;
    doc->search_index.current_match_idx = -1;

    for (int p = 0; p < doc->page_count; p++) {
        /* Uses the content-stream interpreter so every Tj/TJ run is indexed
           with its real position on the page. */
        PdfTextItem items[128];
        int n = pdf_collect_page_text(doc, p, items, 128);
        for (int i = 0; i < n; i++) {
            if (items[i].text[0] == '\0') continue;
            if (doc->search_index.match_count >= PDF_MAX_MATCHES) return;
            PdfMatch* m = &doc->search_index.matches[doc->search_index.match_count++];
            strncpy(m->text, items[i].text, sizeof(m->text) - 1);
            m->text[sizeof(m->text) - 1] = '\0';
            m->page_idx = p;
            m->x = items[i].x;
            m->y = items[i].y;
        }
    }
}

int pdf_load_file(PdfDoc* doc, const char* filepath) {
    if (!doc || !filepath || !filepath[0]) return 0;
    /* Release any previous document state first so a reload can never leak
       or double-use stale buffers. doc must be zero-initialized before the
       first call (pdf_init_document / memset). */
    pdf_close(doc);
    doc->page_width = 612.0;
    doc->page_height = 792.0;
    strncpy(doc->filepath, filepath, sizeof(doc->filepath) - 1);
    doc->filepath[sizeof(doc->filepath) - 1] = '\0';

    FILE* fp = fopen(filepath, "rb");
    if (!fp) return 0;

    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsize <= 0) {           /* empty, unreadable, or ftell failed */
        fclose(fp);
        return 0;
    }
    doc->size = (size_t)fsize;

    doc->data = (char*)malloc(doc->size + 1);
    if (!doc->data) {
        fclose(fp);
        return 0;
    }

    if (fread(doc->data, 1, doc->size, fp) != doc->size) {
        free(doc->data);
        doc->data = NULL;
        doc->size = 0;
        fclose(fp);
        return 0;
    }
    doc->data[doc->size] = '\0';
    fclose(fp);

    pdf_parse_xref(doc);
    if (doc->encrypted) {
        /* Encrypted files would decode to garbage; refuse cleanly. */
        pdf_close(doc);
        return 0;
    }
    pdf_load_embedded_fonts(doc);

    int attempt;
    for (attempt = 0; attempt < 2 && doc->page_count == 0; attempt++) {
        if (attempt == 1) {
            /* Recovery: the xref table/stream was missing or unusable, so
               rescan the file for every "N G obj" header, re-run the xref
               parse (picks up ObjStm members the scan cannot see), retry. */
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
            /* No trailer and no /Root: scan for the catalog object. */
            for (int xi = 0; xi < doc->xref_count && catalog_id <= 0; xi++) {
                const char* o = pdf_get_object_data(doc, doc->xref[xi].id);
                if (o && strstr(o, "/Catalog")) catalog_id = doc->xref[xi].id;
            }
        }
        if (catalog_id > 0) {
            const char* catalog_obj = pdf_get_object_data(doc, catalog_id);
            if (catalog_obj) {
                const char* pages_str = strstr(catalog_obj, "/Pages");
                if (pages_str) {
                    pages_str += 6;
                    while (*pages_str && !isdigit((unsigned char)*pages_str)) pages_str++;
                    int pages_id = atoi(pages_str);
                    const char* pages_obj = pdf_get_object_data(doc, pages_id);
                    if (pages_obj) {
                        pdf_parse_pages_tree(doc, pages_obj);
                    }
                }
            }
        }
    }

    if (doc->page_count > 0) {
        pdf_build_search_index(doc);
        for (int p = 0; p < doc->page_count; p++) {
            pdf_load_page_annotations(doc, p, &doc->annotations[p]);
            if (doc->annotations[p].shape_count > 0 || doc->annotations[p].dim_count > 0) {
                doc->annotation_count++;
            }
        }
        return 1;
    }
    return 0;
}

void pdf_close(PdfDoc* doc) {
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

int pdf_get_page_count(PdfDoc* doc) {
    if (!doc || doc->page_count < 0) return 0;
    return doc->page_count;
}

int pdf_search_text(PdfDoc* doc, const char* query, int direction) {
    if (!doc || doc->search_index.match_count == 0 || !query || query[0] == '\0') return -1;
    if (direction == 0) direction = 1;   /* a zero step would never advance */

    int count = doc->search_index.match_count;
    int start = doc->search_index.current_match_idx;
    if (start < 0) start = 0;

    char q_lower[256];
    strncpy(q_lower, query, sizeof(q_lower) - 1);
    q_lower[sizeof(q_lower) - 1] = '\0';
    for (int i = 0; q_lower[i]; i++) q_lower[i] = tolower((unsigned char)q_lower[i]);

    for (int i = 1; i <= count; i++) {
        int idx = (start + (i * direction) + count) % count;
        char item_lower[256];
        strncpy(item_lower, doc->search_index.matches[idx].text, sizeof(item_lower) - 1);
        item_lower[sizeof(item_lower) - 1] = '\0';
        for (int k = 0; item_lower[k]; k++) item_lower[k] = tolower((unsigned char)item_lower[k]);

        if (strstr(item_lower, q_lower)) {
            doc->search_index.current_match_idx = idx;
            return doc->search_index.matches[idx].page_idx;
        }
    }
    return -1;
}

void pdf_render_page(HDC hdc, PdfDoc* doc, int page_idx, int x, int y, int width, int height) {
    if (!hdc || !doc || doc->page_count <= 0) return;
    if (page_idx < 0 || page_idx >= doc->page_count || page_idx >= PDF_MAX_PAGES) return;
    if (width < 1) width = 1;
    if (height < 1) height = 1;

    HBRUSH bg = CreateSolidBrush(RGB(255, 255, 255));
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(180, 180, 180));
    HGDIOBJ old_br = SelectObject(hdc, bg);
    HGDIOBJ old_pen = SelectObject(hdc, pen);
    Rectangle(hdc, x, y, x + width, y + height);
    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(bg);
    DeleteObject(pen);

    int page_id = doc->page_obj_ids[page_idx];
    const char* page_obj = pdf_get_object_data(doc, page_id);
    if (!page_obj) return;

    const char* mediabox = strstr(page_obj, "/MediaBox");
    double p_w = doc->page_width, p_h = doc->page_height;
    if (mediabox) {
        mediabox = strchr(mediabox, '[');
        if (mediabox) {
            double mb[4] = { 0.0, 0.0, 0.0, 0.0 };
            if (sscanf(mediabox, "[%lf %lf %lf %lf", &mb[0], &mb[1], &mb[2], &mb[3]) == 4) {
                p_w = mb[2] - mb[0];
                p_h = mb[3] - mb[1];
            }
            if (p_w <= 0) p_w = doc->page_width;
            if (p_h <= 0) p_h = doc->page_height;
            if (p_w <= 0) p_w = 612.0;
            if (p_h <= 0) p_h = 792.0;
        }
    }

    double scale_x = (double)width / p_w;
    double scale_y = (double)height / p_h;
    if (scale_x <= 0) scale_x = 1.0;
    if (scale_y <= 0) scale_y = 1.0;

    /* Render context + resource maps for the content-stream interpreter. */
    PdfRendCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.doc = doc;
    ctx.page_idx = page_idx;
    ctx.dev_x = x;
    ctx.dev_y = y;
    ctx.dev_w = width;
    ctx.dev_h = height;
    ctx.scale_x = scale_x;
    ctx.scale_y = scale_y;
    ctx.hdc = hdc;

    if (doc->search_index.current_match_idx >= 0 &&
        doc->search_index.current_match_idx < doc->search_index.match_count) {
        PdfMatch* active_match = &doc->search_index.matches[doc->search_index.current_match_idx];
        if (active_match->page_idx == page_idx) ctx.highlight_text = active_match->text;
    }

    {
        const char* res_obj = pdf_page_resources_obj(doc, page_id);
        if (!res_obj) res_obj = page_obj;
        pdf_parse_res_map(res_obj, "/Font", ctx.fonts, &ctx.font_count, PDF_MAX_RES_ENTRIES);
        pdf_parse_res_map(res_obj, "/XObject", ctx.xobjs, &ctx.xobj_count, PDF_MAX_RES_ENTRIES);
        pdf_parse_res_map(res_obj, "/ExtGState", ctx.egs, &ctx.egs_count, PDF_MAX_RES_ENTRIES);
    }
    {
        int rotate = pdf_page_rotate(page_obj);
        double draw_w = (rotate == 90 || rotate == 270) ? p_h : p_w;
        double draw_h = (rotate == 90 || rotate == 270) ? p_w : p_h;
        if (draw_w <= 0) draw_w = p_w;
        if (draw_h <= 0) draw_h = p_h;
        if (draw_w > 0 && draw_h > 0) {
            ctx.scale_x = (double)width / draw_w;
            ctx.scale_y = (double)height / draw_h;
        }
        if (ctx.scale_x <= 0) ctx.scale_x = 1.0;
        if (ctx.scale_y <= 0) ctx.scale_y = 1.0;
        if (rotate) {
            pdf_page_base_ctm(page_obj, p_w, p_h, ctx.base_ctm);
            ctx.use_base = 1;
        }
    }

    SetBkMode(hdc, TRANSPARENT);

    {
        int content_ids[16];
        int n_streams = pdf_get_content_ids(page_obj, content_ids, 16);
        int s;
        for (s = 0; s < n_streams; s++) {
            const char* content_obj = pdf_get_object_data(doc, content_ids[s]);
            if (!content_obj) continue;
            char* stream_data = NULL;
            size_t stream_len = 0;
            pdf_extract_stream(content_obj, &stream_data, &stream_len);
            if (!stream_data) continue;
            pdf_interpret_stream(&ctx, stream_data, stream_len, 0);
            free(stream_data);
        }
    }

    // Vector Annotation Sidecar Integration (.001, .002, etc.)
    if (doc->annotations[page_idx].shape_count > 0 || doc->annotations[page_idx].dim_count > 0) {
        pdf_render_vector_annotations(hdc, &doc->annotations[page_idx], scale_x, scale_y, x, y);
    }

    // Sidecar PNG Overlay Integration
    char sidecar_path[300];
    snprintf(sidecar_path, sizeof(sidecar_path), "%s.%d.png", doc->filepath, page_idx + 1);
    
    int sw, sh, sc;
    unsigned char* sidecar_pixels = stbi_load(sidecar_path, &sw, &sh, &sc, 4);
    if (sidecar_pixels) {
        BLENDFUNCTION bf = {0};
        bf.BlendOp = AC_SRC_OVER;
        bf.SourceConstantAlpha = 255;
        bf.AlphaFormat = AC_SRC_ALPHA;

        BITMAPINFO sbmi = {0};
        sbmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        sbmi.bmiHeader.biWidth = sw;
        sbmi.bmiHeader.biHeight = -sh;
        sbmi.bmiHeader.biPlanes = 1;
        sbmi.bmiHeader.biBitCount = 32;
        sbmi.bmiHeader.biCompression = BI_RGB;

        HDC mem_dc = CreateCompatibleDC(hdc);
        void* bits = NULL;
        HBITMAP dib = CreateDIBSection(hdc, &sbmi, DIB_RGB_COLORS, &bits, NULL, 0);
        if (dib && bits) {
            memcpy(bits, sidecar_pixels, (size_t)(sw * sh * 4));
            HGDIOBJ old_bmp = SelectObject(mem_dc, dib);

            AlphaBlend(hdc, x, y, width, height, mem_dc, 0, 0, sw, sh, bf);

            SelectObject(mem_dc, old_bmp);
            DeleteObject(dib);
        }
        DeleteDC(mem_dc);
        stbi_image_free(sidecar_pixels);
    }
}

int pdf_save_flattened(PdfDoc* doc, const char* out_filepath) {
    if (!doc || !doc->data || !out_filepath || !out_filepath[0]) return 0;

    FILE* out = fopen(out_filepath, "wb");
    if (!out) return 0;

    // Write original file bytes up to the start of the cross-reference or trailer
    size_t trailer_pos = pdf_find_trailer(doc->data, doc->size);
    if (!trailer_pos) {
        fclose(out);
        return 0;
    }

    // Copy original body content
    fwrite(doc->data, 1, trailer_pos, out);
    size_t current_offset = trailer_pos;

    int next_obj_id = doc->xref_count + 1;

    // Track added objects for XRef table extension
    typedef struct {
        int id;
        size_t offset;
    } NewXRef;
    NewXRef new_refs[32];
    int new_ref_count = 0;

    // Iterate through pages and bake sidecar PNGs if they exist
    for (int p = 0; p < doc->page_count; p++) {
        char sidecar_path[300];
        snprintf(sidecar_path, sizeof(sidecar_path), "%s.%d.png", doc->filepath, p + 1);

        int sw, sh, sc;
        unsigned char* pixels = stbi_load(sidecar_path, &sw, &sh, &sc, 3);
        if (pixels) {
            size_t comp_len = 0;
            void* comp_data = tdefl_compress_mem_to_heap(pixels, (size_t)(sw * sh * 3), &comp_len, 0);
            stbi_image_free(pixels);

            if (comp_data) {
                /* Only bake as many overlays as the new-xref table can track. */
                if (new_ref_count >= 32) {
                    free(comp_data);
                    continue;
                }
                int img_obj_id = next_obj_id++;
                char obj_header[128];
                int header_len = snprintf(obj_header, sizeof(obj_header),
                    "%d 0 obj\n<< /Type /XObject /Subtype /Image /Width %d /Height %d /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode /Length %zu >>\nstream\n",
                    img_obj_id, sw, sh, comp_len);

                long pos = ftell(out);
                if (pos < 0 || header_len <= 0 || (size_t)header_len >= sizeof(obj_header)) {
                    free(comp_data);
                    continue;
                }
                new_refs[new_ref_count].id = img_obj_id;
                new_refs[new_ref_count].offset = (size_t)pos;
                new_ref_count++;

                fwrite(obj_header, 1, (size_t)header_len, out);
                fwrite(comp_data, 1, comp_len, out);
                fwrite("\nendstream\nendobj\n", 1, 18, out);
                free(comp_data);
            }
        }
    }

    // Write out new XRef table and trailer
    long xref_pos = ftell(out);
    if (xref_pos < 0) {
        fclose(out);
        return 0;
    }
    fprintf(out, "xref\n0 %d\n", doc->xref_count + new_ref_count + 1);
    fprintf(out, "0000000000 65535 f \r\n");
    for (int i = 0; i < doc->xref_count; i++) {
        fprintf(out, "%010zu %05d n \r\n", doc->xref[i].offset, doc->xref[i].gen);
    }
    for (int i = 0; i < new_ref_count; i++) {
        fprintf(out, "%010zu 00000 n \r\n", new_refs[i].offset);
    }

    fprintf(out, "trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%ld\n%%EOF\n", 
            doc->xref_count + new_ref_count + 1, xref_pos);

    fclose(out);
    return 1;
}

/* ================= Document Info (properties) ================= */

/* Reads a PDF string starting at '(' (literal, with nesting and escapes) or
   '<' (hex). Returns the number of characters written to out. */
static int pdf_info_read_string(const char* p, const char* end, char* out, int out_size) {
    int n = 0;
    if (!p || p >= end || !out || out_size <= 0) { if (out && out_size > 0) out[0] = '\0'; return 0; }
    out[0] = '\0';
    if (*p == '<') {
        p++;
        int hi = -1;
        while (p < end && *p != '>') {
            int v = isxdigit((unsigned char)*p) ?
                    (isdigit((unsigned char)*p) ? *p - '0' : (tolower((unsigned char)*p) - 'a' + 10)) : -1;
            p++;
            if (v < 0) continue;
            if (hi < 0) hi = v;
            else { if (n < out_size - 1) out[n++] = (char)((hi << 4) | v); hi = -1; }
        }
        if (hi >= 0 && n < out_size - 1) out[n++] = (char)(hi << 4);
        out[n] = '\0';
        return n;
    }
    if (*p != '(') return 0;
    p++;
    int depth = 1;
    while (p < end && depth > 0) {
        char c = *p;
        if (c == '\\') {
            p++;
            if (p >= end) break;
            char e = *p;
            if (e == 'n') { if (n < out_size - 1) out[n++] = '\n'; }
            else if (e == 'r') { if (n < out_size - 1) out[n++] = '\r'; }
            else if (e == 't') { if (n < out_size - 1) out[n++] = '\t'; }
            else if (e == 'b') { if (n < out_size - 1) out[n++] = '\b'; }
            else if (e == 'f') { if (n < out_size - 1) out[n++] = '\f'; }
            else if (e >= '0' && e <= '7') {
                int oct = e - '0', k = 0;
                p++;
                while (k < 2 && p < end && *p >= '0' && *p <= '7') { oct = oct * 8 + (*p - '0'); p++; k++; }
                if (n < out_size - 1) out[n++] = (char)oct;
                continue;
            }
            else { if (n < out_size - 1) out[n++] = e; }
            p++;
            continue;
        }
        if (c == '(') { depth++; }
        else if (c == ')') {
            depth--;
            if (depth <= 0) break;
        }
        if (n < out_size - 1) out[n++] = c;
        p++;
    }
    out[n] = '\0';
    return n;
}

/* Finds /Key inside the Info object body and parses its string value. */
static int pdf_info_get_str(const char* obj, const char* end, const char* key, char* out, int out_size) {
    if (!obj || !end || !key || !out || out_size <= 0) { if (out && out_size > 0) out[0] = '\0'; return 0; }
    out[0] = '\0';
    const char* p = obj;
    while (p && p < end) {
        p = strstr(p, key);
        if (!p || p >= end) break;
        p += strlen(key);
        const char* v = p;
        while (v < end && (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n')) v++;
        if (v < end && (*v == '(' || *v == '<')) {
            return pdf_info_read_string(v, end, out, out_size);
        }
        /* Not a string value (or matched inside another token): keep looking. */
    }
    return 0;
}

static void pdf_info_locate(PdfDoc* doc) {
    if (!doc || !doc->data || doc->info_obj_id > 0) return;
    size_t trailer_pos = pdf_find_trailer(doc->data, doc->size);
    if (!trailer_pos) return;
    const char* ip = strstr(doc->data + trailer_pos, "/Info");
    if (!ip) return;
    ip += 5;
    while (*ip && !isdigit((unsigned char)*ip)) ip++;
    if (isdigit((unsigned char)*ip)) doc->info_obj_id = atoi(ip);
}

int pdf_get_info_fields(PdfDoc* doc, PdfInfoFields* out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!doc || !doc->data || doc->encrypted) return 0;
    pdf_info_locate(doc);
    if (doc->info_obj_id <= 0) return 0;
    const char* obj = pdf_get_object_data(doc, doc->info_obj_id);
    if (!obj) return 0;
    const char* end = strstr(obj, "endobj");
    if (!end) end = obj + strlen(obj);
    pdf_info_get_str(obj, end, "/Title", out->title, (int)sizeof(out->title));
    pdf_info_get_str(obj, end, "/Author", out->author, (int)sizeof(out->author));
    pdf_info_get_str(obj, end, "/Subject", out->subject, (int)sizeof(out->subject));
    pdf_info_get_str(obj, end, "/Keywords", out->keywords, (int)sizeof(out->keywords));
    pdf_info_get_str(obj, end, "/Creator", out->creator, (int)sizeof(out->creator));
    pdf_info_get_str(obj, end, "/Producer", out->producer, (int)sizeof(out->producer));
    pdf_info_get_str(obj, end, "/CreationDate", out->creation_date, (int)sizeof(out->creation_date));
    pdf_info_get_str(obj, end, "/ModDate", out->mod_date, (int)sizeof(out->mod_date));
    return 1;
}

/* Writes s as a PDF literal string with ()\ escaped. */
static void pdf_info_write_string(FILE* out, const char* s) {
    fputc('(', out);
    for (const unsigned char* p = (const unsigned char*)s; p && *p; p++) {
        if (*p == '(' || *p == ')' || *p == '\\') fputc('\\', out);
        fputc(*p, out);
    }
    fputs(") ", out);
}

int pdf_save_with_info(PdfDoc* doc, const char* out_filepath, const PdfInfoFields* fields) {
    if (!doc || !doc->data || doc->size == 0 || doc->encrypted || !out_filepath || !fields) return 0;

    int max_id = 0;
    for (int i = 0; i < doc->xref_count; i++) {
        if (doc->xref[i].id > max_id) max_id = doc->xref[i].id;
    }
    /* Reuse the existing Info object number when present; a later xref
       section overrides the earlier entry through the /Prev chain. */
    int info_id = doc->info_obj_id > 0 ? doc->info_obj_id : max_id + 1;
    if (info_id <= 0) return 0;
    int size_max = (max_id + 1 > info_id + 1) ? max_id + 1 : info_id + 1;

    int catalog_id = doc->root_obj_id;
    if (catalog_id <= 0) {
        size_t tp = pdf_find_trailer(doc->data, doc->size);
        if (tp) {
            const char* rs = strstr(doc->data + tp, "/Root");
            if (rs) {
                rs += 5;
                while (*rs && !isdigit((unsigned char)*rs)) rs++;
                if (isdigit((unsigned char)*rs)) catalog_id = atoi(rs);
            }
        }
    }
    if (catalog_id <= 0) {
        for (int i = 0; i < doc->xref_count && catalog_id <= 0; i++) {
            const char* o = pdf_get_object_data(doc, doc->xref[i].id);
            if (o && strstr(o, "/Catalog")) catalog_id = doc->xref[i].id;
        }
    }
    if (catalog_id <= 0) return 0;

    FILE* out = fopen(out_filepath, "wb");
    if (!out) return 0;
    if (fwrite(doc->data, 1, doc->size, out) != doc->size) { fclose(out); remove(out_filepath); return 0; }

    long obj_off = ftell(out);
    if (obj_off < 0) { fclose(out); remove(out_filepath); return 0; }

    fprintf(out, "\n%d 0 obj\n<< ", info_id);
    if (fields->title[0])     { fprintf(out, "/Title ");       pdf_info_write_string(out, fields->title); }
    if (fields->author[0])    { fprintf(out, "/Author ");      pdf_info_write_string(out, fields->author); }
    if (fields->subject[0])   { fprintf(out, "/Subject ");     pdf_info_write_string(out, fields->subject); }
    if (fields->keywords[0])  { fprintf(out, "/Keywords ");    pdf_info_write_string(out, fields->keywords); }
    if (fields->creator[0])   { fprintf(out, "/Creator ");     pdf_info_write_string(out, fields->creator); }
    if (fields->producer[0])  { fprintf(out, "/Producer ");    pdf_info_write_string(out, fields->producer); }
    if (fields->creation_date[0]) { fprintf(out, "/CreationDate "); pdf_info_write_string(out, fields->creation_date); }
    {
        char modbuf[64];
        if (fields->mod_date[0]) {
            strncpy(modbuf, fields->mod_date, sizeof(modbuf) - 1);
            modbuf[sizeof(modbuf) - 1] = '\0';
        } else {
            time_t now = time(NULL);
            struct tm* lt = localtime(&now);
            if (lt) strftime(modbuf, sizeof(modbuf), "D:%Y%m%d%H%M%S", lt);
            else modbuf[0] = '\0';
        }
        if (modbuf[0]) { fprintf(out, "/ModDate "); pdf_info_write_string(out, modbuf); }
    }
    fprintf(out, ">>\nendobj\n");

    long xref_off = ftell(out);
    if (xref_off < 0) { fclose(out); remove(out_filepath); return 0; }
    fprintf(out, "xref\n%d 1\n%010ld 00000 n \r\n", info_id, obj_off);
    fprintf(out, "trailer\n<< /Size %d /Root %d 0 R /Info %d 0 R", size_max, catalog_id, info_id);
    /* /Prev must point at the previous xref table offset (the number after
       the last startxref token), not at the token itself. */
    size_t sx = pdf_find_startxref(doc->data, doc->size);
    if (sx > 0 && sx + 9 < doc->size) {
        const char* np = doc->data + sx + 9;
        while (np < doc->data + doc->size && *np && !isdigit((unsigned char)*np)) np++;
        if (np < doc->data + doc->size && isdigit((unsigned char)*np)) {
            size_t prev_off = (size_t)atol(np);
            if (prev_off > 0 && prev_off < doc->size) fprintf(out, " /Prev %zu", prev_off);
        }
    }
    fprintf(out, " >>\nstartxref\n%ld\n%%%%EOF\n", xref_off);
    fclose(out);
    return 1;
}

/* ================= Sidecar ink-annotation editing ================= */

PdfAnnShape* pdf_ann_begin_ink(PdfDoc* doc, int page_idx, COLORREF color, int stroke_width) {
    if (!doc || page_idx < 0 || page_idx >= doc->page_count || page_idx >= PDF_MAX_PAGES) return NULL;
    PdfVectorAnnotation* ann = &doc->annotations[page_idx];
    if (!ann->shapes) {
        ann->shapes = (PdfAnnShape*)calloc(PDF_ANN_MAX_SHAPES, sizeof(PdfAnnShape));
        if (!ann->shapes) return NULL;
        ann->page_idx = page_idx;
        strcpy(ann->unitName, "mm");
    }
    if (ann->shape_count >= PDF_ANN_MAX_SHAPES) return NULL;
    PdfAnnShape* s = &ann->shapes[ann->shape_count];
    memset(s, 0, sizeof(PdfAnnShape));
    s->type = 2;                          /* polyline */
    s->stroke = color;
    s->useStroke = 1;
    s->strokeWidth = stroke_width > 0 ? stroke_width : 1;
    s->useFill = 0;
    ann->shape_count++;
    return s;
}

/* Persists one page's ink strokes to the sidecar file the built-in loader
   reads on open (<pdfpath>.<page#>), in the syntax pdf_load_page_annotations
   parses (one case block, CreatePen + POINT/Polyline per stroke). */
int pdf_ann_save_page(PdfDoc* doc, int page_idx) {
    if (!doc || !doc->filepath[0] || page_idx < 0 || page_idx >= doc->page_count ||
        page_idx >= PDF_MAX_PAGES) return 0;
    PdfVectorAnnotation* ann = &doc->annotations[page_idx];
    char path[300];
    snprintf(path, sizeof(path), "%s.%d", doc->filepath, page_idx + 1);
    FILE* f = fopen(path, "wb");
    if (!f) return 0;
    fputs("case 1:\n{\n", f);
    int budget = 55000;                   /* loader ignores sidecars above 60000 bytes */
    for (int i = 0; i < ann->shape_count; i++) {
        PdfAnnShape* s = &ann->shapes[i];
        if (s->type != 2 || s->ptCount < 1) continue;   /* only ink strokes are written back */
        int n = s->ptCount < PDF_ANN_MAX_POINTS ? s->ptCount : PDF_ANN_MAX_POINTS;
        int need = n * 24 + 96;
        if (need > budget) break;
        budget -= need;
        fprintf(f, "  CreatePen(PS_SOLID, %d, RGB(%d,%d,%d));\n",
                s->strokeWidth > 0 ? s->strokeWidth : 1,
                (int)GetRValue(s->stroke), (int)GetGValue(s->stroke), (int)GetBValue(s->stroke));
        fputs("  POINT pts[] = { ", f);
        for (int j = 0; j < n; j++) {
            fprintf(f, "%sPT(%.2f,%.2f)", j ? ", " : "", s->ptsX[j], s->ptsY[j]);
        }
        fprintf(f, " };\n  Polyline(NULL, pts, %d);\n", n);
    }
    fputs("}\nbreak;\n", f);
    fclose(f);
    return 1;
}

int pdf_ann_clear_page(PdfDoc* doc, int page_idx) {
    if (!doc || page_idx < 0 || page_idx >= doc->page_count || page_idx >= PDF_MAX_PAGES) return 0;
    PdfVectorAnnotation* ann = &doc->annotations[page_idx];
    if (ann->shapes) {
        free(ann->shapes);
        ann->shapes = NULL;
    }
    ann->shape_count = 0;
    ann->dim_count = 0;
    if (doc->filepath[0]) {
        char path[300];
        snprintf(path, sizeof(path), "%s.%d", doc->filepath, page_idx + 1);
        remove(path);
    }
    return 1;
}

int pdf_get_page_text_items(PdfDoc* doc, int page_idx, PdfTextItem* items, int max_items) {
    return pdf_collect_page_text(doc, page_idx, items, max_items);
}

int pdf_get_page_text(PdfDoc* doc, int page_idx, char* out, int out_size) {
    if (!out || out_size <= 0) return 0;
    out[0] = '\0';
    if (!doc || page_idx < 0 || page_idx >= doc->page_count) return 0;

    PdfTextItem items[64];
    int n = pdf_collect_page_text(doc, page_idx, items, 64);
    int used = 0, i;
    for (i = 0; i < n; i++) {
        int len = (int)strlen(items[i].text);
        if (len <= 0) continue;
        if (used + len + 2 >= out_size) break;
        if (used > 0) out[used++] = '\n';
        memcpy(out + used, items[i].text, (size_t)len);
        used += len;
        out[used] = '\0';
    }
    return used;
}

#endif /* PDF_IMPLEMENTATION */
#endif /* PDF_H */