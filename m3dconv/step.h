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

/* this code does not need to be fast. Being correct is more important */

/* STEP tokens */
#define STEP_END     0  /* end of statement */
#define STEP_COMMA   1  /* , attribute separator */
#define STEP_PAROP   2  /* ( */
#define STEP_PARCL   3  /* ) */
#define STEP_DOLLAR  4  /* $ */
#define STEP_ASTERIX 5  /* * */
#define STEP_ID      6  /* statement reference */
#define STEP_ENUM    7  /* .enum. */
#define STEP_LABEL   8  /* some label for an entity, probably function name if followed by ( */
#define STEP_STRING  9  /* string literal */
#define STEP_NUM    10  /* number literal */

/* we took 4 bits from 32, that leaves us 256 million unique strings and again that much unique numbers.
 * If that's not enough for your control points, then you're doing the parameterized surfaces thing wrong. */
#define STEP_TOKEN(t, i)    (((i) << 4) | (t))
#define STEP_TYPE(t)        ((t) & 15)
#define STEP_PARAM(t)       ((t) >> 4)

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
 * The actual STEP parser
 *
 * We don't need to link with opencascade neither do we need that monstrocity called NIST SCL just to parse a
 * text file for some coordinates... we are only interested in the part 21-4 schema, and nothing else, and we
 * only need mesh, Bezier curves and surface, and NURBS geometry, nothing else (maybe annotations perhaps).
 * Actually we are only interested what's inside GEOMETRIC_REPRESENTATION_CONTEXT blocks.
 *   CARTESIAN_POINT = vertex coordinate
 *   B_SPLINE_CURVE_WITH_KNOTS = bspline2d
 *   RATIONAL_B_SPLINE_SURFACE = nurbs
 */
