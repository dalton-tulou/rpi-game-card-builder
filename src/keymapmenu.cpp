//
// keymapmenu.cpp
//
#include "keymapmenu.h"
#include <circle/chargenerator.h>
#include <circle/font.h>
#include <circle/logger.h>
#include <circle/util.h>
#include <stdio.h>
#include <stdlib.h>

static const char FromMenu[] = "keymap";

#if !CONFIG_GB		// RGB565, as GnGeo, Snes9x and PicoDrive draw
static const TScreenPixel White = 0xFFFF, Grey = 0x8410, Yellow = 0xFFE0;
#else			// as CEmulator::RGBEncodeCallback
#define RGB(r, g, b)	((TScreenPixel) ((b) | (g) << 8 | (r) << 16 | 0xFF000000u))
static const TScreenPixel White = RGB (0xFF, 0xFF, 0xFF), Grey = RGB (0x80, 0x80, 0x80),
			  Yellow = RGB (0xFF, 0xE0, 0x00);
#endif

#define CHAR_SIZE	8			// Font8x8
#define TEXT_COLS	(SCREEN_WIDTH / CHAR_SIZE)
#define TEXT_ROWS	(SCREEN_HEIGHT / CHAR_SIZE)
#define BLOCK_COLS	20			// the menu, centred (fits the Game Boy)

#define REST_FRAMES	30	// unchanged this long: at rest
#define RELEASE_FRAMES	6	// back at rest this long: released
#define DONE_FRAMES	120	// result shown at least this long

static const CCharGenerator Font (Font8x8);

CKeyMapMenu::CKeyMapMenu (CVideo *pVideo, CInput *pInput)
:	m_pVideo (pVideo),
	m_pInput (pInput),
	m_State (StateOff),
	m_nFrames (0),
	m_nFunction (0),
	m_Rest {},
	m_Last {},
	m_Bindings {},
	m_bSkipped (FALSE),
	m_bSaved (FALSE),
	m_pSavedSource (nullptr),
	m_nSavedPitch (0)
{
}

void CKeyMapMenu::Start (void)
{
	CLogger::Get ()->Write (FromMenu, LogNotice, "Button setup started");

	m_pSavedSource = m_pVideo->GetSource (&m_nSavedPitch);
	m_pVideo->SetSource (m_Screen, SCREEN_WIDTH);

	memset (m_Bindings, 0, sizeof m_Bindings);
	m_nFunction = 0;
	m_nFrames = 0;
	m_pInput->GetPadState (&m_Last);
	m_State = StateWaitIdle;
}

void CKeyMapMenu::Step (void)
{
	if (m_State == StateOff)
	{
		return;
	}
	if (!m_pInput->HasGamePad ())
	{
		// Unplugged: try again when it (or another pad) comes back
		CLogger::Get ()->Write (FromMenu, LogNotice, "Button setup cancelled");
		Finish ();
		return;
	}

	TPadState Pad;
	m_pInput->GetPadState (&Pad);
	m_nFrames++;

	switch (m_State)
	{
	case StateWaitIdle:
	{
		// At rest: nothing changed for a while (axes may jitter a little)
		TPadState Rest = m_Rest;
		m_Rest = m_Last;
		boolean bSame = AtRest (Pad) && Pad.nButtons == m_Last.nButtons;
		m_Rest = Rest;
		if (!bSame)
		{
			m_nFrames = 0;
			m_Last = Pad;
		}
		else if (m_nFrames >= REST_FRAMES)
		{
			m_Rest = Pad;
			m_State = StateAsk;
			m_nFrames = 0;
		}
		break;
	}

	case StateAsk:
	{
		TInputBinding Binding;
		if (!FindMoved (Pad, &Binding))
		{
			break;
		}
		m_bSkipped = FALSE;
		for (unsigned i = 0; i < m_nFunction; i++)
		{
			if (m_Bindings[i] == Binding)
			{
				m_bSkipped = TRUE;	// taken: leave this one out
			}
		}
		if (!m_bSkipped)
		{
			m_Bindings[m_nFunction] = Binding;
		}
		m_State = StateWaitRelease;
		m_nFrames = 0;
		break;
	}

	case StateWaitRelease:
		if (!AtRest (Pad))
		{
			m_nFrames = 0;
		}
		else if (m_nFrames >= RELEASE_FRAMES)
		{
			m_nFrames = 0;
			if (++m_nFunction < NumInputFunctions)
			{
				m_State = StateAsk;
			}
			else
			{
				m_bSaved = m_pInput->SetKeyMap (m_Bindings);
				m_State = StateDone;
			}
		}
		break;

	case StateDone:
		// Until everything is released, so the last press does not
		// reach the game
		if (m_nFrames >= DONE_FRAMES && AtRest (Pad))
		{
			Finish ();
			return;
		}
		break;

	default:
		break;
	}

	Draw ();
}

void CKeyMapMenu::Finish (void)
{
	m_pVideo->SetSource (m_pSavedSource, m_nSavedPitch);
	m_State = StateOff;
}

