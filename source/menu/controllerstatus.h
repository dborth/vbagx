/****************************************************************************
 * Visual Boy Advance GX
 *
 * Daryl Borth 2026
 * 
 * controllerstatus.h
 *
 * The controller strip at the bottom left of the game menu: an icon for what
 * is connected on each of the four channels, with its battery below, and the
 * GamePad on its own at the far left: always on Wii U, and on Wii only while a
 * GamePad is connected (the other columns close up when it isn't).
 *
 *   ControllerStatus status(trigA);
 *   status.setPlaces(2);               // how many players the game takes
 *   status.appendTo(window);
 *   ...
 *   status.update();                   // every frame
 *   if(status.clicked())               // was the Players button chosen?
 *
 * The whole strip is the "Players" button. P1 to P4 show the controller playing
 * as each (see playerseats.h); only as many places as the game takes are shown.
 *
 * A Classic Controller, Pro Controller or Nunchuk is shown instead of the
 * Wiimote it rides on, with that Wiimote's battery below it. Controllers that
 * have no battery to report (GameCube pads) show the icon alone.
 ***************************************************************************/
#pragma once
#ifndef HW_DOL

#include <stdio.h>
#include <string>
#include <vector>
#include "../playerseats.h"
#include "menu.h"

//!A battery: a 1px casing and nub with up to four bars, drawn as one element so every edge can be put on a
//!whole framebuffer pixel. On a 16:9 Wii a design unit is 0.75 pixels wide, so parts laid out in units
//!would land between pixels and smear. Everywhere else the layout is in units, unchanged.
class BatteryGlyph : public GuiElement
{
	public:
		static const int BODY_W = 23, BODY_H = 9;
		static const int NUB_W = 2;

		BatteryGlyph() : bars(0), tint{255, 255, 255, 255}
		{
			width = BODY_W + NUB_W;
			height = BODY_H;
		}

		//!\param lit Number of bars to show, 0 to 4
		void set(int lit, PixelColor color)
		{
			bars = lit;
			tint = color;
		}

		void draw() override
		{
			if(!isVisible())
				return;

			ViewTransform view; // identity: one pixel per unit
#ifdef HW_RVL
			view = platform->getVideo()->getView();
#endif
			const int border = atLeastOne(view.scaleX); // also the gap between casing and bars
			const int borderY = atLeastOne(view.scaleY);
			const int segW = atLeastOne(4 * view.scaleX);
			const int segGap = atLeastOne(view.scaleX);
			const int segH = atLeastOne(5 * view.scaleY);
			const int nubW = atLeastOne(NUB_W * view.scaleX);
			const int bodyW = 4 * border + 4 * segW + 3 * segGap;
			const int bodyH = 4 * borderY + segH;
			int nubH = atLeastOne(3 * view.scaleY);
			if((bodyH - nubH) % 2)
				nubH++; // same parity as the casing, so it centers

			const int left = (int)floorf(view.x + (getLeft() + width * 0.5f) * view.scaleX - (bodyW + nubW) * 0.5f + 0.5f);
			const int top = (int)floorf(view.y + getTop() * view.scaleY + 0.5f);

			PixelColor c = tint;
			c.a = (uint8_t)(c.a * getAlpha() / 255);

			rect(view, left, top, bodyW, borderY, c);
			rect(view, left, top + bodyH - borderY, bodyW, borderY, c);
			rect(view, left, top + borderY, border, bodyH - 2 * borderY, c);
			rect(view, left + bodyW - border, top + borderY, border, bodyH - 2 * borderY, c);
			rect(view, left + bodyW, top + (bodyH - nubH) / 2, nubW, nubH, c);
			for(int i = 0; i < bars; i++)
				rect(view, left + 2 * border + i * (segW + segGap), top + 2 * borderY, segW, segH, c);

			updateEffects();
		}

	private:
		static int atLeastOne(float pixels)
		{
			const int p = (int)(pixels + 0.5f);
			return p < 1 ? 1 : p;
		}

