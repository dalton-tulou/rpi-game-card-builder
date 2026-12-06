//
// config.cpp
//
#include "config.h"
#include <circle/logger.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static const char FromConfig[] = "config";

static const char *const SystemNames[] = {"auto", "dmg", "cgb", "sgb", "gba"};

CGBConfig::CGBConfig (void)
:	m_System (SystemAuto)
{
	m_ROMPath[0] = '\0';
	strcpy (m_Palette, "auto");
}

const char *CGBConfig::GetSystemName (TSystem System)
{
	return SystemNames[System];
}

// Strips leading and trailing blanks in place
static char *Trim (char *p)
{
	while (*p == ' ' || *p == '\t')
	{
		p++;
	}
	char *pEnd = p + strlen (p);
	while (pEnd > p && (pEnd[-1] == ' ' || pEnd[-1] == '\t' || pEnd[-1] == '\r' || pEnd[-1] == '\n'))
	{
		*--pEnd = '\0';
	}
	return p;
}

boolean CGBConfig::Load (char *pError, unsigned nErrorSize)
{
	FILE *pFile = fopen (GB_CONFIG_FILE, "r");
	if (pFile == nullptr)
	{
		snprintf (pError, nErrorSize, "Cannot open " GB_CONFIG_FILE);
		return FALSE;
	}

	char Line[200];
	unsigned nLine = 0;
	while (fgets (Line, sizeof Line, pFile) != nullptr)
	{
		nLine++;
		char *p = Trim (Line);
		if (*p == '#' || *p == ';' || *p == '\0')
		{
			continue;
		}

		char *pEquals = strchr (p, '=');
		if (pEquals == nullptr)
		{
			CLogger::Get ()->Write (FromConfig, LogWarning, "Line %u: no '=' in \"%s\"", nLine, p);
			continue;
		}
		*pEquals = '\0';
		char *pKey = Trim (p);
		char *pValue = Trim (pEquals + 1);

		if (strcasecmp (pKey, "rom") == 0)
		{
			if (strncasecmp (pValue, "SD:", 3) == 0)
			{
				snprintf (m_ROMPath, sizeof m_ROMPath, "%s", pValue);
			}
			else
			{
				snprintf (m_ROMPath, sizeof m_ROMPath, GB_DIR "/%s", pValue);
			}
		}
		else if (strcasecmp (pKey, "system") == 0)
		{
			unsigned i;
			for (i = 0; i < sizeof SystemNames / sizeof SystemNames[0]; i++)
			{
				if (strcasecmp (pValue, SystemNames[i]) == 0)
				{
					m_System = (TSystem) i;
					break;
				}
			}
			if (i == sizeof SystemNames / sizeof SystemNames[0])
			{
				snprintf (pError, nErrorSize, GB_CONFIG_FILE " line %u: system must be "
					  "auto, dmg, cgb, sgb or gba, not \"%s\"", nLine, pValue);
				fclose (pFile);
				return FALSE;
			}
		}
		else if (strcasecmp (pKey, "palette") == 0)
		{
			snprintf (m_Palette, sizeof m_Palette, "%s", pValue);
		}
		else
		{
			CLogger::Get ()->Write (FromConfig, LogWarning, "Line %u: unknown setting \"%s\"", nLine, pKey);
		}
	}
	fclose (pFile);

	if (m_ROMPath[0] == '\0')
	{
		snprintf (pError, nErrorSize, GB_CONFIG_FILE " has no \"rom = <file>\" line");
		return FALSE;
	}

	CLogger::Get ()->Write (FromConfig, LogNotice, "rom = %s, system = %s, palette = %s",
				m_ROMPath, SystemNames[m_System], m_Palette);
	return TRUE;
}
