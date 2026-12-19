# Makefile.am for Arculator

AUTOMAKE_OPTIONS = subdir-objects
bin_PROGRAMS = archimedesbox
noinst_SCRIPTS =
CLEANFILES =

if OS_WINDOWS
CLEANFILES += $(noinst_SCRIPTS)
noinst_SCRIPTS += ../archimedesbox.exe
../archimedesbox.exe: archimedesbox.exe
	cp .libs/archimedesbox.exe .. 2>/dev/null || cp archimedesbox.exe ..
else
CLEANFILES += $(noinst_SCRIPTS)
noinst_SCRIPTS += ../archimedesbox
../archimedesbox: archimedesbox
	cp archimedesbox ..
endif

amrefresh:

EXTRA_DIST = archimedesbox.rc archimedesbox.ico

# Special wxWidgets files
wx.res: wx.rc
	$(WX_RESCOMP) -i wx.rc --input-format=rc -o wx.res -O coff

wx-resources.cc : arculator.xrc
	-wxrc -c arculator.xrc -o wx-resources.cc

# Arculator
archimedesbox_SOURCES = 82c711.c 82c711_fdc.c abox.c abox_adfs.c abox_archive.c abox_crash.c abox_gamedb.c abox_net.c abox_update.c thirdparty/monocypher/monocypher.c thirdparty/monocypher/monocypher-ed25519.c abox_pad.c abox_png.c abox_rom.c abox_settings.c abox_shader.c abox_state.c abox_rewind.c abox_riscpc.c abox_riscpc_pad.c abox_zip.c thirdparty/cjson/cJSON.c arm.c bmu.c cmos.c colourcard.c config.c cp15.c ddnoise.c \
 debugger.c debugger_swis.c disc.c disc_adf.c disc_apd.c disc_fdi.c disc_hfe.c disc_jfd.c disc_mfm_common.c disc_scp.c ds2401.c \
 eterna.c fdi2raw.c fpa.c g16.c g332.c hostfs.c ide.c ide_a3in.c ide_config.c ide_hccs_a3k.c ide_idea.c \
 ide_riscdev.c ide_zidefs.c ide_zidefs_a3k.c ioc.c ioeb.c joystick.c keyboard.c lc.c main.c \
 mem.c memc.c podules.c printer.c riscdev_hdfc.c romload.c sound.c sound_sdl2.c st506.c st506_akd52.c \
 timer.c vidc.c wd1770.c wx-app.cc wx-config.cc wx-controls.cc wx-config_sel.cc wx-hd_conf.cc wx-console.cc \
 wx-hd_new.cc wx-joystick-config.cc wx-launch.cc wx-library.cc wx-main.cc wx-padnav.cc wx-riscos.cc wx-podule-config.cc wx-resources.cc wx-sdl2-joystick.c

archimedesbox_CFLAGS = $(WX_CFLAGS) $(SDL_CFLAGS) $(X_CFLAGS) -O0 -g3
archimedesbox_CXXFLAGS = $(WX_CXXFLAGS) $(SDL_CFLAGS) $(X_CFLAGS) -O0 -g3
archimedesbox_LDADD = @LIBS@

if OS_WINDOWS
archimedesbox_SOURCES += hostfs-win.c input_sdl2.c podules-win.c video_sdl2.c wx-win32.c
archimedesbox_LDADD += -lwinhttp
# Program icon and version info for Windows Explorer
archimedesbox_LDADD += archimedesbox-res.o
archimedesbox-res.o: archimedesbox.rc archimedesbox.ico
	$(WX_RESCOMP) -i $(srcdir)/archimedesbox.rc --input-format=rc -o $@ -O coff
else
if UI_WX
archimedesbox_SOURCES += input_wx.c video_wx.c wx-mainwindow.cc
else
archimedesbox_SOURCES += input_sdl2.c video_sdl2.c wx-sdl2.c
endif
archimedesbox_SOURCES += hostfs-unix.c podules-unix.c
archimedesbox_LDADD += -ldl -lX11 -lXtst
endif