		//!Draws a rectangle given in framebuffer pixels
		static void rect(const ViewTransform& view, int x, int y, int w, int h, PixelColor c)
		{
			const float x0 = (x - view.x) / view.scaleX, x1 = (x + w - view.x) / view.scaleX;
			const float y0 = (y - view.y) / view.scaleY, y1 = (y + h - view.y) / view.scaleY;
			const MeshVertex v[6] = {
				{x0, y0, c}, {x1, y0, c}, {x1, y1, c},
				{x0, y0, c}, {x1, y1, c}, {x0, y1, c}
			};
			platform->getVideo()->getImageRenderer()->drawMesh(v, 6);
		}

		int bars;
		PixelColor tint;
};

//!A connected controller, as the Players panel lists it
struct PlayerController
{
	int channel;
	GuiImageData * icon;
	std::string name;
	std::string detail;		//!< its battery, or empty
};

class ControllerStatus
{
	public:
		static const int SLOTS = 4;

		ControllerStatus(GuiTrigger * trig) :
			iconGamepad(controller_gamepad_png),
			iconWiimote(controller_wiimote_png),
			iconNunchuk(controller_nunchuk_png),
			iconClassic(controller_classic_png),
			iconPro(controller_wiiupro_png),
			iconGameCube(controller_gamecube_png),
			iconCharging(controller_charging_png),
#ifdef __linux__
			iconSdlPad(controller_xbox_generic_png),
#endif
#ifdef __SWITCH__
			iconSwitchPro(controller_switch_pro_png),
			iconJoyCons(controller_joycons_png),
			iconJoyConLeft(controller_joycon_left_png),
			iconJoyConRight(controller_joycon_right_png),
#endif
			screenW(platform->getVideo()->getScreenWidth()),
			numBadges(0),
			drcColumn(DRC_ALWAYS),
			divider(nullptr),
			places(SLOTS),
			frame(100, FRAME_H),
			chip(100, FRAME_H),
			caption("Players", 13, (PixelColor){255, 255, 255, 255})
		{
			// badge[0] is the GamePad, badge[1..4] are P1-P4
			badge[numBadges++] = new Badge(nullptr, screenW);
			for(int i = 0; i < SLOTS; i++)
			{
				char txt[3];
				sprintf(txt, "P%d", i + 1);
				badge[numBadges++] = new Badge(txt, screenW);
			}
			chip.setImage(&frame);
			chip.setTrigger(trig);
			chip.setAlignment(ALIGN_H::LEFT, ALIGN_V::BOTTOM);
			caption.setAlignment(ALIGN_H::LEFT, ALIGN_V::BOTTOM);

			divider = new GuiShape(1, DIVIDER_H);
			divider->setPaint(GuiPaint().color(MenuRGBA(255, 255, 255, 80)));
			divider->setAlignment(ALIGN_H::CENTRE, ALIGN_V::BOTTOM);

			layout(drcColumn);
			for(int i = 0; i < numBadges; i++)
				apply(*badge[i], NONE, -1, false);
			if(!drcColumn)
				hide(*badge[0]);
		}

		~ControllerStatus()
		{
			for(int i = 0; i < numBadges; i++)
				delete badge[i];
			delete divider;
		}
		ControllerStatus(const ControllerStatus&) = delete;
		ControllerStatus& operator=(const ControllerStatus&) = delete;

		//!How many players the game takes (1 to 4): the places beyond are not shown
		void setPlaces(int n)
		{
			if(n == places)
				return;
			places = n;
			layout(drcColumn);
		}

		//!The button itself, to put the selection back on it
		GuiButton& button() { return chip; }

		void appendTo(GuiWindow& w)
		{
			w.append(&chip);
			w.append(&caption);
			w.append(divider);
			for(int i = 0; i < numBadges; i++)
				badge[i]->appendTo(w);
		}

		//!Applies an effect (slide in/out) to every part
		void setEffect(int effect, int amount)
		{
			chip.setEffect(effect, amount);
			caption.setEffect(effect, amount);
			divider->setEffect(effect, amount);
			for(int i = 0; i < numBadges; i++)
				badge[i]->setEffect(effect, amount);
		}

