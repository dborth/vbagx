/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2008-2026
 *
 * input.cpp
 *
 * Controller management
 ***************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "vbagx.h"
#include "button_mapping.h"
#include "video.h"
#include "input.h"
#include "playerseats.h"
#include "gameprofile.h"
#include "gameinput.h"
#include "libgui/Gui.h"
#include "vbasupport.h"
#include "vba/gba/GBA.h"
#include "vba/gba/bios.h"
#include "vba/gba/GBAinline.h"

#define ANALOG_SENSITIVITY 30

int playerMapping[4] = {0,1,2,3};

static unsigned int vbapadmap[MAXJP]; // VBA controller buttons
uint32_t btnmap[INPUT_HW_MAX][MAXJP]; // button mapping

void ResetControls(int wiiCtrl)
{
	int i;

	// VBA controller buttons
	i=0;
	vbapadmap[i++] = VBA_BUTTON_B;
	vbapadmap[i++] = VBA_BUTTON_A;
	vbapadmap[i++] = VBA_BUTTON_SELECT;
	vbapadmap[i++] = VBA_BUTTON_START;
	vbapadmap[i++] = VBA_UP;
	vbapadmap[i++] = VBA_DOWN;
	vbapadmap[i++] = VBA_LEFT;
	vbapadmap[i++] = VBA_RIGHT;
	vbapadmap[i++] = VBA_BUTTON_L;
	vbapadmap[i++] = VBA_BUTTON_R;

	/*** Gamecube controller Padmap ***/
	if(wiiCtrl == INPUT_HW_GAMECUBE || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_GAMECUBE][i++] = INPUT_BTN_B;
		btnmap[INPUT_HW_GAMECUBE][i++] = INPUT_BTN_A;
		btnmap[INPUT_HW_GAMECUBE][i++] = INPUT_TRIGGER_ZR; // GC Z button
		btnmap[INPUT_HW_GAMECUBE][i++] = INPUT_BTN_PLUS;   // GC Start
		btnmap[INPUT_HW_GAMECUBE][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_GAMECUBE][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_GAMECUBE][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_GAMECUBE][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_GAMECUBE][i++] = INPUT_TRIGGER_L;
		btnmap[INPUT_HW_GAMECUBE][i++] = INPUT_TRIGGER_R;
	}

	/*** Wiimote Padmap (Sideways) ***/
	if(wiiCtrl == INPUT_HW_WIIMOTE || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_WIIMOTE][i++] = INPUT_BTN_1;
		btnmap[INPUT_HW_WIIMOTE][i++] = INPUT_BTN_2;
		btnmap[INPUT_HW_WIIMOTE][i++] = INPUT_BTN_MINUS;
		btnmap[INPUT_HW_WIIMOTE][i++] = INPUT_BTN_PLUS;
		btnmap[INPUT_HW_WIIMOTE][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_WIIMOTE][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_WIIMOTE][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_WIIMOTE][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_WIIMOTE][i++] = INPUT_BTN_B;
		btnmap[INPUT_HW_WIIMOTE][i++] = INPUT_BTN_A;
	}

	/*** Classic Controller Padmap ***/
	if(wiiCtrl == INPUT_HW_CLASSIC || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_CLASSIC][i++] = INPUT_BTN_Y;
		btnmap[INPUT_HW_CLASSIC][i++] = INPUT_BTN_B;
		btnmap[INPUT_HW_CLASSIC][i++] = INPUT_BTN_MINUS;
		btnmap[INPUT_HW_CLASSIC][i++] = INPUT_BTN_PLUS;
		btnmap[INPUT_HW_CLASSIC][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_CLASSIC][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_CLASSIC][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_CLASSIC][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_CLASSIC][i++] = INPUT_TRIGGER_L;
		btnmap[INPUT_HW_CLASSIC][i++] = INPUT_TRIGGER_R;
	}

	/*** Nunchuk + Wiimote Padmap ***/
	if(wiiCtrl == INPUT_HW_NUNCHUK || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_NUNCHUK][i++] = INPUT_TRIGGER_L;  // C mapped to L
		btnmap[INPUT_HW_NUNCHUK][i++] = INPUT_TRIGGER_ZL; // Z mapped to ZL
		btnmap[INPUT_HW_NUNCHUK][i++] = INPUT_BTN_MINUS;
		btnmap[INPUT_HW_NUNCHUK][i++] = INPUT_BTN_PLUS;
		btnmap[INPUT_HW_NUNCHUK][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_NUNCHUK][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_NUNCHUK][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_NUNCHUK][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_NUNCHUK][i++] = INPUT_BTN_2;
		btnmap[INPUT_HW_NUNCHUK][i++] = INPUT_BTN_1;
	}
	
	/*** Wii U Pro Controller Padmap ***/
	if(wiiCtrl == INPUT_HW_WUPC || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_WUPC][i++] = INPUT_BTN_Y;
		btnmap[INPUT_HW_WUPC][i++] = INPUT_BTN_B;
		btnmap[INPUT_HW_WUPC][i++] = INPUT_BTN_MINUS;
		btnmap[INPUT_HW_WUPC][i++] = INPUT_BTN_PLUS;
		btnmap[INPUT_HW_WUPC][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_WUPC][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_WUPC][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_WUPC][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_WUPC][i++] = INPUT_TRIGGER_L;
		btnmap[INPUT_HW_WUPC][i++] = INPUT_TRIGGER_R;
	}
	
	/*** Wii U Gamepad (DRC) Padmap ***/
	if(wiiCtrl == INPUT_HW_DRC || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_DRC][i++] = INPUT_BTN_Y;
		btnmap[INPUT_HW_DRC][i++] = INPUT_BTN_B;
		btnmap[INPUT_HW_DRC][i++] = INPUT_BTN_MINUS;
		btnmap[INPUT_HW_DRC][i++] = INPUT_BTN_PLUS;
		btnmap[INPUT_HW_DRC][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_DRC][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_DRC][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_DRC][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_DRC][i++] = INPUT_TRIGGER_L;
		btnmap[INPUT_HW_DRC][i++] = INPUT_TRIGGER_R;
	}

	/*** Switch Pro Controller Padmap ***/
	if(wiiCtrl == INPUT_HW_SWITCH_PRO || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_SWITCH_PRO][i++] = INPUT_BTN_Y;
		btnmap[INPUT_HW_SWITCH_PRO][i++] = INPUT_BTN_B;
		btnmap[INPUT_HW_SWITCH_PRO][i++] = INPUT_BTN_MINUS;
		btnmap[INPUT_HW_SWITCH_PRO][i++] = INPUT_BTN_PLUS;
		btnmap[INPUT_HW_SWITCH_PRO][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_SWITCH_PRO][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_SWITCH_PRO][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_SWITCH_PRO][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_SWITCH_PRO][i++] = INPUT_TRIGGER_L;
		btnmap[INPUT_HW_SWITCH_PRO][i++] = INPUT_TRIGGER_R;
	}

	/*** Switch Joy-Cons (pair or handheld) Padmap ***/
	if(wiiCtrl == INPUT_HW_SWITCH_JOYCONS || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_SWITCH_JOYCONS][i++] = INPUT_BTN_Y;
		btnmap[INPUT_HW_SWITCH_JOYCONS][i++] = INPUT_BTN_B;
		btnmap[INPUT_HW_SWITCH_JOYCONS][i++] = INPUT_BTN_MINUS;
		btnmap[INPUT_HW_SWITCH_JOYCONS][i++] = INPUT_BTN_PLUS;
		btnmap[INPUT_HW_SWITCH_JOYCONS][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_SWITCH_JOYCONS][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_SWITCH_JOYCONS][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_SWITCH_JOYCONS][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_SWITCH_JOYCONS][i++] = INPUT_TRIGGER_L;
		btnmap[INPUT_HW_SWITCH_JOYCONS][i++] = INPUT_TRIGGER_R;
	}

	// A single Joy-Con's D-pad is its stick (the driver reports it as direction buttons), and SL/SR take the
	// Select/Start/shoulder buttons the other half would have

	/*** Switch left Joy-Con Padmap (sideways) ***/
	if(wiiCtrl == INPUT_HW_SWITCH_JOYCON_L || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_SWITCH_JOYCON_L][i++] = INPUT_BTN_Y;
		btnmap[INPUT_HW_SWITCH_JOYCON_L][i++] = INPUT_BTN_B;
		btnmap[INPUT_HW_SWITCH_JOYCON_L][i++] = INPUT_BTN_MINUS;
		btnmap[INPUT_HW_SWITCH_JOYCON_L][i++] = INPUT_TRIGGER_R;
		btnmap[INPUT_HW_SWITCH_JOYCON_L][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_SWITCH_JOYCON_L][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_SWITCH_JOYCON_L][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_SWITCH_JOYCON_L][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_SWITCH_JOYCON_L][i++] = INPUT_TRIGGER_L;
		btnmap[INPUT_HW_SWITCH_JOYCON_L][i++] = INPUT_BTN_X;
	}

	/*** Switch right Joy-Con Padmap (sideways) ***/
	if(wiiCtrl == INPUT_HW_SWITCH_JOYCON_R || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_SWITCH_JOYCON_R][i++] = INPUT_BTN_Y;
		btnmap[INPUT_HW_SWITCH_JOYCON_R][i++] = INPUT_BTN_B;
		btnmap[INPUT_HW_SWITCH_JOYCON_R][i++] = INPUT_TRIGGER_R;
		btnmap[INPUT_HW_SWITCH_JOYCON_R][i++] = INPUT_BTN_PLUS;
		btnmap[INPUT_HW_SWITCH_JOYCON_R][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_SWITCH_JOYCON_R][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_SWITCH_JOYCON_R][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_SWITCH_JOYCON_R][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_SWITCH_JOYCON_R][i++] = INPUT_TRIGGER_L;
		btnmap[INPUT_HW_SWITCH_JOYCON_R][i++] = INPUT_BTN_X;
	}

	/*** SDL gamepad Padmap (Linux). The face buttons keep the positions the Switch Pro's have: B on the left
	     button, A on the bottom one. SDL names them by position, so left is X and bottom is A ***/
	if(wiiCtrl == INPUT_HW_GAMEPAD || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_GAMEPAD][i++] = INPUT_BTN_X;
		btnmap[INPUT_HW_GAMEPAD][i++] = INPUT_BTN_A;
		btnmap[INPUT_HW_GAMEPAD][i++] = INPUT_BTN_MINUS;
		btnmap[INPUT_HW_GAMEPAD][i++] = INPUT_BTN_PLUS;
		btnmap[INPUT_HW_GAMEPAD][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_GAMEPAD][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_GAMEPAD][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_GAMEPAD][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_GAMEPAD][i++] = INPUT_TRIGGER_L;
		btnmap[INPUT_HW_GAMEPAD][i++] = INPUT_TRIGGER_R;
	}

	/*** Keyboard Padmap (Linux): Z is B, X is A, Shift Select, Tab Start, Q and E the shoulder buttons ***/
	if(wiiCtrl == INPUT_HW_KEYBOARD || wiiCtrl == -1)
	{
		i=0;
		btnmap[INPUT_HW_KEYBOARD][i++] = INPUT_TRIGGER_ZL;
		btnmap[INPUT_HW_KEYBOARD][i++] = INPUT_BTN_X;
		btnmap[INPUT_HW_KEYBOARD][i++] = INPUT_BTN_MINUS;
		btnmap[INPUT_HW_KEYBOARD][i++] = INPUT_BTN_PLUS;
		btnmap[INPUT_HW_KEYBOARD][i++] = INPUT_BTN_UP;
		btnmap[INPUT_HW_KEYBOARD][i++] = INPUT_BTN_DOWN;
		btnmap[INPUT_HW_KEYBOARD][i++] = INPUT_BTN_LEFT;
		btnmap[INPUT_HW_KEYBOARD][i++] = INPUT_BTN_RIGHT;
		btnmap[INPUT_HW_KEYBOARD][i++] = INPUT_TRIGGER_L;
		btnmap[INPUT_HW_KEYBOARD][i++] = INPUT_TRIGGER_R;
	}
}