// The first control that moved from the rest state
boolean CKeyMapMenu::FindMoved (const TPadState &rPad, TInputBinding *pBinding) const
{
	unsigned nNew = rPad.nButtons & ~m_Rest.nButtons;
	if (nNew != 0)
	{
		unsigned n = 0;
		while (!(nNew & 1))
		{
			nNew >>= 1;
			n++;
		}
		*pBinding = {TInputBinding::Button, (u8) n, 0};
		return TRUE;
	}

	boolean bHatRest = m_Rest.nHats < 1 || m_Rest.Hat < 0 || m_Rest.Hat > 7;
	if (   rPad.nHats >= 1 && bHatRest
	    && rPad.Hat >= 0 && rPad.Hat <= 7 && !(rPad.Hat & 1))	// not diagonal
	{
		*pBinding = {TInputBinding::Hat, 0, (s8) rPad.Hat};
		return TRUE;
	}

	for (int i = 0; i < rPad.nAxes && i < m_Rest.nAxes; i++)
	{
		int nRange = rPad.AxisMax[i] - rPad.AxisMin[i];
		int nMove = rPad.Axis[i] - m_Rest.Axis[i];
		if (abs (nMove) > nRange * 2 / 5)
		{
			*pBinding = {TInputBinding::Axis, (u8) i, (s8) (nMove < 0 ? -1 : 1)};
			return TRUE;
		}
	}

	return FALSE;
}

boolean CKeyMapMenu::AtRest (const TPadState &rPad) const
{
	if (rPad.nButtons & ~m_Rest.nButtons)
	{
		return FALSE;
	}
	if (rPad.nHats >= 1 && rPad.Hat != m_Rest.Hat)
	{
		return FALSE;
	}
	for (int i = 0; i < rPad.nAxes && i < m_Rest.nAxes; i++)
	{
		int nRange = rPad.AxisMax[i] - rPad.AxisMin[i];
		if (abs (rPad.Axis[i] - m_Rest.Axis[i]) > nRange / 8)
		{
			return FALSE;
		}
	}
	return TRUE;
}

void CKeyMapMenu::Draw (void)
{
	memset (m_Screen, 0, sizeof m_Screen);

	const unsigned nRows = NumInputFunctions + 5;
	const unsigned x = (TEXT_COLS - BLOCK_COLS) / 2;
	unsigned y = (TEXT_ROWS - nRows) / 2;

	DrawText (x + (BLOCK_COLS - 12) / 2, y, "BUTTON SETUP", White);
	y += 2;

	boolean bAsking = m_State == StateAsk || m_State == StateWaitRelease;
	for (unsigned i = 0; i < NumInputFunctions; i++, y++)
	{
		boolean bCurrent = bAsking && i == m_nFunction;
		boolean bAnswered = i < m_nFunction || m_State == StateDone
				    || (i == m_nFunction && m_State == StateWaitRelease);
		char Value[24] = "";
		if (bAnswered)
		{
			m_Bindings[i].Format (Value, sizeof Value);
			if (m_Bindings[i].Type == TInputBinding::None)
			{
				strcpy (Value, "-");
			}
		}
		char Line[48];
		snprintf (Line, sizeof Line, "%c%-7s%s", bCurrent ? '>' : ' ', InputFunctions[i].pName, Value);
		DrawText (x, y, Line, bCurrent ? Yellow : bAnswered ? White : Grey);
	}
	y++;

	char Line[48];
	switch (m_State)
	{
	case StateWaitIdle:
		DrawText (x, y, "Release all buttons", Yellow);
		break;

	case StateAsk:
		snprintf (Line, sizeof Line, "Press %s", InputFunctions[m_nFunction].pName);
		DrawText (x, y, Line, Yellow);
		DrawText (x, y + 1, "Used button: skip", Grey);
		break;

	case StateWaitRelease:
		DrawText (x, y, m_bSkipped ? "Skipped" : "OK", Yellow);
		DrawText (x, y + 1, "Release it", Grey);
		break;

	case StateDone:
		DrawText (x, y, m_bSaved ? "Saved to SD card" : "Not saved (no SD)", Yellow);
		DrawText (x, y + 1, "Delete keymap file", Grey);
		DrawText (x, y + 2, "to set up again", Grey);
		break;

	default:
		break;
	}

	m_pVideo->FrameReady ();
}

void CKeyMapMenu::DrawText (unsigned nCol, unsigned nRow, const char *pText, TScreenPixel Colour)
{
	for (; *pText != '\0' && nCol < TEXT_COLS; pText++, nCol++)
	{
		if (nRow >= TEXT_ROWS)
		{
			return;
		}
		for (unsigned y = 0; y < CHAR_SIZE; y++)
		{
			CCharGenerator::TPixelLine Bits = Font.GetPixelLine (*pText, y);
			TScreenPixel *pPixel = &m_Screen[(nRow * CHAR_SIZE + y) * SCREEN_WIDTH + nCol * CHAR_SIZE];
			for (unsigned x = 0; x < CHAR_SIZE; x++)
			{
				if (Font.GetPixel (x, Bits))
				{
					pPixel[x] = Colour;
				}
			}
		}
	}
}
