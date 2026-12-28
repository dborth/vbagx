/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2026
 *
 * NxEmulatorVideo.cpp
 ***************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <algorithm>

#include "NxEmulatorVideo.h"
#include "NxVideoDriver.h"
#include "NxUpscaleFilters.h"
#include "../Time.h"
#include "../../vbagx.h"
#include "../../vbasupport.h"
#include "../../gameborder.h"
#include "../../video.h"
#include "../../menu/menu.h"
#include "../../vba/gba/Globals.h"

#include "fps_font_png.h"

namespace
{
	// Darkness of the scanline gaps (0..1) when Scanline Overlay is on
	const float SCANLINE_STRENGTH = 0.5f;

	// Units of the Screen Position (videoXshift/videoYshift) setting: one unit is
	// 1/640 of the screen width, 1/480 of the screen height. Same on every
	// platform, so a saved shift looks the same everywhere.
	const float SHIFT_UNITS_X = 640.0f;
	const float SHIFT_UNITS_Y = 480.0f;

	// Fixed Pixel Ratio: "Nx" is N output pixels per console pixel on a
	// 480-line screen (what GC/Wii give), scaled up by whole pixels for taller targets
	const float FIXED_REFERENCE_LINES = 480.0f;

	// Overlay art (FPS font, pointer) is authored for a 1080-line target and drawn
	// at its native size there, scaled uniformly by targetHeight / 1080 elsewhere
	const float HD_ASSET_LINES = 1080.0f;

	// FPS readout anchor, as a fraction of the target, and its glyph advance in HD art pixels
	const float FPS_ANCHOR_X = 0.75f;
	const float FPS_ANCHOR_Y = 0.875f;
	const float FPS_ADVANCE_HD = 42.0f;

	// FPS atlas layout: 16 equal-width cells across (0-9, '.', 'F', 'P', 'S', ':', blank)
	const int fpsGlyphCells = 16;

	// Screen tilt (Yoshi's Universal Gravitation): the game quad turns with the
	// controller and is shrunk so its corners stay on screen - same factor as GC/Wii
	const float TILT_SCREEN_SCALE = 0.8f;

	// What FillFrame() needs to turn the core's RGB555 framebuffer into RGBA
	struct FrameFill
	{
		const uint8_t * src;          // the console frame, as the core left it (pitch gbWidth * 2 + 4)
		int gbWidth, gbHeight;        // the console frame
		int width, height;            // the texture: bigger than the frame when a border is drawn
		int offsetX, offsetY;         // where the console frame sits in the texture
		const uint8_t * border;       // RGBA8, width x height, or nullptr
	};

	// Writes the texture's pixels, tightly packed: the border (if any), with the console frame on top
	void FillFrame(uint8_t * dst, void * context)
	{
		const FrameFill & f = *static_cast<FrameFill *>(context);

		if(f.border)
			memcpy(dst, f.border, (size_t)f.width * f.height * 4);
		else if(f.width != f.gbWidth || f.height != f.gbHeight)
			memset(dst, 0, (size_t)f.width * f.height * 4);

		// VBA-M core pitch: 2 bytes/pixel plus a 4-byte pad
		const int gbPitch = f.gbWidth * 2 + 4;

		for(int y = 0; y < f.gbHeight; y++)
		{
			const uint16_t * srcRow = reinterpret_cast<const uint16_t *>(f.src + (size_t)y * gbPitch);
			uint8_t * dstRow = dst + ((size_t)(f.offsetY + y) * f.width + f.offsetX) * 4;

			for(int x = 0; x < f.gbWidth; x++)
			{
				const uint16_t px = srcRow[x];

				// RGB555 (bit 15 unused/opaque marker)
				const uint8_t r5 = (px >> 10) & 0x1F;
				const uint8_t g5 = (px >> 5) & 0x1F;
				const uint8_t b5 = px & 0x1F;

				uint8_t * out = dstRow + x * 4;
				out[0] = (r5 << 3) | (r5 >> 2);
				out[1] = (g5 << 3) | (g5 >> 2);
				out[2] = (b5 << 3) | (b5 >> 2);
				out[3] = 0xFF;
			}
		}
	}

