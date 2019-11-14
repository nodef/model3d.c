/*
 * m3dconv/step.h
 *
 * Copyright (C) 2019 bzt (bztsrc@gitlab)
 *
 * Permission is hereby granted, free of charge, to any person
 * obtaining a copy of this software and associated documentation
 * files (the "Software"), to deal in the Software without
 * restriction, including without limitation the rights to use, copy,
 * modify, merge, publish, distribute, sublicense, and/or sell copies
 * of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
 * WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 *
 * @brief simple 3D model to M3D converter STEP (ISO-10303-21-4) importer (Work In Progress)
 * https://gitlab.com/bztsrc/model3d
 *
 */

#include <assimp/cimport.h>

/* this code does not need to be fast. Being correct is more important. the standard is seriously fucked up
 * and NOT documented properly. You'll find dead links and password encrypted sites when searching for the spec...
 *
 * I'd like to say thanks to Vangipurapu, Naga Malleswari at Andhra University for their thesis being the only
 * reabable and understandable source on STEP files and extracting geometry.
 *
 * https://en.wikipedia.org/wiki/ISO_10303-21
 * https://www.iso.org/standard/76142.html
 * http://shodhganga.inflibnet.ac.in/bitstream/10603/14116/11/11_chapter_3.pdf
 * https://link.springer.com/content/pdf/10.1007%2F978-0-387-35490-3_9.pdf
 */

/* STEP tokens */
#define ST_END     0  /* end of statement */
#define ST_COMMA   1  /* , attribute separator */
#define ST_PAROP   2  /* ( */
#define ST_PARCL   3  /* ) */
#define ST_DOLLAR  4  /* $ */
#define ST_ASTERIX 5  /* * */
#define ST_ID      6  /* statement reference */
#define ST_ENUM    7  /* .enum. */
#define ST_LABEL   8  /* some label for an entity, probably function name if followed by ( */
#define ST_STRING  9  /* string literal */
#define ST_NUM    10  /* number literal */

/* we took 4 bits from 32, that leaves us 256 million unique strings and again that much unique numbers.
 * If that's not enough for your control points, then you're doing the parameterized surfaces thing wrong. */
#define ST_TOKEN(t, i)    (((i) << 4) | (t))
#define ST_TYPE(t)        ((t) & 15)
#define ST_PARAM(t)       ((t) >> 4)

/* closed shells in STEP file */
typedef struct {
    unsigned int id;
    char *name;
    struct aiMatrix4x4 transform;
} steproot_t;
unsigned int numclosedshells = 0;
steproot_t *closedshells = NULL;

/* cache for tokenized lines */
unsigned int numlines = 0;
unsigned int **lines = NULL;
/* cache for unique strings */
unsigned int numstrings = 0;
char **strings = NULL;
/* cache for unique numbers */
unsigned int numnum = 0;
float *num = NULL;

/**
 * Dump a STEP entity record
 */
void step_dump(unsigned int id)
{
    unsigned int i;

    if(!lines || id >= numlines || !lines[id] || !lines[id][0])
        printf("#%d not defined", id);
    else
        for(i = 1; i < lines[id][0] && lines[id][i] != ST_END; i++)
            switch(ST_TYPE(lines[id][i])) {
                case ST_COMMA: printf(", "); break;
                case ST_PAROP: printf("( "); break;
                case ST_PARCL: printf(") "); break;
                case ST_DOLLAR: printf("$ "); break;
                case ST_ASTERIX: printf("* "); break;
                case ST_ID: printf("#%d ", ST_PARAM(lines[id][i])); break;
                case ST_ENUM:
                case ST_LABEL: printf("%s ", strings[ST_PARAM(lines[id][i])]); break;
                case ST_STRING: printf("\"%s\" ", strings[ST_PARAM(lines[id][i])]); break;
                case ST_NUM: printf("%g ", num[ST_PARAM(lines[id][i])]); break;
            }
    printf("\n");
}

