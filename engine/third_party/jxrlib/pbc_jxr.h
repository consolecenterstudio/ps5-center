/* PS5 Center (C28) : notre pont vers jxrlib (ce fichier n'est pas de jxrlib ; voir PROVENANCE.md). Décode un JPEG XR en
 * mémoire, réduit à la source (mode vignette de jxrlib : 1/2, 1/4, 1/8, 1/16) tant que le grand côté reste au moins
 * `max_side`, et rend les pixels dans leur format d'origine ; la conversion (et le passage HDR → SDR) est faite en C++
 * (core/image_jxr.cpp), ligne par ligne, sans grand tampon de plus. */
#ifndef PBC_JXR_H
#define PBC_JXR_H
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

enum pbc_jxr_kind {
    PBC_JXR_RGB8 = 1, PBC_JXR_BGR8, PBC_JXR_BGRX8, PBC_JXR_BGRA8, PBC_JXR_RGBA8, PBC_JXR_GRAY8,
    PBC_JXR_RGB16, PBC_JXR_RGBA16,                       /* entiers 16 bits (linéaires) */
    PBC_JXR_RGB_HALF, PBC_JXR_RGBX_HALF, PBC_JXR_RGBA_HALF, /* demi-flottants (scRGB linéaire) */
    PBC_JXR_RGB_FLOAT, PBC_JXR_RGBX_FLOAT, PBC_JXR_RGBA_FLOAT
};

typedef struct {
    int w, h;          /* après réduction */
    int kind;          /* pbc_jxr_kind */
    int full_w, full_h;
    size_t stride;     /* octets par ligne */
    unsigned char* px; /* à rendre avec pbc_jxr_free */
} pbc_jxr_image;

/* 0 : lu ; sinon illisible, format pas pris en charge, ou trop grand (64 Mo de fichier, 64 Mo de pixels au plus). */
int pbc_jxr_decode(const void* data, size_t size, int max_side, pbc_jxr_image* out);
void pbc_jxr_free(pbc_jxr_image* img);

#ifdef __cplusplus
}
#endif
#endif
