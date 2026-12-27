//
// input.cpp
//
// Reports buttons by position (TInputButton); the emulator maps them.
//   gamepad: the keymap file the button setup wrote for this pad
//            (SD:/keymap-<system>-<vendor>-<product>.txt). Until then:
//            d-pad (buttons or hat) or left stick, the four face buttons,
//            Start/Plus, Select/Minus/Back; pads Circle does not know
//            report numbered buttons, mapped the common PC way.
//   keyboard: arrows, Z = South, X = East, A = West, S = North,
//             Q = L, W = R, Enter = Start, Right Shift / Backspace = Select
//
#include "input.h"
#include <circle/devicenameservice.h>
#include <circle/logger.h>
#include <circle/usb/usbdevice.h>
#include <circle/util.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <assert.h>

static const char FromInput[] = "input";

#if CONFIG_NEOGEO
const TInputFunction InputFunctions[] =
{
	{"up", InputUp}, {"down", InputDown}, {"left", InputLeft}, {"right", InputRight},
	{"A", InputSouth}, {"B", InputEast}, {"C", InputWest}, {"D", InputNorth},
	{"start", InputStart}, {"coin", InputSelect},
};
#define SYSTEM_NAME	"neogeo"
#elif CONFIG_SNES
const TInputFunction InputFunctions[] =
{
	{"up", InputUp}, {"down", InputDown}, {"left", InputLeft}, {"right", InputRight},
	{"A", InputEast}, {"B", InputSouth}, {"X", InputNorth}, {"Y", InputWest},
	{"L", InputL}, {"R", InputR},
	{"start", InputStart}, {"select", InputSelect},
};
#define SYSTEM_NAME	"snes"
#elif CONFIG_MD
const TInputFunction InputFunctions[] =
{
	{"up", InputUp}, {"down", InputDown}, {"left", InputLeft}, {"right", InputRight},
	{"A", InputWest}, {"B", InputSouth}, {"C", InputEast},
	{"X", InputL}, {"Y", InputNorth}, {"Z", InputR},
	{"start", InputStart}, {"mode", InputSelect},
};
#define SYSTEM_NAME	"md"
#else
// The emulator takes East or North as A, South or West as B
const TInputFunction InputFunctions[] =
{
	{"up", InputUp}, {"down", InputDown}, {"left", InputLeft}, {"right", InputRight},
	{"A", InputEast}, {"B", InputSouth},
	{"start", InputStart}, {"select", InputSelect},
};
#define SYSTEM_NAME	"gb"
#endif
const unsigned NumInputFunctions = sizeof InputFunctions / sizeof InputFunctions[0];
static_assert (sizeof InputFunctions / sizeof InputFunctions[0] <= INPUT_MAX_FUNCTIONS, "too many");

static const char *const HatNames[4] = {"up", "right", "down", "left"};

void TInputBinding::Format (char *pBuffer, unsigned nSize) const
{
	switch (Type)
	{
	case Button:	snprintf (pBuffer, nSize, "button %u", nIndex + 1);	break;
	case Axis:	snprintf (pBuffer, nSize, "axis %u %c", nIndex + 1, nDir < 0 ? '-' : '+');	break;
	case Hat:	snprintf (pBuffer, nSize, "hat %u %s", nIndex + 1, HatNames[(nDir / 2) & 3]);	break;
	default:	snprintf (pBuffer, nSize, "none");	break;
	}
}

boolean TInputBinding::Parse (const char *pText)
{
	unsigned n;
	char Word[16];
	Type = None;
	nIndex = 0;
	nDir = 0;
	if (sscanf (pText, "button %u", &n) == 1 && n >= 1 && n <= 32)
	{
		Type = Button;
		nIndex = n - 1;
		return TRUE;
	}
	if (sscanf (pText, "axis %u %15s", &n, Word) == 2 && n >= 1 && n <= INPUT_MAX_AXES
	    && (Word[0] == '-' || Word[0] == '+'))
	{
		Type = Axis;
		nIndex = n - 1;
		nDir = Word[0] == '-' ? -1 : 1;
		return TRUE;
	}
	if (sscanf (pText, "hat %u %15s", &n, Word) == 2 && n == 1)
	{
		for (unsigned i = 0; i < 4; i++)
		{
			if (strcmp (Word, HatNames[i]) == 0)
			{
				Type = Hat;
				nIndex = 0;
				nDir = i * 2;
				return TRUE;
			}
		}
		return FALSE;
	}
	return strncmp (pText, "none", 4) == 0;
}

