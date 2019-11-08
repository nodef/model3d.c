/*
 * m3dconv/m3dconv.c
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
 * @brief simple 3D model to M3D converter
 * https://gitlab.com/bztsrc/model3d
 *
 */

#include <stdlib.h>
#include <stdio.h>

#include <assimp/cimport.h>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

/* command line parameters */
float arg_scale = 0.0, arg_framedelay = 1.0;
char *arg_name=NULL, *arg_license=NULL, *arg_author=NULL, *arg_comment=NULL, *errstr = NULL, arg_rot[32];
int zip = 1, ascii = 0, doinline = 0, storeinline = 0, doextract = 0, doworld = 0, matlib = 0, quality = 0, dump = 0;
int right = 0, norm = 1, domesh = 0, withoutnorm = 0, withoutuv = 0, verbose = 0, ground = 0;

#define M3D_IMPLEMENTATION
#define M3D_EXPORTER
#define M3D_ASCII
#define M3D_LOG(x) do{if(verbose>1)printf("  %s\n",x);}while(0)
#define M3D_VERTEXTYPE
#include <m3d.h>

#include "dump.h"

/* variables to the material library creator */
uint32_t nummaterial = 0;
m3dm_t *material = NULL;

uint32_t numinlined = 0;
m3di_t *inlined = NULL;

/**
 * External asset reader for the readfile callback. Also used to load the model itself
 */
unsigned char *readfile(char *fn, unsigned int *size)
{
    FILE *f;
    unsigned char *ret = NULL;
    char *in, *p;

    *size = 0;
    f = fopen(fn, "rb");
    if(f) {
        fseek(f, 0L, SEEK_END);
        *size = (unsigned int)ftell(f);
        fseek(f, 0L, SEEK_SET);
        ret = (unsigned char*)malloc(*size + 1);
        if(ret) {
            fread(ret, *size, 1, f);
            ret[*size] = 0;
        } else
            *size = 0;
        fclose(f);
        if(storeinline) {
            inlined = (m3di_t*)realloc(inlined, (numinlined+1) * sizeof(m3di_t));
            in = strrchr(fn, '/');
            if(!in) in = strrchr(fn, '\\');
            if(!in) in = fn; else in++;
            in = _m3d_safestr(in, 0);
            p = strrchr(in, '.');
            if(p && (p[1] == 'p' || p[1] == 'P') && (p[2] == 'n' || p[2] == 'N') && (p[3] == 'g' || p[3] == 'G')) *p = 0;
            inlined[numinlined].name = in;
            inlined[numinlined].length = *size;
            inlined[numinlined].data = ret;
            numinlined++;
        }
    }
    return ret;
}

/**
 * Parse materials from a model, collect them in global variables and remove them from the file
 */
void parse_material(char *fn)
{
    unsigned int size, i, j, k, l;
    unsigned char *out, *data = readfile(fn, &size);
    m3d_t *m3d;
    FILE *f;

    if(data) {
        storeinline = 1;
        m3d = m3d_load(data, readfile, free, NULL);
        if(m3d && m3d->nummaterial) {
            for(i = 0; i < m3d->nummaterial; i++) {
                for(j = 0, k = -1U; j < nummaterial; j++)
                    if(!strcmp(m3d->material[i].name, material[j].name)) { k = j; break; }
                if(k == -1U) {
                    k = nummaterial++;
                    material = (m3dm_t*)realloc(material, nummaterial * sizeof(m3dm_t));
                    if(!material) { fprintf(stderr, "m3dconv: memory allocation error\n"); exit(3); }
                    material[k].name = m3d->material[i].name;
                    material[k].numprop = m3d->material[i].numprop;
                    material[k].prop = m3d->material[i].prop;
                    /* replace textureids with the index in the global inlined array */
                    for(j = 0; j < material[k].numprop; j++)
                        if(material[k].prop[j].type >= 128 && material[k].prop[j].value.textureid < m3d->numtexture)
                            for(l = 0; l < numinlined; l++)
                                if(!strcmp(m3d->texture[material[k].prop[j].value.textureid].name, inlined[l].name)) {
                                    material[k].prop[j].value.textureid = l;
                                    break;
                                }
                }
            }
            /* if it was a binary model, remove materials and save back */
            if(M3D_CHUNKMAGIC(data, '3','D','M','O')) {
                /* remove materials and inlined textures (but not inlined scripts) */
                for(i = 0; i < m3d->numinlined; i++)
                    for(j = 0; j < m3d->numtexture; j++)
                        if(!strcmp(m3d->inlined[i].name, m3d->texture[j].name))
                            m3d->inlined[i].name = NULL;
                m3d->nummaterial = 0;
                m3d->material = NULL;
                m3d->numtexture = 0;
                m3d->texture = NULL;
                out = m3d_save(m3d, m3d->vc_s == 1? 0 : (m3d->vc_s == 2 ? 1 : (m3d->vc_s == 8 ? 3 : 2)),
                    (m3d->flags & M3D_FLG_FREERAW ? 0 : M3D_EXP_NOZLIB) | (m3d->inlined ? M3D_EXP_INLINE : 0), &size);
                if(out) {
                    f = fopen(fn, "wb");
                    if(f) {
                        fwrite(out, size, 1, f);
                        fclose(f);
                    }
                    free(out);
                }
            }
        }
        /* don't free data and m3d, because material array still has pointers into them */
    }
}

/**
 * Get the bounding cube of the model
 */
void bcube(m3d_t *m3d, M3D_FLOAT *min_x, M3D_FLOAT *max_x, M3D_FLOAT *min_y, M3D_FLOAT *max_y, M3D_FLOAT *min_z, M3D_FLOAT *max_z)
{
    unsigned int i;
    *min_x = *min_y = *min_z = (M3D_FLOAT)1e10;
    *max_x = *max_y = *max_z = (M3D_FLOAT)-1e10;
    for(i = 0; i < m3d->numvertex; i++) {
        if(m3d->vertex[i].type || m3d->vertex[i].skinid == (M3D_INDEX)-2U) continue;
        if(m3d->vertex[i].x > *max_x) *max_x = m3d->vertex[i].x;
        if(m3d->vertex[i].x < *min_x) *min_x = m3d->vertex[i].x;
        if(m3d->vertex[i].y > *max_y) *max_y = m3d->vertex[i].y;
        if(m3d->vertex[i].y < *min_y) *min_y = m3d->vertex[i].y;
        if(m3d->vertex[i].z > *max_z) *max_z = m3d->vertex[i].z;
        if(m3d->vertex[i].z < *min_z) *min_z = m3d->vertex[i].z;
    }
}

/*** Assimp specific code. BEWARE, DRAGONS LIVE HERE ***/
const struct aiScene *scene = NULL;

typedef struct {
    char *pKey;
    unsigned int type;
    unsigned int index;
} aiMatProp;

/* --- Scalar Properties ---        !!!!! must match m3d_propertytypes !!!!! */
static aiMatProp aiProps[] = {
    { AI_MATKEY_COLOR_DIFFUSE },                                /* m3dp_Kd */
    { AI_MATKEY_COLOR_AMBIENT },                                /* m3dp_Ka */
    { AI_MATKEY_COLOR_SPECULAR },                               /* m3dp_Ks */
    { AI_MATKEY_SHININESS },                                    /* m3dp_Ns */
    { AI_MATKEY_COLOR_EMISSIVE },                               /* m3dp_Ke */
    { AI_MATKEY_COLOR_REFLECTIVE },                             /* m3dp_Tf */
    { AI_MATKEY_BUMPSCALING },                                  /* m3dp_Km */
    { AI_MATKEY_OPACITY },                                      /* m3dp_d */
    { AI_MATKEY_SHADING_MODEL },                                /* m3dp_il */

    { NULL, 0, 0 },                                             /* m3dp_Pr */
    { AI_MATKEY_REFLECTIVITY },                                 /* m3dp_Pm */
    { NULL, 0, 0 },                                             /* m3dp_Ps */
    { AI_MATKEY_REFRACTI },                                     /* m3dp_Ni */
    { NULL, 0, 0 },
    { NULL, 0, 0 },
    { NULL, 0, 0 },
    { NULL, 0, 0 }
};

/* --- Texture Map Properties ---   !!!!! must match m3d_propertytypes !!!!! */
static aiMatProp aiTxProps[] = {
    { AI_MATKEY_TEXTURE_DIFFUSE(0) },                        /* m3dp_map_Kd */
    { AI_MATKEY_TEXTURE_AMBIENT(0) },                        /* m3dp_map_Ka */
    { AI_MATKEY_TEXTURE_SPECULAR(0) },                       /* m3dp_map_Ks */
    { AI_MATKEY_TEXTURE_SHININESS(0) },                      /* m3dp_map_Ns */
    { AI_MATKEY_TEXTURE_EMISSIVE(0) },                       /* m3dp_map_Ke */
    { NULL, 0, 0 },                                          /* m3dp_map_Tf */
    { AI_MATKEY_TEXTURE_HEIGHT(0) },                         /* m3dp_bump */
    { AI_MATKEY_TEXTURE_OPACITY(0) },                        /* m3dp_map_d */
    { AI_MATKEY_TEXTURE_REFLECTION(0) },                     /* m3dp_refl */

    { AI_MATKEY_TEXTURE(aiTextureType_DIFFUSE_ROUGHNESS,0) },/* m3dp_map_Pr */
    { AI_MATKEY_TEXTURE(aiTextureType_METALNESS,0) },        /* m3dp_map_Pm */
    { NULL, 0, 0 },                                          /* m3dp_map_Ps */
    { AI_MATKEY_TEXTURE(aiTextureType_AMBIENT_OCCLUSION,0) },/* m3dp_map_Ni */
    { NULL, 0, 0 },
    { NULL, 0, 0 },
    { NULL, 0, 0 },
    { NULL, 0, 0 }
};