	// Corners of a pixel rect turned `degrees` clockwise about its own centre and scaled by
	// `shrink`, in target pixels, clockwise from the top left. Rotating in physical pixels keeps
	// the turn rigid; mapping it to canvas pixels afterwards keeps it right on screen.
	void TiltedCorners(const float x, const float y, const float w, const float h, const float degrees, const float shrink, float corners[8])
	{
		const float cx = x + w * 0.5f;
		const float cy = y + h * 0.5f;
		const float hw = w * shrink * 0.5f;
		const float hh = h * shrink * 0.5f;
		const float rad = degrees * ((float)M_PI / 180.0f);
		const float c = cosf(rad);
		const float s = sinf(rad);

		static const float lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
		static const float ly[4] = { -1.0f, -1.0f, 1.0f, 1.0f }; // TL TR BR BL, pixel space is y-down

		for(int i = 0; i < 4; i++)
		{
			const float dx = lx[i] * hw;
			const float dy = ly[i] * hh;
			corners[i * 2 + 0] = cx + dx * c - dy * s;
			corners[i * 2 + 1] = cy + dx * s + dy * c;
		}
	}
}

NxEmulatorVideo::NxEmulatorVideo()
	: videoDriver(nullptr), texture(nullptr)
	, vwidth(0), vheight(0), oldvwidth(0), oldvheight(0)
	, checkVideo(1)
	, lastFrameWidth(0), lastFrameHeight(0)
	, placement{ 0, 0, 0, 0 }
	, quadX(0), quadY(0), quadWidth(0), quadHeight(0)
	, fpsFont(nullptr), lastFpsTime(0)
	, screenshotSnapshot(nullptr), screenshotWidth(0), screenshotHeight(0)
{
	fpsStr[0] = '\0';
}

NxEmulatorVideo::~NxEmulatorVideo()
{
	destroyTexture();
	delete fpsFont;
	fpsFont = nullptr;
	free(screenshotSnapshot);
	screenshotSnapshot = nullptr;
}

void NxEmulatorVideo::init(VideoDriver* driver)
{
	videoDriver = static_cast<NxVideoDriver*>(driver);
}

/****************************************************************************
 * resetVideo
 *
 * Computes where the game quad goes on the screen, in the render target's
 * own physical pixels, from the current vwidth/vheight and EmuSettings'
 * aspect ratio / zoom / fixed-scale / shift options.
 *
 * The target is square-pixel (always 1920x1080: the system scales that to
 * the panel in handheld mode), so its aspect ratio is simply width/height.
 *
 * The console picture is stretched up to maxStretchRatio (1.0 maintain,
 * 1.3 partial, 1.6 stretch to fit) towards the target's aspect ratio, then
 * letterboxed/pillarboxed if that falls short.
 *
 * quadX/Y/Width/Height (and gameScreenPng) are the same placement expressed
 * in UI-canvas pixels. They only exist for the menu's game screenshot,
 * which lives in canvas space.
 ***************************************************************************/