boolean InputBindingActive (const TInputBinding &rBinding, const TPadState &rState)
{
	switch (rBinding.Type)
	{
	case TInputBinding::Button:
		return (rState.nButtons >> rBinding.nIndex) & 1;

	case TInputBinding::Axis:
	{
		unsigned i = rBinding.nIndex;
		if ((int) i >= rState.nAxes)
		{
			return FALSE;
		}
		int nMin = rState.AxisMin[i], nMax = rState.AxisMax[i];
		int nCentre = nMin + (nMax - nMin) / 2;
		int nThreshold = (nMax - nMin) / 4;
		return rBinding.nDir < 0 ? rState.Axis[i] < nCentre - nThreshold
					 : rState.Axis[i] > nCentre + nThreshold;
	}

	case TInputBinding::Hat:
		// Diagonals count for both directions
		if (rState.nHats < 1 || rState.Hat < 0 || rState.Hat > 7)
		{
			return FALSE;
		}
		return    rState.Hat == rBinding.nDir
		       || rState.Hat == ((rBinding.nDir + 1) & 7)
		       || rState.Hat == ((rBinding.nDir + 7) & 7);

	default:
		return FALSE;
	}
}

CInput *CInput::s_pThis = nullptr;

CInput::CInput (void)
:	m_pGamePad (nullptr),
	m_pKeyboard (nullptr),
	m_nGamePadKeys (0),
	m_nKeyboardKeys (0),
	m_nHidden (0),
	m_nScalingKeys (0),
	m_bGamePadReported (FALSE),
	m_bGamePadKnown (FALSE),
	m_nGamePadID (0),
	m_Bindings {},
	m_bMapped (FALSE),
	m_bMapAsked (FALSE),
	m_Pad {},
	m_nPadSeq (0),
	m_nRawLogged (0),
	m_nRawLines (0),
	m_LastLogged {}
{
	s_pThis = this;
	m_LastLogged.nButtons = ~0U;
}

CInput::~CInput (void)
{
	s_pThis = nullptr;
}

void CInput::UpdateDevices (void)
{
	if (m_pGamePad == nullptr)
	{
		m_pGamePad = (CUSBGamePadDevice *)
			CDeviceNameService::Get ()->GetDevice ("upad", 1, FALSE);
		if (m_pGamePad != nullptr)
		{
			m_pGamePad->RegisterRemovedHandler (GamePadRemovedHandler, this);
			m_bGamePadKnown = (m_pGamePad->GetProperties () & GamePadPropertyIsKnown) != 0;
			const TUSBDeviceDescriptor *pDesc = m_pGamePad->GetDevice ()->GetDeviceDescriptor ();
			m_nGamePadID = pDesc != nullptr ? (unsigned) pDesc->idVendor << 16 | pDesc->idProduct : 0;
			CLogger::Get ()->Write (FromInput, LogNotice, "Gamepad %04x:%04x attached (%s)",
						m_nGamePadID >> 16, m_nGamePadID & 0xFFFF,
						m_bGamePadKnown ? "known model" : "generic HID");

			m_bMapped = FALSE;
			m_bMapAsked = LoadKeyMap ();
			m_pGamePad->RegisterStatusHandler (GamePadStatusHandler);
		}
	}

	if (m_pKeyboard == nullptr)
	{
		m_pKeyboard = (CUSBKeyboardDevice *)
			CDeviceNameService::Get ()->GetDevice ("ukbd", 1, FALSE);
		if (m_pKeyboard != nullptr)
		{
			m_pKeyboard->RegisterRemovedHandler (KeyboardRemovedHandler, this);
			m_pKeyboard->RegisterKeyStatusHandlerRaw (KeyboardStatusHandler);
			CLogger::Get ()->Write (FromInput, LogNotice, "Keyboard attached");
		}
	}
}

int CInput::PollScalingStep (void)
{
	unsigned nKeys = m_nGamePadKeys | m_nKeyboardKeys;
	unsigned nPressed = nKeys & ~m_nScalingKeys;
	m_nScalingKeys = nKeys;
	m_nHidden = nKeys & InputSelect ? InputLeft | InputRight : 0;
	if (!(nKeys & InputSelect))
	{
		return 0;
	}
	return nPressed & InputRight ? 1 : nPressed & InputLeft ? -1 : 0;
}