/**
 * The actual STEP parser
 *
 * We don't need to link with opencascade neither do we need that monstrocity called NIST SCL just to parse a
 * text file for some coordinates... we are only interested in the part 21-4 schema, and nothing else, and we
 * only need shapes, Bezier curves and surface, and NURBS geometry, nothing else (maybe annotations perhaps).
 */
m3d_t *step_parse(m3d_t *m3d)
{
    unsigned int i, j, k, l, m, n, o;
    char name[6];

    if(!lines) return m3d;

    /* get the closed shell root node(s). There can be more roots in a STEP file... both vertically and horizontally */
    for(i = 0; i < numlines; i++)
        if(lines[i] && lines[i][0] > 8 && ST_TYPE(lines[i][1]) == ST_LABEL && lines[i][2] == ST_PAROP &&
            ST_TYPE(lines[i][3]) == ST_STRING) {
            /* use product name as model name */
            if(!m3d->name && !strcmp(strings[ST_PARAM(lines[i][1])], "PRODUCT"))
                    m3d->name = _m3d_safestr(strings[ST_PARAM(lines[i][3])], 2);
            /* get the closed shell with name and transformation matrix */
            if(!strcmp(strings[ST_PARAM(lines[i][1])], "ADVANCED_BREP_SHAPE_REPRESENTATION") &&
                ST_TYPE(lines[i][6]) == ST_ID && lines[ST_TYPE(lines[i][6])] && lines[ST_TYPE(lines[i][6])][0] > 4) {
                for(j = m = -1U, n = 0, l = 6; l < 9 && lines[i][l] != ST_PARCL; l++) {
                    k = ST_PARAM(lines[i][l]);
                    if(ST_TYPE(lines[i][l]) == ST_ID && lines[k] && lines[k][0] > 4 && ST_TYPE(lines[k][1]) == ST_LABEL) {
                        if(!strcmp(strings[ST_PARAM(lines[k][1])], "MANIFOLD_SOLID_BREP") &&
                            ST_TYPE(lines[k][3]) == ST_STRING &&
                            ST_TYPE(lines[k][5]) == ST_ID && lines[ST_PARAM(lines[k][5])] &&
                            lines[ST_PARAM(lines[k][5])][0] > 5 && ST_TYPE(lines[ST_PARAM(lines[k][5])][1]) == ST_LABEL &&
                            ST_TYPE(lines[ST_PARAM(lines[k][5])][3]) == ST_STRING &&
                            !strcmp(strings[ST_PARAM(lines[ST_PARAM(lines[k][5])][1])], "CLOSED_SHELL")) {
                                n = ST_PARAM(lines[k][3]) ? ST_PARAM(lines[k][3]) :
                                    (ST_PARAM(lines[ST_PARAM(lines[k][5])][3]) ? ST_PARAM(lines[ST_PARAM(lines[k][5])][3]) :
                                    0);
                                j = ST_PARAM(lines[k][5]);
                        }
                        if(!strcmp(strings[ST_PARAM(lines[k][1])], "AXIS2_PLACEMENT_3D") && ST_TYPE(lines[k][5]) == ST_ID &&
                            ST_TYPE(lines[k][7]) == ST_ID && ST_TYPE(lines[k][9]) == ST_ID)
                                m = k;
                    }
                }
                if(j != -1U) {
                    /* add closed shell */
                    l = numclosedshells++;
                    closedshells = (steproot_t*)realloc(closedshells, numclosedshells * sizeof(steproot_t));
                    if(!closedshells) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                    closedshells[l].id = j;
                    /* find out its name */
                    if(!n && ST_PARAM(lines[i][3])) n = ST_PARAM(lines[i][3]);
                    if(n) {
                        closedshells[l].name = _m3d_safestr(strings[n], 0);
                    } else {
                        sprintf(name, "s%04x", l);
                        closedshells[l].name = _m3d_safestr(name, 0);
                    }
                    /* find the transformation matrix */
                    if(m != -1U) {
                        /* TODO: convert axis2_placement_3d in lines[m] to transformation matrix */
                        memset(&closedshells[l].transform, 0, sizeof(struct aiMatrix4x4));
                    } else
                        aiIdentityMatrix4(&closedshells[l].transform);
                }
            }
        }
    /* if the advanced method failed, look for solids */
    if(!numclosedshells)
        for(i = 0; i < numlines; i++)
            if(lines[i] && lines[i][0] > 5 && ST_TYPE(lines[i][1]) == ST_LABEL && lines[i][2] == ST_PAROP &&
                ST_TYPE(lines[i][3]) == ST_STRING && !strcmp(strings[ST_PARAM(lines[i][1])], "MANIFOLD_SOLID_BREP") &&
                ST_TYPE(lines[i][5]) == ST_ID && lines[ST_PARAM(lines[i][5])] && lines[ST_PARAM(lines[i][5])][0] > 5 &&
                ST_TYPE(lines[ST_PARAM(lines[i][5])][1]) == ST_LABEL &&
                !strcmp(strings[ST_PARAM(lines[ST_PARAM(lines[i][5])][1])], "CLOSED_SHELL")) {
                    j = numclosedshells++;
                    closedshells = (steproot_t*)realloc(closedshells, numclosedshells * sizeof(steproot_t));
                    if(!closedshells) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                    closedshells[j].id = ST_PARAM(lines[i][5]);
                    if(ST_PARAM(lines[i][3]) && strings[ST_PARAM(lines[i][3])][0])
                        closedshells[j].name = _m3d_safestr(strings[ST_PARAM(lines[i][3])], 0);
                    else if(ST_PARAM(lines[ST_PARAM(lines[i][5])][3]) && strings[ST_PARAM(lines[ST_PARAM(lines[i][5])][3])][0])
                        closedshells[j].name = _m3d_safestr(strings[ST_PARAM(lines[ST_PARAM(lines[i][5])][3])], 0);
                    else {
                        sprintf(name, "s%04x", j);
                        closedshells[j].name = _m3d_safestr(name, 0);
                    }
                    /* no transformation */
                    aiIdentityMatrix4(&closedshells[j].transform);
            }
    /* if all the above failed, simply look for closed shells */
    if(!numclosedshells)
        for(i = 0; i < numlines; i++)
            if(lines[i] && lines[i][0] > 5 && ST_TYPE(lines[i][1]) == ST_LABEL && lines[i][2] == ST_PAROP &&
                ST_TYPE(lines[i][3]) == ST_STRING && !strcmp(strings[ST_PARAM(lines[i][1])], "CLOSED_SHELL")) {
                    j = numclosedshells++;
                    closedshells = (steproot_t*)realloc(closedshells, numclosedshells * sizeof(steproot_t));
                    if(!closedshells) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                    closedshells[j].id = i;
                    if(ST_PARAM(lines[i][3]) && strings[ST_PARAM(lines[i][3])][0])
                        closedshells[j].name = _m3d_safestr(strings[ST_PARAM(lines[i][3])], 0);
                    else {
                        sprintf(name, "s%04x", j);
                        closedshells[j].name = _m3d_safestr(name, 0);
                    }
                    /* no transformation */
                    aiIdentityMatrix4(&closedshells[j].transform);
            }
    /* parse them (if we have found any) into M3D shapes */
    if(numclosedshells) {
        o = m3d->numshape; m3d->numshape += numclosedshells;
        m3d->shape = (m3dh_t*)realloc(m3d->shape, m3d->numshape * sizeof(m3dh_t));
        if(!m3d->shape) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
        memset(&m3d->shape[o], 0, (m3d->numshape - o) * sizeof(m3dh_t));
        for(i = 0; i < numclosedshells; i++) {
            m3d->shape[o + i].name = closedshells[i].name;
            printf("name '%s', id %d, children:\n", closedshells[i].name, closedshells[i].id);
            /* TODO: we just print out tokens for now */
            k = closedshells[i].id;
            for(l = 6; l < lines[k][0] && lines[k][l] != ST_PARCL; l++) {
                if(ST_TYPE(lines[k][l]) == ST_ID && lines[ST_PARAM(lines[k][l])] && lines[ST_PARAM(lines[k][l])][0] > 2) {
                    printf("  ");
                    step_dump(ST_PARAM(lines[k][l]));
                }
            }
        }
    }

    /* free cache */
    for(i = 0; i < numlines; i++)
        if(lines[i]) free(lines[i]);
    for(i = 0; i < numstrings; i++)
        if(strings[i]) free(strings[i]);
    if(lines) { free(lines); lines = NULL; }
    if(strings) { free(strings); strings = NULL; }
    if(num) { free(num); num = NULL; }
    if(closedshells) { free(closedshells); closedshells = NULL; }
    numlines = numstrings = numnum = numclosedshells = 0;

    return m3d;
}

