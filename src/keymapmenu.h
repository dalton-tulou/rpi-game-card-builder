//
// keymapmenu.h - on-screen button setup for a gamepad without a keymap file
//
// Asks for each function in turn (up, down, ..., start); the first control
// that moves is taken. A control that is already taken leaves the function
// unassigned, for pads with fewer buttons. The result goes to the pad's
// keymap file (see CInput), so the setup runs once per pad; deleting the
// file runs it again.
//
#ifndef _keymapmenu_h
#define _keymapmenu_h

#include "video.h"
#include "input.h"
#include <circle/types.h>

class CKeyMapMenu
{
public:
	CKeyMapMenu (CVideo *pVideo, CInput *pInput);

	boolean IsActive (void) const	{ return m_State != StateOff; }

	// Takes over the screen until the setup is done
	void Start (void);

	// Once per frame while active (before CVideo::Present)
	void Step (void);

private:
	enum TState
	{
		StateOff,
		StateWaitIdle,		// for the pad to rest, to know its rest state
		StateAsk,		// for a control to move
		StateWaitRelease,	// for it to go back
		StateDone		// showing the result
	};

	boolean FindMoved (const TPadState &rPad, TInputBinding *pBinding) const;
	boolean AtRest (const TPadState &rPad) const;
	void Finish (void);

	void Draw (void);
	void DrawText (unsigned nCol, unsigned nRow, const char *pText, TScreenPixel Colour);

private:
	CVideo *m_pVideo;
	CInput *m_pInput;

	TState m_State;
	unsigned m_nFrames;		// in the current state
	unsigned m_nFunction;		// being asked for
	TPadState m_Rest;
	TPadState m_Last;
	TInputBinding m_Bindings[INPUT_MAX_FUNCTIONS];
	boolean m_bSkipped;		// the last answer was a taken control
	boolean m_bSaved;

	const TScreenPixel *m_pSavedSource;
	unsigned m_nSavedPitch;

	TScreenPixel m_Screen[SCREEN_WIDTH * SCREEN_HEIGHT];
};

#endif
