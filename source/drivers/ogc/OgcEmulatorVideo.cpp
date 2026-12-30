/****************************************************************************
 * Visual Boy Advance GX
 * Daryl Borth 2008-2026
 * OgcEmulatorVideo.cpp
 ***************************************************************************/
#include <gccore.h>
#include <ogcsys.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ogc/timesupp.h>
#include <ogc/machine/processor.h>

#include "OgcEmulatorVideo.h"
#include "OgcVideoDriver.h"
#include "videofilters.h"
#include "../../vbagx.h"
#include "../../video.h"
#include "../../menu/menu.h"
#include "../../vbasupport.h"
#include "../../gameborder.h"
#include "../../vba/gba/Globals.h"

#include "fps_font_png.h"

/****************************************************************************
 * IsWideTV
 *
 * The Wii has a system setting for the TV's shape; a GameCube has to be told
 ***************************************************************************/
static bool IsWideTV()
{
#ifdef HW_RVL
	return CONF_GetAspectRatio() == CONF_ASPECT_16_9;
#else
	return EmuSettings.tvShape == TV_SHAPE_16_9;
#endif
}

/****************************************************************************
 * DisplayPixelAspect
 *
 * How wide one horizontal drawing unit is, relative to the height of one
 * vertical unit, as the TV shows them. VI resamples the frame buffer to
 * viWidth samples, and those are not square: a 4:3 picture is about 704 of
 * them on a 480-line signal (702 on a 576-line one). TVs and video adapters
 * vary, so this is close rather than exact.
 ***************************************************************************/
static float DisplayPixelAspect(const GXRModeObj *mode, float unitsW, float unitsH)
{
	const float sampleAspect = (mode->viTVMode >> 2) == VI_PAL ? 59.0f / 54.0f : 10.0f / 11.0f;
	const float frameLines = mode->viHeight < 300 ? mode->viHeight * 2.0f : (float)mode->viHeight;
	const float aspect = (mode->viWidth / unitsW) * sampleAspect / (frameLines / unitsH);
	return IsWideTV() ? aspect * 4.0f / 3.0f : aspect;
}

/*** GX ***/
// FPS - 256x20 RGBA8 texture
#define FPS_FONT_TEX_WIDTH  256
#define FPS_FONT_TEX_HEIGHT 20
#define FPS_FONT_TEX_SIZE   (FPS_FONT_TEX_WIDTH * FPS_FONT_TEX_HEIGHT * 4)

static u8 fps_font_texture_data[FPS_FONT_TEX_SIZE] ATTRIBUTE_ALIGN(32);
static unsigned char scanline_tex_data[32] ATTRIBUTE_ALIGN (32);

static GXTexObj texobj;
#ifdef HW_RVL
static GXTexObj cursorObj;
#endif
static GXTexObj scanlineTexObj;
static GXTexObj fpsFontTexObj;
static Mtx view;
static int vwidth, vheight;
static int fscale = 1;
static int updateScaling;

/* New texture based scaler */
typedef struct tagcamera
  {
    guVector pos;
    guVector up;
    guVector view;
  }
camera;

/*** Square Matrix
     This structure controls the size of the image on the screen.
***/
static s16 square[] ATTRIBUTE_ALIGN(32) = {
	/*
	* X,   Y,  Z
	* Values set are for roughly 4:3 aspect
	*/
	-200,  200, 0,	// 0
	 200,  200, 0,	// 1
	 200, -200, 0,	// 2
	-200, -200, 0	// 3
    };

#ifdef HW_RVL
// 40x56 static quad for the cursor, placed around the point (0,0), which is not its centre: the art is cropped
// to the hand
static s16 cursor_square[] ATTRIBUTE_ALIGN(32) = {
	-12,   8, 0,	// 0: Top Left
	 28,   8, 0,	// 1: Top Right
	 28, -48, 0,	// 2: Bottom Right
	-12, -48, 0	// 3: Bottom Left
};
#endif

// 16x20 static quad for font characters
static s16 fps_char_square[] ATTRIBUTE_ALIGN(32) = {
	0,     0, 0,	// Top-Left
	16,    0, 0,	// Top-Right
	16,  -20, 0,	// Bottom-Right
	0,   -20, 0 	// Bottom-Left
};

static camera cam = { {0.0F, 0.0F, 0.0F},
                      {0.0F, 0.5F, 0.0F},
                      {0.0F, 0.0F, -0.5F}
                    };

/****************************************************************************
 * Scanline / FPS overlay support
 ***************************************************************************/

void OgcEmulatorVideo::initFPSFontData() {
	GuiImageData fpsFont((const uint8_t *)fps_font_png, fps_font_texture_data, FPS_FONT_TEX_WIDTH, FPS_FONT_TEX_HEIGHT);
}