//!Rumble goes to whoever is Player 1
static InputController * FirstPlayer()
{
	const int chan = PlayerSeats::ChannelFor(0);
	return chan >= 0 ? controller[chan] : nullptr;
}

void systemPossibleCartridgeRumble(bool rumbleOn) {
	if (FirstPlayer()) FirstPlayer()->setContinuousRumble(rumbleOn);
}

void systemCartridgeRumble(bool rumbleOn) {
	if (FirstPlayer()) FirstPlayer()->setContinuousRumble(rumbleOn);
}

void systemGameRumble(int rumbleForFrames) {
	if (FirstPlayer()) FirstPlayer()->ensureGameRumble(rumbleForFrames);
}

void systemGameRumbleOnlyFor(int onlyRumbleForFrames) {
	if (FirstPlayer()) FirstPlayer()->setGameRumble(onlyRumbleForFrames);
}

uint32_t MappedButtons(int hw, uint32_t held)
{
	uint32_t J = 0;
	for (int i = 0; i < MAXJP; ++i)
		if (held & btnmap[hw][i])
			J |= vbapadmap[i];
	return J;
}

//! SDL names a gamepad's face buttons by position, Xbox style. The per-game handlers are written for the
//! Nintendo layout of the Classic Controller, so give them the button that is in the same place
uint32_t NintendoLayout(uint32_t buttons)
{
	uint32_t out = buttons & ~(INPUT_BTN_A | INPUT_BTN_B | INPUT_BTN_X | INPUT_BTN_Y);
	if (buttons & INPUT_BTN_A) out |= INPUT_BTN_B; // bottom
	if (buttons & INPUT_BTN_B) out |= INPUT_BTN_A; // right
	if (buttons & INPUT_BTN_X) out |= INPUT_BTN_Y; // left
	if (buttons & INPUT_BTN_Y) out |= INPUT_BTN_X; // top
	return out;
}

