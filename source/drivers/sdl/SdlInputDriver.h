/****************************************************************************
 * Platform Abstraction Layer (SDL driver)
 * Daryl Borth 2026
 * SdlInputDriver.h
 ***************************************************************************/
#pragma once
#include <SDL3/SDL.h>
#include "../InputDriver.h"
#include "../InputData.h"
#include "../InputTouch.h"

//!SDL3 InputDriver: up to four gamepads, plus the keyboard, mouse and touch screen on channel 0.
//!
//!A gamepad is whatever SDL calls one, in SDL's standard layout, and is reported as the single
//!INPUT_HW_GAMEPAD profile. Pads take the channels in the order they are attached, and a channel
//!is free again when its pad is unplugged. SDL's face buttons are named by position, so on a
//!pad with other labels the bottom button is still A: south is accept.
//!
//!The keyboard and mouse are the INPUT_HW_KEYBOARD profile of channel 0. The mouse is a pointer
//!(left click is A, right click B) that shows from the first time it moves until the next gamepad or
//!key press, the way a console's pointer shows while it is aimed at the screen.
//!
//!Touch is kept out of the profiles: the primary finger is reported as a TouchPoint on channel 0, and
//!the InputController turns it into taps and drags.
//!
//!Rumble goes to the pad on the channel, as for the other platforms. A game that reads a motion sensor gets
//!player 1's accelerometer, where the pad has one, in the frame of a Wii Remote held sideways and flat.
//!
//!Events are fed in by SdlPlatform::pumpEvents(), which owns SDL's event queue.
//!\ingroup grp_sdl
class SdlInputDriver : public InputDriver {
	public:
		SdlInputDriver();
		~SdlInputDriver() override;
		void init() override;
		void shutdown() override;
		void update() override;
		void setRumble(int channel, bool rumble) override;
		void setGameRumble(int channel, int frames) override;
		void ensureGameRumble(int channel, int frames) override;
		void setContinuousRumble(int channel, bool continuous) override;
		void pulse(int channel, Haptic kind, uint32_t sourceHw = INPUT_HW_MAX) override;
		void stopAllRumble() override;
		void requestMotion() override;

		//!Takes one event from SDL's queue: gamepads coming and going, fingers, the mouse
		void handleEvent(const SDL_Event & event);
	private:
		static const int kChannels = 4;
		static const int kMaxTouches = 10;

		struct Pad
		{
			SDL_Gamepad * gamepad = nullptr;
			SDL_JoystickID id = 0;
			uint32_t held = 0;          //!< buttons held at the last update, to find the edges
		};
		struct Finger
		{
			SDL_FingerID id = 0;
			float x = 0.0f, y = 0.0f;   //!< 0..1 across the screen
			bool down = false;
		};

		void openGamepad(SDL_JoystickID id);
		void closeGamepad(SDL_JoystickID id);
		int  channelOf(SDL_JoystickID id) const;
		void setVibration(int channel, bool on, float amplitude);
		void updateRumble(int channel);
		uint32_t readKeyboard() const;
		void setMotion(bool on);
		void readMotion(InputPadData & padData);

		Pad pads[kChannels];
		uint32_t keysHeld;           //!< keyboard keys held at the last update
		uint32_t keyboardHeld;       //!< keys and mouse buttons held at the last update, to find the edges
		Finger fingers[kMaxTouches];
		TouchTracker touchTracker;

		bool mouseActive;            //!< the pointer is showing
		float mouseX, mouseY;        //!< 0..1 across the window
		bool mouseLeft, mouseRight;

		// Motion (player 1 only): the pad's accelerometer, on only while a game asks for it
		SDL_Gamepad * motionPad;
		int motionKeepAlive;                  //!< frames left before it is turned off, renewed by requestMotion()

		bool vibLastOn[kChannels];
		bool rumbleRequest[kChannels];
		int menuRumbleFrames[kChannels];      // frames left in the current menu "tick" (0 = idle)
		int menuRumbleGapFrames[kChannels];   // frames left in the enforced silent gap after a tick
		int gameRumbleFrames[kChannels];      // frames left of a game rumble request
		bool continuousRumble[kChannels];     // the game holds the motor on
		int continuousRumbleCount[kChannels]; // consecutive frames the motor has been driven
		int silenceFrames[kChannels];         // frames left in the forced rest after a long continuous run
		bool tapPending[kChannels];
		int tapFrames[kChannels];             // frames left in the current tap pulse (0 = idle)
		int tapGapFrames[kChannels];          // frames left in the quiet gap after a tap pulse
};