void OgcEmulatorVideo::initFPSFontTexture() {
	DCStoreRange(fps_font_texture_data, sizeof(fps_font_texture_data));
	GX_InitTexObj(&fpsFontTexObj, fps_font_texture_data, FPS_FONT_TEX_WIDTH, FPS_FONT_TEX_HEIGHT, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_InitTexObjFilterMode(&fpsFontTexObj, GX_NEAR, GX_NEAR);
}

void OgcEmulatorVideo::initScanlineTexture() {
	// GX_TF_I8 represents one byte per pixel.
	// We create an 8x4 tile: Rows 0 and 2 are white (0xFF), Rows 1 and 3 are dark (0xA0).
	for (int y = 0; y < 4; y++) {
		u8 intensity = (y % 2 == 0) ? 0xFF : 0xA0; // 0xA0 controls the scanline darkness
		for (int x = 0; x < 8; x++) {
			scanline_tex_data[y * 8 + x] = intensity;
		}
	}

	// CRITICAL: Flush the CPU data cache. GX reads directly from main memory.
	DCStoreRange(scanline_tex_data, 32);

	// Initialize the texture object. Wrap modes MUST be GX_REPEAT to tile across the screen.
	GX_InitTexObj(&scanlineTexObj, scanline_tex_data, 8, 4, GX_TF_I8, GX_REPEAT, GX_REPEAT, GX_FALSE);

	// CRITICAL: Filter mode MUST be GX_NEAR. GX_LINEAR will blur the lines into a muddy gray.
	GX_InitTexObjFilterMode(&scanlineTexObj, GX_NEAR, GX_NEAR);

	// Load the scanline texture into MAP1
	GX_LoadTexObj(&scanlineTexObj, GX_TEXMAP1);
}

void OgcEmulatorVideo::setupScanlineFilterTEV() {
	GX_SetVtxAttrFmt (GX_VTXFMT0, GX_VA_TEX1, GX_TEX_ST, GX_F32, 0);

	// Allow a second texture coordinate to be passed to the vertex stream
	GX_SetVtxDesc(GX_VA_TEX1, GX_DIRECT);

	// Enable two textures and two TEV stages
	GX_SetNumTexGens(2);
	GX_SetNumTevStages(2);
	GX_SetNumChans(0);

	// Configure Texture Coordinate Generation for both textures
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
	GX_SetTexCoordGen(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_TEX1, GX_IDENTITY);

	// --- STAGE 0: Sample the Game Screen ---
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
	GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
	GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);

	// Configure Stage 0 Alpha path
	GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
	GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);

	// --- STAGE 1: Multiply by Scanlines ---
	GX_SetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD1, GX_TEXMAP1, GX_COLORNULL);
	// Formula: d + ((1.0 - c) * a + c * b)
	// By setting: a=ZERO, b=CPREV, c=TEXC, d=ZERO -> (TEXC * CPREV)
	GX_SetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_CPREV, GX_CC_TEXC, GX_CC_ZERO);
	GX_SetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);

	// Configure Stage 1 Alpha path (Pass-through blend)
	GX_SetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_APREV, GX_CA_TEXA, GX_CA_ZERO);
	GX_SetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
}

/****************************************************************************
 * Scaler Support Functions
 ****************************************************************************/
void OgcEmulatorVideo::configureTEV()
{
	if(EmuSettings.videoUpscalingFilter == UPSCALE_SCANLINES) {
		setupScanlineFilterTEV();
	}
	else {
		GX_SetNumTexGens (1);
		GX_SetNumTevStages (1);
		GX_SetNumChans (0);

		GX_SetTexCoordGen (GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);

		GX_SetTevOp (GX_TEVSTAGE0, GX_REPLACE);
		GX_SetTevOrder (GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
	}
}

void OgcEmulatorVideo::drawInit()
{
	GX_ClearVtxDesc ();
	GX_SetVtxDesc (GX_VA_POS, GX_INDEX8);
	GX_SetVtxDesc (GX_VA_TEX0, GX_DIRECT);

	GX_SetVtxAttrFmt (GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_S16, 0);
	GX_SetVtxAttrFmt (GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);

	configureTEV();

	GX_SetArray (GX_VA_POS, square, 3 * sizeof (s16));

	memset (&view, 0, sizeof (Mtx));
	guLookAt(view, &cam.pos, &cam.up, &cam.view);
	GX_LoadPosMtxImm (view, GX_PNMTX0);

	GX_InvVtxCache ();	// update vertex cache
}

static inline void draw_vert(u8 pos, f32 s, f32 t)
{
	GX_Position1x8(pos);
	GX_TexCoord2f32(s, t);
}

void OgcEmulatorVideo::drawSquare()
{
	Mtx m;			// model matrix.
	Mtx mv;			// modelview matrix.

	if (TiltScreen)
	{
		guMtxRotDeg(m, 'z', -TiltAngle);
		guMtxScaleApply(m, m, 0.8, 0.8, 1);
	}
	else
	{
		guMtxIdentity(m);
	}

	guMtxTransApply(m, m, 0, 0, -100);
	guMtxConcat(view, m, mv);

	GX_LoadPosMtxImm(mv, GX_PNMTX0);
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);

	if(EmuSettings.videoUpscalingFilter == UPSCALE_SCANLINES) {
		// Calculate physical dimensions of the rendering quad in EFB pixels
		// We use the static 'square' array which holds the final scaled/zoomed screen footprint
		// square[3] and square[0] are the Right and Left X bounds
		// square[1] and square[7] are the Top and Bottom Y bounds
		f32 quad_width = (f32)(square[3] - square[0]);
		f32 quad_height = (f32)(square[1] - square[7]);

		// Map exactly 1 texel to 1 EFB physical TV pixel
		// Our scanline texture is 8 pixels wide and 4 pixels high
		f32 u_repeat = quad_width / 8.0f;
		f32 v_repeat = quad_height / 4.0f;

		// The "Half-Texel Offset" Epsilon.
		// By shifting the UV start coordinates by exactly half a texel, we force the
		// GPU sampler to hit the 'dead center' of the texture pixels (e.g. 0.5, 1.5, 2.5),
		// preventing the moiré effect caused by floating-point edge-rounding.
		// U: 1/8 texel = 0.125. Half of that = 0.0625f
		// V: 1/4 texel = 0.25. Half of that = 0.125f
		f32 u_off = 0.0625f;
		f32 v_off = 0.125f;

		draw_vert (0, 0.0f, 0.0f); // TEX0
		GX_TexCoord2f32 (u_off, v_off); // TEX1

		draw_vert (1, 1.0f, 0.0f); // TEX0
		GX_TexCoord2f32 (u_repeat + u_off, v_off); // TEX1

		draw_vert (2, 1.0f, 1.0f); // TEX0
		GX_TexCoord2f32 (u_repeat + u_off, v_repeat + v_off); // TEX1

		draw_vert (3, 0.0f, 1.0f); // TEX0
		GX_TexCoord2f32 (u_off, v_repeat + v_off); // TEX1
	}
	else {
		draw_vert(0, 0.0, 0.0);
		draw_vert(1, 1.0, 0.0);
		draw_vert(2, 1.0, 1.0);
		draw_vert(3, 0.0, 1.0);
	}
	GX_End();

	if(EmuSettings.videoUpscalingFilter == UPSCALE_SCANLINES) {
		// force identity matrix to ensure texture mapping is pristine and devoid of stray scaling
		Mtx texMtx;
		guMtxIdentity(texMtx);
		GX_LoadTexMtxImm(texMtx, GX_TEXMTX1, GX_MTX2x4);
	}
}