void NxEmulatorVideo::resetVideo()
{
	if(vwidth <= 0 || vheight <= 0)
		return;

	const float maxStretchRatio =
		(EmuSettings.videoAspectRatioCorrection == SCALING_PARTIAL_STRETCH) ? 1.3f :
		(EmuSettings.videoAspectRatioCorrection == SCALING_STRETCH_TO_FIT)  ? 1.6f : 1.0f;

	const float consoleAspectRatio = (float)vwidth / (float)vheight;

	float zoomHor, zoomVert;
	int fixed;
	if(cartridgeType == CARTRIDGE_GBA)
	{
		zoomHor  = EmuSettings.gbaZoomHor;
		zoomVert = EmuSettings.gbaZoomVert;
		fixed    = EmuSettings.gbaFixed;
	}
	else
	{
		zoomHor  = EmuSettings.gbZoomHor;
		zoomVert = EmuSettings.gbZoomVert;
		fixed    = EmuSettings.gbFixed;
	}

	const float targetW = (float)videoDriver->getTargetWidth();
	const float targetH = (float)videoDriver->getTargetHeight();
	placedHeight = videoDriver->getTargetHeight();

	float w, h;
	if(fixed)
	{
		// Whole output pixels per console pixel, square. The "16:9 correction"
		// bit of 'fixed' is an anamorphic-output workaround and never applies here.
		const int ratio = fixed % 10;
		const float pixelScale = std::max(1.0f, floorf(ratio * targetH / FIXED_REFERENCE_LINES + 0.001f));
		w = (float)vwidth * pixelScale;
		h = (float)vheight * pixelScale;
	}
	else
	{
		const float targetAspectRatio = targetW / targetH;

		float fillW, fillH; // fraction of the target
		if(targetAspectRatio > consoleAspectRatio)
		{
			fillH = 1.0f;
			const float stretchRatio = std::min(targetAspectRatio / consoleAspectRatio, maxStretchRatio);
			fillW = consoleAspectRatio * stretchRatio / targetAspectRatio;
		}
		else
		{
			fillW = 1.0f;
			const float stretchRatio = std::min(consoleAspectRatio / targetAspectRatio, maxStretchRatio);
			fillH = targetAspectRatio * stretchRatio / consoleAspectRatio;
		}

		w = targetW * fillW * zoomHor;
		h = targetH * fillH * zoomVert;
	}

	float x = (targetW - w) * 0.5f + EmuSettings.videoXshift * (targetW / SHIFT_UNITS_X);
	float y = (targetH - h) * 0.5f + EmuSettings.videoYshift * (targetH / SHIFT_UNITS_Y);

	if(fixed)
	{
		// Pixel-exact only if the quad also starts on a pixel boundary
		x = floorf(x + 0.5f);
		y = floorf(y + 0.5f);
	}

	placement.x = x;
	placement.y = y;
	placement.w = w;
	placement.h = h;

	const ViewTransform& view = videoDriver->getTargetView();
	quadX = (placement.x - view.x) / view.scaleX;
	quadY = (placement.y - view.y) / view.scaleY;
	quadWidth = placement.w / view.scaleX;
	quadHeight = placement.h / view.scaleY;

	// Record where/how big the quad is so we can composite gameScreenPng
	// back at the exact spot and size it was actually drawn at.
	gameScreenPng.width = vwidth;
	gameScreenPng.height = vheight;
	gameScreenPng.scaleX = quadWidth  / (float)vwidth;
	gameScreenPng.scaleY = quadHeight / (float)vheight;
	gameScreenPng.xoffset = (quadX + quadWidth  * 0.5f) - (videoDriver->getScreenWidth()  * 0.5f);
	gameScreenPng.yoffset = (quadY + quadHeight * 0.5f) - (videoDriver->getScreenHeight() * 0.5f);
}

/****************************************************************************
 * mapPointerToUnit
 *
 * The pointer is reported in UI-canvas coordinates. The canvas's place on the
 * screen gives a screen position, which is mapped through the game's
 * placement on it.
 ***************************************************************************/
bool NxEmulatorVideo::mapPointerToUnit(float canvasX, float canvasY, bool, float* u, float* v)
{
	if(!u || !v)
		return false;
	if(placement.w <= 0.0f || placement.h <= 0.0f) // resetVideo() hasn't run yet
		return false;

	const ViewTransform& view = videoDriver->getTargetView();
	const float px = view.x + canvasX * view.scaleX;
	const float py = view.y + canvasY * view.scaleY;

	const float fx = (px - placement.x) / placement.w;
	const float fy = (py - placement.y) / placement.h;
	*u = fx < 0.0f ? 0.0f : (fx > 1.0f ? 1.0f : fx);
	*v = fy < 0.0f ? 0.0f : (fy > 1.0f ? 1.0f : fy);
	return true;
}

/****************************************************************************
 * rebuildTexture / destroyTexture
 *
 * The game texture is recreated only when the emulator's rendered
 * width/height actually changes (see presentFrame), not every frame.
 ***************************************************************************/
void NxEmulatorVideo::destroyTexture()
{
	if(!texture)
		return;

	// Handed back through the renderer: it is held until the frame that may still draw it has retired
	videoDriver->retireTexture(texture);
	texture = nullptr;
}