typedef struct {
    struct aiNode *node;
    struct aiMatrix4x4 mt;
    uint32_t parent;
    M3D_INDEX boneid;
    M3D_INDEX pos;
    M3D_INDEX ori;
    M3D_INDEX lpos;
    M3D_INDEX lori;
    int isbone;
} node_t;
node_t *nodes = NULL;
unsigned int numnodes = 0;
unsigned int numskeleton = 0;

/* helpers for debugging */
void _assimp_prt(struct aiMatrix4x4 *m)
{
    printf("%g %g %g %g\n", m->a1,m->a2,m->a3,m->a4);
    printf("%g %g %g %g\n", m->b1,m->b2,m->b3,m->b4);
    printf("%g %g %g %g\n", m->c1,m->c2,m->c3,m->c4);
    printf("%g %g %g %g\n\n", m->d1,m->d2,m->d3,m->d4);
}
void _assimp_nodedump(struct aiNode *node, int l)
{
    unsigned int i;

    if(!node) return;
    for(i=0;(int)i < l; i++) printf("  ");
    printf("node '%s'\n", node->mName.data);
    _assimp_prt(&node->mTransformation);
    for (i = 0; i < node->mNumChildren; i++)
        _assimp_nodedump(node->mChildren[i], l+1);
}

/* those lazy assimp devs forgot to expose aiInverseMatrix4() */
void _assimp_inverse(struct aiMatrix4x4 *m)
{
    struct aiMatrix4x4 ret;
    float det =
          m->a1*m->b2*m->c3*m->d4 - m->a1*m->b2*m->c4*m->d3 + m->a1*m->b3*m->c4*m->d2 - m->a1*m->b3*m->c2*m->d4
        + m->a1*m->b4*m->c2*m->d3 - m->a1*m->b4*m->c3*m->d2 - m->a2*m->b3*m->c4*m->d1 + m->a2*m->b3*m->c1*m->d4
        - m->a2*m->b4*m->c1*m->d3 + m->a2*m->b4*m->c3*m->d1 - m->a2*m->b1*m->c3*m->d4 + m->a2*m->b1*m->c4*m->d3
        + m->a3*m->b4*m->c1*m->d2 - m->a3*m->b4*m->c2*m->d1 + m->a3*m->b1*m->c2*m->d4 - m->a3*m->b1*m->c4*m->d2
        + m->a3*m->b2*m->c4*m->d1 - m->a3*m->b2*m->c1*m->d4 - m->a4*m->b1*m->c2*m->d3 + m->a4*m->b1*m->c3*m->d2
        - m->a4*m->b2*m->c3*m->d1 + m->a4*m->b2*m->c1*m->d3 - m->a4*m->b3*m->c1*m->d2 + m->a4*m->b3*m->c2*m->d1;
    if(det == 0.0 || det == -0.0) det = 1.0; else det = 1.0 / det;
    ret.a1 = det *(m->b2*(m->c3*m->d4 - m->c4*m->d3) + m->b3*(m->c4*m->d2 - m->c2*m->d4) + m->b4*(m->c2*m->d3 - m->c3*m->d2));
    ret.a2 = -det*(m->a2*(m->c3*m->d4 - m->c4*m->d3) + m->a3*(m->c4*m->d2 - m->c2*m->d4) + m->a4*(m->c2*m->d3 - m->c3*m->d2));
    ret.a3 = det *(m->a2*(m->b3*m->d4 - m->b4*m->d3) + m->a3*(m->b4*m->d2 - m->b2*m->d4) + m->a4*(m->b2*m->d3 - m->b3*m->d2));
    ret.a4 = -det*(m->a2*(m->b3*m->c4 - m->b4*m->c3) + m->a3*(m->b4*m->c2 - m->b2*m->c4) + m->a4*(m->b2*m->c3 - m->b3*m->c2));
    ret.b1 = -det*(m->b1*(m->c3*m->d4 - m->c4*m->d3) + m->b3*(m->c4*m->d1 - m->c1*m->d4) + m->b4*(m->c1*m->d3 - m->c3*m->d1));
    ret.b2 = det *(m->a1*(m->c3*m->d4 - m->c4*m->d3) + m->a3*(m->c4*m->d1 - m->c1*m->d4) + m->a4*(m->c1*m->d3 - m->c3*m->d1));
    ret.b3 = -det*(m->a1*(m->b3*m->d4 - m->b4*m->d3) + m->a3*(m->b4*m->d1 - m->b1*m->d4) + m->a4*(m->b1*m->d3 - m->b3*m->d1));
    ret.b4 = det *(m->a1*(m->b3*m->c4 - m->b4*m->c3) + m->a3*(m->b4*m->c1 - m->b1*m->c4) + m->a4*(m->b1*m->c3 - m->b3*m->c1));
    ret.c1 = det *(m->b1*(m->c2*m->d4 - m->c4*m->d2) + m->b2*(m->c4*m->d1 - m->c1*m->d4) + m->b4*(m->c1*m->d2 - m->c2*m->d1));
    ret.c2 = -det*(m->a1*(m->c2*m->d4 - m->c4*m->d2) + m->a2*(m->c4*m->d1 - m->c1*m->d4) + m->a4*(m->c1*m->d2 - m->c2*m->d1));
    ret.c3 = det *(m->a1*(m->b2*m->d4 - m->b4*m->d2) + m->a2*(m->b4*m->d1 - m->b1*m->d4) + m->a4*(m->b1*m->d2 - m->b2*m->d1));
    ret.c4 = -det*(m->a1*(m->b2*m->c4 - m->b4*m->c2) + m->a2*(m->b4*m->c1 - m->b1*m->c4) + m->a4*(m->b1*m->c2 - m->b2*m->c1));
    ret.d1 = -det*(m->b1*(m->c2*m->d3 - m->c3*m->d2) + m->b2*(m->c3*m->d1 - m->c1*m->d3) + m->b3*(m->c1*m->d2 - m->c2*m->d1));
    ret.d2 = det *(m->a1*(m->c2*m->d3 - m->c3*m->d2) + m->a2*(m->c3*m->d1 - m->c1*m->d3) + m->a3*(m->c1*m->d2 - m->c2*m->d1));
    ret.d3 = -det*(m->a1*(m->b2*m->d3 - m->b3*m->d2) + m->a2*(m->b3*m->d1 - m->b1*m->d3) + m->a3*(m->b1*m->d2 - m->b2*m->d1));
    ret.d4 = det *(m->a1*(m->b2*m->c3 - m->b3*m->c2) + m->a2*(m->b3*m->c1 - m->b1*m->c3) + m->a3*(m->b1*m->c2 - m->b2*m->c1));
    memcpy(m, &ret, sizeof(struct aiMatrix4x4));
}

/* fix minus zeros in matrix */
void _assimp_fixmat(struct aiMatrix4x4 *m)
{
    if(m->a1 > -M3D_EPSILON && m->a1 < M3D_EPSILON) m->a1 = 0.0;
    if(m->a2 > -M3D_EPSILON && m->a2 < M3D_EPSILON) m->a2 = 0.0;
    if(m->a3 > -M3D_EPSILON && m->a3 < M3D_EPSILON) m->a3 = 0.0;
    if(m->a4 > -M3D_EPSILON && m->a4 < M3D_EPSILON) m->a4 = 0.0;
    if(m->b1 > -M3D_EPSILON && m->b1 < M3D_EPSILON) m->b1 = 0.0;
    if(m->b2 > -M3D_EPSILON && m->b2 < M3D_EPSILON) m->b2 = 0.0;
    if(m->b3 > -M3D_EPSILON && m->b3 < M3D_EPSILON) m->b3 = 0.0;
    if(m->b4 > -M3D_EPSILON && m->b4 < M3D_EPSILON) m->b4 = 0.0;
    if(m->c1 > -M3D_EPSILON && m->c1 < M3D_EPSILON) m->c1 = 0.0;
    if(m->c2 > -M3D_EPSILON && m->c2 < M3D_EPSILON) m->c2 = 0.0;
    if(m->c3 > -M3D_EPSILON && m->c3 < M3D_EPSILON) m->c3 = 0.0;
    if(m->c4 > -M3D_EPSILON && m->c4 < M3D_EPSILON) m->c4 = 0.0;
    if(m->d1 > -M3D_EPSILON && m->d1 < M3D_EPSILON) m->d1 = 0.0;
    if(m->d2 > -M3D_EPSILON && m->d2 < M3D_EPSILON) m->d2 = 0.0;
    if(m->d3 > -M3D_EPSILON && m->d3 < M3D_EPSILON) m->d3 = 0.0;
    if(m->d4 > -M3D_EPSILON && m->d4 < M3D_EPSILON) m->d4 = 0.0;
}