boolean CInput::NeedsKeyMap (void) const
{
	// Wait for the pad's first report: the setup needs its rest state
	return m_pGamePad != nullptr && !m_bMapAsked && m_bGamePadReported;
}

void CInput::GetPadState (TPadState *pState) const
{
	*pState = m_Pad;		// may tear: fine for the setup
}

void CInput::GetKeyMapPath (char *pBuffer, unsigned nSize) const
{
	snprintf (pBuffer, nSize, "SD:/keymap-" SYSTEM_NAME "-%04x-%04x.txt",
		  m_nGamePadID >> 16, m_nGamePadID & 0xFFFF);
}

boolean CInput::SetKeyMap (const TInputBinding *pBindings)
{
	m_bMapAsked = TRUE;
	m_bMapped = FALSE;
	memcpy (m_Bindings, pBindings, NumInputFunctions * sizeof m_Bindings[0]);
	m_bMapped = TRUE;
	return SaveKeyMap ();
}

boolean CInput::LoadKeyMap (void)
{
	char Path[64];
	GetKeyMapPath (Path, sizeof Path);
	FILE *pFile = fopen (Path, "r");
	if (pFile == nullptr)
	{
		CLogger::Get ()->Write (FromInput, LogNotice, "No %s, button setup will start", Path);
		return FALSE;
	}

	TInputBinding Bindings[INPUT_MAX_FUNCTIONS] = {};
	char Line[100];
	unsigned nLine = 0;
	while (fgets (Line, sizeof Line, pFile) != nullptr)
	{
		nLine++;
		char *p = Line;
		while (*p == ' ' || *p == '\t') p++;
		if (*p == '#' || *p == '\r' || *p == '\n' || *p == '\0')
		{
			continue;
		}

		char *pEquals = strchr (p, '=');
		boolean bOK = FALSE;
		if (pEquals != nullptr)
		{
			char *pEnd = pEquals;
			while (pEnd > p && (pEnd[-1] == ' ' || pEnd[-1] == '\t')) pEnd--;
			*pEnd = '\0';
			char *pValue = pEquals + 1;
			while (*pValue == ' ' || *pValue == '\t') pValue++;

			for (unsigned i = 0; i < NumInputFunctions; i++)
			{
				if (strcasecmp (p, InputFunctions[i].pName) == 0)
				{
					bOK = Bindings[i].Parse (pValue);
					break;
				}
			}
		}
		if (!bOK)
		{
			CLogger::Get ()->Write (FromInput, LogWarning, "%s line %u not understood", Path, nLine);
		}
	}
	fclose (pFile);

	memcpy (m_Bindings, Bindings, sizeof Bindings);
	m_bMapped = TRUE;
	CLogger::Get ()->Write (FromInput, LogNotice, "Buttons from %s", Path);
	return TRUE;
}

boolean CInput::SaveKeyMap (void) const
{
	char Path[64];
	GetKeyMapPath (Path, sizeof Path);
	FILE *pFile = fopen (Path, "w");
	if (pFile == nullptr)
	{
		CLogger::Get ()->Write (FromInput, LogWarning, "Cannot write %s", Path);
		return FALSE;
	}

	fprintf (pFile, "# Buttons of USB gamepad %04x:%04x, written by the button setup.\n"
			"# Delete this file to run the setup again at the next start.\n"
			"# Values: button N, axis N + or -, hat 1 up/down/left/right, none\n",
		 m_nGamePadID >> 16, m_nGamePadID & 0xFFFF);
	for (unsigned i = 0; i < NumInputFunctions; i++)
	{
		char Value[32];
		m_Bindings[i].Format (Value, sizeof Value);
		fprintf (pFile, "%s = %s\n", InputFunctions[i].pName, Value);
	}
	boolean bOK = ferror (pFile) == 0;
	bOK = fclose (pFile) == 0 && bOK;

	CLogger::Get ()->Write (FromInput, bOK ? LogNotice : LogWarning,
				bOK ? "Saved %s" : "Cannot write %s", Path);
	return bOK;
}

unsigned CInput::MapBindings (void) const
{
	unsigned nKeys = 0;
	for (unsigned i = 0; i < NumInputFunctions; i++)
	{
		if (InputBindingActive (m_Bindings[i], m_Pad))
		{
			nKeys |= InputFunctions[i].nButton;
		}
	}
	return nKeys;
}