void NxEmulatorVideo::rebuildTexture(int width, int height)
{
	destroyTexture();
	if(width <= 0 || height <= 0)
		return;

	texture = videoDriver->createTexture(width, height, false);
}

/****************************************************************************
 * drawGame
 *
 * Records the uploaded frame, through the selected filters, into the screen
 ***************************************************************************/
void NxEmulatorVideo::drawGame()
{
	const bool sharp = EmuSettings.videoUpscalingFilter == UPSCALE_SHARP_BILINEAR;
	const float scanlines = EmuSettings.videoScanlines ? SCANLINE_STRENGTH : 0.0f;
	bool linear = EmuSettings.videoBilinearFilter || sharp;
	const NxTexture* source = texture;

	videoDriver->useTargetResolution();

	// The ScaleFX passes draw offscreen, so they go first. They are skipped while the screen tilts
	if(EmuSettings.videoUpscalingFilter != UPSCALE_SCALEFX || TiltScreen)
		scalefx.release();
	else if(scalefx.run(videoDriver, texture))
	{
		source = scalefx.output();
		linear = true; // the 3x result is resampled to the quad
	}

	// The picture may not fill the screen (aspect correction, zoom): the rest is black
	const float canvasWidth = (float)videoDriver->getScreenWidth();
	const float canvasHeight = (float)videoDriver->getScreenHeight();
	const float screen[8] = { 0, 0, canvasWidth, 0, canvasWidth, canvasHeight, 0, canvasHeight };
	videoDriver->drawQuad(NxVideoDriver::Pipeline::Color, nullptr, screen, PixelColor{ 0, 0, 0, 255 });

	if(TiltScreen)
	{
		// Turned in physical pixels, then mapped to the canvas. Drawn plain: the output filters are skipped
		float corners[8];
		TiltedCorners(placement.x, placement.y, placement.w, placement.h, TiltAngle, TILT_SCREEN_SCALE, corners);
		const ViewTransform& view = videoDriver->getTargetView();
		for(int i = 0; i < 4; i++)
		{
			corners[i * 2 + 0] = (corners[i * 2 + 0] - view.x) / view.scaleX;
			corners[i * 2 + 1] = (corners[i * 2 + 1] - view.y) / view.scaleY;
		}
		videoDriver->drawQuad(NxVideoDriver::Pipeline::Texture, texture, corners, PixelColor{ 255, 255, 255, 255 }, nullptr, EmuSettings.videoBilinearFilter);
		return;
	}

	const float quad[8] = { quadX, quadY, quadX + quadWidth, quadY, quadX + quadWidth, quadY + quadHeight, quadX, quadY + quadHeight };
	if(sharp || scanlines > 0.0f)
		videoDriver->drawFiltered(source, quad, linear, placement.w, placement.h, sharp, scanlines, (float)texture->height);
	else
		videoDriver->drawQuad(NxVideoDriver::Pipeline::Texture, source, quad, PixelColor{ 255, 255, 255, 255 }, nullptr, linear);
}

/****************************************************************************
 * drawFpsOverlay
 ***************************************************************************/