/* compose a transformation matrix */
void _assimp_composematrix(struct aiMatrix4x4 *m, struct aiVector3D *p, struct aiQuaternion *q, struct aiVector3D *s)
{
    /* quat to rotation matrix */
    if(q->x == 0.0 && q->y == 0.0 && q->z >= 0.7071065 && q->z <= 0.7071075 && q->w == 0.0) {
        m->a2 = m->a3 = m->b1 = m->b3 = m->c1 = m->c2 = 0.0;
        m->a1 = m->b2 = m->c3 = -1.0;
    } else {
        m->a1 = 1 - 2 * (q->y * q->y + q->z * q->z); if(m->a1 > -M3D_EPSILON && m->a1 < M3D_EPSILON) m->a1 = 0.0;
        m->a2 = 2 * (q->x * q->y - q->z * q->w);     if(m->a2 > -M3D_EPSILON && m->a2 < M3D_EPSILON) m->a2 = 0.0;
        m->a3 = 2 * (q->x * q->z + q->y * q->w);     if(m->a3 > -M3D_EPSILON && m->a3 < M3D_EPSILON) m->a3 = 0.0;
        m->b1 = 2 * (q->x * q->y + q->z * q->w);     if(m->b1 > -M3D_EPSILON && m->b1 < M3D_EPSILON) m->b1 = 0.0;
        m->b2 = 1 - 2 * (q->x * q->x + q->z * q->z); if(m->b2 > -M3D_EPSILON && m->b2 < M3D_EPSILON) m->b2 = 0.0;
        m->b3 = 2 * (q->y * q->z - q->x * q->w);     if(m->b3 > -M3D_EPSILON && m->b3 < M3D_EPSILON) m->b3 = 0.0;
        m->c1 = 2 * (q->x * q->z - q->y * q->w);     if(m->c1 > -M3D_EPSILON && m->c1 < M3D_EPSILON) m->c1 = 0.0;
        m->c2 = 2 * (q->y * q->z + q->x * q->w);     if(m->c2 > -M3D_EPSILON && m->c2 < M3D_EPSILON) m->c2 = 0.0;
        m->c3 = 1 - 2 * (q->x * q->x + q->y * q->y); if(m->c3 > -M3D_EPSILON && m->c3 < M3D_EPSILON) m->c3 = 0.0;
    }

    /* scale matrix */
    if(s) {
        m->a1 *= s->x; m->a2 *= s->x; m->a3 *= s->x;
        m->b1 *= s->y; m->b2 *= s->y; m->b3 *= s->y;
        m->c1 *= s->z; m->c2 *= s->z; m->c3 *= s->z;
    }

    /* set translation */
    m->a4 = p->x; m->b4 = p->y; m->c4 = p->z;

    m->d1 = 0; m->d2 = 0; m->d3 = 0; m->d4 = 1;
}
/* decompose a transformation matrix */
void _assimp_decomposematrix(struct aiMatrix4x4 *m, struct aiVector3D *p, struct aiQuaternion *q, struct aiVector3D *s)
{
    struct aiMatrix3x3 rot;
    if(s) aiDecomposeMatrix(m, s, q, p);
    else {
        p->x = m->a4; p->y = m->b4; p->z = m->c4;
        rot.a1 = m->a1; rot.a2 = m->a2; rot.a3 = m->a3;
        rot.b1 = m->b1; rot.b2 = m->b2; rot.b3 = m->b3;
        rot.c1 = m->c1; rot.c2 = m->c2; rot.c3 = m->c3;
        aiCreateQuaternionFromMatrix(q, &rot);
    }
}

/**
 * Add a material property
 */
void _assimp_addprop(m3dm_t *m, uint8_t type, uint32_t value)
{
    unsigned int i;
    if(type < 128 && !value) return;
    i = m->numprop++;
    m->prop = (m3dp_t*)realloc(m->prop, m->numprop * sizeof(m3dp_t));
    if(!m->prop) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
    m->prop[i].type = type;
    m->prop[i].value.num = value;
}

/**
 * Convert colors
 */
static uint32_t _assimp_color(struct aiColor4D *c)
{
    return  ((uint8_t)(c->a*255) << 24L) |
            ((uint8_t)(c->b*255) << 16L) |
            ((uint8_t)(c->g*255) <<  8L) |
            ((uint8_t)(c->r*255) <<  0L);
}

/**
 * Transform bone relative matrix to world matrix
 */
void _assimp_toworld(struct aiMatrix4x4 *result, struct aiNode *node)
{
    if(node->mParent) {
        _assimp_toworld(result, node->mParent);
        aiMultiplyMatrix4(result, &node->mTransformation);
    } else {
        *result = node->mTransformation;
    }
}

/**
 * Add a vertex to list
 */
static m3dv_t *_assimp_addvrtx(m3dv_t *vrtx, uint32_t *numvrtx, m3dv_t *v, uint32_t *idx)
{
    if(v->x == (M3D_FLOAT)-0.0) v->x = (M3D_FLOAT)0.0;
    if(v->y == (M3D_FLOAT)-0.0) v->y = (M3D_FLOAT)0.0;
    if(v->z == (M3D_FLOAT)-0.0) v->z = (M3D_FLOAT)0.0;
    if(v->w == (M3D_FLOAT)-0.0) v->w = (M3D_FLOAT)0.0;
    vrtx = (m3dv_t*)M3D_REALLOC(vrtx, ((*numvrtx) + 1) * sizeof(m3dv_t));
    memcpy(&vrtx[*numvrtx], v, sizeof(m3dv_t));
    *idx = *numvrtx;
    (*numvrtx)++;
    return vrtx;
}

/**
 * Convert node-tree
 */
void _assimp_nodes(struct aiNode *node)
{
    unsigned int i;

    if(!node) return;
    nodes = (node_t*)realloc(nodes, (numnodes+1) * sizeof(node_t));
    if(!nodes) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
    memset(&nodes[numnodes], 0, sizeof(node_t));
    nodes[numnodes].node = node;
    memcpy(&nodes[numnodes].mt, &node->mTransformation, sizeof(struct aiMatrix4x4));
    _assimp_fixmat(&nodes[numnodes].mt);
    nodes[numnodes].parent = nodes[numnodes].boneid = -1U;
    numnodes++;
    for (i = 0; i < node->mNumChildren; i++)
        _assimp_nodes(node->mChildren[i]);
}

/**
 * Fix the node tree...
 */
void _assimp_fixnodes()
{
    struct aiMesh *mesh;
    struct aiNode *node;
    struct aiNode *bone;
/*
    struct aiAnimation *an;
    struct aiNodeAnim *na;
    struct aiVector3D scaling, pos;
    struct aiQuaternion rot;
    int x, y, z, w;
*/
    unsigned int i, j, k, l, m;

    for(m = 0; m < numnodes; m++) {
        node = nodes[m].node;
        for(i = 0; i < node->mNumMeshes; i++) {
            mesh = scene->mMeshes[node->mMeshes[i]];
            /* mark nodes that are listed here as bones */
            for(j = 0; j < mesh->mNumBones; j++)
                for(k = 0; k < numnodes; k++)
                    if(!strcmp(nodes[k].node->mName.data, mesh->mBones[j]->mName.data)) {
                        for(bone = nodes[k].node; bone != NULL; bone = bone->mParent) {
                            for(l = 0; l < numnodes; l++) if(nodes[l].node == bone) break;
                            if(nodes[l].node != scene->mRootNode) {
                                if(!nodes[l].isbone) numskeleton++;
                                nodes[l].isbone = 1;
                            }
                        }
                        break;
                    }
        }
    }
/*
    for(m = 0; m < scene->mNumAnimations; m++) {
        an = scene->mAnimations[m];
        if(an->mTicksPerSecond <= 0.0) an->mTicksPerSecond = 30.0;
        for(j = 0; j < an->mNumChannels; j++) {
            na = an->mChannels[j];
            for(l = 0; l < numnodes; l++)
                if(!strcmp(nodes[l].node->mName.data, na->mNodeName.data)) {
                    if(!nodes[l].isbone) {
                        node = nodes[l].node;
                        aiDecomposeMatrix(&node->mTransformation, &scaling, &rot, &pos);
                        if(na->mNumPositionKeys) {
                            memcpy(&pos, &na->mPositionKeys[0].mValue, sizeof(struct aiVector3D));
                            x = (int)(pos.x * 1000000);
                            y = (int)(pos.y * 1000000);
                            z = (int)(pos.z * 1000000);
                            for(k = 0; k < na->mNumPositionKeys; k++) {
                                if( (int)(na->mPositionKeys[k].mValue.x * 1000000) != x ||
                                    (int)(na->mPositionKeys[k].mValue.y * 1000000) != y ||
                                    (int)(na->mPositionKeys[k].mValue.z * 1000000) != z) {
                                    printf("ERROR: mesh '%s' position transform cannot be converted as a skeletal animation\n",
                                        na->mNodeName.data);
                                    break;
                                }
                            }
                        }
                        if(na->mNumRotationKeys) {
                            memcpy(&rot, &na->mRotationKeys[0].mValue, sizeof(struct aiQuaternion));
                            x = (int)(rot.x * 1000000);
                            y = (int)(rot.y * 1000000);
                            z = (int)(rot.z * 1000000);
                            w = (int)(rot.w * 1000000);
                            for(k = 0; k < na->mNumRotationKeys; k++)
                                if( (int)(na->mRotationKeys[k].mValue.x * 1000000) != x ||
                                    (int)(na->mRotationKeys[k].mValue.y * 1000000) != y ||
                                    (int)(na->mRotationKeys[k].mValue.z * 1000000) != z ||
                                    (int)(na->mRotationKeys[k].mValue.w * 1000000) != w) {
                                    printf("ERROR: mesh '%s' rotation transform cannot be converted as a skeletal animation\n",
                                        na->mNodeName.data);
                                    break;
                                }
                        }
                        if(na->mNumScalingKeys) {
                            memcpy(&scaling, &na->mScalingKeys[0].mValue, sizeof(struct aiVector3D));
                            x = (int)(scaling.x * 1000000);
                            y = (int)(scaling.y * 1000000);
                            z = (int)(scaling.z * 1000000);
                            for(k = 0; k < na->mNumScalingKeys; k++)
                                if( (int)(na->mScalingKeys[k].mValue.x * 1000000) != x ||
                                    (int)(na->mScalingKeys[k].mValue.y * 1000000) != y ||
                                    (int)(na->mScalingKeys[k].mValue.z * 1000000) != z) {
                                    printf("ERROR: mesh '%s' scaling transform cannot be converted as a skeletal animation\n",
                                        na->mNodeName.data);
                                    break;
                                }
                        }
                        printf("INFO: fixing %s %g,%g,%g %g,%g,%g,%g\n",node->mName.data,pos.x,pos.y,pos.z,rot.x,rot.y,rot.z,rot.w);
                        _assimp_prt(&node->mTransformation);
                        _assimp_composematrix(&node->mTransformation, &pos, &rot, &scaling);
                    }
                    break;
                }
        }
    }
*/
}

