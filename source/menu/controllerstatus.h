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
 * GamePad is connected (the other columns close up when it isn't). There are no
 * player labels: the column is the player.
 *
 * In a game for two or more, a button with two arrows follows the columns
 * whenever a controller can change player. It opens the Players panel.
 ***************************************************************************/
#pragma once
#ifndef HW_DOL

#include <stdio.h>
#include <string>
#include <vector>
#include "../playerseats.h"
#include "menu.h"
#include "playerspanel.h"

//!A battery: a 1px casing and nub with up to four bars, drawn as one element so every edge can be put on a
//!whole pixel. A design unit is rarely a whole number of pixels (0.75 wide on a 16:9 Wii, 1.5 at 720p),
//!so parts laid out in units would smear, or come out with uneven gaps. Each part is given a whole size for
//!the output it is drawn on, and the Wii U draws it separately for the TV and the GamePad.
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

			VideoDriver * video = platform->getVideo();
			for(int i = 0; i < video->getOutputCount(); i++)
			{
				video->setDrawOutput(i);
				drawOn(video->getOutputView(i));
			}
			video->setDrawOutput(VideoDriver::ALL_OUTPUTS);

			updateEffects();
		}

	private:
		//!Draws the battery in one output's pixels
		void drawOn(const ViewTransform& view)
		{
			// the casing is as thick as the gaps: between casing and bars, and between bars
			const int border = atLeastOne(view.scaleX);
			const int borderY = atLeastOne(view.scaleY);
			// the bars take what is left, to keep the whole as near its design size as whole pixels allow
			const int segW = atLeastOne((BODY_W * view.scaleX - 7 * border) / 4);
			const int segH = atLeastOne(BODY_H * view.scaleY - 4 * borderY);
			const int nubW = atLeastOne(NUB_W * view.scaleX);
			const int bodyW = 7 * border + 4 * segW;
			const int bodyH = 4 * borderY + segH;
			int nubH = atLeastOne(3 * view.scaleY);
			if((bodyH - nubH) % 2)
				nubH++; // same parity as the casing, so it centers

			const int left = (int)floorf(view.x + (getLeft() + width * 0.5f) * view.scaleX - (bodyW + nubW) * 0.5f + 0.5f);
			const int top = (int)floorf(view.y + (getTop() + height * 0.5f) * view.scaleY - bodyH * 0.5f + 0.5f);

			PixelColor c = tint;
			c.a = (uint8_t)(c.a * getAlpha() / 255);

			rect(view, left, top, bodyW, borderY, c);
			rect(view, left, top + bodyH - borderY, bodyW, borderY, c);
			rect(view, left, top + borderY, border, bodyH - 2 * borderY, c);
			rect(view, left + bodyW - border, top + borderY, border, bodyH - 2 * borderY, c);
			rect(view, left + bodyW, top + (bodyH - nubH) / 2, nubW, nubH, c);
			for(int i = 0; i < bars; i++)
				rect(view, left + 2 * border + i * (segW + border), top + 2 * borderY, segW, segH, c);
		}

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
	int segs;				//!< battery segments, -1 = none to show
	bool charging;
	bool pressed;			//!< a button other than a direction is down
};

//!The arrows button's icon: one arrow each way, anti-aliased, centered in the box it is given
class SwapArrows : public GuiElement
{
	public:
		SwapArrows(int size) : color{255, 255, 255, 255}, meshFeather(-1.0f) { width = size; height = size; }
		void setColor(PixelColor c) { color = c; }

		void draw() override
		{
			if(!isVisible())
				return;
			const float scale = platform->getVideo()->getUIScale();
			const float feather = scale > 0.0f ? 1.0f / scale : 1.0f;
			if(feather != meshFeather)
				build(feather);

			const float cx = getLeft() + width / 2.0f, cy = getTop() + height / 2.0f;
			const int a = getAlpha() * color.a / 255;
			scratch = mesh.vertices();
			for(MeshVertex& v : scratch)
			{
				v.x += cx;
				v.y += cy;
				// the mesh is white: its alpha is the anti-aliasing
				v.c = PixelColor{ color.r, color.g, color.b, (uint8_t)((v.c.a * a + 127) / 255) };
			}
			platform->getVideo()->getImageRenderer()->drawMesh(scratch.data(), scratch.size());
			updateEffects();
		}