uint32_t ClassicStyleHeld(const InputPadData& data)
{
	uint32_t held = 0;
	if (data.hw_connected[INPUT_HW_CLASSIC]) held |= data.hw_buttons_h[INPUT_HW_CLASSIC];
	if (data.hw_connected[INPUT_HW_WUPC]) held |= data.hw_buttons_h[INPUT_HW_WUPC];
	if (data.hw_connected[INPUT_HW_DRC]) held |= data.hw_buttons_h[INPUT_HW_DRC];
	if (data.hw_connected[INPUT_HW_SWITCH_PRO]) held |= data.hw_buttons_h[INPUT_HW_SWITCH_PRO];
	if (data.hw_connected[INPUT_HW_SWITCH_JOYCONS]) held |= data.hw_buttons_h[INPUT_HW_SWITCH_JOYCONS];
	if (data.hw_connected[INPUT_HW_GAMEPAD]) held |= NintendoLayout(data.hw_buttons_h[INPUT_HW_GAMEPAD]);
	return held;
}

//! The left stick of `pad` as directions
static uint32_t StickMovement(const InputPadData& pad)
{
	uint32_t J = 0;

	// Not for a single Joy-Con: its stick is its D-pad, so it goes through the buttons like one
	if (pad.hw_connected[INPUT_HW_SWITCH_JOYCON_L] || pad.hw_connected[INPUT_HW_SWITCH_JOYCON_R]) return 0;
	
	float sensitivity = (float)ANALOG_SENSITIVITY / 128.0f;
	if (pad.stickY > sensitivity) J |= VBA_UP;
	else if (pad.stickY < -sensitivity) J |= VBA_DOWN;
	if (pad.stickX < -sensitivity) J |= VBA_LEFT;
	else if (pad.stickX > sensitivity) J |= VBA_RIGHT;

	return J;
}

uint32_t StandardMovement(unsigned short chan)
{
	return controller[chan] ? StickMovement(controller[chan]->getPadData()) : 0;
}

