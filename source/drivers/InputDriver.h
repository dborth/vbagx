/****************************************************************************
 * Platform Abstraction Layer
 * Daryl Borth 2026
 * InputDriver.h
 *
 * Platform input backend GuiElements delegate to.
 * Exactly one driver implements this and assigns the single global instance.
 ***************************************************************************/
#pragma once

#include <cstdint>
#include "InputData.h"

//!The kinds of haptic feedback the menu asks for
enum class Haptic {
	Hover,  //!< the pointer moved onto something (a short tick)
	Tap     //!< a touch tap was recognized: the lightest pulse the hardware can give
};

enum {
	WIIMOTE_ORIENTATION_VERTICAL = 0,
	WIIMOTE_ORIENTATION_HORIZONTAL,
	WIIMOTE_ORIENTATION_LENGTH
};

//!Platform input backend GuiElements delegate to, via the per-channel
//!InputController objects update() feeds. Exactly one driver implements
//!this and assigns the single global Platform instance.
//!\ingroup grp_input
class InputDriver
{
	public:
		virtual ~InputDriver() = default;
		
		//!Initializes the controller subsystem.
		virtual void init() = 0;
		//!Shuts the controller subsystem down.
		virtual void shutdown() = 0;
		
		//! Polls the hardware and dispatches InputPadData payloads
		virtual void update() = 0;
		
		//! Requests a rumble event on the specified controller channel
		virtual void setRumble(int channel, bool rumble) = 0;
		virtual void setGameRumble(int channel, int frames) = 0;
		virtual void ensureGameRumble(int channel, int frames) = 0;
		//! Holds a channel's motor on (or releases it) until changed. Drivers cap an unbroken run and insert a short gap so the motor is not driven continuously.
		virtual void setContinuousRumble(int channel, bool continuous) = 0;

		//! Requests a haptic pulse. \param sourceHw the hardware profile whose screen was touched (INPUT_HW_DRC), so
		//! only that device vibrates; INPUT_HW_MAX means every device of the channel. The default is the plain
		//! rumble tick, which is all a motor that is only on or off (Wiimote, GameCube pad) can do.
		virtual void pulse(int channel, Haptic kind, uint32_t sourceHw = INPUT_HW_MAX)
		{
			(void)kind;
			(void)sourceHw;
			setRumble(channel, true);
		}
		
		//! Called every frame (from the emulation loop) while the game being played reads a motion sensor. A driver
		//! whose motion sensors cost power (the Switch's) runs them only while this keeps coming, and stops them
		//! shortly after it stops. Drivers whose sensors are always on need not do anything
		virtual void requestMotion() {}

		//!Globally enables or disables rumble requested through setRumble().
		void setRumbleEnabled(bool enabled) { rumbleEnabled = enabled; }
		//!\return true if rumble is enabled (and not halted, see haltRumble())
		bool isRumbleEnabled() const { return rumbleEnabled && !rumbleHalted; }
		//!For good (app exit): stops every motor and keeps them off
		void haltRumble() { rumbleHalted = true; stopAllRumble(); }
		//!\param orientation WIIMOTE_ORIENTATION_VERTICAL or WIIMOTE_ORIENTATION_HORIZONTAL
		void setWiimoteOrientation(int orientation) { wiimoteOrientation = orientation; }
		//!\return the current Wiimote orientation (a WIIMOTE_ORIENTATION_* value)
		int getWiimoteOrientation() const { return wiimoteOrientation; }
	
	protected:
		//! Stops every motor on every channel and clears all pending rumble state
		virtual void stopAllRumble() = 0;

		bool rumbleEnabled = true; //!< see setRumbleEnabled()
		bool rumbleHalted = false; //!< see haltRumble()
		int wiimoteOrientation = WIIMOTE_ORIENTATION_VERTICAL; //!< see setWiimoteOrientation()
};