#ifdef HW_RVL
void OgcEmulatorVideo::drawCursor()
{
	if (!CursorVisible || !CursorValid)
		return;

	// --- 1. ISOLATE AND BIND THE CURSOR ARRAY ---
	// We reuse GX_VTXFMT0 to avoid crashing the menu, but we swap the positional array.
	// Flush the static array to main memory to guarantee the GPU reads it correctly.
	DCFlushRange(cursor_square, 32);
	GX_SetArray(GX_VA_POS, cursor_square, 3 * sizeof(s16));

	// --- 2. DISABLE TEX1 ---
	// If scanlines were drawn just before this, TEX1 is required.
	// We must turn it off for the UI pass to prevent a FIFO stall.
	GX_SetVtxDesc(GX_VA_TEX1, GX_NONE);

	// --- 3. CONFIGURE TEV FOR UI ---
	// 1-stage replacement perfectly bypasses any scanline multiplication
	GX_SetNumTexGens(1);
	GX_SetNumTevStages(1);
	GX_SetNumChans(0);

	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
	GX_SetTevOp(GX_TEVSTAGE0, GX_REPLACE);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);

	// --- 4. CONFIGURE ALPHA BLENDING ---
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_LoadTexObj(&cursorObj, GX_TEXMAP0);

	// --- 5. MATH & POSITIONING ---
	// Map the canvas coordinates of the pointer into the -320 to 320 ortho space,
	// which spans the whole screen
	const ViewTransform& cursorView = videoDriver->getView();
	f32 cX = (cursorView.x + CursorX * cursorView.scaleX) * 640.0f / cursorView.targetWidth - 320.0f;
	f32 cY = 240.0f - (cursorView.y + CursorY * cursorView.scaleY) * 480.0f / cursorView.targetHeight;

	Mtx m, mv;
	guMtxIdentity(m);
	// Z MUST BE -100.0f
	guMtxTransApply(m, m, cX, cY, -100.0f);
	guMtxConcat(view, m, mv);
	GX_LoadPosMtxImm(mv, GX_PNMTX0);

	// --- 6. DRAW THE CURSOR ---
	// Using the exact same draw_vert logic the game loop uses
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		draw_vert(0, 0.0f, 0.0f);
		draw_vert(1, 1.0f, 0.0f);
		draw_vert(2, 1.0f, 1.0f);
		draw_vert(3, 0.0f, 1.0f);
	GX_End();

	// --- 7. CRITICAL STATE RESTORATION ---
	// Restore array pointer to the game's dynamic scaling square
	GX_SetArray(GX_VA_POS, square, 3 * sizeof(s16));

	// Rebind the game texture to MAP0
	GX_LoadTexObj(&texobj, GX_TEXMAP0);

	// Restore Blending
	GX_SetBlendMode(GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);

	// Restore TEV pipeline exactly how the next frame's draw_square expects it
	configureTEV();
}
#endif

void OgcEmulatorVideo::drawFps(const char* str, f32 x, f32 y) {
	if (!str) return;

	DCFlushRange(fps_char_square, 32);
	GX_SetArray(GX_VA_POS, fps_char_square, 3 * sizeof(s16));

	// Disable TEX1 (Crucial if scanlines were active)
	GX_SetVtxDesc(GX_VA_TEX1, GX_NONE);

	// Configure TEV for pure UI rendering
	GX_SetNumTexGens(1);
	GX_SetNumTevStages(1);
	GX_SetNumChans(0);
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);

	GX_SetTevOp(GX_TEVSTAGE0, GX_REPLACE);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);

	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_LoadTexObj(&fpsFontTexObj, GX_TEXMAP0);

	f32 cursorX = x;

	for (int i = 0; str[i] != '\0'; i++) {
		char c = str[i];
		int texIdx = 15; // Default to space

		// Map character to the 16x20 grid index
		if (c >= '0' && c <= '9') texIdx = c - '0';
		else if (c == '.') texIdx = 10;
		else if (c == 'F' || c == 'f') texIdx = 11;
		else if (c == 'P' || c == 'p') texIdx = 12;
		else if (c == 'S' || c == 's') texIdx = 13;
		else if (c == ':') texIdx = 14;
		else if (c == ' ') texIdx = 15;

		// Calculate UV coordinates based on 16px character width out of 256px total
		f32 u0 = (texIdx * 16.0f) / 256.0f;
		f32 u1 = ((texIdx + 1) * 16.0f) / 256.0f;

		Mtx m, mv;
		guMtxIdentity(m);
		guMtxTransApply(m, m, cursorX, y, -100.0f);
		guMtxConcat(view, m, mv);
		GX_LoadPosMtxImm(mv, GX_PNMTX0);

		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
			draw_vert(0, u0, 0.0f);
			draw_vert(1, u1, 0.0f);
			draw_vert(2, u1, 1.0f);
			draw_vert(3, u0, 1.0f);
		GX_End();

		// Advance cursor X by 14 pixels for tight visual kerning
		cursorX += 14.0f;
	}

	// State restoration
	GX_SetArray(GX_VA_POS, square, 3 * sizeof(s16));
	GX_LoadTexObj(&texobj, GX_TEXMAP0);
	GX_SetBlendMode(GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	configureTEV();
}