void NxEmulatorVideo::drawFpsOverlay()
{
	if(!EmuSettings.displayFrameRate || !fpsFont)
		return;

	const NxTexture* fontTex = static_cast<const NxTexture*>(fpsFont->getTexture());
	if(!fontTex)
		return;

	const uint32_t nowMs = (uint32_t)(SystemTime::diffMillisecs(0, SystemTime::now()));
	if(fpsStr[0] == '\0' || nowMs - lastFpsTime >= 1000)
	{
		const float fps = (EmuSettings.displayFrameRate == FRAMERATE_CORE) ? systemGetCoreFPS() : systemGetRenderFPS();
		snprintf(fpsStr, sizeof(fpsStr), "FPS: %.1f", fps);
		lastFpsTime = nowMs;
	}

	const float targetW = (float)videoDriver->getTargetWidth();
	const float targetH = (float)videoDriver->getTargetHeight();
	const ViewTransform& view = videoDriver->getTargetView();
	const float s = targetH / HD_ASSET_LINES; // uniform: art keeps its shape on any target

	// Native size of a glyph cell, in physical pixels
	const float glyphW = ((float)fontTex->width / (float)fpsGlyphCells) * s;
	const float glyphH = (float)fontTex->height * s;

	float penX = targetW * FPS_ANCHOR_X;
	const float penY = targetH * FPS_ANCHOR_Y;

	for(int i = 0; fpsStr[i] != '\0'; i++)
	{
		const char c = fpsStr[i];
		int texIdx = 15; // default: blank cell
		if(c >= '0' && c <= '9') texIdx = c - '0';
		else if(c == '.') texIdx = 10;
		else if(c == 'F') texIdx = 11;
		else if(c == 'P') texIdx = 12;
		else if(c == 'S') texIdx = 13;
		else if(c == ':') texIdx = 14;

		// Cells are equal-width across the atlas
		const float u0 = (float)texIdx / (float)fpsGlyphCells;
		const float u1 = (float)(texIdx + 1) / (float)fpsGlyphCells;
		const float uvs[8] = { u0, 0.0f, u1, 0.0f, u1, 1.0f, u0, 1.0f };

		const float x0 = (penX - view.x) / view.scaleX;
		const float y0 = (penY - view.y) / view.scaleY;
		const float x1 = ((penX + glyphW) - view.x) / view.scaleX;
		const float y1 = ((penY + glyphH) - view.y) / view.scaleY;
		const float corners[8] = { x0, y0, x1, y0, x1, y1, x0, y1 };

		// Point sampled for crisp pixel text, unless shrunk (handheld), which would drop pixels
		videoDriver->drawQuad(NxVideoDriver::Pipeline::Texture, fontTex, corners, PixelColor{ 255, 255, 255, 255 }, uvs, s < 1.0f);

		penX += FPS_ADVANCE_HD * s;
	}
}

/****************************************************************************
 * drawCursorOverlay
 ***************************************************************************/
void NxEmulatorVideo::drawCursorOverlay()
{
	if(!CursorVisible || !CursorValid)
		return;

	GuiImageData* cursorImg = pointer[0];
	if(!cursorImg)
		return;

	const NxTexture* cursorTex = static_cast<const NxTexture*>(cursorImg->getTexture());
	if(!cursorTex)
		return;

	// The position comes from the input driver in UI-canvas coordinates; the size is the
	// HD art's own, in physical pixels
	const float targetH = (float)videoDriver->getTargetHeight();
	const ViewTransform& view = videoDriver->getTargetView();
	const float s = targetH / HD_ASSET_LINES;
	const float halfW = (float)cursorTex->width * s * 0.5f / view.scaleX;
	const float halfH = (float)cursorTex->height * s * 0.5f / view.scaleY;

	// The art is cropped to the hand: its centre is right of and below the point
	const float cx = (float)CursorX + halfW * 0.4f;
	const float cy = (float)CursorY + halfH * (5.0f / 7.0f);
	const float corners[8] = { cx - halfW, cy - halfH, cx + halfW, cy - halfH, cx + halfW, cy + halfH, cx - halfW, cy + halfH };
	videoDriver->drawQuad(NxVideoDriver::Pipeline::Texture, cursorTex, corners, PixelColor{ 255, 255, 255, 255 });
}

/****************************************************************************
 * presentFrame
 *
 * width/height are the raw console frame dimensions for *this* call
 * When gameBorder holds a border, the target is sized to the border instead
 ***************************************************************************/
