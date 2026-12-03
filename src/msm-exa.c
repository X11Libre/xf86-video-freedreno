/* msm-exa.c
 *
 * Copyright (c) 2009-2010, Code Aurora Forum. All rights reserved.
 * Copyright © 2012 Rob Clark <robclark@freedesktop.org>
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the distribution.
 *     * Neither the name of Code Aurora nor
 *       the names of its contributors may be used to endorse or promote
 *       products derived from this software without specific prior written
 *       permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NON-INFRINGEMENT ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
 * ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */
#include "config.h"

#include "xf86.h"
#include "exa.h"

#include "msm.h"
#include "msm-accel.h"

/**
 * WaitMarker() waits for all rendering before the given marker to have
 * completed.  If the driver does not implement MarkSync(), marker is
 * meaningless, and all rendering by the hardware should be completed before
 * WaitMarker() returns.
 *
 * Note that drivers should call exaWaitSync() to wait for all acceleration
 * to finish, as otherwise EXA will be unaware of the driver having
 * synchronized, resulting in excessive WaitMarker() calls.
 *
 * WaitMarker() is required of all drivers.
 */
static void
MSMWaitMarker(ScreenPtr pScreen, int marker)
{
}

static Bool
MSMPixmapIsOffscreen(PixmapPtr pPixmap)
{
	ScreenPtr pScreen = pPixmap->drawable.pScreen;
	struct msm_pixmap_priv *priv;

	if ((pScreen->GetScreenPixmap(pScreen) == pPixmap)) {
		return TRUE;
	}

	priv = exaGetPixmapDriverPrivate(pPixmap);

	if (priv && priv->bo)
		return TRUE;

	return FALSE;
}

static Bool
MSMPrepareAccess(PixmapPtr pPixmap, int index)
{
	static const unsigned int usage[EXA_NUM_PREPARE_INDICES] = {
			[EXA_PREPARE_DEST] = DRM_FREEDRENO_PREP_READ | DRM_FREEDRENO_PREP_WRITE,
			[EXA_PREPARE_SRC]  = DRM_FREEDRENO_PREP_READ,
			[EXA_PREPARE_MASK] = DRM_FREEDRENO_PREP_READ,
			[EXA_PREPARE_AUX_DEST] = DRM_FREEDRENO_PREP_READ | DRM_FREEDRENO_PREP_WRITE,
			[EXA_PREPARE_AUX_SRC]  = DRM_FREEDRENO_PREP_READ,
			[EXA_PREPARE_AUX_MASK] = DRM_FREEDRENO_PREP_READ,
	};
	MSMPtr pMsm = MSMPTR_FROM_PIXMAP(pPixmap);
	struct msm_pixmap_priv *priv;

	priv = exaGetPixmapDriverPrivate(pPixmap);

	if (!priv)
		return FALSE;

	if (!priv->bo)
		return TRUE;

	fd_bo_cpu_prep(priv->bo, pMsm->pipe, usage[index]);

	pPixmap->devPrivate.ptr = fd_bo_map(priv->bo);

	return TRUE;
}

static void
MSMFinishAccess(PixmapPtr pPixmap, int index)
{
	struct msm_pixmap_priv *priv;
	priv = exaGetPixmapDriverPrivate(pPixmap);

	if (!priv || !priv->bo)
		return;

	fd_bo_cpu_fini(priv->bo);

	pPixmap->devPrivate.ptr = NULL;
}

static void *
MSMCreatePixmap2(ScreenPtr pScreen, int width, int height,
		int depth, int usage_hint, int bpp,
		int *new_fb_pitch)
{
	struct msm_pixmap_priv *priv;
	ScrnInfoPtr pScrn = xf86ScreenToScrn(pScreen);
	MSMPtr pMsm = MSMPTR(pScrn);
	int pitch, size;

	pitch = MSMAlignedStride(width, bpp);
	size = pitch * height;

	*new_fb_pitch = pitch;

	priv = calloc(1, sizeof(struct msm_pixmap_priv));

	if (priv == NULL)
		return NULL;

	if (!size)
		return priv;

	if (usage_hint & CREATE_PIXMAP_USAGE_DRI2) {
		priv->bo = fd_bo_new(pMsm->dev, size,
				DRM_FREEDRENO_GEM_TYPE_KMEM |
				DRM_FREEDRENO_GEM_TYPE_SMI);
	}

	if (!priv->bo) {
		priv->bo = fd_bo_new(pMsm->dev, size,
				DRM_FREEDRENO_GEM_TYPE_KMEM);
	}

	if (priv->bo)
		return priv;

	free(priv);
	return NULL;
}

static void
MSMDestroyPixmap(ScreenPtr pScreen, void *dpriv)
{
	struct msm_pixmap_priv *priv = dpriv;

	if (!priv)
		return;

	if (priv->bo)
		fd_bo_del(priv->bo);

	free(priv);
}

static Bool
MSMPrepareSolidFail(PixmapPtr pPixmap, int alu, Pixel planemask, Pixel fg)
{
	return FALSE;
}

static Bool
MSMPrepareCopyFail(PixmapPtr pSrcPixmap, PixmapPtr pDstPixmap, int dx, int dy,
		int alu, Pixel planemask)
{
	return FALSE;
}

Bool
MSMSetupExa(ScreenPtr pScreen)
{
	ScrnInfoPtr pScrn = xf86ScreenToScrn(pScreen);
	MSMPtr pMsm = MSMPTR(pScrn);
	ExaDriverPtr pExa;

	/* Set up EXA */
	xf86LoadSubModule(pScrn, "exa");

	if (pMsm->pExa == NULL)
		pMsm->pExa = exaDriverAlloc();

	if (pMsm->pExa == NULL)
		return FALSE;

	pExa = pMsm->pExa;

	/* This is the current major/minor that we support */

	pExa->exa_major = 2;
	pExa->exa_minor = 2;

	/* Max blit extents that hw supports */
	pExa->maxX = 2048;
	pExa->maxY = 2048;

	pExa->flags = EXA_OFFSCREEN_PIXMAPS | EXA_HANDLES_PIXMAPS | EXA_SUPPORTS_PREPARE_AUX;

	/* Align pixmap offsets along page boundaries */
	pExa->pixmapOffsetAlign = 4096;

	/* Align pixmap pitches to the maximum needed aligment for the
      GPU - this ensures that we have enough room, and we adjust the
      pitches down to the depth later */

	pExa->pixmapPitchAlign = 128;

	/* The maximum acceleratable pitch is 2048 pixels */
	pExa->maxPitchPixels = 2048;

	DEBUG_MSG("soft-exa");
	pExa->PrepareSolid       = MSMPrepareSolidFail;
	pExa->PrepareCopy        = MSMPrepareCopyFail;
	pExa->WaitMarker         = MSMWaitMarker;
	pExa->PixmapIsOffscreen  = MSMPixmapIsOffscreen;
	pExa->CreatePixmap2      = MSMCreatePixmap2;
	pExa->DestroyPixmap      = MSMDestroyPixmap;
	pExa->PrepareAccess      = MSMPrepareAccess;
	pExa->FinishAccess       = MSMFinishAccess;

	return exaDriverInit(pScreen, pMsm->pExa);
}