		//!Reads the controllers and updates what is shown. Cheap when nothing changed.
		void update()
		{
			// the GamePad is always channel 0's DRC profile; it has its own column
			const InputPadData& drc = controller[0]->getPadData();
#ifdef __linux__
			// A handheld's own controls take that column. They are not a player: they ride on channel 0
			// beside any external pad, and show the machine's battery, plugged in when it is charging
			const bool here = drc.handheld;
			const uint32_t gamepadLevel = drc.handheld_battery_level;
			const bool gamepadCharging = drc.handheld_charging;
#else
			const bool here = drc.hw_connected[INPUT_HW_DRC];
			const uint32_t gamepadLevel = drc.hw_battery_level[INPUT_HW_DRC];
			const bool gamepadCharging = drc.hw_charging[INPUT_HW_DRC];
#endif
			const bool column = DRC_ALWAYS || here;
			if(column != drcColumn)
				layout(column);
			leftSlot = Slot(here ? GAMEPAD : NONE, here ? Segments(gamepadLevel) : -1, here && gamepadCharging);
			if(column)
				apply(*badge[0], here ? GAMEPAD : NONE, here ? Segments(gamepadLevel) : -1, here && gamepadCharging);
			else
				hide(*badge[0]);

			for(int i = 0; i < SLOTS; i++)
			{
				const InputPadData& pad = controller[i]->getPadData();
				Kind kind = NONE;
				if(pad.hw_connected[INPUT_HW_SWITCH_PRO]) kind = SWITCH_PRO;
				else if(pad.hw_connected[INPUT_HW_SWITCH_JOYCONS]) kind = JOYCONS;	// a pair, or handheld
				else if(pad.hw_connected[INPUT_HW_SWITCH_JOYCON_L]) kind = JOYCON_L;
				else if(pad.hw_connected[INPUT_HW_SWITCH_JOYCON_R]) kind = JOYCON_R;
				else if(pad.hw_connected[INPUT_HW_WUPC]) kind = PRO;
				else if(pad.hw_connected[INPUT_HW_CLASSIC]) kind = CLASSIC;
				else if(pad.hw_connected[INPUT_HW_NUNCHUK]) kind = NUNCHUK;
				else if(pad.hw_connected[INPUT_HW_WIIMOTE]) kind = WIIMOTE;
				else if(pad.hw_connected[INPUT_HW_GAMECUBE]) kind = GAMECUBE;
#ifdef __linux__
				// Any external SDL gamepad has the generic Xbox look. The handheld's own controls have the
				// GamePad column and the keyboard has no badge
				else if(pad.external_pad) kind = SDL_PAD;
#endif

				// Every Wiimote-based controller reports the battery of the Wiimote it rides on
				bool hasBattery = (kind == WIIMOTE || kind == NUNCHUK || kind == CLASSIC || kind == PRO);
				int batteryHw = INPUT_HW_WIIMOTE;
				bool charging = false;
#ifdef __SWITCH__
				// A Switch controller reports its own battery (the lower of the two, for a pair)
				if(kind >= SWITCH_PRO && kind <= JOYCON_R)
				{
					hasBattery = true;
					batteryHw = (kind == SWITCH_PRO) ? INPUT_HW_SWITCH_PRO : (kind == JOYCONS) ? INPUT_HW_SWITCH_JOYCONS :
						(kind == JOYCON_L) ? INPUT_HW_SWITCH_JOYCON_L : INPUT_HW_SWITCH_JOYCON_R;
					charging = pad.hw_charging[batteryHw];
				}
#endif
#ifdef __linux__
				if(pad.external_pad && kind == SDL_PAD)
				{
					// SDL says nothing about the battery of a wired pad: level 0 with no charge is no information
					batteryHw = INPUT_HW_GAMEPAD;
					charging = pad.hw_charging[batteryHw];
					hasBattery = pad.hw_battery_level[batteryHw] > 0 || charging;
				}
#endif
				slots[i] = Slot(kind, hasBattery ? Segments(pad.hw_battery_level[batteryHw]) : -1, charging);
			}
		
			showPlaces();
			paintFrame();
		}

//!Whether the Players button was chosen
		bool clicked()
		{
			return chip.getState() == STATE::CLICKED;
		}