	private:
		void build(float feather)
		{
			// the upper arrow, pointing right, around the center; the lower one is it turned half way round
			static const float arrow[7][2] = { {-9, -6}, {2, -6}, {2, -8.5f}, {9, -4.5f}, {2, -0.5f}, {2, -3}, {-9, -3} };
			mesh = GuiMesh(feather);
			for(int turn = 1; turn >= -1; turn -= 2)
			{
				std::vector<GuiPoint> pts;
				for(int i = 0; i < 7; i++)
					pts.push_back(GuiPoint{ arrow[i][0] * turn, arrow[i][1] * turn });
				mesh.addPolygon(pts, GuiFill::solid(PixelColor{ 255, 255, 255, 255 }));
			}
			meshFeather = feather;
		}

		PixelColor color;
		float meshFeather;
		GuiMesh mesh;
		std::vector<MeshVertex> scratch;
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
			places(2),
			notice(false),
			gamePad(false),
			swapBtn(SWAP, SWAP),
			disc(SWAP, SWAP),
			arrows(SWAP)
		{
			// badge[0] is the GamePad, badge[1..4] are players 1 to 4
			for(int i = 0; i <= SLOTS; i++)
				badge[numBadges++] = new Badge(screenW);
			disc.setShape(SHAPE::ELLIPSE);
			swapBtn.setImage(&disc);
			swapBtn.setIcon(&arrows);
			swapBtn.setTrigger(trig);
			swapBtn.setAlignment(ALIGN_H::LEFT, ALIGN_V::BOTTOM);

			layout(drcColumn);
			for(int i = 0; i < numBadges; i++)
				apply(*badge[i], NONE, -1, false);
			if(!drcColumn)
				hide(*badge[0]);
			showSwap(false);
		}

		~ControllerStatus()
		{
			for(int i = 0; i < numBadges; i++)
				delete badge[i];
		}
		ControllerStatus(const ControllerStatus&) = delete;
		ControllerStatus& operator=(const ControllerStatus&) = delete;

		//!What the game allows: how many players, and whether there is something to say about it
		void setSetup(const PlayersSetup& setup)
		{
			places = setup.places;
			notice = setup.notice != nullptr;
		}

		//!The button itself, to put the selection back on it
		GuiButton& button() { return swapBtn; }

		void appendTo(GuiWindow& w)
		{
			for(int i = 0; i < numBadges; i++)
				badge[i]->appendTo(w);
			w.append(&swapBtn);
		}

		//!Applies an effect (slide in/out) to every part
		void setEffect(int effect, int amount)
		{
			for(int i = 0; i < numBadges; i++)
				badge[i]->setEffect(effect, amount);
			swapBtn.setEffect(effect, amount);
		}

		//!The player the controller on `channel` would become, one step left or right; -1 if it cannot
		int stepTarget(int channel, int dir) const
		{
			int to = playerMapping[channel] + dir;
			if(dir < 0 && to >= places)
				to = places - 1;
			bool connected[SLOTS];
			for(int i = 0; i < SLOTS; i++)
				connected[i] = slots[i].kind != NONE;
			return PlayerSeats::CanMove(channel, to, places, connected, gamePad) ? to : -1;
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
			gamePad = drc.hw_connected[INPUT_HW_DRC];
			const bool column = DRC_ALWAYS || here;
			if(column != drcColumn)
				layout(column);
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

			bool movable = false;
			for(int i = 0; i < SLOTS; i++)
				movable = movable || stepTarget(i, -1) >= 0 || stepTarget(i, 1) >= 0;
			showSwap(movable || notice);	// a notice can be how a game gets its second place
		}

//!Whether the Players button was chosen
		bool clicked()
		{
			return swapBtn.getState() == STATE::CLICKED;
		}