/****************************************************************************
 * resetVideo
 *
 * Reset the video/rendering mode for the emulator rendering
****************************************************************************/
void OgcEmulatorVideo::resetVideo()
{
	Mtx44 p;
	GXRModeObj * rmode = videoDriver->findVideoMode();

	videoDriver->setupVideoMode(rmode); // reconfigure VI

	// reconfigure GX
	GX_SetViewport (0, 0, rmode->fbWidth, rmode->efbHeight, 0, 1);
	GX_SetScissor (0, 0, rmode->fbWidth, rmode->efbHeight);

	GX_SetDispCopyFrame2Field (rmode->copy_interlaced);
	GX_SetDispCopySrc (0, 0, rmode->fbWidth, rmode->efbHeight);
	GX_SetDispCopyYScale (GX_GetYScaleFactor (rmode->efbHeight, rmode->xfbHeight));
	GX_SetDispCopyDst (rmode->fbWidth, rmode->xfbHeight);
	u8 sharp[7] = {0,0,21,22,21,0,0};
	u8 soft[7] = {8,8,10,12,10,8,8};
	u8* vfilter =
			EmuSettings.videoHardwareSoften == VIDEO_HW_SOFTEN_SHARP ? sharp
			: EmuSettings.videoHardwareSoften == VIDEO_HW_SOFTEN_SOFT ? soft
			: rmode->vfilter;

	u8 vf_enable = EmuSettings.videoHardwareSoften != VIDEO_HW_SOFTEN_OFF ? GX_TRUE : GX_FALSE;
	GX_SetCopyFilter(rmode->aa, rmode->sample_pattern, vf_enable, vfilter);

	GX_SetFieldMode (rmode->field_rendering, ((rmode->viHeight / rmode->efbHeight == 2) ? GX_ENABLE : GX_DISABLE));

	if (rmode->aa)
		GX_SetPixelFmt(GX_PF_RGB565_Z16, GX_ZC_LINEAR);
	else
		GX_SetPixelFmt(GX_PF_RGB8_Z24, GX_ZC_LINEAR);

	GX_SetCullMode (GX_CULL_NONE);
	GX_SetDispCopyGamma (GX_GM_1_0);

	GX_SetZMode (GX_TRUE, GX_LEQUAL, GX_TRUE);
	GX_SetColorUpdate (GX_TRUE);
	GX_SetBlendMode (GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);

	guOrtho(p, 480/2, -(480/2), -(640/2), 640/2, 100, 1000);	// matrix, t, b, l, r, n, f
	GX_LoadProjectionMtx (p, GX_ORTHOGRAPHIC);

	fscale = GetFilterScale();
	drawInit();
	// set aspect ratio
	updateScaling = 1;
}

/****************************************************************************
 * recalculateScaling
 *
 * Recomputes the on-screen quad and gameScreenPng scale/offset whenever the
 * console resolution or the active border changes.
 ***************************************************************************/
void OgcEmulatorVideo::recalculateScaling()
{
	int xscale;
	int yscale;

	float GameboyAspectRatio;
	float MaxStretchRatio = 1.6f;

	if (EmuSettings.videoAspectRatioCorrection == SCALING_PARTIAL_STRETCH)
		MaxStretchRatio = 1.3f;
	else if (EmuSettings.videoAspectRatioCorrection == SCALING_STRETCH_TO_FIT)
		MaxStretchRatio = 1.6f;
	else
		MaxStretchRatio = 1.0f;

	// The projection is 640 x 480 units across the whole frame buffer (see resetVideo)
	const float pixelAspect = DisplayPixelAspect(videoDriver->getVideoMode(), 640, 480);
	const float areaAspectRatio = (640.0f / 480.0f) * pixelAspect; // the frame buffer's shape on the TV

	GameboyAspectRatio = ((vwidth * 1.0) / vheight);

	if (areaAspectRatio>GameboyAspectRatio)
	{
		yscale = 240; // half of TV resolution 640x480
		float StretchRatio = areaAspectRatio/GameboyAspectRatio;
		if (StretchRatio > MaxStretchRatio)
			StretchRatio = MaxStretchRatio;
		xscale = 240.0f*GameboyAspectRatio*StretchRatio / pixelAspect;
	}
	else
	{
		xscale = 320; // half of TV resolution 640x480
		float StretchRatio = GameboyAspectRatio/areaAspectRatio;
		if (StretchRatio > MaxStretchRatio)
			StretchRatio = MaxStretchRatio;
		yscale = 320.0f*pixelAspect/GameboyAspectRatio*StretchRatio;
	}

	// change zoom
	float zoomHor, zoomVert;
	int fixed;
	if (cartridgeType == CARTRIDGE_GBA)
	{
		zoomHor = EmuSettings.gbaZoomHor;
		zoomVert = EmuSettings.gbaZoomVert;
		fixed = EmuSettings.gbaFixed;
	}
	else
	{
		zoomHor = EmuSettings.gbZoomHor;
		zoomVert = EmuSettings.gbZoomVert;
		fixed = EmuSettings.gbFixed;
	}

	if (fixed) {
		xscale = 320;
		yscale = 240;
	} else {
		xscale *= zoomHor;
		yscale *= zoomVert;
	}

	// Set new aspect
	square[0] = square[9]  = -xscale + EmuSettings.videoXshift;
	square[3] = square[6]  =  xscale + EmuSettings.videoXshift;
	square[1] = square[4]  =  yscale - EmuSettings.videoYshift;
	square[7] = square[10] = -yscale - EmuSettings.videoYshift;
	DCFlushRange (square, 32); // update memory BEFORE the GPU accesses it!

	drawInit ();

	memset(&view, 0, sizeof(Mtx));
	guLookAt(view, &cam.pos, &cam.up, &cam.view);

	GXRModeObj *vmode = videoDriver->getVideoMode();

	// Track the active EFB Viewport bounds
	float vpX, vpY, vpW, vpH;

	if (fixed) {
		int ratio = fixed % 10;
		bool widescreen = fixed / 10;

		float vw = vwidth * ratio;
		if (widescreen) vw /= 4.0 / 3.0;
		float vh = vheight * ratio;

		// 240p adjustment
		if (EmuSettings.videoMode == VIDEOMODE_240P || EmuSettings.videoMode == VIDEOMODE_EURGB_240P) vw *= 2;

		float vx = (vmode->fbWidth - vw) / 2;
		float vy = (vmode->efbHeight - vh) / 2;
		GX_SetViewport(vx, vy, vw, vh, 0, 1);

		// Save custom viewport coordinates
		vpX = vx;
		vpY = vy;
		vpW = vw;
		vpH = vh;
	} else {
		GX_SetViewport(0, 0, vmode->fbWidth, vmode->efbHeight, 0, 1);

		// Save fullscreen viewport coordinates
		vpX = 0;
		vpY = 0;
		vpW = (float)vmode->fbWidth;
		vpH = (float)vmode->efbHeight;
	}

	GXRModeObj *menu_vmode = videoDriver->findVideoMode();

	// 1. Projection bounds (The geometry quad drawn by the emulator)
	// Base Ortho matrix is [-320, 320] width and [-240, 240] height.
	float projW = 2.0f * xscale;
	float projH = 2.0f * yscale;

	// 2. Map the Projection bounds strictly to the active EFB Viewport pixels
	float efbGameWidth  = vpW * (projW / 640.0f);
	float efbGameHeight = vpH * (projH / 480.0f);

	// Calculate the EFB center coordinates, accounting for user X/Y shifting.
	// Base center X is +xshift, Y is -yshift mapped against 640x480
	float efbCenterX = vpX + vpW * ((320.0f + EmuSettings.videoXshift) / 640.0f);
	float efbCenterY = vpY + vpH * ((240.0f + EmuSettings.videoYshift) / 480.0f);

	// 3. Map EFB pixels to Physical TV (VI) pixels
	// The copy stretches the full EFB to the physical VI dimensions
	float efb_to_vi_x = (float)vmode->viWidth / (float)vmode->fbWidth;
	float efb_to_vi_y = (float)vmode->viHeight / (float)vmode->efbHeight;

	float physGameWidth  = efbGameWidth * efb_to_vi_x;
	float physGameHeight = efbGameHeight * efb_to_vi_y;
	float physCenterX    = efbCenterX * efb_to_vi_x;
	float physCenterY    = efbCenterY * efb_to_vi_y;

	// 4. Map Physical TV pixels back to the Menu's logical canvas. These are the canvas units the
	// whole frame buffer spans, which on the Wii at 16:9 is a little less than the canvas width
	const ViewTransform& menuView = videoDriver->getView();
	const float fullWidth  = menuView.targetWidth / menuView.scaleX;
	const float fullHeight = menuView.targetHeight / menuView.scaleY;
	float vi_to_menu_x = fullWidth / (float)menu_vmode->viWidth;
	float vi_to_menu_y = fullHeight / (float)menu_vmode->viHeight;

	float targetWidth   = physGameWidth * vi_to_menu_x;
	float targetHeight  = physGameHeight * vi_to_menu_y;
	float targetCenterX = physCenterX * vi_to_menu_x;
	float targetCenterY = physCenterY * vi_to_menu_y;

	gameScreenPng.width  = vwidth * fscale;
	gameScreenPng.height = vheight * fscale;

	gameScreenPng.scaleX = targetWidth / (float)gameScreenPng.width;
	gameScreenPng.scaleY = targetHeight / (float)gameScreenPng.height;

	// X/Y offsets are calculated dynamically from the 320/240 true center point
	gameScreenPng.xoffset = targetCenterX - (fullWidth / 2.0f);
	gameScreenPng.yoffset = targetCenterY - (fullHeight / 2.0f);

	// The game quad's rect on the canvas, for mapping the pointer to the picture
	frameW = targetWidth;
	frameH = targetHeight;
	frameX = videoDriver->getScreenWidth() * 0.5f + gameScreenPng.xoffset - targetWidth  * 0.5f;
	frameY = videoDriver->getScreenHeight() * 0.5f + gameScreenPng.yoffset - targetHeight * 0.5f;

	updateScaling = 0;
}