/**
 * Add a string to a unique list
 */
unsigned int step_addstr(char *s, char *e)
{
    unsigned int i, l;
    if(!s) return 0;
    if(e) l = (unsigned int)(e-s); else l = strlen(s);
    if(!l || !strcmp(s, "none") || !strcmp(s, "NONE")) return 0;
    for(i = 0; i < numstrings; i++)
        if(strlen(strings[i]) == l && !memcmp(s, strings[i], l)) return i;
    if(numstrings >= 0x0FFFFFFF) { fprintf(stderr, "m3dconv: too many unique strings\n"); exit(1); }
    i = numstrings++;
    strings = (char**)realloc(strings, numstrings * sizeof(char*));
    if(!strings) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
    strings[i] = (char*)malloc(l + 1);
    if(!strings[i]) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
    memcpy(strings[i], s, l);
    strings[i][l] = 0;
    return i;
}

/**
 * Add a number to a unique list
 */
unsigned int step_addnum(float f)
{
    unsigned int i;
    for(i = 0; i < numnum; i++)
        if(num[i] == f) return i;
    if(numnum >= 0x0FFFFFFF) { fprintf(stderr, "m3dconv: too many unique numbers\n"); exit(1); }
    i = numnum++;
    num = (float*)realloc(num, numnum * sizeof(float));
    if(!num) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
    num[i] = f;
    return i;
}