/**
 * This does the hard work of parsing most of the assimp structures
 */
void _assimp_mesh(m3d_t *m3d, char *fn)
{
    struct aiMatrix4x4 mt;
    struct aiMaterial *mat = NULL;
    struct aiMesh *mesh;
    struct aiFace *face;
    struct aiNode *node;
    struct aiVector3D v;
    struct aiString name;
    struct aiColor4D c;
    char *tn, *path, *bn, *sn;
    unsigned int i, j, k, l, n, m, o, mi, idx, ti;
    float f;
    m3dv_t *vertex;

    for(m = 0; m < numnodes; m++) {
        node = nodes[m].node;
        _assimp_toworld(&mt, node);
        _assimp_fixmat(&mt);
        for(i = 0; i < node->mNumMeshes; i++) {
            mesh = scene->mMeshes[node->mMeshes[i]];
            /* mesh->mMaterialIndex */
            mi = (M3D_INDEX)-1U;
            if(scene->mMaterials) {
                mat = scene->mMaterials[mesh->mMaterialIndex];
                if(mat && aiGetMaterialString(mat, AI_MATKEY_NAME, &name) == AI_SUCCESS && name.length &&
                    strcmp(name.data, AI_DEFAULT_MATERIAL_NAME)) {
                    for(j = 0; j < m3d->nummaterial; j++)
                        if(!strcmp(name.data, m3d->material[j].name)) { mi = j; break; }
                    if(mi == -1U) {
                        mi = m3d->nummaterial++;
                        m3d->material = (m3dm_t*)realloc(m3d->material, m3d->nummaterial * sizeof(m3dm_t));
                        if(!m3d->material) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                        m3d->material[mi].name = _m3d_safestr(name.data, 0);
                        m3d->material[mi].numprop = 0;
                        m3d->material[mi].prop = NULL;
                        for(k = 0; k < sizeof(m3d_propertytypes)/sizeof(m3d_propertytypes[0]); k++) {
                            if(m3d_propertytypes[k].format == m3dpf_map) continue;
                            if(aiProps[k].pKey) {
                                switch(m3d_propertytypes[k].format) {
                                    case m3dpf_color:
                                        if(aiGetMaterialColor(mat, aiProps[k].pKey,aiProps[k].type,aiProps[k].index, &c)
                                            == AI_SUCCESS) {
                                            l = _assimp_color(&c);
                                            if(l != 0 && (l != 0xff000000 || m3d_propertytypes[k].id == m3dp_Kd)) {
                                                if(m3d_propertytypes[k].id == m3dp_Kd && aiGetMaterialFloatArray(mat,
                                                    AI_MATKEY_OPACITY, &f, NULL) == AI_SUCCESS && f > 0.1f) {
                                                        l &= 0xffffff;
                                                        l |= ((unsigned int)(f * 255)) << 24;
                                                }
                                                _assimp_addprop(&m3d->material[mi], m3d_propertytypes[k].id, l);
                                            }
                                        }
                                    break;
                                    case m3dpf_float:
                                        if(aiGetMaterialFloatArray(mat, aiProps[k].pKey,aiProps[k].type,aiProps[k].index, &f, NULL)
                                            == AI_SUCCESS) {
                                            _assimp_addprop(&m3d->material[mi], m3d_propertytypes[k].id, *((uint32_t*)&f));
                                        }
                                    break;
                                    default:
                                        if(aiGetMaterialIntegerArray(mat, aiProps[k].pKey,aiProps[k].type,aiProps[k].index, (int*)&l,
                                            NULL) == AI_SUCCESS) {
                                            if(m3d_propertytypes[k].id == m3dp_il)
                                                switch(l) {
                                                    case aiShadingMode_NoShading: l = 0; break;
                                                    case aiShadingMode_Phong: l = 2; break;
                                                    default: l = 1; break;
                                                }
                                            _assimp_addprop(&m3d->material[mi], m3d_propertytypes[k].id, l);
                                        }
                                    break;
                                }
                            }
                            if(aiTxProps[k].pKey && aiGetMaterialTexture(mat, aiTxProps[k].type, aiTxProps[k].index,
                                &name, NULL, NULL, NULL, NULL, NULL, NULL) == AI_SUCCESS) {
                                    /* some designers are foolish enough to store ABSOLUTE paths in texture names... */
                                    sn = strrchr(name.data, '/');
                                    if(!sn) sn = strrchr(name.data, '\\');
                                    if(!sn) sn = name.data; else sn++;
                                    path = (char*)malloc(strlen(fn) + strlen(sn) + 5);
                                    if(!path) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                                    strcpy(path, fn);
                                    bn = strrchr(path, '/');
                                    if(!bn) bn = strrchr(path, '\\');
                                    if(!bn) bn = path; else bn++;
                                    strcpy(bn, sn);
                                    tn = _m3d_safestr(sn, 0);
                                    bn = strrchr(tn, '.');
                                    if(bn) *bn = 0;
                                    for(l = 0, o = -1U; l < m3d->numtexture; l++)
                                        if(!strcmp(tn, m3d->texture[l].name)) { o = l; free(tn); break; }
                                    if(o == -1U) {
                                        /* only png textures can be inlined. Let's try to find the texture file... */
                                        if(storeinline) {
                                            bn = strrchr(path, '.');
                                            if(bn) strcpy(bn, ".png");
                                            if(!readfile(path, &o) && bn) {
                                                strcpy(bn, ".PNG");
                                                if(!readfile(path, &o)) {
                                                    for(o = strlen(path)-1; o > 0 && sn[o]!='/' && sn[o]!='\\'; o--)
                                                        if(sn[o] >= 'A' && sn[o] <= 'Z') sn[o] += 'a'-'A';
                                                    readfile(path, &o);
                                                }
                                            }
                                        }
                                        o = m3d->numtexture++;
                                        m3d->texture = (m3dtx_t*)realloc(m3d->texture, m3d->numtexture * sizeof(m3dtx_t));
                                        if(!m3d->texture) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                                        m3d->texture[o].name = tn;
                                        m3d->texture[o].w = 0;
                                        m3d->texture[o].h = 0;
                                        m3d->texture[o].d = NULL;
                                    }
                                    free(path);
                                    _assimp_addprop(&m3d->material[mi], m3d_propertytypes[k].id + 128, o);
                            }
                        }
                    }
                }
            }
            /* dirty hack, we need a place to store global m3d vertex ids for these local vertices */
            if(mesh->mBitangents) free(mesh->mBitangents);
            mesh->mBitangents = (struct aiVector3D*)malloc(mesh->mNumVertices * sizeof(uint32_t));
            if(!mesh->mBitangents) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
            memset(mesh->mBitangents, 0, mesh->mNumVertices * sizeof(uint32_t));
            /* iterate on face polygons */
            for(l = j = 0; j < mesh->mNumFaces; j++) {
                if(mesh->mFaces[j].mNumIndices != 3) continue;
                l++;
            }
            m3d->face = (m3df_t*)realloc(m3d->face, (m3d->numface + l) * sizeof(m3df_t));
            if(!m3d->face) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
            memset(&m3d->face[m3d->numface], 255, l * sizeof(m3df_t)); /* set all index to -1 by default */
            idx = m3d->numvertex;
            m3d->numvertex += (mesh->mNormals && !withoutnorm ? 6 : 3) * l;
            m3d->vertex = (m3dv_t*)realloc(m3d->vertex, m3d->numvertex * sizeof(m3dv_t));
            if(!m3d->vertex) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
            memset(&m3d->vertex[idx], 0, (m3d->numvertex - idx) * sizeof(m3dv_t));
            ti = m3d->numtmap;
            m3d->numtmap += (mesh->mTextureCoords && mesh->mTextureCoords[0] && !withoutuv ? 3 : 0) * l;
            if(m3d->numtmap > ti) {
                m3d->tmap = (m3dti_t*)realloc(m3d->tmap, m3d->numtmap * sizeof(m3dti_t));
                if(!m3d->tmap) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                memset(&m3d->tmap[ti], 0, (m3d->numtmap - ti) * sizeof(m3dti_t));
            }
            for(j = 0; j < mesh->mNumFaces; j++) {
                face = &mesh->mFaces[j];
                if(face->mNumIndices != 3) continue;
                n = m3d->numface++;
                m3d->face[n].materialid = mi;
                for(k = 0; k < face->mNumIndices; k++) {
                    l = face->mIndices[k];
                    v = mesh->mVertices[l];
                    aiTransformVecByMatrix4(&v, &mt);
                    m3d->face[n].vertex[k] = (M3D_INDEX)idx;
                    ((uint32_t*)(mesh->mBitangents))[l] = idx;
                    vertex = &m3d->vertex[idx];
                    vertex->x = v.x;
                    vertex->y = v.y;
                    vertex->z = v.z;
                    vertex->w = 1.0;
                    vertex->skinid = (M3D_INDEX)-1U;
                    vertex->type = 0;
                    if(mesh->mColors[0] != NULL)
                        vertex->color = _assimp_color(&mesh->mColors[0][l]);
                    idx++;
                    if(mesh->mNormals != NULL && !withoutnorm) {
                        v = mesh->mNormals[l];
                        aiTransformVecByMatrix4(&v, &mt);
                        m3d->face[n].normal[k] = (M3D_INDEX)idx;
                        vertex = &m3d->vertex[idx];
                        vertex->x = v.x;
                        vertex->y = v.y;
                        vertex->z = v.z;
                        vertex->w = 1.0;
                        vertex->skinid = (M3D_INDEX)-1U;
                        vertex->type = 1;
                        idx++;
                    }
                    if(mesh->mTextureCoords[0] != NULL && !withoutuv) {
                        m3d->tmap[ti].u = mesh->mTextureCoords[0][l].x;
                        m3d->tmap[ti].v = mesh->mTextureCoords[0][l].y;
                        m3d->face[n].texcoord[k] = (M3D_INDEX)ti;
                        ti++;
                    }
                }
            }

        }
    }
}

