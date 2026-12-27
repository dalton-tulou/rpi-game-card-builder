//
// input.h - USB gamepad and USB keyboard input (hot-pluggable)
//
#ifndef _input_h
#define _input_h

#include <circle/device.h>
#include <circle/usb/usbgamepad.h>
#include <circle/usb/usbkeyboard.h>
#include <circle/types.h>

#include "system.h"

// Buttons by position, so each system maps them its own way: South is the
// bottom face button (Circle's GamePadButtonA, Cross on a PlayStation pad),
// East the right one, West the left one, North the top one.
enum TInputButton
{
	InputUp		= 1 << 0,
	InputDown	= 1 << 1,
	InputLeft	= 1 << 2,
	InputRight	= 1 << 3,
	InputSouth	= 1 << 4,
	InputEast	= 1 << 5,
	InputWest	= 1 << 6,
	InputNorth	= 1 << 7,
	InputStart	= 1 << 8,
	InputSelect	= 1 << 9,	// Select / Minus / Back: coin on the Neo Geo, Mode on the Mega Drive
	InputL		= 1 << 10,	// shoulder buttons (SNES; X and Z on the Mega Drive)
	InputR		= 1 << 11,
};

// The functions the button setup asks for, in order, with their names in
// the keymap file and on screen
struct TInputFunction
{
	const char *pName;
	unsigned nButton;		// TInputButton
};
extern const TInputFunction InputFunctions[];
extern const unsigned NumInputFunctions;

// One pad control, as the button setup found it
struct TInputBinding
{
	enum TType : u8 {None, Button, Axis, Hat} Type;
	u8 nIndex;			// button, axis or hat number (from 0)
	s8 nDir;			// axis: -1 or +1; hat: 0, 2, 4, 6 (up, right, down, left)

	boolean operator== (const TInputBinding &r) const
	{
		return Type == r.Type && nIndex == r.nIndex && (Type == Button || nDir == r.nDir);
	}

	// "button 3", "axis 2 -", "hat 0 up", "none"
	void Format (char *pBuffer, unsigned nSize) const;
	boolean Parse (const char *pText);
};

#define INPUT_MAX_AXES		8
#define INPUT_MAX_FUNCTIONS	12

// The gamepad's controls as reported, for the button setup
struct TPadState
{
	unsigned nButtons;		// bit n: button n
	int nAxes;
	int Axis[INPUT_MAX_AXES];
	int AxisMin[INPUT_MAX_AXES];
	int AxisMax[INPUT_MAX_AXES];
	int nHats;
	int Hat;			// first hat: 0-7 (up, then clockwise), other: centred
};

class CInput
{
public:
	CInput (void);
	~CInput (void);

	// Call after USB plug-and-play reported a change. Loads the attached
	// pad's keymap file, if there is one.
	void UpdateDevices (void);

	// Bit mask of TInputButton currently pressed (gamepad OR keyboard).
	unsigned GetKeys (void) const	{ return (m_nGamePadKeys | m_nKeyboardKeys) & ~m_nHidden; }

	// With SCALETEST=1: the step to another scaling method that Select with
	// left or right asks for (-1, 0 or 1). Hides left and right from the
	// game while Select is held. Call once per frame.
	int PollScalingStep (void);

	// A gamepad is attached that has no keymap yet (the button setup
	// should run)
	boolean NeedsKeyMap (void) const;
	boolean HasGamePad (void) const	{ return m_pGamePad != nullptr; }
	unsigned GetGamePadID (void) const { return m_nGamePadID; }	// vendor << 16 | product

	void GetPadState (TPadState *pState) const;

	// Bindings[i] for InputFunctions[i]. Applies them and writes the
	// keymap file; TRUE if it was written.
	boolean SetKeyMap (const TInputBinding *pBindings);

	// The keymap file for the attached pad
	void GetKeyMapPath (char *pBuffer, unsigned nSize) const;

	// Logs the gamepad's raw state when it changed (the first
	// RAW_LOG_LIMIT changes only). Call from the main loop; TRUE if it
	// wrote a line.
	boolean LogRawChanges (void);

private:
	boolean LoadKeyMap (void);
	boolean SaveKeyMap (void) const;
	unsigned MapDefault (const TGamePadState *pState) const;
	unsigned MapBindings (void) const;

	static void GamePadStatusHandler (unsigned nDeviceIndex, const TGamePadState *pState);
	static void KeyboardStatusHandler (unsigned char ucModifiers, const unsigned char RawKeys[6]);
	static void GamePadRemovedHandler (CDevice *pDevice, void *pContext);
	static void KeyboardRemovedHandler (CDevice *pDevice, void *pContext);

private:
	CUSBGamePadDevice *m_pGamePad;
	CUSBKeyboardDevice *m_pKeyboard;

	volatile unsigned m_nGamePadKeys;
	volatile unsigned m_nKeyboardKeys;
	unsigned m_nHidden;			// keys GetKeys() leaves out
	unsigned m_nScalingKeys;		// as PollScalingStep() last saw them
	volatile boolean m_bGamePadReported;	// logged its first report
	boolean m_bGamePadKnown;		// Circle knows its button layout
	unsigned m_nGamePadID;

	TInputBinding m_Bindings[INPUT_MAX_FUNCTIONS];
	volatile boolean m_bMapped;		// m_Bindings apply
	boolean m_bMapAsked;			// setup ran (or file loaded) for this pad

	TPadState m_Pad;			// written by the status handler
	volatile unsigned m_nPadSeq;
	unsigned m_nRawLogged;
	unsigned m_nRawLines;
	TPadState m_LastLogged;

	static CInput *s_pThis;
};

// Is the control in State pressed? (axes: beyond a quarter of the range
// from the centre)
boolean InputBindingActive (const TInputBinding &rBinding, const TPadState &rState);

#endif