bool OgcEmulatorVideo::mapPointerToUnit(float canvasX, float canvasY, bool, float* u, float* v)
{
	if (!u || !v || frameW <= 0.0f || frameH <= 0.0f) // scaling hasn't been computed yet
		return false;

	float fx = (canvasX - frameX) / frameW;
	float fy = (canvasY - frameY) / frameH;
	*u = fx < 0.0f ? 0.0f : (fx > 1.0f ? 1.0f : fx);
	*v = fy < 0.0f ? 0.0f : (fy > 1.0f ? 1.0f : fy);
	return true;
}

// Converts flat, row-major RGBA8 pixels into GX's native 4x4-tiled
// GX_TF_RGB5A3 layout, opaque/RGB555-mode (bit15 set), writing directly into
// a caller-supplied destination (the live GX texture memory).

void OgcEmulatorVideo::tileRGBA8ToGxTexture(const uint8_t *rgba, int width, int height, void *dst)
{
	int padWidth = (width + 3) & ~3;
	int padHeight = (height + 3) & ~3;

	uint16_t *tiled = (uint16_t *) dst;

	for (int y = 0; y < padHeight; y++) {
		int tile_y = y / 4;
		int in_tile_y = y % 4;
		for (int x = 0; x < padWidth; x++) {
			int tile_x = x / 4;
			int in_tile_x = x % 4;
			int idx = (tile_y * (padWidth / 4) + tile_x) * 16 + (in_tile_y * 4 + in_tile_x);

			uint16_t color = 0x8000; // RGB555 mode, opaque
			if (x < width && y < height) {
				const uint8_t *px = rgba + (y * width + x) * 4;
				uint8_t r5 = px[0] >> 3;
				uint8_t g5 = px[1] >> 3;
				uint8_t b5 = px[2] >> 3;
				color |= (r5 << 10) | (g5 << 5) | b5;
			}
			tiled[idx] = color;
		}
	}
}

// GX-specific border compositor. Syncs gameBorder's platform-agnostic RGBA8
// pixels into the live tiled GX texture once (when dirty), then returns the
// tile-aligned destination pointer the console's own frame should be written
// to, centered inside the border.