/**
 * Load a model and convert it's structures into a Model 3D in-memory format
 */
m3d_t *step_load(char *data)
{
    unsigned int idx, i, j, line = 1;
    char *s, *e, np;
    m3d_t *m3d;
    float f = 0.0f;

    m3d = (m3d_t*)malloc(sizeof(m3d_t));
    if(!m3d) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
    memset(m3d, 0, sizeof(m3d_t));
    m3d->flags = M3D_FLG_FREESTR;

    /* parse header */
    while(*data && memcmp(data, "ENDSEC;", 7)) {
        if(data[0] == '/' && data[1] == '*') {
            for(data += 2; *data && (data[-1] != '/' || data[-2] != '*'); data++)
                if(data[0] == '\n') line++;
            continue;
        }
        if(!memcmp(data, "FILE_NAME", 9)) {
            for(data += 9, np = 0; *data && *data != ';'; data++) {
                if(data[0] == '/' && data[1] == '*') {
                    for(data += 2; *data && (data[0] != '/' || data[-1] != '*'); data++)
                        if(data[0] == '\n') line++;
                    continue;
                }
                if(data[0] == '\'') {
                    data++;
                    for(s = data; data[0] && data[0] != '\''; data++);
                    if(np == 2) { *data++ = 0; m3d->author = _m3d_safestr(s, 2); }
                }
                if(*data == ',') np++;
            }
        }
        if(!memcmp(data, "FILE_DESCRIPTION", 16)) {
            data += 16;
            while(*data && *data != '\'') {
                if(data[0] == '/' && data[1] == '*') {
                    for(data += 2; *data && (data[-1] != '/' || data[-2] != '*'); data++)
                        if(data[0] == '\n') line++;
                    continue;
                }
                data++;
            }
            if(*data == '\'') {
                data++;
                for(s = data; data[0] && data[0] != '\''; data++);
                *data++ = 0;
                s = _m3d_safestr((char*)s, 2);
                if(s && *s) {
                    m3d->desc = (char*)malloc(strlen(s) + 56);
                    if(!m3d->desc) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                    sprintf(m3d->desc, "ISO-10303-21\nGENERATOR=m3dconv-1.0.0\nFILE_DESCRIPTION=%s\n", s);
                    free(s);
                }
            }
        }
        if(!memcmp(data, "FILE_SCHEMA", 11)) {
            data += 11;
            while(*data && *data != '\'') {
                if(data[0] == '/' && data[1] == '*') {
                    for(data += 2; *data && (data[-1] != '/' || data[-2] != '*'); data++)
                        if(data[0] == '\n') line++;
                    continue;
                }
                data++;
            }
            if(*data == '\'') {
                data++;
                if(memcmp(data, "AUTOMOTIVE_DESIGN { 1 0 10303 214 1 1 1", 39)) {
                    for(s = data; data[0] && data[0] != '\''; data++);
                    *data++ = 0;
                    fprintf(stderr, "m3dconv: unsupported STEP schema '%s', result might be wrong\n", s);
                }
            }
        }
        if(data[0] == '\n') line++;
        data++;
    }
    if(*data) data++;

    /* parse data */
    step_addstr("(null)", NULL);
    while(*data) {
        /* find data section blocks */
        while(*data && memcmp(data, "DATA;", 5)) {
            /* skip comments and keep track of the actual line number */
            if(data[0] == '/' && data[1] == '*') {
                for(data += 2; *data && (data[-1] != '/' || data[-2] != '*'); data++)
                    if(data[0] == '\n') line++;
                continue;
            }
            if(data[0] == '\n') line++;
            data++;
        }
        /* clean up STEP statements. This is a nightmare, some idiots must have designed the spec */
        while(*data && memcmp(data, "ENDSEC;", 7)) {
            data = _m3d_findnl(data);
            line++;
            for(; *data == ' ' || *data == '\t' || *data == '\r' || *data == '\n' || *data == '/' || *data == ';'; data++) {
                if(data[0] == '/' && data[1] == '*') {
                    for(data += 2; *data && (data[0] != '/' || data[-1] != '*'); data++)
                        if(data[0] == '\n') line++;
                }
                if(data[0] == '\n') line++;
            }
            /* first, read the lines into a clean tokenized form. We must read *EVERYTHING* in advance, because identifier
             * references can be backward and forward as well... Even worse, lines can be in *ANY* order... What kind of fool
             * designed this file format??? This supposed to be a declerative language only, not a fully blown, insane
             * programming language structure! */
            if(*data == '#') {
                data = _m3d_getint(data + 1, &idx);
                for(; *data == ' ' || *data == '\t' || *data == '\r' || *data == '\n' || *data == '/' || *data == '='; data++) {
                    if(data[0] == '/' && data[1] == '*') {
                        for(data += 2; *data && (data[0] != '/' || data[-1] != '*'); data++)
                            if(data[0] == '\n') line++;
                    }
                    if(data[0] == '\n') line++;
                }
                if(idx >= numlines) {
                    i = numlines; numlines += 512;
                    if(numlines >= 0x0FFFFFFF) { fprintf(stderr, "m3dconv: too many statements\n"); exit(1); }
                    lines = (unsigned int**)realloc(lines, numlines * sizeof(unsigned int*));
                    if(!lines) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                    memset(&lines[i], 0, (numlines - i) * sizeof(unsigned int*));
                }
                /* find the actual end of the statement... don't increment line yet */
                for(s = data, i = 0; *data && (i || *data != ';'); data++) {
                    if(data[0] == '/' && data[1] == '*') {
                        for(data += 2; *data && (data[0] != '/' || data[-1] != '*'); data++);
                        continue;
                    }
                    if(data[0] == '\'') {
                        for(data++; *data && data[0] != '\''; data++)
                            if(data[0] == '\\') data++;
                        continue;
                    }
                    if(*data == '(') i++;
                    if(*data == ')') i--;
                }
                /* assume every character is a different token */
                lines[idx] = (unsigned int*)realloc(lines[idx], ((int)(data - s) + 1) * sizeof(unsigned int));
                if(!lines[idx]) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                /* tokenize statement */
                for(i = 1; s < data;) {
                    if(s[0] == '/' && s[1] == '*') {
                        for(s += 2; s < data && *s && (s[-1] != '/' || s[-2] != '*'); s++)
                            if(s[0] == '\n') line++;
                        continue;
                    } else
                    if(*s == ' ' || *s == '\r' || *s == '\n' || *s == '\t' || *s == ';') {
                        if(s[0] == '\n') line++;
                        s++;
                    } else
                    if(*s == ',') { lines[idx][i++] = ST_COMMA; s++; } else
                    if(*s == '(') { lines[idx][i++] = ST_PAROP; s++; } else
                    if(*s == ')') { lines[idx][i++] = ST_PARCL; s++; } else
                    if(*s == '$') { lines[idx][i++] = ST_DOLLAR; s++; } else
                    if(*s == '*') { lines[idx][i++] = ST_ASTERIX; s++; } else
                    if(*s == '.') {
                        for(e = s + 1; e < data && *e && *e != '.'; e++);
                        e++;
                        lines[idx][i++] = ST_TOKEN(ST_ENUM, step_addstr(s, e));
                        s = e;
                    } else
                    if(*s == '\'') {
                        for(s++, e = s; e < data && *e && *e != '\''; e++) { if(*e == '\\') e++; }
                        lines[idx][i++] = ST_TOKEN(ST_STRING, step_addstr(s, e));
                        s = e + 1;
                    } else
                    if((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')) {
                        for(e = s; e < data && *e && *e != '\'' && *e != '\"' && *e != '/' && *e != '(' && *e != ')' &&
                            *e != ',' && *e != ';' && *e != ' ' && *e != '\t' && *e != '\r' && *e != '\n'; e++);
                        lines[idx][i++] = ST_TOKEN(ST_LABEL, step_addstr(s, e));
                        s = e;
                    } else if(*s == '#') {
                        s = _m3d_getint(s + 1, &j);
                        lines[idx][i++] = ST_TOKEN(ST_ID, j);
                    } else if(*s == '\"') {
                        /* FIXME: WTF is unused bits indicator? is this BE really or sometimes LE? */
                        /*
                        idx = 0;
                        s = _m3d_gethex(s + 2, &j);
                        ((unsigned char*)&f)[3] = ((unsigned char*)&j)[0];
                        ((unsigned char*)&f)[2] = ((unsigned char*)&j)[1];
                        ((unsigned char*)&f)[1] = ((unsigned char*)&j)[2];
                        ((unsigned char*)&f)[0] = ((unsigned char*)&j)[3];
                        lines[idx][i++] = ST_TOKEN(ST_NUM, step_addnum(f));
                        */
                        fprintf(stderr, "m3dconv: warning, unparsed hex value '%c%c%c%c...' in line %d\n",
                            s[0], s[1], s[2], s[3], line);
                        for(; s < data && *s && *s != '\"'; s++);
                        s++;
                    } else if(*s == '-' || (*s >= '0' && *s <= '9')) {
                        for(e = s; *e == '-' || *e == '+' || *e == '.' || (*e >= '0' && *e <= '9') || *e == 'e' || *e == 'E'; e++);
                        f = (float)strtod(s, &s);
                        lines[idx][i++] = ST_TOKEN(ST_NUM, step_addnum(f));
                    } else {
                        /* should never reach this */
                        fprintf(stderr, "m3dconv: warning, unrecognized token '%c%c%c%c...' in line %d\n",
                            s[0], s[1], s[2], s[3], line);
                        s++;
                    }
                }
                lines[idx][0] = i;
                lines[idx][i++] = ST_END;
                /* free extra memory */
                lines[idx] = (unsigned int*)realloc(lines[idx], i * sizeof(unsigned int));
                if(!lines[idx]) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
            }
        }
        /* when we reached endsec, then we have all the identifiers, so parse */
        m3d = step_parse(m3d);
    }
    if(!m3d->numshape)
        fprintf(stderr, "m3dconv: no closed shell solid brep was found in STEP file.\n");

    fprintf(stderr, "m3dconv: geometry not parsed yet, sorry.\n");
    return m3d;
}