		//!The connected controllers, in channel order. Valid after update()
		std::vector<PlayerController> roster()
		{
			std::vector<PlayerController> list;
			for(int i = 0; i < SLOTS; i++)
			{
				Slot slot = slots[i];
				// channel 0 always exists for the application: the left slot's controller, or the keyboard
				if(slot.kind == NONE && i == 0)
					slot = leftSlot;
				if(slot.kind == NONE && i != 0)
					continue;
				PlayerController c;
				c.channel = i;
				c.icon = slot.kind == NONE ? nullptr : IconFor(slot.kind);
				c.name = std::string(Tr(NameFor(slot.kind))) + " " + std::to_string(i + 1);
				if(slot.charging)
					c.detail = Tr("Charging");
				else if(slot.segs >= 0)
					c.detail = std::string(Tr("Battery")) + " " + std::to_string(slot.segs * 25) + "%";
				list.push_back(c);
			}
			return list;
		}

	private:
enum Kind { NONE, GAMEPAD, WIIMOTE, NUNCHUK, CLASSIC, PRO, GAMECUBE, SWITCH_PRO, JOYCONS, JOYCON_L, JOYCON_R, SDL_PAD };
		//!What one badge shows
		struct Slot
		{
			Kind kind;
			int segs;			// battery segments, -1 = no battery
			bool charging;
			Slot(Kind k = NONE, int s = -1, bool c = false) : kind(k), segs(s), charging(c) {}
		};

		static const int HIDDEN = -2;			// Badge::key of a badge that is off screen

		// Layout, in design-canvas pixels. Distances are from the bottom of the screen.
		static const int LEFT_MARGIN = 26;		// left edge of the first column
		static const int PITCH = 42;			// column width: the widest icons are 40
		static const int GAP = 6;				// extra space either side of the divider
		static const int ICON_BOX_H = 30;		// icons are centered in a box this tall...
		static const int ICON_BOX_BOTTOM = 58;	// ...whose bottom edge is this high
		static const int BATTERY_CY = 44;		// battery's vertical center
		static const int LABEL_BOTTOM = 20;
		static const int DIVIDER_H = 64;
		static const int DIVIDER_BOTTOM = 22;
		static const int FRAME_H = 96, FRAME_BOTTOM = 10, FRAME_PAD = 8, FRAME_MIN_W = 84;
		static const int CAPTION_BOTTOM = 87;

		// Battery (see BatteryGlyph)
		static const int BODY_W = BatteryGlyph::BODY_W, BODY_H = BatteryGlyph::BODY_H;
		static const int BATT_LEFT = -12;		// casing's left edge, from the column center (23 + nub 2 = 25 wide)
		static const int BATT_BOTTOM = BATTERY_CY - BODY_H / 2;

#ifdef __WIIU__
		static const bool DRC_ALWAYS = true;		// the Wii U GamePad column is always there
#else
		static const bool DRC_ALWAYS = false;	// on Wii it only exists while a GamePad is connected
#endif

		static int Segments(uint32_t level)
		{
			int s = (int)(level * 4 / 100);
			return s > 4 ? 4 : s;
		}

		static PixelColor White(int a = 255) { return MenuRGBA(255, 255, 255, a); }
		static PixelColor Amber() { return MenuRGBA(255, 201, 51); }

		struct Badge
		{
			int cx;
			int key;				// what is shown now, so unchanged frames cost nothing
			bool hasLabel;
			int screenW;
			GuiImage icon;
			GuiImage bolt;
			GuiShape ring;			// placeholder for an empty slot
			BatteryGlyph battery;
			GuiText * label;