// Without a keymap: Circle's named buttons for known pads, the common PC
// layout for others, plus hat and left stick as d-pad
unsigned CInput::MapDefault (const TGamePadState *pState) const
{
	unsigned nButtons = pState->buttons;
	unsigned nKeys = 0;

	if (m_bGamePadKnown)
	{
		// Xbox, PlayStation, Switch Pro, 8BitDo: named buttons
		if (nButtons & GamePadButtonUp)		nKeys |= InputUp;
		if (nButtons & GamePadButtonDown)	nKeys |= InputDown;
		if (nButtons & GamePadButtonLeft)	nKeys |= InputLeft;
		if (nButtons & GamePadButtonRight)	nKeys |= InputRight;

		if (nButtons & GamePadButtonA)	nKeys |= InputSouth;
		if (nButtons & GamePadButtonB)	nKeys |= InputEast;
		if (nButtons & GamePadButtonX)	nKeys |= InputWest;
		if (nButtons & GamePadButtonY)	nKeys |= InputNorth;
		if (nButtons & (GamePadButtonSelect | GamePadButtonMinus))	nKeys |= InputSelect;
		if (nButtons & (GamePadButtonStart | GamePadButtonPlus))	nKeys |= InputStart;
		if (nButtons & GamePadButtonL)	nKeys |= InputL;
		if (nButtons & GamePadButtonR)	nKeys |= InputR;
	}
	else
	{
		// Generic HID pad: bit n is button n+1 (1 = left, 2 = bottom,
		// 3 = right, 4 = top, 9 = Select, 10 = Start). With 5 to 8
		// buttons, the last two are Select and Start.
		if (nButtons & BIT (0))	nKeys |= InputWest;
		if (nButtons & BIT (1))	nKeys |= InputSouth;
		if (nButtons & BIT (2))	nKeys |= InputEast;
		if (nButtons & BIT (3))	nKeys |= InputNorth;
		unsigned nSelect = 8, nStart = 9;
		if (pState->nbuttons > 4 && pState->nbuttons <= 8)
		{
			nSelect = pState->nbuttons - 2;
			nStart = pState->nbuttons - 1;
		}
		if (nButtons & BIT (nSelect))	nKeys |= InputSelect;
		if (nButtons & BIT (nStart))	nKeys |= InputStart;
		if (pState->nbuttons > 8)	// 5 and 6: the shoulder buttons
		{
			if (nButtons & BIT (4))	nKeys |= InputL;
			if (nButtons & BIT (5))	nKeys |= InputR;
		}
	}

	static const TInputBinding Hat[4] =
	{
		{TInputBinding::Hat, 0, 0}, {TInputBinding::Hat, 0, 4},
		{TInputBinding::Hat, 0, 6}, {TInputBinding::Hat, 0, 2}
	};
	static const TInputBinding Stick[4] =
	{
		{TInputBinding::Axis, 1, -1}, {TInputBinding::Axis, 1, 1},
		{TInputBinding::Axis, 0, -1}, {TInputBinding::Axis, 0, 1}
	};
	static const unsigned Dirs[4] = {InputUp, InputDown, InputLeft, InputRight};
	for (unsigned i = 0; i < 4; i++)
	{
		if (InputBindingActive (Hat[i], m_Pad) || InputBindingActive (Stick[i], m_Pad))
		{
			nKeys |= Dirs[i];
		}
	}

	return nKeys;
}

void CInput::GamePadStatusHandler (unsigned nDeviceIndex, const TGamePadState *pState)
{
	assert (s_pThis != nullptr);
	assert (pState != nullptr);

	TPadState *pPad = &s_pThis->m_Pad;
	pPad->nButtons = pState->buttons;
	pPad->nAxes = pState->naxes < INPUT_MAX_AXES ? pState->naxes : INPUT_MAX_AXES;
	for (int i = 0; i < pPad->nAxes; i++)
	{
		int nMin = pState->axes[i].minimum;
		int nMax = pState->axes[i].maximum;
		if (nMax <= nMin)
		{
			// A one-byte HID "logical maximum 255" reads as -1:
			// assume an 8-bit axis
			nMin = 0;
			nMax = 255;
		}
		pPad->Axis[i] = pState->axes[i].value;
		pPad->AxisMin[i] = nMin;
		pPad->AxisMax[i] = nMax;
	}
	pPad->nHats = pState->nhats;
	pPad->Hat = pState->nhats >= 1 ? pState->hats[0] : -1;
	s_pThis->m_nPadSeq++;

	if (!s_pThis->m_bGamePadReported)
	{
		CLogger::Get ()->Write (FromInput, LogNotice, "Gamepad reports: %d buttons, %d axes, %d hats",
					pState->nbuttons, pState->naxes, pState->nhats);
		s_pThis->m_bGamePadReported = TRUE;
	}

	s_pThis->m_nGamePadKeys = s_pThis->m_bMapped ? s_pThis->MapBindings ()
						     : s_pThis->MapDefault (pState);
}