uint32_t StandardDPad(unsigned short pad)
{
	if (!controller[pad]) return 0;
	const InputPadData& data = controller[pad]->getPadData();
	uint32_t J = 0;
	if (data.buttons_h & INPUT_BTN_UP) J |= VBA_UP;
	if (data.buttons_h & INPUT_BTN_DOWN) J |= VBA_DOWN;
	if (data.buttons_h & INPUT_BTN_LEFT) J |= VBA_LEFT;
	if (data.buttons_h & INPUT_BTN_RIGHT) J |= VBA_RIGHT;
	return J;
}

//! The D-pad of every connected piece of hardware as directions - each in its own orientation, so a
//! Wiimote held sideways has its D-pad turned a quarter (as StandardSideways does)
static uint32_t HardwareDPad(unsigned short pad)
{
	if (!controller[pad]) return 0;
	const InputPadData& data = controller[pad]->getPadData();
	const bool sideways = controller[pad]->isSideways();
	uint32_t J = 0;

	for (uint32_t hw = 0; hw < INPUT_HW_MAX; hw++)
	{
		if (!data.hw_connected[hw]) continue;
		const uint32_t held = data.hw_buttons_h[hw];

		if (hw == INPUT_HW_WIIMOTE && sideways)
		{
			if (held & INPUT_BTN_RIGHT) J |= VBA_UP;
			if (held & INPUT_BTN_LEFT) J |= VBA_DOWN;
			if (held & INPUT_BTN_UP) J |= VBA_LEFT;
			if (held & INPUT_BTN_DOWN) J |= VBA_RIGHT;
		}
		else
		{
			if (held & INPUT_BTN_UP) J |= VBA_UP;
			if (held & INPUT_BTN_DOWN) J |= VBA_DOWN;
			if (held & INPUT_BTN_LEFT) J |= VBA_LEFT;
			if (held & INPUT_BTN_RIGHT) J |= VBA_RIGHT;
		}
	}
	return J;
}

//! The sticks and the D-pads: every way a controller can say "left"
uint32_t StandardDirections(unsigned short pad)
{
	return StandardMovement(pad) | HardwareDPad(pad);
}

//! Held buttons for the per-game "Match Wii Controls" handlers, which are written for the Wii layout:
//! A is the main action and B the secondary one (as on the Wiimote, whose B is the trigger). On the Classic
//! Controller, Pro Controller and GamePad the main action is the bottom button, B, as it was for the Classic
//! Controller in those handlers before the input refactor - so there A and B change places.
uint32_t GameButtonsHeld(const InputPadData& data)
{
	uint32_t held = 0;

	for (uint32_t hw = 0; hw < INPUT_HW_MAX; hw++)
	{
		if (!data.hw_connected[hw]) continue;
		uint32_t buttons = data.hw_buttons_h[hw];
		if (hw == INPUT_HW_GAMEPAD) buttons = NintendoLayout(buttons);

		if (hw == INPUT_HW_GAMEPAD || hw == INPUT_HW_CLASSIC || hw == INPUT_HW_WUPC || hw == INPUT_HW_DRC ||
			hw == INPUT_HW_SWITCH_PRO || hw == INPUT_HW_SWITCH_JOYCONS)
		{
			const uint32_t a = buttons & INPUT_BTN_A;
			const uint32_t b = buttons & INPUT_BTN_B;
			buttons &= ~(INPUT_BTN_A | INPUT_BTN_B);
			if (a) buttons |= INPUT_BTN_B;
			if (b) buttons |= INPUT_BTN_A;
		}
		held |= buttons;
	}
	return held;
}

uint32_t StandardSideways(unsigned short pad)
{
	if (!controller[pad]) return 0;
	const InputPadData& data = controller[pad]->getPadData();
	uint32_t J = 0;

	// A Wii Remote with a Nunchuk is not held sideways
	if (data.hw_connected[INPUT_HW_NUNCHUK]) return 0;

	// Read directly from isolated Wiimote state
	uint32_t wp = data.hw_buttons_h[INPUT_HW_WIIMOTE];

	if (wp & INPUT_BTN_RIGHT) J |= VBA_UP;
	else if (wp & INPUT_BTN_LEFT) J |= VBA_DOWN;
	if (wp & INPUT_BTN_UP) J |= VBA_LEFT;
	else if (wp & INPUT_BTN_DOWN) J |= VBA_RIGHT;

	if (wp & INPUT_BTN_PLUS) J |= VBA_BUTTON_START;
	if (wp & INPUT_BTN_MINUS) J |= VBA_BUTTON_SELECT;
	if (wp & INPUT_BTN_1) J |= VBA_BUTTON_B;
	if (wp & INPUT_BTN_2) J |= VBA_BUTTON_A;

	if (cartridgeType == CARTRIDGE_GBA) {
		if (wp & INPUT_BTN_A) J |= VBA_BUTTON_R;
		if (wp & INPUT_BTN_B) J |= VBA_BUTTON_L;
	} else {
		if ((wp & INPUT_BTN_B) || (wp & INPUT_BTN_A)) J |= VBA_SPEED;
	}
	return J;
}