			Badge(const char * text, int sw) :
				cx(0), key(-1), hasLabel(text != nullptr), screenW(sw),
				ring(12, 12),
				label(nullptr)
			{
				ring.setShape(SHAPE::ELLIPSE);
				ring.setPaint(GuiPaint().stroke(1.0f, White(90)));

				if(hasLabel)
					label = new GuiText(text, 15, White());
			}
			~Badge()
			{
				delete label;
			}

			//!Centers an element on a column (odd widths round the left edge down)
			void place(GuiElement * e, int centerX, int bottom)
			{
				e->setAlignment(ALIGN_H::CENTRE, ALIGN_V::BOTTOM);
				e->setPosition(centerX - screenW / 2, -bottom);
			}

			//!Puts an element's left/bottom edge on exact pixels
			void placeAt(GuiElement * e, int left, int bottom)
			{
				e->setAlignment(ALIGN_H::LEFT, ALIGN_V::BOTTOM);
				e->setPosition(left, -bottom);
			}

			//!Moves the badge to a column. The icon and bolt are placed by apply().
			void setCenter(int centerX)
			{
				cx = centerX;
				place(&ring, cx, ICON_BOX_BOTTOM + ICON_BOX_H / 2 - 6);

				placeAt(&battery, cx + BATT_LEFT, BATT_BOTTOM);
				if(label)
					place(label, cx, LABEL_BOTTOM);
			}

			void appendTo(GuiWindow& w)
			{
				w.append(&ring);
				w.append(&icon);
				w.append(&battery);
				w.append(&bolt);
				if(label) w.append(label);
			}

			void setEffect(int effect, int amount)
			{
				ring.setEffect(effect, amount);
				icon.setEffect(effect, amount);
				battery.setEffect(effect, amount);
				bolt.setEffect(effect, amount);
				if(label) label->setEffect(effect, amount);
			}
		};

		GuiImageData * IconFor(Kind kind)
		{
			GuiImageData * data = &iconWiimote;
				switch(kind)
				{
					case GAMEPAD: data = &iconGamepad; break;
#ifdef __linux__
					case SDL_PAD: data = &iconSdlPad; break;
#endif
					case NUNCHUK: data = &iconNunchuk; break;
					case CLASSIC: data = &iconClassic; break;
					case PRO: data = &iconPro; break;
					case GAMECUBE: data = &iconGameCube; break;
#ifdef __SWITCH__
					case SWITCH_PRO: data = &iconSwitchPro; break;
					case JOYCONS: data = &iconJoyCons; break;
					case JOYCON_L: data = &iconJoyConLeft; break;
					case JOYCON_R: data = &iconJoyConRight; break;
#endif
					default: break;
				}
			return data;
		}

		static const char * NameFor(Kind kind)
		{
			switch(kind)
			{
				case GAMEPAD: return "GamePad";
				case WIIMOTE: return "Wii Remote";
				case NUNCHUK: return "Nunchuk";
				case CLASSIC: return "Classic Controller";
				case PRO: return "Pro Controller";
				case GAMECUBE: return "GameCube Controller";
				case SWITCH_PRO: return "Pro Controller";
				case JOYCONS: case JOYCON_L: case JOYCON_R: return "Joy-Con";
				default: return "Controller";
			}
		}

		void apply(Badge& b, const Slot& slot) { apply(b, slot.kind, slot.segs, slot.charging); }

		//!Lays the columns out, with or without the GamePad column at the left
		void layout(bool drc)
		{
			drcColumn = drc;
			// On a 640 wide canvas the extra column would push P4 into the Main Menu button, so tighten up
			const int pitch = (drc && screenW < 700) ? 38 : PITCH;
			int x = LEFT_MARGIN;
			badge[0]->setCenter(x + pitch / 2);
			if(drc)
				x += pitch + GAP;
			for(int i = 0; i < SLOTS; i++)
				badge[1 + i]->setCenter(x + pitch / 2 + i * pitch);
			const int width = std::max((int)FRAME_MIN_W, x + places * pitch - LEFT_MARGIN + 2 * FRAME_PAD);
			frame.setSize(width, FRAME_H);
			chip.setSize(width, FRAME_H);
			chip.setPosition(LEFT_MARGIN - FRAME_PAD, -FRAME_BOTTOM);
			caption.setPosition(LEFT_MARGIN, -CAPTION_BOTTOM);
			paintFrame();
			divider->setVisible(drc);
			divider->setPosition(x - GAP / 2 - screenW / 2, -DIVIDER_BOTTOM);
			for(int i = 0; i < numBadges; i++)	// everything moved: have apply() redo it all
				badge[i]->key = -1;
		}