		//!The connected controllers, in channel order. Valid after update()
		std::vector<PlayerController> roster()
		{
			std::vector<PlayerController> list;
			const uint32_t directions = INPUT_BTN_UP | INPUT_BTN_DOWN | INPUT_BTN_LEFT | INPUT_BTN_RIGHT;
			for(int i = 0; i < SLOTS; i++)
			{
				const Slot& slot = slots[i];
				if(slot.kind == NONE)
					continue;
				PlayerController c;
				c.channel = i;
				c.icon = PanelIconFor(slot.kind);
				c.name = Tr(NameFor(slot.kind));
#ifdef __linux__
				c.name += " " + std::to_string(i + 1); // no lights to tell two alike apart
#endif
				c.segs = slot.segs;
				c.charging = slot.charging;
				c.pressed = (controller[i]->getPadData().buttons_h & ~directions) != 0;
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
		static const int GAP = 6;				// extra space between the left column and the players'
		static const int ICON_BOX_H = 30;		// icons are centered in a box this tall...
		static const int ICON_BOX_BOTTOM = 58;	// ...whose bottom edge is this high
		static const int BATTERY_CY = 44;		// battery's vertical center
		static const int SWAP = 34, SWAP_CY = 73;	// the arrows button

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
			int screenW;
			GuiImage icon;
			GuiImage bolt;
			GuiShape ring;			// placeholder for an empty slot
			BatteryGlyph battery;

			Badge(int sw) :
				cx(0), key(-1), screenW(sw), ring(12, 12)
			{
				ring.setShape(SHAPE::ELLIPSE);
				ring.setPaint(GuiPaint().stroke(1.0f, White(90)));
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
			}

			void appendTo(GuiWindow& w)
			{
				w.append(&ring);
				w.append(&icon);
				w.append(&battery);
				w.append(&bolt);
			}

			void setEffect(int effect, int amount)
			{
				ring.setEffect(effect, amount);
				icon.setEffect(effect, amount);
				battery.setEffect(effect, amount);
				bolt.setEffect(effect, amount);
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

		//!The panel is white, so it has its own black icons (the strip's are white)
		GuiImageData * PanelIconFor(Kind kind)
		{
			switch(kind)
			{
#ifdef __linux__
				case SDL_PAD: return &darkSdlPad;
#endif
				case NUNCHUK: return &darkNunchuk;
				case CLASSIC: return &darkClassic;
				case PRO: return &darkPro;
				case GAMECUBE: return &darkGameCube;
#ifdef __SWITCH__
				case SWITCH_PRO: return &darkSwitchPro;
				case JOYCONS: return &darkJoyCons;
				case JOYCON_L: return &darkJoyConLeft;
				case JOYCON_R: return &darkJoyConRight;
#endif
				default: return &darkWiimote;
			}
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
			const bool tight = drc && screenW < 700;
			const int pitch = tight ? 38 : PITCH;
			int x = tight ? LEFT_MARGIN - 6 : LEFT_MARGIN;
			badge[0]->setCenter(x + pitch / 2);
			if(drc)
				x += pitch + GAP;
			for(int i = 0; i < SLOTS; i++)
				badge[1 + i]->setCenter(x + pitch / 2 + i * pitch);
			// the arrows button follows the last column
			// (2 in from the column's edge: icons seldom fill it, and Main Menu is close on a 640 wide canvas)
			swapBtn.setPosition(x + SLOTS * pitch - 2, -(SWAP_CY - SWAP / 2));
			for(int i = 0; i < numBadges; i++)	// everything moved: have apply() redo it all
				badge[i]->key = -1;
		}

		//!Only the arrows change when the button is selected: white on a white disc turns them blue
		void showSwap(bool visible)
		{
			swapBtn.setVisible(visible);
			if(!visible)
				swapBtn.setState(STATE::DISABLED);
			else if(swapBtn.getState() == STATE::DISABLED)
				swapBtn.setState(STATE::DEFAULT);
			const STATE state = swapBtn.getState();
			const bool lit = state == STATE::SELECTED || state == STATE::HELD;
			disc.setPaint(GuiPaint().color(White(lit ? 255 : 0)));
			arrows.setColor(lit ? MenuPaletteCurrent().accent : White());
		}

		//!Puts each controller in its player's column; in a single-player game, in its channel's
		void showPlaces()
		{
			for(int p = 0; p < SLOTS; p++)
			{
				const int ch = places < 2 ? p : PlayerSeats::ChannelFor(p);
				Slot slot = ch >= 0 ? slots[ch] : Slot();
				apply(*badge[1 + p], slot);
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
		GuiImageData darkWiimote{controller_wiimote_black_png}, darkNunchuk{controller_nunchuk_black_png},
			darkClassic{controller_classic_black_png}, darkPro{controller_wiiupro_black_png},
			darkGameCube{controller_gamecube_black_png};
#ifdef __linux__
		GuiImageData darkSdlPad{controller_xbox_generic_black_png};
#endif
#ifdef __SWITCH__
		GuiImageData darkSwitchPro{controller_switch_pro_black_png}, darkJoyCons{controller_joycons_black_png},
			darkJoyConLeft{controller_joycon_left_black_png}, darkJoyConRight{controller_joycon_right_black_png};
#endif
		int screenW;
		int numBadges;
		bool drcColumn;				// whether the GamePad column is laid out
		Badge * badge[SLOTS + 1];	// the GamePad first, then players 1 to 4
		int places;
		bool notice, gamePad;
		GuiButton swapBtn;
		GuiShape disc;
		SwapArrows arrows;
		Slot slots[SLOTS];		// by channel
};

#endif