/**
 * Get the skeleton from the node tree
 */
int _assimp_skeleton(m3d_t *m3d)
{
    unsigned int i, j, k, r = 0;
    struct aiVector3D position;
    struct aiQuaternion rotation;
    struct aiMatrix4x4 m, inv;
    m3dv_t vertex;

    for(i = 0; i < numnodes; i++) {
        k = -1U;
        if(nodes[i].node->mParent && nodes[i].node->mParent != scene->mRootNode) {
            if(nodes[i].parent != -1U)
                k = nodes[i].parent;
            else {
                for(j = 0; j < i; j++)
                    if(nodes[j].node == nodes[i].node->mParent) {
                        k = nodes[i].parent = j;
                        break;
                    }
                if(k == -1U) {
                    printf("ERROR: inconsistent bone structure, no such parent '%s' for node '%s'\n",
                        nodes[i].node->mParent->mName.data, nodes[i].node->mName.data);
                    exit(1);
                }
            }
        }
        /* corrigate for the mess we might have in assimp node structures... */
        if(doworld) {
            if(k != -1U)
                _assimp_toworld(&inv, nodes[k].node);
            else
                aiIdentityMatrix4(&inv);
            _assimp_inverse(&inv);
            _assimp_toworld(&m, nodes[i].node);
            aiMultiplyMatrix4(&m, &inv);
        } else
            memcpy(&m, &nodes[i].node->mTransformation, sizeof(struct aiMatrix4x4));
        _assimp_fixmat(&m);
        /* now m is a parent bone relative transformation matrix */
        _assimp_decomposematrix(&m, &position, &rotation, NULL);
        vertex.color = 0;
        vertex.x = position.x;
        vertex.y = position.y;
        vertex.z = position.z;
        vertex.w = (M3D_FLOAT)1.0;
        vertex.skinid = (M3D_INDEX)-1U;
        vertex.type = 0;
        m3d->vertex = _assimp_addvrtx(m3d->vertex, &m3d->numvertex, &vertex, &k);
/*printf("bone%d %s %d %g,%g,%g ",i,nodes[i].node->mName.data,k,vertex.x,vertex.y,vertex.z);*/
        nodes[i].pos = (M3D_INDEX)k;
        vertex.x = rotation.x;
        vertex.y = rotation.y;
        vertex.z = rotation.z;
        vertex.w = rotation.w;
        vertex.skinid = (M3D_INDEX)-2U;
        vertex.type = 2;
        m3d->vertex = _assimp_addvrtx(m3d->vertex, &m3d->numvertex, &vertex, &k);
/*printf(" %d %g,%g,%g,%g\n",k,vertex.x,vertex.y,vertex.z,vertex.w);*/
        nodes[i].ori = (M3D_INDEX)k;
        if(nodes[i].boneid != -1U && (nodes[i].pos != nodes[i].lpos || nodes[i].ori != nodes[i].lori)) r++;
    }
    return r;
}

/**
 * Export bone structure
 */
void _assimp_bones(m3d_t *m3d)
{
    unsigned int i, j;

    if(!numskeleton) return;
    m3d->numbone = numskeleton;
    m3d->bone = (m3db_t*)malloc(numskeleton * sizeof(m3db_t));
    if(!m3d->bone) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
    memset(m3d->bone, 0, numskeleton * sizeof(m3db_t));
    _assimp_skeleton(m3d);

    for(i = j = 0; i < numnodes; i++) {
        if(nodes[i].isbone) {
            m3d->bone[j].name = _m3d_safestr(nodes[i].node->mName.data, 0);
            m3d->bone[j].parent = (nodes[i].parent != -1U ? nodes[nodes[i].parent].boneid : -1U);
            m3d->bone[j].pos = nodes[i].pos;
            m3d->bone[j].ori = nodes[i].ori;
            nodes[i].boneid = j++;
        }
    }
}

/**
 * Export skin into a temporary skintrans array
 */
void _assimp_skin(m3d_t *m3d)
{
    unsigned int i, j, k, l, m, boneid, idx;
    M3D_FLOAT w;
    struct aiNode *node;
    struct aiMesh *mesh;
    struct aiBone *bone;

    /* allocate separate skin group for each vertex. m3d_save will compress it */
    m3d->skin = (m3ds_t*)malloc(m3d->numvertex * sizeof(m3ds_t));
    if(!m3d->skin) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
    m3d->numskin = m3d->numvertex;
    for(i = 0; i < m3d->numvertex; i++)
        for(j = 0; j < M3D_NUMBONE; j++) {
            m3d->skin[i].boneid[j] = (M3D_INDEX)-1U;
            m3d->skin[i].weight[j] = (M3D_FLOAT)0.0;
        }

    /* this is messed up, m3d_t stores boneid+weight pairs (skin records) per vertex, but Assimp
     * has mesh local list of bones and local vertex indices+weight pairs */
    for(m = 0; m < numnodes; m++) {
        node = nodes[m].node;
        for(i = 0; i < node->mNumMeshes; i++) {
            mesh = scene->mMeshes[node->mMeshes[i]];
            if(mesh->mBitangents) {
                for(j = 0; j < mesh->mNumBones; j++) {
                    bone = mesh->mBones[j];
                    if(bone) {
                        boneid = -1U;
                        for(k = 0; k < numnodes; k++)
                            if(!strcmp(nodes[k].node->mName.data, bone->mName.data)) { boneid = nodes[k].boneid; break; }
                        if(boneid != -1U) {
                            for(k = 0; k < bone->mNumWeights; k++) {
                                idx = ((uint32_t*)(mesh->mBitangents))[bone->mWeights[k].mVertexId];
                                m3d->vertex[idx].skinid = (M3D_INDEX)idx;
                                w = (M3D_FLOAT)bone->mWeights[k].mWeight;
                                /* sort skin records by weight descending */
                                for(l = 0; l < M3D_NUMBONE && m3d->skin[idx].weight[l] > w; l++);
                                if(m3d->skin[idx].boneid[l] == boneid && m3d->skin[idx].weight[l] == w) continue;
                                /* insert new boneid+weight pair if there's place */
                                if(l < M3D_NUMBONE) {
                                    if(l + 1 < M3D_NUMBONE && m3d->skin[idx].weight[l] != (M3D_FLOAT)0.0) {
                                        memmove(&m3d->skin[idx].boneid[l+1], &m3d->skin[idx].boneid[l], (M3D_NUMBONE - l - 1) * sizeof(M3D_INDEX));
                                        memmove(&m3d->skin[idx].weight[l+1], &m3d->skin[idx].weight[l], (M3D_NUMBONE - l - 1) * sizeof(M3D_FLOAT));
                                    }
                                    m3d->skin[idx].boneid[l] = boneid;
                                    m3d->skin[idx].weight[l] = w;
                                }
                            }
                        } else
                            printf("ERROR: inconsistent skeleton, no bone aiNode for aiBone '%s'\n", bone->mName.data);
                    }
                }
            }
        }
    }
}

/**
 * Import assimp animation data
 */