void* OgcEmulatorVideo::applyBorderToGxTexture(void *textureBase, int gbWidth, int gbHeight) {
	if (!gameBorder.hasBorder()) {
		return textureBase; // Borderless fallback
	}

	int width = gameBorder.getWidth();
	int height = gameBorder.getHeight();

	// One-time GX texture sync if the border just changed
	if (gameBorder.needsSync()) {
		tileRGBA8ToGxTexture(gameBorder.getPixelsRGBA8(), width, height, textureBase);
		DCStoreRange(textureBase, width * height * 2);
		gameBorder.markSynced();
	}

	// Calculate exact center offset for the game viewport
	int offsetX = (width - gbWidth) / 2;
	int offsetY = (height - gbHeight) / 2;

	// Align the offset to 4x4 hardware tiles.
	// If a user loads a bizarrely sized PNG, this bitwise operation forces
	// the start pointer to the nearest tile boundary, preventing swizzle tearing
	offsetX &= ~3;
	offsetY &= ~3;

	// Calculate the hardware offset in bytes.
	// A 4x4 RGB5A3 tile is 32 bytes.
	int tileRowBytes = (width / 4) * 32;
	int offsetBytes = (offsetY / 4) * tileRowBytes + (offsetX / 4) * 32;

	return (uint8_t*)textureBase + offsetBytes;
}

// texturemem lives in the mode-specific mspace, which SwitchMemoryModeMenu()
// destroys - so it must be copied out to a plain malloc()'d buffer
// (survives the switch) before that happens.
void OgcEmulatorVideo::snapshotFrame()
{

#ifdef HW_RVL
#define SNAPSHOT_ALLOC(n) mem2_malloc(n)
#define SNAPSHOT_FREE(p) mem2_free(p)
#else
#define SNAPSHOT_ALLOC(n) malloc(n)
#define SNAPSHOT_FREE(p) free(p)
#endif

	if(screenshotSnapshot)
	{
		SNAPSHOT_FREE(screenshotSnapshot);
		screenshotSnapshot = nullptr;
	}

	if(!texturemem)
		return;

	screenshotSnapshot = (uint8_t *)SNAPSHOT_ALLOC(TEXTUREMEM_SIZE);
	if(screenshotSnapshot)
		memcpy(screenshotSnapshot, texturemem, TEXTUREMEM_SIZE);
}

// Un-swizzles the 4x4-tiled GX_TF_RGB5A3 buffer snapshotFrame() captured
void OgcEmulatorVideo::readFrameRGB24(int width, int height, uint8_t* dst)
{
	if(!screenshotSnapshot)
		return;

	int padded_width = (width + 3) & ~3;

	const uint16_t * tex16 = (const uint16_t *) screenshotSnapshot;

	for(int y = 0; y < height; y++) {
		int tile_y = y / 4;
		int in_tile_y = y % 4;
		for(int x = 0; x < width; x++) {
			int tile_x = x / 4;
			int in_tile_x = x % 4;

			int tex_pixel_idx = (tile_y * (padded_width / 4) + tile_x) * 16 + (in_tile_y * 4 + in_tile_x);
			uint16_t color = tex16[tex_pixel_idx];

			// RGB555 format
			u8 r = (color >> 10) & 0x1F;
			u8 g = (color >> 5) & 0x1F;
			u8 b = color & 0x1F;

			int out_idx = (y * width + x) * 3;
			dst[out_idx]     = (r << 3) | (r >> 2);
			dst[out_idx + 1] = (g << 3) | (g >> 2);
			dst[out_idx + 2] = (b << 3) | (b >> 2);
		}
	}

	SNAPSHOT_FREE(screenshotSnapshot);
	screenshotSnapshot = nullptr;
}

/****************************************************************************
 * MakeTextureVBA
 *
 * High-performance texture swizzling (Linear to 4x4 Tiled)
 * specifically optimized for VBA GX's dynamic widths and border gaps.
 * Uses a pipelined 32-bit integer strategy to strictly enforce 4-byte
 * alignment.
 ***************************************************************************/
/****************************************************************************
 * MakeTextureVBA_Impl (Static Template)
 *
 * Employs compile-time constants to embed memory offsets directly into
 * the PowerPC load instructions. Completely eliminates pointer arithmetic
 * from the inner loop.
 ***************************************************************************/
template <int PITCH>
static inline void MakeTextureVBA_Impl(const void *src, void *dst, s32 width, s32 height, s32 dst_gap_bytes)
{
    u32 src_row_stride = PITCH * 4;
    u32 r_src_row, mask;
    u32 tmpA, tmpB, tmpC, tmpD;

    __asm__ __volatile__ (
        "lis    %[mask], 0x8000\n"             // mask = 0x80000000
        "ori    %[mask], %[mask], 0x8000\n"    // mask = 0x80008000 (Sets MSB for 2x RGB5A3 pixels)

        "srwi   %[width], %[width], 2\n"
        "srwi   %[height], %[height], 2\n"

    "2: mtctr   %[width]\n"
        "mr     %[r_src_row], %[src]\n"

    "1: dcbz    0, %[dst]\n"

        // Load Row 0
        "lwz    %[tmpA], 0(%[src])\n"
        "lwz    %[tmpB], 4(%[src])\n"

        // Load Row 1, Store Row 0
        "lwz    %[tmpC], %c[p1](%[src])\n"
        "or     %[tmpA], %[tmpA], %[mask]\n"
        "stw    %[tmpA], 0(%[dst])\n"

        "lwz    %[tmpD], %c[p1_4](%[src])\n"
        "or     %[tmpB], %[tmpB], %[mask]\n"
        "stw    %[tmpB], 4(%[dst])\n"

        // Load Row 2, Store Row 1
        "lwz    %[tmpA], %c[p2](%[src])\n"
        "or     %[tmpC], %[tmpC], %[mask]\n"
        "stw    %[tmpC], 8(%[dst])\n"

        "lwz    %[tmpB], %c[p2_4](%[src])\n"
        "or     %[tmpD], %[tmpD], %[mask]\n"
        "stw    %[tmpD], 12(%[dst])\n"

        // Load Row 3, Store Row 2
        "lwz    %[tmpC], %c[p3](%[src])\n"
        "or     %[tmpA], %[tmpA], %[mask]\n"
        "stw    %[tmpA], 16(%[dst])\n"

        "lwz    %[tmpD], %c[p3_4](%[src])\n"
        "or     %[tmpB], %[tmpB], %[mask]\n"
        "stw    %[tmpB], 20(%[dst])\n"

        // Store Row 3
        "or     %[tmpC], %[tmpC], %[mask]\n"
        "stw    %[tmpC], 24(%[dst])\n"

        "or     %[tmpD], %[tmpD], %[mask]\n"
        "stw    %[tmpD], 28(%[dst])\n"

        // Advance inner loop (X)
        "addi   %[src], %[src], 8\n"
        "addi   %[dst], %[dst], 32\n"
        "bdnz   1b\n"

        // Advance outer loop (Y)
        "add    %[src], %[r_src_row], %[src_row_stride]\n"
        "add    %[dst], %[dst], %[dst_gap_bytes]\n"

        "subic. %[height], %[height], 1\n"
        "bne    2b\n"

        : [r_src_row] "=&b" (r_src_row),
          [mask] "=&r" (mask),
          [tmpA] "=&r" (tmpA),
          [tmpB] "=&r" (tmpB),
          [tmpC] "=&r" (tmpC),
          [tmpD] "=&r" (tmpD),
          [src] "+b" (src),
          [dst] "+b" (dst),
          [width] "+r" (width),
          [height] "+r" (height)
        : [p1] "n" (PITCH),
          [p1_4] "n" (PITCH + 4),
          [p2] "n" (PITCH * 2),
          [p2_4] "n" (PITCH * 2 + 4),
          [p3] "n" (PITCH * 3),
          [p3_4] "n" (PITCH * 3 + 4),
          [src_row_stride] "r" (src_row_stride),
          [dst_gap_bytes] "r" (dst_gap_bytes)
        : "memory", "cc"
    );
}