m3d_t *step_parse(m3d_t *m3d)
{
    unsigned int i, j;

    if(!lines) return m3d;

    /* look for geometric contexts */
    for(i = 0; i < numlines; i++) {
        if(!lines[i]) continue;
        /* use product name as model name */
        if(!m3d->name && STEP_TYPE(lines[i][0]) == STEP_LABEL && lines[i][1] == STEP_PAROP &&
            STEP_TYPE(lines[i][2]) == STEP_STRING && !strcmp(strings[STEP_PARAM(lines[i][0])], "PRODUCT"))
                m3d->name = _m3d_safestr(strings[STEP_PARAM(lines[i][2])], 2);

        /* TODO: we just print out tokens for now */
        printf("%4d. ", i);
        for(j = 0; lines[i][j] != STEP_END; j++)
            switch(STEP_TYPE(lines[i][j])) {
                case STEP_COMMA: printf(", "); break;
                case STEP_PAROP: printf("( "); break;
                case STEP_PARCL: printf(") "); break;
                case STEP_DOLLAR: printf("$ "); break;
                case STEP_ASTERIX: printf("* "); break;
                case STEP_ID: printf("#%d ", STEP_PARAM(lines[i][j])); break;
                case STEP_ENUM:
                case STEP_LABEL: printf("%s ", strings[STEP_PARAM(lines[i][j])]); break;
                case STEP_STRING: printf("\"%s\" ", strings[STEP_PARAM(lines[i][j])]); break;
                case STEP_NUM: printf("%g ", num[STEP_PARAM(lines[i][j])]); break;
            }
        printf("\n");
    }

    /* free cache */
    for(i = 0; i < numlines; i++)
        if(lines[i]) free(lines[i]);
    for(i = 0; i < numstrings; i++)
        if(strings[i]) free(strings[i]);
    if(lines) { free(lines); lines = NULL; }
    if(strings) { free(strings); strings = NULL; }
    if(num) { free(num); num = NULL; }
    numlines = numstrings = numnum = 0;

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
    for(i = 0; i < numstrings; i++)
        if(!memcmp(s, strings[i], l) && !strings[i][l]) return i;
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
                lines[idx] = (unsigned int*)realloc(lines[idx], (data - s) * sizeof(unsigned int));
                if(!lines[idx]) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                /* tokenize statement */
                for(i = 0; s < data;) {
                    if(s[0] == '/' && s[1] == '*') {
                        for(s += 2; s < data && *s && (s[-1] != '/' || s[-2] != '*'); s++)
                            if(s[0] == '\n') line++;
                        continue;
                    } else
                    if(*s == ' ' || *s == '\r' || *s == '\n' || *s == '\t' || *s == ';') {
                        if(s[0] == '\n') line++;
                        s++;
                    } else
                    if(*s == ',') { lines[idx][i++] = STEP_COMMA; s++; } else
                    if(*s == '(') { lines[idx][i++] = STEP_PAROP; s++; } else
                    if(*s == ')') { lines[idx][i++] = STEP_PARCL; s++; } else
                    if(*s == '$') { lines[idx][i++] = STEP_DOLLAR; s++; } else
                    if(*s == '*') { lines[idx][i++] = STEP_ASTERIX; s++; } else
                    if(*s == '.') {
                        for(e = s + 1; e < data && *e && *e != '.'; e++);
                        e++;
                        lines[idx][i++] = STEP_TOKEN(STEP_ENUM, step_addstr(s, e));
                        s = e;
                    } else
                    if(*s == '\'') {
                        for(s++, e = s; e < data && *e && *e != '\''; e++) { if(*e == '\\') e++; }
                        lines[idx][i++] = STEP_TOKEN(STEP_STRING, step_addstr(s, e));
                        s = e + 1;
                    } else
                    if((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')) {
                        for(e = s; e < data && *e && *e != '\'' && *e != '\"' && *e != '/' && *e != '(' && *e != ')' &&
                            *e != ',' && *e != ';'; e++);
                        lines[idx][i++] = STEP_TOKEN(STEP_LABEL, step_addstr(s, e));
                        s = e;
                    } else if(*s == '#') {
                        s = _m3d_getint(s + 1, &j);
                        lines[idx][i++] = STEP_TOKEN(STEP_ID, j);
                    } else if(*s == '\"') {
                        /* FIXME: WTF is unused bits indicator? is this BE really or sometimes LE? */
                        /*
                        idx = 0;
                        s = _m3d_gethex(s + 2, &j);
                        ((unsigned char*)&f)[3] = ((unsigned char*)&j)[0];
                        ((unsigned char*)&f)[2] = ((unsigned char*)&j)[1];
                        ((unsigned char*)&f)[1] = ((unsigned char*)&j)[2];
                        ((unsigned char*)&f)[0] = ((unsigned char*)&j)[3];
                        lines[idx][i++] = STEP_TOKEN(STEP_NUM, step_addnum(f));
                        */
                        fprintf(stderr, "m3dconv: warning, unparsed hex value '%c%c%c%c...' in line %d\n",
                            s[0], s[1], s[2], s[3], line);
                        for(; s < data && *s && *s != '\"'; s++);
                        s++;
                    } else if(*s == '-' || (*s >= '0' && *s <= '9')) {
                        for(e = s; *e == '-' || *e == '+' || *e == '.' || (*e >= '0' && *e <= '9') || *e == 'e' || *e == 'E'; e++);
                        f = (float)strtod(s, &s);
                        lines[idx][i++] = STEP_TOKEN(STEP_NUM, step_addnum(f));
                    } else {
                        /* should never reach this */
                        fprintf(stderr, "m3dconv: warning, unrecognized token '%c%c%c%c...' in line %d\n",
                            s[0], s[1], s[2], s[3], line);
                        s++;
                    }
                }
                lines[idx][i++] = STEP_END;
                /* free extra memory */
                lines[idx] = (unsigned int*)realloc(lines[idx], i * sizeof(unsigned int));
                if(!lines[idx]) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
            }
        }
        /* when we reached endsec, then we have all the identifiers, so parse */
        m3d = step_parse(m3d);
    }

    fprintf(stderr, "m3dconv: not implemented, only STEP header parsed so far, sorry.\n");
    return m3d;
}