void NxEmulatorVideo::presentFrame(int width, int height)
{
	lastFrameWidth = width;
	lastFrameHeight = height;

	const bool useBorder = gameBorder.hasBorder();
	vwidth  = useBorder ? gameBorder.getWidth()  : width;
	vheight = useBorder ? gameBorder.getHeight() : height;

	if(checkVideo || vwidth != oldvwidth || vheight != oldvheight || placedHeight != videoDriver->getTargetHeight())
	{
		resetVideo(); // recompute quad placement for the (possibly new) target size
		rebuildTexture(vwidth, vheight);

		oldvwidth = vwidth;
		oldvheight = vheight;
		checkVideo = 0;
	}

	if(videoDriver->isForeground() && texture && width > 0 && height > 0)
	{
		const uint8_t* buffer = pix;
		if(cartridgeType == CARTRIDGE_GBA)
			buffer += 484; // skip the uninitialized top row

		FrameFill fill = { buffer, width, height, vwidth, vheight, 0, 0, nullptr };
		if(useBorder)
		{
			fill.border = gameBorder.getPixelsRGBA8();
			fill.offsetX = (gameBorder.getWidth()  - width)  / 2;
			fill.offsetY = (gameBorder.getHeight() - height) / 2;
			gameBorder.markSynced();
		}

		videoDriver->uploadTextureFilled(texture, vwidth, vheight, FillFrame, &fill);

		drawGame();
		drawFpsOverlay();
		drawCursorOverlay();
	}

	videoDriver->endFrame();
}

/****************************************************************************
 * snapshotFrame / readFrameRGB24
 *
 * There is no CPU copy of the texture to read back, so the snapshot is
 * built from the core's framebuffer, as the upload is.
 ***************************************************************************/
void NxEmulatorVideo::snapshotFrame()
{
	free(screenshotSnapshot);
	screenshotSnapshot = nullptr;

	if(!texture || vwidth <= 0 || vheight <= 0)
		return;

	screenshotSnapshot = static_cast<uint8_t*>(malloc((size_t)vwidth * vheight * 4));
	if(!screenshotSnapshot)
		return;

	// The console frame is the one most recently presented; the texture is bigger when a border is drawn
	const int width = lastFrameWidth;
	const int height = lastFrameHeight;
	const bool useBorder = gameBorder.hasBorder();

	const uint8_t* buffer = pix;
	if(cartridgeType == CARTRIDGE_GBA)
		buffer += 484;

	FrameFill fill = { buffer, width, height, vwidth, vheight, 0, 0, nullptr };
	if(useBorder)
	{
		fill.border = gameBorder.getPixelsRGBA8();
		fill.offsetX = (gameBorder.getWidth()  - width)  / 2;
		fill.offsetY = (gameBorder.getHeight() - height) / 2;
	}

	FillFrame(screenshotSnapshot, &fill);
	screenshotWidth = vwidth;
	screenshotHeight = vheight;
}

void NxEmulatorVideo::readFrameRGB24(int width, int height, uint8_t* dst)
{
	if(!screenshotSnapshot || !dst)
		return;

	// width/height come from gameScreenPng
	if(width != screenshotWidth || height != screenshotHeight)
	{
		free(screenshotSnapshot);
		screenshotSnapshot = nullptr;
		return;
	}

	for(int y = 0; y < height; y++)
	{
		const uint8_t* srcRow = screenshotSnapshot + (size_t)y * width * 4;
		uint8_t* dstRow = dst + (size_t)y * width * 3;

		for(int x = 0; x < width; x++)
		{
			dstRow[x * 3 + 0] = srcRow[x * 4 + 0];
			dstRow[x * 3 + 1] = srcRow[x * 4 + 1];
			dstRow[x * 3 + 2] = srcRow[x * 4 + 2];
		}
	}

	free(screenshotSnapshot);
	screenshotSnapshot = nullptr;
}

/****************************************************************************
 * renderInit
 *
 * Sets the initial (possibly border-inclusive) target dimensions, ahead of
 * the first presentFrame() call, and forces the next presentFrame() to
 * rebuild the texture and re-run resetVideo() regardless of whether the
 * size happens to match whatever was already there.
 ***************************************************************************/
void NxEmulatorVideo::renderInit(int width, int height)
{
	vwidth = width;
	vheight = height;
	checkVideo = 1;
}

/****************************************************************************
 * initFPSFontData
 *
 * Called once at startup (before any memory-mode switching happens).
 ***************************************************************************/
void NxEmulatorVideo::initFPSFontData()
{
	if(!fpsFont)
		fpsFont = new GuiImageData(fps_font_png);
}
