/* PS5 Center (C28) : notre pont vers jxrlib ; voir pbc_jxr.h. Ce fichier n'est pas de jxrlib (PROVENANCE.md). */
#include <stdlib.h>
#include <string.h>

#include "JXRGlue.h"
#include "pbc_jxr.h"

static int kind_of(const PKPixelFormatGUID* g) {
    static const struct { const PKPixelFormatGUID* guid; int kind; } known[] = {
        {&GUID_PKPixelFormat24bppRGB, PBC_JXR_RGB8}, {&GUID_PKPixelFormat24bppBGR, PBC_JXR_BGR8},
        {&GUID_PKPixelFormat32bppBGR, PBC_JXR_BGRX8}, {&GUID_PKPixelFormat32bppBGRA, PBC_JXR_BGRA8},
        {&GUID_PKPixelFormat32bppRGBA, PBC_JXR_RGBA8}, {&GUID_PKPixelFormat8bppGray, PBC_JXR_GRAY8},
        {&GUID_PKPixelFormat48bppRGB, PBC_JXR_RGB16}, {&GUID_PKPixelFormat64bppRGBA, PBC_JXR_RGBA16},
        {&GUID_PKPixelFormat48bppRGBHalf, PBC_JXR_RGB_HALF}, {&GUID_PKPixelFormat64bppRGBHalf, PBC_JXR_RGBX_HALF},
        {&GUID_PKPixelFormat64bppRGBAHalf, PBC_JXR_RGBA_HALF}, {&GUID_PKPixelFormat96bppRGBFloat, PBC_JXR_RGB_FLOAT},
        {&GUID_PKPixelFormat128bppRGBFloat, PBC_JXR_RGBX_FLOAT}, {&GUID_PKPixelFormat128bppRGBAFloat, PBC_JXR_RGBA_FLOAT},
    };
    size_t i;
    for (i = 0; i < sizeof known / sizeof known[0]; ++i) if (IsEqualGUID(g, known[i].guid)) return known[i].kind;
    return 0;
}

int pbc_jxr_decode(const void* data, size_t size, int max_side, pbc_jxr_image* out) {
    struct WMPStream* st = NULL;
    PKImageDecode* dec = NULL;
    PKPixelInfo pi;
    PKRect r;
    I32 fw = 0, fh = 0;
    int t = 0, rc = -1;
    size_t ts, tw, th, stride;
    memset(out, 0, sizeof *out);
    if (!data || size < 16 || size > ((size_t)64 << 20)) return -1;
    if (CreateWS_Memory(&st, (void*)data, size) != WMP_errSuccess) return -1;
    if (PKImageDecode_Create_WMP(&dec) != WMP_errSuccess) goto done;
    if (dec->Initialize(dec, st) != WMP_errSuccess) goto done;
    out->kind = kind_of(&dec->guidPixFormat);
    if (!out->kind) goto done;  /* format pas pris en charge : refusé proprement */
    memset(&pi, 0, sizeof pi);
    pi.pGUIDPixFmt = &dec->guidPixFormat;
    if (PixelFormatLookup(&pi, LOOKUP_FORWARD) != WMP_errSuccess) goto done;
    /* Les réglages du décodeur, comme le programme de jxrlib (JxrDecApp.c), sans conversion de format. */
    dec->WMP.wmiI.cfColorFormat = pi.cfColorFormat;
    dec->WMP.wmiI.bdBitDepth = pi.bdBitDepth;
    dec->WMP.wmiI.cBitsPerUnit = pi.cbitUnit;
    dec->WMP.wmiSCP.uAlphaMode = (pi.grBit & PK_pixfmtHasAlpha) ? 2 : 0;
    if (dec->GetSize(dec, &fw, &fh) != WMP_errSuccess || fw <= 0 || fh <= 0 || fw > 16384 || fh > 16384) goto done;
    /* Réduit à la source tant que le grand côté reste au moins max_side (la réduction fine est faite après). */
    if (max_side > 0)
        while (t < 4 && ((fw > fh ? fw : fh) >> (t + 1)) >= max_side) ++t;
    ts = (size_t)1 << t;
    tw = ((size_t)fw + ts - 1) / ts;
    th = ((size_t)fh + ts - 1) / ts;
    dec->WMP.wmiI.cThumbnailWidth = tw;
    dec->WMP.wmiI.cThumbnailHeight = th;
    dec->WMP.wmiI.bSkipFlexbits = FALSE;
    if (t > 0 && (dec->WMP.wmiI.cfColorFormat == YUV_420 || dec->WMP.wmiI.cfColorFormat == YUV_422)) dec->WMP.wmiI.cfColorFormat = YUV_444;
    dec->WMP.wmiI.cROILeftX = 0;
    dec->WMP.wmiI.cROITopY = 0;
    dec->WMP.wmiI.cROIWidth = tw;
    dec->WMP.wmiI.cROIHeight = th;
    stride = ((tw * pi.cbitUnit + 7) / 8 + 15) & ~(size_t)15;
    if (stride * th > ((size_t)64 << 20)) goto done;  /* 64 Mo de pixels au plus */
    out->px = (unsigned char*)calloc(1, stride * th + 64);
    if (!out->px) goto done;
    r.X = 0; r.Y = 0; r.Width = (I32)tw; r.Height = (I32)th;
    if (dec->Copy(dec, &r, out->px, (U32)stride) != WMP_errSuccess) goto done;
    out->w = (int)tw; out->h = (int)th; out->full_w = (int)fw; out->full_h = (int)fh; out->stride = stride;
    rc = 0;
done:
    if (dec) dec->Release(&dec);  /* le flux est à nous (fStreamOwner faux) : fermé juste après */
    if (st) CloseWS_Memory(&st);
    if (rc != 0) { free(out->px); memset(out, 0, sizeof *out); }
    return rc;
}

void pbc_jxr_free(pbc_jxr_image* img) {
    if (!img) return;
    free(img->px);
    img->px = NULL;
}