// Fallback for custom/bizarre resolutions (Uses dynamic row_ptr)
static void MakeTextureVBA_Dynamic(const void *src, void *dst, s32 width, s32 height, s32 pitch, s32 dst_gap_bytes)
{
    u32 src_row_stride = pitch * 4;
    u32 r_src_row, row_ptr, mask;
    u32 tmpA, tmpB, tmpC, tmpD;

    __asm__ __volatile__ (
        "lis    %[mask], 0x8000\n"
        "ori    %[mask], %[mask], 0x8000\n"

        "srwi   %[width], %[width], 2\n"       // num_tiles_x = width / 4
        "srwi   %[height], %[height], 2\n"     // num_tiles_y = height / 4

    "2: mtctr   %[width]\n"                    // Set inner loop counter (X)
        "mr     %[r_src_row], %[src]\n"        // Save the start of the current source 4-row block

    "1: dcbz    0, %[dst]\n"                   // ZERO L1 CACHE: Dest is perfectly 32-byte aligned
        "mr     %[row_ptr], %[src]\n"

        // Load Row 0
        "lwz    %[tmpA], 0(%[row_ptr])\n"
        "lwz    %[tmpB], 4(%[row_ptr])\n"
        "add    %[row_ptr], %[row_ptr], %[pitch]\n"

        // Load Row 1, Store Row 0
        // Interleaving hides the 3-cycle load latency
        "lwz    %[tmpC], 0(%[row_ptr])\n"
        "or     %[tmpA], %[tmpA], %[mask]\n"
        "stw    %[tmpA], 0(%[dst])\n"

        "lwz    %[tmpD], 4(%[row_ptr])\n"
        "or     %[tmpB], %[tmpB], %[mask]\n"
        "stw    %[tmpB], 4(%[dst])\n"
        "add    %[row_ptr], %[row_ptr], %[pitch]\n"

        // Load Row 2, Store Row 1
        "lwz    %[tmpA], 0(%[row_ptr])\n"      // Recycle tmpA and tmpB
        "or     %[tmpC], %[tmpC], %[mask]\n"
        "stw    %[tmpC], 8(%[dst])\n"

        "lwz    %[tmpB], 4(%[row_ptr])\n"
        "or     %[tmpD], %[tmpD], %[mask]\n"
        "stw    %[tmpD], 12(%[dst])\n"
        "add    %[row_ptr], %[row_ptr], %[pitch]\n"

        // Load Row 3, Store Row 2
        "lwz    %[tmpC], 0(%[row_ptr])\n"
        "or     %[tmpA], %[tmpA], %[mask]\n"
        "stw    %[tmpA], 16(%[dst])\n"

        "lwz    %[tmpD], 4(%[row_ptr])\n"
        "or     %[tmpB], %[tmpB], %[mask]\n"
        "stw    %[tmpB], 20(%[dst])\n"

        // Store Row 3
        "or     %[tmpC], %[tmpC], %[mask]\n"
        "stw    %[tmpC], 24(%[dst])\n"

        "or     %[tmpD], %[tmpD], %[mask]\n"
        "stw    %[tmpD], 28(%[dst])\n"

        // Advance pointers for the next tile in the row
        "addi   %[src], %[src], 8\n"           // Advance src X by 4 pixels (8 bytes)
        "addi   %[dst], %[dst], 32\n"          // Advance dst by 1 full tile (32 bytes)
        "bdnz   1b\n"                          // Decrement CTR, loop inner if > 0

        // Advance pointers to the next row of tiles
        "add    %[src], %[r_src_row], %[src_row_stride]\n" // Jump down 4 source rows
        "add    %[dst], %[dst], %[dst_gap_bytes]\n"        // Skip right/left borders in dest

        "subic. %[height], %[height], 1\n"     // Decrement height counter (Y)
        "bne    2b\n"                          // Loop outer if > 0

        : [r_src_row] "=&b" (r_src_row),
          [row_ptr] "=&b" (row_ptr),
          [mask] "=&r" (mask),
          [tmpA] "=&r" (tmpA),
          [tmpB] "=&r" (tmpB),
          [tmpC] "=&r" (tmpC),
          [tmpD] "=&r" (tmpD),
          [src] "+b" (src),
          [dst] "+b" (dst),
          [width] "+r" (width),
          [height] "+r" (height)
        : [pitch] "r" (pitch),
          [src_row_stride] "r" (src_row_stride),
          [dst_gap_bytes] "r" (dst_gap_bytes)
        : "memory", "cc"
    );
}

/****************************************************************************
 * writeFrameToTextureMemory
 ****************************************************************************/
