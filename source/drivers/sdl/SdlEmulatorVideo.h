/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2026
 *
 * SdlEmulatorVideo.h
 *
 * EmulatorVideoDriver implementation for Linux: uploads the console's
 * RGB555 framebuffer into a SDL_GPU texture and draws it as one quad.
 ***************************************************************************/
#pragma once
#include <stdint.h>
#include "../EmulatorVideoDriver.h"
#include "SdlScaleFX.h"

class SdlVideoDriver;
class GuiImageData;
struct SdlTexture;

//! Draws the emulated frame through SdlVideoDriver's quad pipeline, point or bilinear sampled by
//! the videoBilinearFilter setting, with ScaleFX or sharp bilinear upscaling and scanlines on top.
//! Also owns the FPS overlay and the pointer cursor, drawn as extra quads over the game.
//!\ingroup grp_sdl
class SdlEmulatorVideo : public EmulatorVideoDriver
{
	public:
		SdlEmulatorVideo();
		~SdlEmulatorVideo() override;

		void init(VideoDriver* videoDriver) override;
		void resetVideo() override;
		void presentFrame(int width, int height) override;
		void snapshotFrame() override;
		void readFrameRGB24(int width, int height, uint8_t* dst) override;
		bool mapPointerToUnit(float canvasX, float canvasY, bool onGamePad, float* u, float* v) override;

		//! Sets the initial console dimensions, before the first presentFrame() call
		void renderInit(int width, int height) override;

		//! Loads the FPS overlay font into its own texture
		void initFPSFontData() override;

	private:
		void rebuildTexture(int width, int height);
		void destroyTexture();
		void drawGame();
		void drawFpsOverlay();
		void drawCursorOverlay();

		SdlVideoDriver* videoDriver;
		SdlTexture* texture;
		SdlScaleFX scalefx;

		int vwidth, vheight;
		int oldvwidth, oldvheight;
		int checkVideo;
		// The console frame most recently presented (smaller than vwidth x vheight when a border is drawn)
		int lastFrameWidth, lastFrameHeight;

		// Where the game quad sits, in UI-canvas pixels: what is drawn, and mirrored into gameScreenPng
		float quadX, quadY, quadWidth, quadHeight;

		GuiImageData* fpsFont;
		uint32_t lastFpsTime;
		char fpsStr[16];

		// One-shot: filled by snapshotFrame(), consumed and freed by the next readFrameRGB24()
		uint8_t* screenshotSnapshot;
		int screenshotWidth, screenshotHeight;
};
