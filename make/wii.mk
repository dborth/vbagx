#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITPPC)),)
$(error "Please set DEVKITPPC in your environment. export DEVKITPPC=<path to>devkitPPC")
endif

include $(DEVKITPRO)/libogc2/wii_rules
export	FREETYPE_CFLAGS		:=	`$(DEVKITPRO)/portlibs/ppc/bin/powerpc-eabi-pkg-config --cflags freetype2`
export	FREETYPE_LIBS		:=	`$(DEVKITPRO)/portlibs/ppc/bin/powerpc-eabi-pkg-config --libs freetype2`

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# INCLUDES is a list of directories containing extra header files
#---------------------------------------------------------------------------------
TARGET		:=	vbagx-wii
TARGETDIR   :=  executables
BUILD		:=	build/wii
CORE_SOURCES	:=	source/vba source/vba/apu source/vba/common source/vba/gb source/vba/gba
SOURCES		:=	source source/menu source/libgui source/widgets source/coverflow source/utils source/utils/sz source/printer \
				source/drivers source/drivers/ogc source/drivers/ogc/wii \
				source/goomba source/goomba/minilzo-2.06 \
				$(CORE_SOURCES)
DATA		:=	data/images data/fonts data/lang data/sounds
INCLUDES 	:=  source source/vba

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------

WARNFLAGS		:=	-Wall -Wextra
CORE_WARNFLAGS	:=	-Wall
CORE_CXXFLAGS	:=	-Wno-register -Wno-reorder

# -fno-strict-aliasing: critical for GCC pointer casting inside Memory.cpp
CFLAGS		=	-g -O3 $(WARNFLAGS) $(MACHDEP) $(INCLUDE) $(FREETYPE_CFLAGS) \
				-DVBAGX -DCURSOR_SUPPORT -D__ppc__ -DNO_PNG -DHAVE_ZUTIL_H \
				-DBLARGG_NONPORTABLE -DBLARGG_BIG_ENDIAN -DBLARGG_CPU_POWERPC \
				-D_SZ_ONE_DIRECTORY -D_LZMA_IN_CB -D_LZMA_OUT_READ \
				-fomit-frame-pointer -fno-strict-aliasing -ffunction-sections -fdata-sections

# Strip C++ runtime bloating to conserve L1 I-Cache lines
# no exceptions are used: don't emit unwind tables
CFLAGS		+=	-fno-unwind-tables -fno-asynchronous-unwind-tables
CXXFLAGS	=	$(CFLAGS) -fno-exceptions -fno-rtti -fno-threadsafe-statics

# Added -O3 and LTO directly to linker pipeline for global scope analysis optimization
LDFLAGS		=	-g -O3 $(MACHDEP) -Wl,-Map,$(notdir $@).map -Wl,--gc-sections
LDFLAGS		+=	-L../buildtools
# One linker-reserved MEM1 block holds the embedded assets' load image and, after boot, the JIT arena /
# menu+GB heap (see make/wii_mem.ld). Size in MB: the single source of truth for JIT_ARENA_SIZE and the linker.
JIT_ARENA_MB	?=	16
CFLAGS		+=	-DJIT_ARENA_MB=$(JIT_ARENA_MB)
WII_LD		?=	rvl.ld
OGC_LD		=	$(shell $(CC) $(MACHDEP) -print-file-name=$(WII_LD))
LDFLAGS		+=	-Wl,--defsym,__jit_region_size=$(JIT_ARENA_MB)M -T $(WII_MEM_LD) -T $(OGC_LD)

#---------------------------------------------------------------------------------
# any extra libraries we wish to link with
#---------------------------------------------------------------------------------
LIBS	:=	-ldi -liso9660 -lpng -lmxml	-lfat -lwiiuse -lz -lbte -lasnd -logc \
			-lvorbisidec -logg -lsmb2 $(FREETYPE_LIBS)

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:= $(PORTLIBS)

#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifeq ($(filter %/$(BUILD),$(CURDIR)),)
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGETDIR)/$(TARGET)
export WII_MEM_LD	:=	$(CURDIR)/make/wii_mem.ld

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

