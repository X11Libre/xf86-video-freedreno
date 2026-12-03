AM_CFLAGS = \
	@XORG_CFLAGS@ \
	-Wall \
	-I$(top_builddir)/

freedreno_drv_la_LTLIBRARIES = freedreno_drv.la
freedreno_drv_la_LDFLAGS = -module -avoid-version
freedreno_drv_la_LIBADD = @XORG_LIBS@
freedreno_drv_ladir = @moduledir@/drivers

freedreno_drv_la_SOURCES = \
	drmmode_display.c \
	msm-driver.c

EXTRA_DIST = \
	msm.h