void _assimp_anim(m3d_t *m3d)
{
    unsigned int i, j, k, l, m, a, n;
    struct aiMesh *mesh;
    struct aiBone *bone;
    struct aiMatrix4x4 ma;
    struct aiAnimation *an;
    struct aiNodeAnim *na;
    struct aiNode *node;
    struct aiVector3D scaling, pos;
    struct aiQuaternion rot;
    double *t;
    m3da_t *anim;

    if(!m3d->numbone) return;
    /* Assimp has:
     * anim
     *  \-channels (bones)
     *     |-positionkeys (each with it's own timestamp)
     *     |-rotationkeys (each with it's own timestamp)
     *     \-scalingkeys  (each with it's own timestamp)
     *
     * We need:
     * anim
     *  \-frame (timestamp)
     *     \-bone, position, rotation (only that changed compared to the previous frame, scaling in rotation)
     */

    if(arg_framedelay <= 0.0) arg_framedelay = 1.0;
    for(a = 0; a < scene->mNumAnimations; a++) {
        an = scene->mAnimations[a];
        if(an->mTicksPerSecond <= 0.0) an->mTicksPerSecond = 1.0;
        /* add a new action */
        j = m3d->numaction++;
        m3d->action = (m3da_t*)realloc(m3d->action, m3d->numaction * sizeof(m3da_t));
        if(!m3d->action) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
        anim = &m3d->action[j];
        anim->name = _m3d_safestr(an->mName.data[0] ? an->mName.data : "Global", 0);
        /* don't trust Assimp, mDuration is often wrong! */
        /* anim->durationmsec = an->mDuration / an->mTicksPerSecond * 1000.0 * arg_framedelay; */
        anim->durationmsec = 0;
        anim->numframe = 0;
        anim->frame = NULL;
        /* at this point I'm absolutely certain that assimp devs were on drugs. Pretty strong ones may I add.
         * let's get how many frames are there actually, and what timestamps they have */
        for(j = n = 0, t = NULL; j < an->mNumChannels; j++) {
            na = an->mChannels[j];
            for(k = 0; k < na->mNumPositionKeys; k++) {
                for(l = 0; l < n && t[l] < na->mPositionKeys[k].mTime; l++);
                if(l == n || t[l] > na->mPositionKeys[k].mTime) {
                    n++; t = (double*)realloc(t, n * sizeof(double));
                    if(l + 1 != n) memmove(&t[l+1], &t[l], (n - l - 1) * sizeof(double));
                }
                t[l] = na->mPositionKeys[k].mTime;
            }
            for(k = 0; k < na->mNumRotationKeys; k++) {
                for(l = 0; l < n && t[l] < na->mRotationKeys[k].mTime; l++);
                if(l == n || t[l] > na->mRotationKeys[k].mTime) {
                    n++; t = (double*)realloc(t, n * sizeof(double));
                    if(l + 1 != n) memmove(&t[l+1], &t[l], (n - l - 1) * sizeof(double));
                }
                t[l] = na->mRotationKeys[k].mTime;
            }
            for(k = 0; k < na->mNumScalingKeys; k++) {
                for(l = 0; l < n && t[l] < na->mScalingKeys[k].mTime; l++);
                if(l == n || t[l] > na->mScalingKeys[k].mTime) {
                    n++; t = (double*)realloc(t, n * sizeof(double));
                    if(l + 1 != n) memmove(&t[l+1], &t[l], (n - l - 1) * sizeof(double));
                }
                t[l] = na->mScalingKeys[k].mTime;
            }
        }
        /* ok, now t[n] contains the timestamps in a sorted list */
        /* reset skeleton to bind-pose on animation start */
        for(j = 0; j < numnodes; j++) {
            if(nodes[j].boneid != -1U) {
                nodes[j].pos = nodes[j].lpos = m3d->bone[nodes[j].boneid].pos;
                nodes[j].ori = nodes[j].lori = m3d->bone[nodes[j].boneid].ori;
            }
        }
        /* iterate on frames */
        for(i = 0; i < n; i++) {
            /* reset skeleton transformation matrices on every frame start */
            for(j = 0; j < numnodes; j++)
                memcpy(&nodes[j].node->mTransformation, &nodes[j].mt, sizeof(struct aiMatrix4x4));
            /* one does not simply get an animation-pose from assimp... */
            for(j = l = 0; j < an->mNumChannels; j++) {
                na = an->mChannels[j];
                node = NULL;
                for(k = 0; k < numnodes; k++)
                    if(!strcmp(nodes[k].node->mName.data, na->mNodeName.data)) {
                        if(nodes[k].boneid != -1U) node = nodes[k].node;
                        else {
                            l = 1;
                            fprintf(stderr, "m3dconv: mesh transform for '%s' in '%s' frame %d\n",
                                na->mNodeName.data, an->mName.data, n + 1);
                        }
                        break;
                    }
                if(!node) continue;
                aiDecomposeMatrix(&node->mTransformation, &scaling, &rot, &pos);
                for(k = 0; k < na->mNumPositionKeys && na->mPositionKeys[k].mTime <= t[i]; k++)
                    if(na->mPositionKeys[k].mTime == t[i]) {
                        memcpy(&pos, &na->mPositionKeys[k].mValue, sizeof(struct aiVector3D));
                        break;
                    }
                for(k = 0; k < na->mNumRotationKeys && na->mRotationKeys[k].mTime <= t[i]; k++)
                    if(na->mRotationKeys[k].mTime == t[i]) {
                        memcpy(&rot, &na->mRotationKeys[k].mValue, sizeof(struct aiQuaternion));
                        break;
                    }
                for(k = 0; k < na->mNumScalingKeys && na->mScalingKeys[k].mTime <= t[i]; k++)
                    if(na->mScalingKeys[k].mTime == t[i]) {
                        memcpy(&scaling, &na->mScalingKeys[k].mValue, sizeof(struct aiVector3D));
                        break;
                    }
                _assimp_composematrix(&node->mTransformation, &pos, &rot, &scaling);
            }
            /* dirty hack. we try to compensate for mesh transforms in skeletal animation... by multiplying the
             * affected bones with the mesh transform. We have to do this in a second round, since matrix
             * multiplication is not commutative. */
            if(l) {
                for(j = 0; j < an->mNumChannels; j++) {
                    na = an->mChannels[j];
                    node = NULL;
                    for(k = 0; k < numnodes; k++)
                        if(!strcmp(nodes[k].node->mName.data, na->mNodeName.data) && nodes[k].boneid == -1U) {
                            node = nodes[k].node;
                            break;
                        }
                    if(node) {
                        memcpy(&ma, &node->mTransformation, sizeof(struct aiMatrix4x4));
                        aiTransposeMatrix4(&ma);
                        for(k = 0; k < node->mNumMeshes; k++) {
                            mesh = scene->mMeshes[node->mMeshes[k]];
                            if(mesh)
                                for(l = 0; l < mesh->mNumBones; l++) {
                                    bone = mesh->mBones[l];
                                    if(bone) {
                                        for(m = 0; m < numnodes; m++)
                                            if(!strcmp(nodes[m].node->mName.data, bone->mName.data)) {
                                                aiMultiplyMatrix4(&nodes[m].node->mTransformation, &ma);
                                                break;
                                            }
                                    }
                                }
                        }
                    }
                }
            }
            /* now get the animation-pose skeleton */
            j = _assimp_skeleton(m3d);
            /* if we have changed bones */
            if(j) {
                /* add a new frame */
                m = anim->numframe++;
                anim->frame = (m3dfr_t*)realloc(anim->frame, anim->numframe * sizeof(m3dfr_t));
                if(!anim->frame) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                anim->frame[m].transform = (m3dtr_t*)malloc(j * sizeof(m3dtr_t));
                if(!anim->frame[m].transform) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                anim->frame[m].msec = t[i] / an->mTicksPerSecond * 1000.0 * arg_framedelay;
                if(anim->frame[m].msec > anim->durationmsec)
                    anim->durationmsec = anim->frame[m].msec;
                anim->frame[m].numtransform = j;
                /* add changed bones transforms to this frame */
                for(k = j = 0; k < numnodes; k++)
                    if(nodes[k].boneid != -1U && (nodes[k].pos != nodes[k].lpos || nodes[k].ori != nodes[k].lori)) {
                        anim->frame[m].transform[j].boneid = nodes[k].boneid;
                        anim->frame[m].transform[j].pos = nodes[k].lpos = nodes[k].pos;
                        anim->frame[m].transform[j].ori = nodes[k].lori = nodes[k].ori;
                        j++;
                    }
            }
        }
        free(t);
    }
}

/**
 * Fix materials if there's a texture next to the model by the same name
 */
void _assimp_fixmaterials(m3d_t *m3d, char *fn)
{
    unsigned char *data;
    char *tfn, *ext;
    unsigned int i, j, o, mi, s;

    /* first, look for modelname.png */
    tfn = malloc(strlen(fn) + 512);
    if(!tfn) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); return; }
    strcpy(tfn, fn);
    ext = strrchr(tfn, '.');
    if(ext) *ext = 0;
    strcat(tfn, ".png");
    ext = tfn + strlen(tfn) - 4;
    /* check if file exists, and read it into inlined array if inline requested */
    data = readfile(tfn, &s);
    if(!data) { memcpy(ext, ".PNG", 4); data = readfile(tfn, &s); }
    if(!data) { free(tfn); return; }
    /* file exists */
    if(!storeinline) free(data);
    *ext = 0;
    ext = strrchr(tfn, '/');
    if(!ext) ext = strrchr(tfn, '\\');
    if(!ext) ext = tfn; else ext++;
    /* is this texture already defined in the model? */
    for(i = 0, o = -1U; i < m3d->numtexture; i++)
        if(!strcmp(ext, m3d->texture[i].name)) { o = i; break; }
    if(o == -1U) {
        /* add texture */
        o = m3d->numtexture++;
        m3d->texture = (m3dtx_t*)realloc(m3d->texture, m3d->numtexture * sizeof(m3dtx_t));
        if(!m3d->texture) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
        m3d->texture[o].name = (char*)malloc(strlen(ext)+1);
        if(!m3d->texture[o].name) { free(tfn); return; }
        strcpy(m3d->texture[o].name, ext);
        m3d->texture[o].w = 0;
        m3d->texture[o].h = 0;
        m3d->texture[o].d = NULL;
        /* add a material with this texture as diffuse color map */
        mi = m3d->nummaterial++;
        m3d->material = (m3dm_t*)realloc(m3d->material, m3d->nummaterial * sizeof(m3dm_t));
        if(!m3d->material) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
        m3d->material[mi].name = _m3d_safestr("Default", 0);
        m3d->material[mi].numprop = 0;
        m3d->material[mi].prop = NULL;
        _assimp_addprop(&m3d->material[mi], m3dp_map_Kd, o);
        /* replace materialid to this new material in face for triangles which have UV coordinates */
        for(i = 0; i < m3d->numface; i++) {
            if(m3d->face[i].materialid == -1U && m3d->face[i].texcoord[0] != -1U)
                m3d->face[i].materialid = mi;
        }
    }
    /* now let's look for materialname.png */
    for(i = 0; i < m3d->nummaterial; i++) {
        /* does this material have a Kd map? */
        for(j = 0, o = -1U; j < m3d->material[i].numprop; j++)
            if(m3d->material[i].prop[j].type == m3dp_map_Kd) { o = j; break; }
        if(o == -1U) {
            /* no, and is there a materialname.png? */
            strcpy(ext, m3d->material[i].name);
            strcat(ext, ".png");
            data = readfile(tfn, &s);
            if(data) {
                /* file exists */
                if(!storeinline) free(data);
                for(j = 0, o = -1U; j < m3d->numtexture; j++)
                    if(!strcmp(m3d->material[i].name, m3d->texture[j].name)) { o = j; break; }
                if(o == -1U) {
                    /* add texture */
                    o = m3d->numtexture++;
                    m3d->texture = (m3dtx_t*)realloc(m3d->texture, m3d->numtexture * sizeof(m3dtx_t));
                    if(!m3d->texture) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
                    m3d->texture[o].name = (char*)malloc(strlen(m3d->material[i].name)+1);
                    if(!m3d->texture[o].name) { free(tfn); return; }
                    strcpy(m3d->texture[o].name, m3d->material[i].name);
                    m3d->texture[o].w = 0;
                    m3d->texture[o].h = 0;
                    m3d->texture[o].d = NULL;
                }
                _assimp_addprop(&m3d->material[i], m3dp_map_Kd, o);
            }
        }
    }
    free(tfn);
}