uint32_t StandardClassic(unsigned short pad)
{
	if (!controller[pad]) return 0;
	const InputPadData& data = controller[pad]->getPadData();
	uint32_t J = 0;

	// Read the Classic Controller, Pro Controller and GamePad as one
	uint32_t wp = ClassicStyleHeld(data);

	if (wp & INPUT_BTN_RIGHT) J |= VBA_RIGHT;
	else if (wp & INPUT_BTN_LEFT) J |= VBA_LEFT;
	if (wp & INPUT_BTN_UP) J |= VBA_UP;
	else if (wp & INPUT_BTN_DOWN) J |= VBA_DOWN;

	if (wp & INPUT_BTN_PLUS) J |= VBA_BUTTON_START;
	if (wp & INPUT_BTN_MINUS) J |= VBA_BUTTON_SELECT;
	if ((wp & INPUT_TRIGGER_L) || (wp & INPUT_TRIGGER_ZL)) J |= VBA_BUTTON_L;
	if ((wp & INPUT_TRIGGER_R) || (wp & INPUT_TRIGGER_ZR)) J |= VBA_BUTTON_R;

	if (wp & INPUT_BTN_A) J |= VBA_BUTTON_A;
	if (wp & INPUT_BTN_B) J |= VBA_BUTTON_B;
	if ((wp & INPUT_BTN_Y) || (wp & INPUT_BTN_X)) J |= VBA_SPEED;

	return J;
}

GameInputFn CurrentGameInput()
{
	switch (RomIdCode & 0xFFFFFF) {
		// Zelda
		case ZELDA1:
			return Zelda1Input;
		case ZELDA2:
			return Zelda2Input;
		case ALINKTOTHEPAST:
			return ALinkToThePastInput;
		case LINKSAWAKENING:
			return LinksAwakeningInput;
		case ORACLEOFAGES:
			return OracleOfAgesInput;
		case ORACLEOFSEASONS:
			return OracleOfSeasonsInput;
		case MINISHCAP:
			return MinishCapInput;

		// Metroid
		case METROID0:
			return MetroidZeroInput;
		case METROID1:
			return Metroid1Input;
		case METROID2:
			return Metroid2Input;
		case METROID4:
			return MetroidFusionInput;

		// TMNT
		case TMNT1:
			return TMNT1Input;
		case TMNT2:
			return TMNT2Input;
		case TMNT3:
			return TMNT3Input;
		case TMNTGBA:
			return TMNTGBAInput;
		case TMNTGBA2:
			return TMNTGBA2Input;
		case TMNT:
			return TMNTInput;

		// Medal Of Honor
		case MOHUNDERGROUND:
			return MohUndergroundInput;
		case MOHINFILTRATOR:
			return MohInfiltratorInput;

		// Harry Potter
		case HARRYPOTTER1GBC:
			return HarryPotter1GBCInput;
		case HARRYPOTTER2GBC:
			return HarryPotter2GBCInput;
		case HARRYPOTTER1:
			return HarryPotter1Input;
		case HARRYPOTTER2:
			return HarryPotter2Input;
		case HARRYPOTTER3:
			return HarryPotter3Input;
		case HARRYPOTTER4:
			return HarryPotter4Input;
		case HARRYPOTTER5:
			return HarryPotter5Input;

		// Mario
		case MARIO1CLASSIC:
		case MARIO2CLASSIC:
			return Mario1ClassicInput;
		case MARIO1DX:
			return Mario1DXInput;
		case MARIO2ADV:
			return Mario2Input;
		case MARIO3ADV:
			return Mario3Input;
		case MARIOWORLD:
			return MarioWorldInput;
		case YOSHIISLAND:
			return YoshiIslandInput;
		case MARIOLAND1:
			return MarioLand1Input;
		case MARIOLAND2:
			return MarioLand2Input;
		case YOSHIUG:
			return UniversalGravitationInput;

		// Mario Kart
		case MARIOKART:
			return MarioKartInput;

		// Lego Star Wars
		case LSW1:
			return LegoStarWars1Input;
		case LSW2:
			return LegoStarWars2Input;

		// Star Wars
		case SWOBIWAN:
			return SWObiWanInput;
		case SWJPB:
			return SWJediPowerBattlesInput;
		case SWEP2:
			return SWEpisode2Input;
		case SWEP3:
			return SWEpisode3Input;
		case SWEP4:
			return SWEpisode4Input;
		case SWEP5:
			return SWEpisode5Input;
		case SWEP6:
			return SWEpisode6Input;
		case SWTRILOGY:
			return SWTrilogyInput;
		case SWNDA:
			return SWNDAInput;
		case SWYODA:
			return SWYodaStoriesInput;

		// Mortal Kombat
		case MK1:
			return MK1Input;
		case MK12:
			return MK12Input;
		case MK2:
			return MK2Input;
		case MK3:
			return MK3Input;
		case MK4:
			return MK4Input;
		case MKA:
			return MKAInput;
		case MKDA:
			return MKDAInput;
		case MKTE:
			return MKTEInput;

		// WarioWare
		case TWISTED:
			return TwistedInput;

		// Kirby
		case KIRBYTNT:
		case KIRBYTNTJ:
			return KirbyTntInput;

		// Boktai
		case BOKTAI1:
			return BoktaiInput;
		case BOKTAI2:
		case BOKTAI3:
			return Boktai2Input;

		// One Piece
		case ONEPIECE:
			return OnePieceInput;

		// Lord of the Rings
		case HOBBIT:
			return HobbitInput;
		case LOTR1:
			return FellowshipOfTheRingInput;
		case LOTR2:
		case LOTR3:
			return ReturnOfTheKingInput;

		// Castlevania
		case CVADVENTURE:
			return CastlevaniaAdventureInput;
		case CVBELMONT:
			return CastlevaniaBelmontInput;
		case CVLEGENDS:
			return CastlevaniaLegendsInput;
		case CVCIRCLEMOON:
		case CVHARMONY:
		case CVARIA:
			return CastlevaniaCircleMoonInput;

		case KIDDRACULA:
			return KidDraculaInput;
	}
	return nullptr;
}