#---------------------------------------------------------------------------------
# automatically build a list of object files for our project
#---------------------------------------------------------------------------------
CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
sFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.S)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.ttf) \
					$(patsubst %.lang,%.mo,$(wildcard $(dir)/*.lang)) $(wildcard $(dir)/*.png) \
					$(wildcard $(dir)/*.ogg) $(wildcard $(dir)/*.pcm)))

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
	export LD	:=	$(CC)
else
	export LD	:=	$(CXX)
endif

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES))

# ISOLATION: Filter out GBA.o GBA-arm.o GBA-thumb.o from the automatic optimization rule
export OFILES_SOURCES := $(filter-out GBA.o GBA-arm.o GBA-thumb.o, $(CPPFILES:.cpp=.o)) $(CFILES:.c=.o) $(sFILES:.s=.o) $(SFILES:.S=.o)
export OFILES := $(OFILES_BIN) $(OFILES_SOURCES) GBA.o GBA-arm.o GBA-thumb.o

# the objects built from CORE_SOURCES, which get CORE_WARNFLAGS (see the top of this file)
export CORE_COFILES	:=	$(foreach dir,$(CORE_SOURCES),$(patsubst %.c,%.o,$(notdir $(wildcard $(dir)/*.c))))
export CORE_CXXOFILES	:=	$(foreach dir,$(CORE_SOURCES),$(patsubst %.cpp,%.o,$(notdir $(wildcard $(dir)/*.cpp))))

export HFILES := $(addsuffix .h,$(subst .,_,$(BINFILES)))

#---------------------------------------------------------------------------------
# build a list of include paths (-iquote helps speed up header namespaces maps)
#---------------------------------------------------------------------------------
export INCLUDE	:=	$(foreach dir,$(INCLUDES),-iquote $(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					-I$(CURDIR)/$(BUILD) \
					-I$(LIBOGC_INC)

#---------------------------------------------------------------------------------
# build a list of library paths
#---------------------------------------------------------------------------------
export LIBPATHS	:= -L$(LIBOGC_LIB) $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export OUTPUT	:=	$(CURDIR)/$(TARGETDIR)/$(TARGET)
.PHONY: $(BUILD) clean

#---------------------------------------------------------------------------------
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@[ -d $(TARGETDIR) ] || mkdir -p $(TARGETDIR)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/make/wii.mk

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).dol

#---------------------------------------------------------------------------------
run:
	wiiload $(OUTPUT).dol

#---------------------------------------------------------------------------------
reload:
	wiiload -r $(OUTPUT).dol

#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

# the emulator core is built with CORE_WARNFLAGS rather than WARNFLAGS
$(CORE_COFILES) $(CORE_CXXOFILES): WARNFLAGS := $(CORE_WARNFLAGS)
$(CORE_CXXOFILES): CXXFLAGS += $(CORE_CXXFLAGS)

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).dol: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)

$(OFILES_SOURCES) : $(HFILES)

#---------------------------------------------------------------------------------
# This rule links in binary data with these extensions: ttf mo (compiled from lang) png ogg pcm
#---------------------------------------------------------------------------------
%.ttf.o %_ttf.h : %.ttf
	@echo $(notdir $<)
	$(bin2o)
	@$(OBJCOPY) --prefix-alloc-sections=.mem2 $(notdir $<).o
	
.SECONDARY: $(filter %.mo,$(BINFILES))

%.mo : %.lang
	@echo msgfmt $(notdir $<)
	@command -v msgfmt >/dev/null 2>&1 || { echo "msgfmt (GNU gettext) is required to build the language files"; exit 1; }
	@{ grep -q 'charset=' $< || printf 'msgid ""\nmsgstr "Content-Type: text/plain; charset=UTF-8\\n"\n\n'; tr -d '\r' < $<; } | msgfmt --no-hash -o $@ -
	@test -f $@ || { echo "$(notdir $<) has no translations, so there is nothing to compile: remove it"; exit 1; }

%.mo.o %_mo.h : %.mo
	@echo $(notdir $<)
	$(bin2o)
	@$(OBJCOPY) --prefix-alloc-sections=.mem2 $(notdir $<).o

%.png.o %_png.h : %.png
	@echo $(notdir $<)
	$(bin2o)
	@$(OBJCOPY) --prefix-alloc-sections=.mem2 $(notdir $<).o
	
%.ogg.o %_ogg.h : %.ogg
	@echo $(notdir $<)
	$(bin2o)
	@$(OBJCOPY) --prefix-alloc-sections=.mem2 $(notdir $<).o
	
%.pcm.o %_pcm.h : %.pcm
	@echo $(notdir $<)
	$(bin2o)
	@$(OBJCOPY) --prefix-alloc-sections=.mem2 $(notdir $<).o

-include $(DEPENDS)

#---------------------------------------------------------------------------------
# Optimized rules to prevent I-Cache thrashing
# Forces -O2 and restricts code-bloating unrolls inside large switch blocks
# Place -O2 and -fno-unroll-loops AFTER $(CXXFLAGS) to ensure they aren't overwritten by the global -O3
#---------------------------------------------------------------------------------
GBA.o: GBA.cpp
	@mkdir -p $(dir $@)
	@echo "Compiling GBA.o with I-Cache optimized flags (-O2 to compress template loops)..."
	$(CXX) -c $(CXXFLAGS) -O2 $< -o $@
	
GBA-arm.o: GBA-arm.cpp
	@mkdir -p $(dir $@)
	@echo "Compiling GBA-arm.o with I-Cache optimized flags..."
	$(CXX) -c $(CXXFLAGS) -O2 -fno-unroll-loops $< -o $@

GBA-thumb.o: GBA-thumb.cpp
	@mkdir -p $(dir $@)
	@echo "Compiling GBA-thumb.o with I-Cache optimized flags..."
	$(CXX) -c $(CXXFLAGS) -O2 -fno-unroll-loops $< -o $@

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------