/**
 * Load a model and convert it's structures into a Model 3D in-memory format
 */
m3d_t *assimp_load(char *fn)
{
    m3d_t *m3d;
    unsigned int i;
    char *name = strrchr(fn, '/');
    if(!name) name = strrchr(fn, '\\');

    m3d = (m3d_t*)malloc(sizeof(m3d_t));
    if(!m3d) return NULL;
    memset(m3d, 0, sizeof(m3d_t));
    m3d->flags = M3D_FLG_FREESTR;

    if(verbose>1) printf("  aiImportFile\n");
    scene = aiImportFile(fn, aiProcess_Triangulate |
        (withoutnorm ? 0 : aiProcess_GenSmoothNormals) | (withoutuv ? 0 : aiProcess_GenUVCoords));
    if(!scene) {
        free(m3d);
        errstr = (char*)aiGetErrorString();
        return NULL;
    }
    m3d->name = _m3d_safestr( arg_name && *arg_name ? arg_name : ( strcmp(scene->mRootNode->mName.data, "ROOT") &&
        strcmp(scene->mRootNode->mName.data, "Root") && strcmp(scene->mRootNode->mName.data, "root") ?
        scene->mRootNode->mName.data : (name ? name + 1 : fn)), 2);
    m3d->license = _m3d_safestr(arg_license, 2);
    m3d->author = _m3d_safestr(arg_author, 2);
    m3d->desc = _m3d_safestr(arg_comment, 3);

    /* convert assimp node structure into something we can actually work with */
    if(verbose>1) printf("  Converting nodes\n");
    _assimp_nodes(scene->mRootNode);
    _assimp_fixnodes();
    /* convert assimp meshes into m3d_t */
    if(verbose>1) printf("  Converting meshes\n");
    _assimp_mesh(m3d, fn);
    if(!domesh && numskeleton) {
        if(verbose>1) printf("  Converting bones\n");
        _assimp_bones(m3d);
        if(m3d->numvertex && m3d->numbone) {
            if(verbose>1) printf("  Converting skins\n");
            _assimp_skin(m3d);
            if(verbose>1) printf("  Converting animations\n");
            _assimp_anim(m3d);
        }
    }
    if(verbose>1) printf("  Fix materials\n");
    _assimp_fixmaterials(m3d, fn);
    for(i = 0; i < scene->mNumMeshes; i++)
        if(scene->mMeshes[i]->mBitangents) { free(scene->mMeshes[i]->mBitangents); scene->mMeshes[i]->mBitangents = NULL; }
    free(nodes);

    if(verbose>1) printf("  aiReleaseImport\n");
    aiReleaseImport(scene);
    scene = NULL;
    return m3d;
}

/**
 * Usage instructions
 */
void usage()
{
    printf("Model 3D Converter by bzt Copyright (C) 2019 MIT license\n\n"
           "./m3dconv [-0|-1|-2|-3] [-u|-A] [-i|-e] [-x|-X] [-y|-Y] [-z|-Y] [-r]\n"
           "    [-g|-G] [-w] [-C] [-N] [-U] [-M] [-f <delay>] [-s <size>]\n"
           "    [-n <name>] [-l <license>] [-a <author>] [-c <comment>] [-v|-vv]\n"
           "    <in> <out.m3d>\n"
           "./m3dconv -m [-u|-A] [-i] [-n <name>] [-l <license>] [-a <author>]\n"
           "    [-c <comment>] <in1.m3d> [<in2.m3d> ...] <out.m3d>\n"
           "./m3dconv [-d|-dd|-ddd|-D] <in.m3d>\n\n"
           " -0:    use  8 bit coordinate precision (int8_t 1/256, default)\n");
    printf(" -1:    use 16 bit coordinate precision (int16_t 1/65536)\n"
           " -2:    use 32 bit coordinate precision (float)\n"
           " -3:    use 64 bit coordinate precision (double)\n"
           " -u:    save uncompressed binary model\n"
           " -A:    save in ASCII format\n"
           " -i:    inline assets (like textures)\n"
           " -e:    extract inlined assets\n"
           " -x:    rotate model +90 degrees clock-wise around its X axis in place\n"
           " -X:    rotate model +90 degrees clock-wise around the X axis\n"
           " -y:    rotate model +90 degrees clock-wise around its Y axis in place\n");
    printf(" -Y:    rotate model +90 degrees clock-wise around the Y axis\n"
           " -z:    rotate model +90 degrees clock-wise around its Z axis in place\n"
           " -Z:    rotate model +90 degrees clock-wise around the Z axis\n"
           " -r:    convert to right-handed coordinate system\n"
           " -g:    move model to ground (only positive Y, and centered X, Z)\n"
           " -G:    move model global, to absolute center\n"
           " -w:    recalculate world transformation\n"
           " -C:    don't normalize coordinates (only for debug purposes)\n"
           " -N:    don't save normal vectors\n");
    printf(" -U:    don't save texture UV coordinates\n"
           " -M:    export mesh only, no skeleton or animation\n"
           " -f:    set framedelay multiplier\n"
           " -s:    set model's size in SI meters (float)\n"
           " -n:    set model's name\n"
           " -l:    set model's license string (\"MIT\", \"CC-0\", \"GPL\" etc.)\n"
           " -a:    set author's name, contact (email address or git repo etc.)\n"
           " -c:    set comment on model\n"
           " -m:    create material library\n"
           " -v:    verbose\n");
    printf(" -d:    dump contents of a M3D file\n"
           " -D:    dump the m3d_t in-memory structure\n"
           " in:    input file(s), any format that assimp can handle\n"
           " out:   output M3D filename\n\n");
    exit(1);
}

/**
 * Main function
 */