bool GameHasWiiControls()
{
	return CurrentGameInput() != nullptr;
}

bool WiiControlsOverrideActive()
{
	return EmuSettings.wiiControls && GameHasWiiControls();
}

//! Whether this controller is holding the Turbo Mode Button
static bool IsTurboButtonHeld(const InputPadData& pad)
{
	switch(EmuSettings.turboModeButton)
	{
		case TURBO_BUTTON_RSTICK:
			if (pad.substickX > 0.55f)
				return true;
			// A single Joy-Con has no right stick: its stick click stands in
			return (pad.hw_connected[INPUT_HW_SWITCH_JOYCON_L] && (pad.hw_buttons_h[INPUT_HW_SWITCH_JOYCON_L] & INPUT_THUMB_L)) ||
				(pad.hw_connected[INPUT_HW_SWITCH_JOYCON_R] && (pad.hw_buttons_h[INPUT_HW_SWITCH_JOYCON_R] & INPUT_THUMB_L));
		case TURBO_BUTTON_A:
			return (pad.buttons_h & INPUT_BTN_A);
		case TURBO_BUTTON_B:
			return (pad.buttons_h & INPUT_BTN_B);
		case TURBO_BUTTON_X:
			return (pad.buttons_h & INPUT_BTN_X);
		case TURBO_BUTTON_Y:
			return (pad.buttons_h & INPUT_BTN_Y);
		case TURBO_BUTTON_L:
			return (pad.buttons_h & INPUT_TRIGGER_L);
		case TURBO_BUTTON_R:
			return (pad.buttons_h & INPUT_TRIGGER_R);
		case TURBO_BUTTON_ZL:
			return (pad.buttons_h & INPUT_TRIGGER_ZL);
		case TURBO_BUTTON_ZR:
			return (pad.buttons_h & INPUT_TRIGGER_ZR);
		case TURBO_BUTTON_Z: // GC Z (reported as ZR by the generic mapping)
			return (pad.buttons_h & INPUT_TRIGGER_ZR);
		case TURBO_BUTTON_C: // Nunchuk C (reported as L by the generic mapping)
			return (pad.buttons_h & INPUT_TRIGGER_L);
		case TURBO_BUTTON_1:
			return (pad.buttons_h & INPUT_BTN_1);
		case TURBO_BUTTON_2:
			return (pad.buttons_h & INPUT_BTN_2);
		case TURBO_BUTTON_PLUS:
			return (pad.buttons_h & INPUT_BTN_PLUS);
		case TURBO_BUTTON_MINUS:
			return (pad.buttons_h & INPUT_BTN_MINUS);
		case TURBO_BUTTON_L3:
			return (pad.buttons_h & INPUT_THUMB_L);
		case TURBO_BUTTON_R3:
			return (pad.buttons_h & INPUT_THUMB_R);
		default:
			return false;
	}
}

//! The face buttons the right stick stands in for, placed as they are on the controller
static uint32_t RightStickButtons(const InputPadData& data, uint32_t hw)
{
	if (!EmuSettings.mapAbxyRightStick) return 0;

	const float sensitivity = (float)ANALOG_SENSITIVITY / 128.0f;
	uint32_t buttons = 0;

	if (data.hw_substickY[hw] > sensitivity) buttons |= INPUT_BTN_X;
	else if (data.hw_substickY[hw] < -sensitivity) buttons |= INPUT_BTN_B;
	if (data.hw_substickX[hw] < -sensitivity) buttons |= INPUT_BTN_Y;
	else if (data.hw_substickX[hw] > sensitivity) buttons |= INPUT_BTN_A;

	// SDL names the buttons by position, Xbox style
	return hw == INPUT_HW_GAMEPAD ? NintendoLayout(buttons) : buttons;
}

/****************************************************************************
 * DecodeJoy
 *
 * Reads the STATE (not changes) from a controller and reports
 * this STATE (not changes) to VBA
 ****************************************************************************/

//! The keyboard can't stand in for a right stick, so it has its own fast forward key: C
static uint32_t KeyboardTurbo(const InputPadData& data)
{
	return (data.hw_connected[INPUT_HW_KEYBOARD] && EmuSettings.turboModeEnabled &&
		(data.hw_buttons_h[INPUT_HW_KEYBOARD] & INPUT_TRIGGER_ZR)) ? VBA_SPEED : 0;
}

//! What the hardware in `data` holds, through its button mappings
static uint32_t DecodeJoy(const InputPadData& data)
{
	// Get baseline movement (translates unified Analog Sticks to VBA directions)
	uint32_t J = StickMovement(data) | KeyboardTurbo(data);

	if (EmuSettings.turboModeEnabled && IsTurboButtonHeld(data))
		J |= VBA_SPEED;

	// Evaluate Standard Buttons
	for (int i = 0; i < 10; ++i)
	{
		bool button_pressed = false;

		// Check if ANY connected hardware matches the mapping
		for (uint32_t hw = 0; hw < INPUT_HW_MAX; hw++)
		{
			if (!data.hw_connected[hw]) continue;
			uint32_t mapped_btn = btnmap[hw][i];

			if ((data.hw_buttons_h[hw] | RightStickButtons(data, hw)) & mapped_btn) {
				button_pressed = true;
				break;
			}
		}

		if (button_pressed) {
			J |= vbapadmap[i];
		}
	}

	return J;
}

