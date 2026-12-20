/****************************************************************************
 * Platform Abstraction Layer (Switch driver)
 * Daryl Borth 2026
 * NxInputDriver.h
 ***************************************************************************/
#pragma once
#include "NxSwitch.h"
#include "../InputDriver.h"
#include "../InputData.h"
#include "../InputTouch.h"

//!Switch InputDriver: libnx pad for up to four players, and the touch screen on channel 0.
//!A pad is reported as one of four hardware profiles, by what is connected to it: INPUT_HW_SWITCH_PRO,
//!INPUT_HW_SWITCH_JOYCONS (a detached pair, or the console's own controls in handheld mode),
//!INPUT_HW_SWITCH_JOYCON_L and INPUT_HW_SWITCH_JOYCON_R (a single Joy-Con, held sideways: its buttons
//!are named by position, see NxInputDriver.cpp). A single Joy-Con's stick is also reported as
//!INPUT_BTN_UP/DOWN/LEFT/RIGHT, in its profile only (not in the unified buttons). Touch is kept out of the profiles: the
//!primary finger is reported as a TouchPoint on channel 0, and the InputController turns it into taps and drags. HOME is
//!reserved by the system and never reaches the app.
//!\ingroup grp_nx
class NxInputDriver : public InputDriver {
	public:
		NxInputDriver();
		~NxInputDriver() override;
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

	private:
		static const int kChannels = 4;
		static const int kMaxHandles = 2;

		void refreshVibrationDevices(int channel);
		void sendVibration(int channel, bool on, float amplitude);
		bool startMotion(const PadState& pad);
		void stopMotion();
		void readMotion(const PadState& pad, uint32_t hw, InputPadData& padData);

		PadState pads[kChannels];
		HidVibrationDeviceHandle vibHandles[kChannels][kMaxHandles];
		int vibHandleCount[kChannels];
		u32 vibStyle[kChannels];     //!< style set the handles were created for, 0 = none yet
		bool vibHandheld[kChannels];
		bool vibLastOn[kChannels];

		bool rumbleRequest[kChannels];
		int menuRumbleFrames[kChannels];      // frames left in the current menu "tick" (0 = idle)
		int menuRumbleGapFrames[kChannels];   // frames left in the enforced silent gap after a tick
		int gameRumbleFrames[kChannels];      // frames left of a game rumble request
		bool continuousRumble[kChannels];     // the game holds the motor on
		int continuousRumbleCount[kChannels]; // frames the motor has been on without a break
		int silenceFrames[kChannels];         // frames left of the enforced break

		uint32_t stickDirs[kChannels];        // a single Joy-Con's stick as direction buttons, last update

		// Motion (player 1 only): the accelerometer of the controller in use, running only while a game asks for
		// it (requestMotion()), since the sensors draw power
		HidSixAxisSensorHandle motionHandle;
		bool motionRunning;
		u32 motionStyle;              //!< style set the sensor was started for
		bool motionHandheld;
		int motionKeepAlive;          //!< frames left before the sensor is stopped, renewed by requestMotion()

		bool tapPending[kChannels];
		int tapFrames[kChannels];             // frames left in the current tap pulse (0 = idle)
		int tapGapFrames[kChannels];          // frames left in the quiet gap after a tap pulse

		static const int kMaxTouches = 16;
		TouchTracker touchTracker;
		TouchSample lastTouches[kMaxTouches];  // the contacts of the last state read, reused if a frame brings none
		int lastTouchCount;
		bool touchReady;
};