void OgcEmulatorVideo::writeFrameToTextureMemory(u8* srcBuffer, void* textureBase, int width, int height)
{
	long long int* dst_ptr = (long long int*)applyBorderToGxTexture(textureBase, width, height);

	int targetWidth  = gameBorder.hasBorder() ? gameBorder.getWidth()  : width;
	int targetHeight = gameBorder.hasBorder() ? gameBorder.getHeight() : height;

	int gbPitch = width * 2 + 4;
	int dst_gap_bytes = ((targetWidth - width) / 4) * 32;

	// Route to the statically optimized ASM based on console resolution width
	switch (width) {
		case 160: // GB / GBC (Pitch = 324)
			MakeTextureVBA_Impl<324>(srcBuffer, dst_ptr, width, height, dst_gap_bytes);
			break;
		case 240: // GBA (Pitch = 484)
			MakeTextureVBA_Impl<484>(srcBuffer, dst_ptr, width, height, dst_gap_bytes);
			break;
		case 256: // SGB (Pitch = 516)
			MakeTextureVBA_Impl<516>(srcBuffer, dst_ptr, width, height, dst_gap_bytes);
			break;
		default:  // Fallback for custom borders/resolutions
			MakeTextureVBA_Dynamic(srcBuffer, dst_ptr, width, height, gbPitch, dst_gap_bytes);
			break;
	}

	// High-efficiency targeted data cache flushing
	if (targetWidth > width && !updateScaling) {
		// Normal Frame: Flush ONLY the game screen cache lines
		u8* flush_ptr = (u8*)dst_ptr;
		u32 row_bytes = width * 8; // bytes per tile row for game screen
		u32 stride_bytes = targetWidth * 8; // full texture pitch stride bytes
		int tile_rows = height / 4;
		for (int i = 0; i < tile_rows; i++) {
			DCStoreRange(flush_ptr, row_bytes);
			flush_ptr += stride_bytes;
		}
	} else {
		// Flush everything if borderless, OR if the border was just copied this frame
		DCStoreRange(textureBase, targetWidth * targetHeight * 2);
	}
}

void OgcEmulatorVideo::init(VideoDriver* driver)
{
	videoDriver = static_cast<OgcVideoDriver*>(driver);
}

void OgcEmulatorVideo::renderInit(int width, int height)
{
	// Setup for first call to scaler
	vwidth = width;
	vheight = height;
}

/****************************************************************************
 * presentFrame
 *
 * Pass in the console's width/height to update as a tiled RGB555 texture
 * (2 bytes per pixel). Reads directly from the emulator core's shared
 * display buffer ('pix'), matching what GX_Render used to receive as its
 * explicit buffer argument.
 ****************************************************************************/
void OgcEmulatorVideo::presentFrame(int consoleWidth, int consoleHeight)
{
	u8* buffer = pix;

	// Advance pointer by 484 bytes (240 pixels * 2 bpp + 4 byte pitch pad)
	// to skip the uninitialized top row without runtime multiplication stalls
	if (cartridgeType == CARTRIDGE_GBA) {
		buffer += 484;
	}

	bool useBorder = gameBorder.hasBorder() && (fscale == 1);
	int targetWidth  = useBorder ? gameBorder.getWidth()  : consoleWidth;
	int targetHeight = useBorder ? gameBorder.getHeight() : consoleHeight;

	if (vwidth != targetWidth || vheight != targetHeight) {
		vwidth = targetWidth;
		vheight = targetHeight;
		updateScaling = 1;
	}

	// Wait for the VI to finish displaying the previously submitted frame,
	// and for the GPU to finish rendering it, before touching texture memory.
	videoDriver->waitForBufferReady();

	if (updateScaling) {
		recalculateScaling();

		GX_InitTexObj(&texobj, texturemem, vwidth * fscale, vheight * fscale, GX_TF_RGB5A3, GX_CLAMP, GX_CLAMP, GX_FALSE);

		if (!EmuSettings.videoBilinearFilter)
			GX_InitTexObjFilterMode(&texobj,GX_NEAR,GX_NEAR);
		else
			GX_InitTexObjFilterMode(&texobj,GX_LINEAR,GX_LINEAR);

		GX_LoadTexObj(&texobj, GX_TEXMAP0);

		if(EmuSettings.videoUpscalingFilter == UPSCALE_SCANLINES)
			initScanlineTexture();

		if(EmuSettings.displayFrameRate)
			initFPSFontTexture();

		#ifdef HW_RVL
		GX_InitTexObj(&cursorObj, pointer[0]->getTexture(), pointer[0]->getWidth(), pointer[0]->getHeight(), GX_TF_RGBA8,GX_CLAMP, GX_CLAMP,GX_FALSE);
		#endif
	}

	if (fscale > 1) {
		// Calculate the VBA-M core pitch ((width * 2) + 4)
		int gbPitch = (consoleWidth * 2) + 4;

		FilterMethod(buffer, gbPitch, texturemem, consoleWidth * fscale * 2, consoleWidth, consoleHeight);

		// Pad flush size cleanly to 32-byte cache line boundaries
		u32 padded_width = (consoleWidth * fscale + 3) & ~3;
		u32 padded_height = (consoleHeight * fscale + 3) & ~3;
		DCStoreRange(texturemem, padded_width * padded_height * 2);
	}
	else {
		writeFrameToTextureMemory(buffer, texturemem, consoleWidth, consoleHeight);
	}

	GX_InvalidateTexAll();

	drawSquare(); // render textured quad

	if(EmuSettings.displayFrameRate) {
		static u32 lastFpsTime = 0;
		static char fpsStr[16] = "FPS: 60.0";

		u32 currentTime = ticks_to_millisecs(gettime());

		// Only calculate and format the string once per second
		if (currentTime - lastFpsTime >= 1000) {
			if(EmuSettings.displayFrameRate == FRAMERATE_CORE)
				sprintf(fpsStr, "FPS: %.1f", systemGetCoreFPS());
			else
				sprintf(fpsStr, "FPS: %.1f", systemGetRenderFPS());

			lastFpsTime = currentTime;
		}
		drawFps(fpsStr, 160.0f, -180.0f);
	}

	#ifdef HW_RVL
	drawCursor(); // render cursor
	#endif

	videoDriver->presentBuffer();
}