int main(int argc, char **argv)
{
    unsigned char *data = NULL, *out = NULL;
    char *infile = NULL, *outfile = NULL;
    unsigned int size, k;
    int i, j, rot = 0, ret = 0;
    float scale;
    FILE *f;
    m3d_t *m3d = NULL;
    M3D_FLOAT t, min_x, max_x, min_y, max_y, min_z, max_z;

    /* parse flags and arguments */
    if(argc<3) usage();
    memset(&arg_rot, 0, sizeof(arg_rot));
    for(i=1;argv[i];i++){
        if(argv[i][0] == '-') {
            switch(argv[i][1]) {
                case 'n': if(++i>=argc) { usage(); } arg_name = argv[i]; continue;
                case 'l': if(++i>=argc) { usage(); } arg_license = argv[i]; continue;
                case 'a': if(++i>=argc) { usage(); } arg_author = argv[i]; continue;
                case 'c': if(++i>=argc) { usage(); } arg_comment = argv[i]; continue;
                case 's': if(++i>=argc) { usage(); } arg_scale = atof(argv[i]); continue;
                case 'f': if(++i>=argc) { usage(); } arg_framedelay = atof(argv[i]); continue;
                default:
                    for(j=1;argv[i][j];j++) {
                        switch(argv[i][j]) {
                            case 'd': dump++; break;
                            case 'D': dump = 99; break;
                            case 'r': right = 1; break;
                            case 'g': ground = 1; break;
                            case 'G': ground = 2; break;
                            case 'C': norm = 0; break;
                            case 'u': zip = 0; break;
                            case 'm': matlib = 1; break;
                            case 'i': doinline = 1; break;
                            case 'e': doextract = 1; break;
                            case 'A': ascii = 1; break;
                            case 'M': domesh = 1; break;
                            case 'N': withoutnorm = 1; break;
                            case 'U': withoutuv = 1; break;
                            case 'v': verbose++; break;
                            case 'w': doworld = 1; break;
                            case 'x':
                            case 'X':
                            case 'y':
                            case 'Y':
                            case 'z':
                            case 'Z': if(rot < (int)sizeof(arg_rot)-1) { arg_rot[rot++] = argv[i][j]; } break;
                            case '3':
                            case '2':
                            case '1':
                            case '0': quality = argv[i][j] - '0'; break;
                            default: fprintf(stderr, "unknown flag '%c'\n", argv[i][j]); return 1;
                        }
                    }
                break;
            }
        } else {
            if(!infile) { infile = argv[i]; continue; }
            if(argv[i+1]) {
                if(matlib)
                    parse_material(argv[i]);
            } else outfile = argv[i];
        }
    }
    if(!dump && !outfile) usage();

    /* do the thing */
    if(matlib) {
        /* create a fake model from global material data and save it */
        m3d = (m3d_t*)malloc(sizeof(m3d_t));
        if(!m3d) { fprintf(stderr, "m3dconv: unable to allocate memory\n"); exit(1); }
        memset(m3d, 0, sizeof(m3d_t));
        m3d->name = arg_name && *arg_name ? arg_name : "MaterialLibrary";
        m3d->license = arg_license;
        m3d->author = arg_author;
        m3d->desc = arg_comment;
        m3d->scale = 1.0;
        m3d->nummaterial = nummaterial;
        m3d->material = material;
        /* use the inlined list for texture names, those must match anyway */
        m3d->numtexture = numinlined;
        m3d->texture = (m3dtx_t*)inlined;
        goto savem3d;
    } else {
        data = readfile(infile, &size);
        if(data && size > 0) {
            if(dump && dump < 99) {
                /* print out and explain every single byte in the model file */
                ret = dump_file(data, size, dump);
            } else {
                if(verbose) printf("Parsing model (%d bytes)\n", size);
                storeinline = doinline;
                if(M3D_CHUNKMAGIC(data, '3','D','M','O') || M3D_CHUNKMAGIC(data, '3','d','m','o')) {
                    /* if it's a binary or ASCII Model 3D file, use our own library */
                    m3d = m3d_load(data, readfile, free, NULL);
                } else {
                    /* use assimp for all the other formats */
                    free(data);
                    data = NULL;
                    m3d = assimp_load(infile);
                }
                if(m3d) {
                    if(verbose) printf("Got model numvertex %d numface %d\n", m3d->numvertex, m3d->numface);
                    /* if we have to rotate the model */
                    if(rot) {
                        if(verbose) printf("Rotating model (%s)\n", arg_rot);
                        bcube(m3d, &min_x, &max_x, &min_y, &max_y, &min_z, &max_z);
                        max_x -= min_x; max_x /= 2; max_x += min_x;
                        max_y -= min_y; max_y /= 2; max_y += min_y;
                        max_z -= min_z; max_z /= 2; max_z += min_z;
                        for(j = 0; j < rot; j++) {
                            for(k = 0; k < m3d->numvertex; k++) {
                                switch(arg_rot[j]) {
                                    case 'X': t = m3d->vertex[k].z; m3d->vertex[k].z = -m3d->vertex[k].y; m3d->vertex[k].y = t; break;
                                    case 'x':
                                        if(!m3d->vertex[k].type) { m3d->vertex[k].y -= max_y; m3d->vertex[k].z -= max_z; }
                                        t = m3d->vertex[k].z; m3d->vertex[k].z = -m3d->vertex[k].y; m3d->vertex[k].y = t;
                                        if(!m3d->vertex[k].type) { m3d->vertex[k].y += max_y; m3d->vertex[k].z += max_z; }
                                    break;
                                    case 'Y': t = m3d->vertex[k].z; m3d->vertex[k].z = m3d->vertex[k].x; m3d->vertex[k].x = -t; break;
                                    case 'y':
                                        if(!m3d->vertex[k].type) { m3d->vertex[k].x -= max_x; m3d->vertex[k].z -= max_z; }
                                        t = m3d->vertex[k].z; m3d->vertex[k].z = m3d->vertex[k].x; m3d->vertex[k].x = -t;
                                        if(!m3d->vertex[k].type) { m3d->vertex[k].x += max_x; m3d->vertex[k].z += max_z; }
                                    break;
                                    case 'Z': t = m3d->vertex[k].y; m3d->vertex[k].y = -m3d->vertex[k].x; m3d->vertex[k].x = t; break;
                                    case 'z':
                                        if(!m3d->vertex[k].type) { m3d->vertex[k].x -= max_x; m3d->vertex[k].y -= max_y; }
                                        t = m3d->vertex[k].y; m3d->vertex[k].y = -m3d->vertex[k].x; m3d->vertex[k].x = t;
                                        if(!m3d->vertex[k].type) { m3d->vertex[k].x += max_x; m3d->vertex[k].y += max_y; }
                                    break;
                                }
                            }
                        }
                    }
                    /* move model to ground */
                    if(ground) {
                        if(verbose) printf("Move model %s\n", ground == 2 ? "global" : "to ground");
                        bcube(m3d, &min_x, &max_x, &min_y, &max_y, &min_z, &max_z);
                        max_x -= min_x; max_x /= 2; max_x += min_x;
                        max_y -= min_y; max_y /= 2; max_y += min_y;
                        max_z -= min_z; max_z /= 2; max_z += min_z;
                        if(ground > 1) min_y = max_y;
                        for(k = 0; k < m3d->numvertex; k++) {
                            if(m3d->vertex[i].type) continue;
                            m3d->vertex[k].x -= max_x;
                            m3d->vertex[k].y -= min_y;
                            m3d->vertex[k].z -= max_z;
                        }
                    }
                    /* normalize coordinates. Don't rely on m3d_save, use M3D_EXP_NORECALC because
                     * we might need this with dump_cstruct() too */
                    if(norm) {
                        if(verbose) printf("Normalizing model\n");
                        bcube(m3d, &min_x, &max_x, &min_y, &max_y, &min_z, &max_z);
                        if(min_x < (M3D_FLOAT)0.0) min_x = -min_x;
                        if(max_x < (M3D_FLOAT)0.0) max_x = -max_x;
                        if(min_y < (M3D_FLOAT)0.0) min_y = -min_y;
                        if(max_y < (M3D_FLOAT)0.0) max_y = -max_y;
                        if(min_z < (M3D_FLOAT)0.0) min_z = -min_z;
                        if(max_z < (M3D_FLOAT)0.0) max_z = -max_z;
                        scale = min_x;
                        if(max_x > scale) scale = max_x;
                        if(min_y > scale) scale = min_y;
                        if(max_y > scale) scale = max_y;
                        if(min_z > scale) scale = min_z;
                        if(max_z > scale) scale = max_z;
                        if(scale == 0.0f) scale = 1.0f;
                        for(k = 0; k < m3d->numvertex; k++) {
                            if(m3d->vertex[k].skinid == (M3D_INDEX)-2U) continue;
                            m3d->vertex[k].x /= scale;
                            m3d->vertex[k].y /= scale;
                            m3d->vertex[k].z /= scale;
                        }
                        m3d->scale = (M3D_FLOAT)scale;
                    }
                    /* convert to right-handed coordinate system. Don't use M3D_EXP_IDOSUCK flag
                     * here, because we might need this with dump_cstruct() too */
                    if(right) {
                        if(verbose) printf("CCW conversion\n");
                        for(k = 0; k < m3d->numface; k++) {
                            /* swap 2nd and 3rd indices in triangles */
                            j = m3d->face[k].vertex[1];
                            m3d->face[k].vertex[1] = m3d->face[k].vertex[2];
                            m3d->face[k].vertex[2] = j;
                            j = m3d->face[k].texcoord[1];
                            m3d->face[k].texcoord[1] = m3d->face[k].texcoord[2];
                            m3d->face[k].texcoord[2] = j;
                            j = m3d->face[k].normal[1];
                            m3d->face[k].normal[1] = m3d->face[k].normal[2];
                            m3d->face[k].normal[2] = j;
                        }
                    }
                    /* override the default scale factor with command line argument if specified */
                    if(arg_scale > 0.0f) m3d->scale = arg_scale;
                    if(m3d->scale <= (M3D_FLOAT)0.0) m3d->scale = (M3D_FLOAT)1.0;
savem3d:            if(dump >= 99) {
                        /* print out the structure we have in memory */
                        dump_cstruct(m3d);
                    } else {
                        /* save output */
                        if(doextract) {
                            if(verbose) printf("Extracting assets (%d)\n", m3d->numinlined);
                            for(k = 0; k < m3d->numinlined; k++) {
                                if(m3d->inlined[k].name && m3d->inlined[k].length && m3d->inlined[k].data) {
                                    infile = (char*)malloc(strlen(m3d->inlined[k].name) + 5);
                                    strcpy(infile, m3d->inlined[k].name);
                                    if(m3d->inlined[k].data[1] == 'P' && m3d->inlined[k].data[2] == 'N' &&
                                        m3d->inlined[k].data[3] == 'G')
                                        strcat(infile, ".png");
                                    if(verbose>1) printf("  Extracting %s\n", infile);
                                    f = fopen(infile, "wb");
                                    if(f) {
                                        fwrite(m3d->inlined[k].data, m3d->inlined[k].length, 1, f);
                                        fclose(f);
                                    } else {
                                        fprintf(stderr, "m3dconv: unable to write file: %s\n", infile);
                                    }
                                    free(infile);
                                }
                            }
                            quality = m3d->vc_s == 1 ? 0 : (m3d->vc_s == 2 ? 1 : (m3d->vc_s == 8 ? 3 : 2));
                            m3d->numinlined = 0;
                            doinline = 0;
                        }
                        if(doinline && numinlined) {
                            if(verbose) printf("Inlining assets %d\n", numinlined);
                            m3d->inlined = (m3di_t*)realloc(m3d->inlined, (m3d->numinlined + numinlined) * sizeof(m3di_t));
                            memcpy(&m3d->inlined[m3d->numinlined], inlined, numinlined * sizeof(m3di_t));
                            m3d->numinlined += numinlined;
                        }

                        if(verbose) printf("Generating m3d\n");
                        out = m3d_save(m3d, quality, (zip ? 0 : M3D_EXP_NOZLIB) | (ascii ? M3D_EXP_ASCII : 0) |
                            (doinline ? M3D_EXP_INLINE : 0) | M3D_EXP_NORECALC |
                            (withoutnorm ? M3D_EXP_NONORMAL : 0 ) | (withoutuv ? M3D_EXP_NOTXTCRD : 0), &size);

                        if(out) {
                            if(verbose) printf("Writing model (%d bytes)\n", size);
                            f = fopen(outfile, "wb");
                            if(f) {
                                fwrite(out, size, 1, f);
                                fclose(f);
                            } else {
                                fprintf(stderr, "m3dconv: unable to write file: %s\n", outfile);
                                ret = 2;
                            }
                        } else {
                            fprintf(stderr, "m3dconv: unable to create model binary\n");
                            ret = 2;
                        }
                    }
                } else {
                    fprintf(stderr, "m3dconv: unable to parse model: %s\n%s\n", infile, errstr ? errstr : "");
                    ret = 1;
                }
            }
        } else {
            fprintf(stderr, "m3dconv: unable to read file: %s\n", infile);
            ret = 1;
        }
    }
    /* clean up */
    if(m3d) m3d_free(m3d);
    if(data) free(data);
    if(out) free(out);
    return ret;
}