		//!The frame brightens while the button is selected
		void paintFrame()
		{
			const STATE state = chip.getState();
			const bool lit = state == STATE::SELECTED || state == STATE::HELD;
			frame.setPaint(GuiPaint().color(White(lit ? 55 : 16)).stroke(lit ? 2.0f : 1.0f, White(lit ? 255 : 100)));
		}

		//!Puts each channel's controller under the player it is
		void showPlaces()
		{
			for(int p = 0; p < SLOTS; p++)
			{
				Badge & b = *badge[1 + p];
				if(p >= places)
				{
					hide(b);
					continue;
				}
				const int ch = PlayerSeats::ChannelFor(p);
				Slot slot = ch >= 0 ? slots[ch] : Slot();
				if(ch == 0 && slot.kind == NONE)
					slot = leftSlot;
				apply(b, slot);
			}
		}

		//!Takes a badge off screen entirely (the GamePad column on a Wii with no GamePad)
		void hide(Badge& b)
		{
			if(b.key == HIDDEN)
				return;
			b.key = HIDDEN;
			b.ring.setVisible(false);
			b.icon.setVisible(false);
			b.battery.setVisible(false);
			b.bolt.setVisible(false);
			if(b.label) b.label->setVisible(false);
		}

		//!Shows `kind` with `segs` battery segments (-1 = no battery shown), or the charging look
		void apply(Badge& b, Kind kind, int segs, bool charging)
		{
			const int key = kind | ((segs + 1) << 4) | (charging << 8);
			if(key == b.key)
				return;
			b.key = key;

			const bool present = (kind != NONE);
			b.ring.setVisible(!present);
			b.icon.setVisible(present);
			if(b.label)
			{
				b.label->setVisible(true);
				b.label->setAlpha(present ? 255 : 90);
			}

			if(present)
			{
				b.icon.setImage(IconFor(kind));
				b.place(&b.icon, b.cx, ICON_BOX_BOTTOM + (ICON_BOX_H - b.icon.getHeight()) / 2);
			}

			const bool showBattery = present && (segs >= 0 || charging);
			const int lit = charging ? 4 : segs;
			const PixelColor tint = (!charging && segs <= 1) ? Amber() : White(); // low or empty
			b.battery.setVisible(showBattery);
			if(showBattery)
				b.battery.set(lit, tint);
			b.bolt.setVisible(showBattery && charging);
			if(showBattery && charging)
			{
				b.bolt.setImage(&iconCharging);
				// centered on the casing by whole pixels (it is taller than the casing, so it overhangs evenly)
				b.placeAt(&b.bolt, b.cx + BATT_LEFT + (BODY_W - b.bolt.getWidth()) / 2, BATT_BOTTOM + (BODY_H - b.bolt.getHeight()) / 2);
			}
		}

		GuiImageData iconGamepad, iconWiimote, iconNunchuk, iconClassic, iconPro, iconGameCube, iconCharging;
#ifdef __linux__
		GuiImageData iconSdlPad;	// any SDL gamepad
#endif
#ifdef __SWITCH__
		GuiImageData iconSwitchPro, iconJoyCons, iconJoyConLeft, iconJoyConRight;
#endif
		int screenW;
		int numBadges;
		bool drcColumn;				// whether the GamePad column is laid out
		Badge * badge[SLOTS + 1];	// the GamePad first, then P1-P4
		GuiShape * divider;
		int places;
		GuiShape frame;
		GuiButton chip;			// the whole strip
		GuiText caption;
		Slot slots[SLOTS];		// by channel
		Slot leftSlot;
};

#endif