//! What a channel reads as in a game with Wii controls of its own
static uint32_t DecodeWiiControls(unsigned short chan, GameInputFn gameInput)
{
	const InputPadData& data = controller[chan]->getPadData();
	uint32_t J = gameInput(chan) | KeyboardTurbo(data);
	// The handlers know nothing of the keyboard, which keeps its Button Mappings beside them
	if (data.hw_connected[INPUT_HW_KEYBOARD])
		J |= MappedButtons(INPUT_HW_KEYBOARD, data.hw_buttons_h[INPUT_HW_KEYBOARD]);
	return J;
}

//! The hardware of a channel that is in `mask`, as a pad of its own: for a channel split between two players
static InputPadData PadSubset(const InputPadData& all, uint32_t mask)
{
	auto larger = [](float a, float b) { return std::abs(b) > std::abs(a) ? b : a; };
	InputPadData pad;
	for (uint32_t hw = 0; hw < INPUT_HW_MAX; hw++)
	{
		if (!(mask & (1u << hw)) || !all.hw_connected[hw]) continue;
		pad.hw_connected[hw] = true;
		pad.hw_buttons_h[hw] = all.hw_buttons_h[hw];
		pad.buttons_h |= all.hw_buttons_h[hw];
		pad.stickX = larger(pad.stickX, all.hw_stickX[hw]);
		pad.stickY = larger(pad.stickY, all.hw_stickY[hw]);
		pad.hw_substickX[hw] = all.hw_substickX[hw];
		pad.hw_substickY[hw] = all.hw_substickY[hw];
		pad.substickX = larger(pad.substickX, all.hw_substickX[hw]);
		pad.substickY = larger(pad.substickY, all.hw_substickY[hw]);
	}
	return pad;
}

//! Whether this controller has both stick clicks
static bool HasStickClicks(const InputPadData& pad)
{
#if defined(HW_RVL) || defined(HW_DOL)
	(void)pad;
	return false; // the GameCube / Wii input driver reports no stick clicks
#else
	return pad.hw_connected[INPUT_HW_WUPC] || pad.hw_connected[INPUT_HW_DRC] || pad.hw_connected[INPUT_HW_SWITCH_PRO] ||
		pad.hw_connected[INPUT_HW_SWITCH_JOYCONS] || pad.hw_connected[INPUT_HW_GAMEPAD];
#endif
}

//! Whether this controller has both ZL and ZR. A single Joy-Con does not
static bool HasZLAndZR(const InputPadData& pad)
{
	return pad.hw_connected[INPUT_HW_SWITCH_PRO] || pad.hw_connected[INPUT_HW_SWITCH_JOYCONS] ||
		pad.hw_connected[INPUT_HW_CLASSIC] || pad.hw_connected[INPUT_HW_WUPC] ||
		pad.hw_connected[INPUT_HW_DRC] || pad.hw_connected[INPUT_HW_GAMEPAD];
}

//! Whether this controller has both Plus and Minus (Start and Select)
static bool HasPlusAndMinus(const InputPadData& pad)
{
	return pad.hw_connected[INPUT_HW_WIIMOTE] || pad.hw_connected[INPUT_HW_CLASSIC] || HasStickClicks(pad) ||
		pad.hw_connected[INPUT_HW_WUPC] || pad.hw_connected[INPUT_HW_DRC];
}