boolean CInput::LogRawChanges (void)
{
	static const unsigned RAW_LOG_LIMIT = 200;

	unsigned nSeq = m_nPadSeq;
	if (nSeq == m_nRawLogged || m_pGamePad == nullptr || m_nRawLines >= RAW_LOG_LIMIT)
	{
		return FALSE;
	}
	m_nRawLogged = nSeq;

	TPadState Pad = m_Pad;		// may tear; good enough for a log
	if (memcmp (&Pad, &m_LastLogged, sizeof Pad) == 0)
	{
		return FALSE;
	}
	m_LastLogged = Pad;

	m_nRawLines++;
	CLogger::Get ()->Write (FromInput, LogNotice,
				"Pad: buttons %04X, axes %d %d %d %d, hat %d -> keys %03X",
				Pad.nButtons, Pad.Axis[0], Pad.Axis[1], Pad.Axis[2], Pad.Axis[3],
				Pad.Hat, m_nGamePadKeys);
	return TRUE;
}

void CInput::KeyboardStatusHandler (unsigned char ucModifiers, const unsigned char RawKeys[6])
{
	assert (s_pThis != nullptr);

	// USB HID usage IDs
	enum
	{
		HIDKeyA		= 0x04,
		HIDKeyQ		= 0x14,
		HIDKeyS		= 0x16,
		HIDKeyW		= 0x1A,
		HIDKeyX		= 0x1B,
		HIDKeyZ		= 0x1D,
		HIDKeyEnter	= 0x28,
		HIDKeyBackspace	= 0x2A,
		HIDKeyRight	= 0x4F,
		HIDKeyLeft	= 0x50,
		HIDKeyDown	= 0x51,
		HIDKeyUp	= 0x52,
	};
	const unsigned char RightShift = 0x20;	// modifier bit

	unsigned nKeys = 0;
	for (unsigned i = 0; i < 6; i++)
	{
		switch (RawKeys[i])
		{
		case HIDKeyUp:		nKeys |= InputUp;	break;
		case HIDKeyDown:	nKeys |= InputDown;	break;
		case HIDKeyLeft:	nKeys |= InputLeft;	break;
		case HIDKeyRight:	nKeys |= InputRight;	break;
		case HIDKeyZ:		nKeys |= InputSouth;	break;
		case HIDKeyX:		nKeys |= InputEast;	break;
		case HIDKeyA:		nKeys |= InputWest;	break;
		case HIDKeyS:		nKeys |= InputNorth;	break;
		case HIDKeyQ:		nKeys |= InputL;	break;
		case HIDKeyW:		nKeys |= InputR;	break;
		case HIDKeyEnter:	nKeys |= InputStart;	break;
		case HIDKeyBackspace:	nKeys |= InputSelect;	break;
		default:					break;
		}
	}
	if (ucModifiers & RightShift)
	{
		nKeys |= InputSelect;
	}

	s_pThis->m_nKeyboardKeys = nKeys;
}

void CInput::GamePadRemovedHandler (CDevice *pDevice, void *pContext)
{
	CInput *pThis = (CInput *) pContext;
	pThis->m_pGamePad = nullptr;
	pThis->m_nGamePadKeys = 0;
	pThis->m_bGamePadReported = FALSE;
	pThis->m_bMapped = FALSE;
	pThis->m_bMapAsked = FALSE;
	CLogger::Get ()->Write (FromInput, LogNotice, "Gamepad removed");
}

void CInput::KeyboardRemovedHandler (CDevice *pDevice, void *pContext)
{
	CInput *pThis = (CInput *) pContext;
	pThis->m_pKeyboard = nullptr;
	pThis->m_nKeyboardKeys = 0;
	CLogger::Get ()->Write (FromInput, LogNotice, "Keyboard removed");
}
