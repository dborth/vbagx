# The real menus of Visual Boy Advance GX on a PC. See host/preview.mk for usage.
ROOT := ../..
SOURCE_DIRS := source source/menu source/libgui source/widgets source/coverflow source/utils source/utils/sz source/drivers \
	source/goomba source/goomba/minilzo-2.06
DATA := data/images_hd data/sounds data/fonts data/lang
DEFINES := -DHOST_EMULATOR -I$(ROOT)/source/vba -fwrapv -funsigned-char -DVBAGX -DCURSOR_SUPPORT -DNO_PNG -DHAVE_ZUTIL_H \
	-D_SZ_ONE_DIRECTORY -D_LZMA_IN_CB -D_LZMA_OUT_READ
# emulator core stand-ins
SOURCES_EXTRA := emulator.cpp
LIBS_EXTRA := -lmxml -lvorbisidec -logg
include host/preview.mk