bool isMenuRequested()
{
	for(int i=0; i<4; i++)
	{
		if (!controller[i]) continue;
		const InputPadData& pad = controller[i]->getPadData();

		bool rightStickLeft = (pad.substickX < -0.55f);
		bool homePressed = (pad.buttons_h & INPUT_BTN_HOME);

		// The keyboard can't make the gamepad combinations, so its menu keys work whatever the setting
		if (pad.hw_connected[INPUT_HW_KEYBOARD] &&
			(pad.hw_buttons_h[INPUT_HW_KEYBOARD] & (INPUT_BTN_ESCAPE | INPUT_BTN_HOME)))
			return true;

		bool lPlusRPlusStart = (pad.buttons_h & INPUT_TRIGGER_L) && (pad.buttons_h & INPUT_TRIGGER_R) && (pad.buttons_h & INPUT_BTN_PLUS);

		// A left Joy-Con on its own has Minus where the others have Plus
		const uint32_t leftJoyConMenu = INPUT_TRIGGER_L | INPUT_TRIGGER_R | INPUT_BTN_MINUS;
		if (pad.hw_connected[INPUT_HW_SWITCH_JOYCON_L] &&
			(pad.hw_buttons_h[INPUT_HW_SWITCH_JOYCON_L] & leftJoyConMenu) == leftJoyConMenu)
			lPlusRPlusStart = true;
		bool oneTwoPlus = (pad.buttons_h & INPUT_BTN_1) && (pad.buttons_h & INPUT_BTN_2) && (pad.buttons_h & INPUT_BTN_PLUS);

		const uint32_t sticks = INPUT_THUMB_L | INPUT_THUMB_R;
		const uint32_t startSelect = INPUT_BTN_PLUS | INPUT_BTN_MINUS;
		const bool l3PlusR3 = (pad.buttons_h & sticks) == sticks;
		const bool plusMinus = (pad.buttons_h & startSelect) == startSelect;
		const uint32_t zTriggers = INPUT_TRIGGER_ZL | INPUT_TRIGGER_ZR;
		const bool zlPlusZr = (pad.buttons_h & zTriggers) == zTriggers;

		// A combination chosen on its own must not lock out a controller that can't make it
		int toggle = EmuSettings.gamepadMenuToggle;
		if ((toggle == GAMEPAD_MENU_TOGGLE_L3R3 && !HasStickClicks(pad)) ||
			(toggle == GAMEPAD_MENU_TOGGLE_PLUSMINUS && !HasPlusAndMinus(pad)) ||
			(toggle == GAMEPAD_MENU_TOGGLE_ZLZR && !HasZLAndZR(pad)))
			toggle = GAMEPAD_MENU_TOGGLE_DEFAULT;

		if (toggle == GAMEPAD_MENU_TOGGLE_HOME_RIGHTSTICK)
		{
			if (rightStickLeft || homePressed) return true;
		}
		else if (toggle == GAMEPAD_MENU_TOGGLE_LRSTART_12PLUS)
		{
			if (lPlusRPlusStart || oneTwoPlus) return true;
		}
		else if (toggle == GAMEPAD_MENU_TOGGLE_L3R3)
		{
			if (l3PlusR3) return true;
		}
		else if (toggle == GAMEPAD_MENU_TOGGLE_PLUSMINUS)
		{
			if (plusMinus) return true;
		}
		else if (toggle == GAMEPAD_MENU_TOGGLE_ZLZR)
		{
			if (zlPlusZr) return true;
		}
		else // All toggle options enabled (Plus+Minus and ZL+ZR are opt-in: games can use them)
		{
			if (rightStickLeft || homePressed || lPlusRPlusStart || oneTwoPlus || l3PlusR3) return true;
		}
	}
	return false;
}

//! Player 1's pointer: from the first of its channels that is pointing
static void UpdatePointer(int places)
{
	bool valid = false;
	for (int c = 0; c < PlayerSeats::COUNT && !valid; c++)
	{
		if (!controller[c]) continue;
		const InputPadData& data = controller[c]->getPadData();
		if (PlayerSeats::PlayerFor(c, false, places) != 0 && !data.hw_connected[INPUT_HW_DRC]) continue;

		// A finger on the touch screen points where it is, whether it taps or drags (the menu's pointer is hidden by a drag)
		const TouchGesture& touch = controller[c]->touch();
		const bool touching = touch.active || touch.ended;
		if (!touching && !data.validPointer) continue;
		CursorX = touching ? touch.x : data.cursor_x;
		CursorY = touching ? touch.y : data.cursor_y;
		valid = true;
	}
	CursorValid = valid;
}

uint32_t GetJoy(int player)
{
	// request to go back to menu
	if (isMenuRequested())
	{
		appRequest = AppRequest::MENU;
		return 0;
	}

	// Each channel adds to the player it is: every one to player 1 in a single-player game. The GamePad is
	// always player 1, so it is read apart from a channel 1 that is someone else
	const int places = GameProfile_PlayersSetup().places;
	if (player == 0)
		UpdatePointer(places);

	// A game's own Wii controls remember things from one frame to the next, so they are read from one channel:
	// whichever of the player's last had a button down
	const GameInputFn gameInput = EmuSettings.wiiControls ? CurrentGameInput() : nullptr;
	static int lastUsed[PlayerSeats::COUNT];
	int wiiChan = -1;

	uint32_t J = 0;
	for (int c = 0; c < PlayerSeats::COUNT; c++)
	{
		if (!controller[c]) continue;
		const InputPadData& data = controller[c]->getPadData();
		bool connected = false;
		for (uint32_t hw = 0; hw < INPUT_HW_MAX; hw++)
			connected = connected || data.hw_connected[hw];
		if (!connected) continue;

		const bool mine = PlayerSeats::PlayerFor(c, false, places) == player;
		const bool split = PlayerSeats::PlayerFor(c, false, places) != 0 && data.hw_connected[INPUT_HW_DRC];

		if (split)
		{
			if (player == 0)
				J |= DecodeJoy(PadSubset(data, 1u << INPUT_HW_DRC));
			else if (mine)
				J |= DecodeJoy(PadSubset(data, ~(1u << INPUT_HW_DRC)));
		}
		else if (mine && gameInput)
		{
			if (wiiChan < 0 || data.buttons_h)
				wiiChan = c;
			if (data.buttons_h)
				lastUsed[player] = c;
		}
		else if (mine)
		{
			J |= DecodeJoy(data);
		}
	}

	if (wiiChan >= 0)
	{
		// with nothing down, stay with the one used last
		const int last = lastUsed[player];
		if (!controller[wiiChan]->getPadData().buttons_h && controller[last] &&
			PlayerSeats::PlayerFor(last, false, places) == player)
			wiiChan = last;
		J |= DecodeWiiControls(wiiChan, gameInput);
	}

	// don't allow up+down or left+right
	if ((J & 48) == 48)
		J &= ~16;
	if ((J & 192) == 192)
		J &= ~128;

	return J;
}
