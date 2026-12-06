//
// audio.cpp
//
#include "audio.h"
#include <circle/sound/hdmisoundbasedevice.h>
#include <circle/sound/pwmsoundbasedevice.h>
#include <circle/logger.h>

static const char FromAudio[] = "audio";

CAudio::CAudio (CInterruptSystem *pInterrupt)
:	m_pInterrupt (pInterrupt),
	m_pPWM (nullptr),
	m_pHDMI (nullptr),
	m_nSampleRate (AUDIO_RATE_PWM),
	m_nBufferFrames (0)
{
}

CAudio::~CAudio (void)
{
	delete m_pPWM;
	delete m_pHDMI;
}

boolean CAudio::Initialize (boolean bHDMI)
{
	boolean bUseHDMI = CONFIG_AUDIO == AUDIO_HDMI || (CONFIG_AUDIO == AUDIO_AUTO && bHDMI);
	boolean bUsePWM = CONFIG_AUDIO == AUDIO_PWM || CONFIG_AUDIO == AUDIO_AUTO;
	m_nSampleRate = bUseHDMI ? AUDIO_RATE_HDMI : AUDIO_RATE_PWM;

	if (!bUseHDMI && !bUsePWM)
	{
		CLogger::Get ()->Write (FromAudio, LogNotice, "Sound disabled (AUDIO=none)");
		return TRUE;
	}

	if (bUsePWM)
	{
		m_pPWM = Start (new CPWMSoundBaseDevice (m_pInterrupt, m_nSampleRate), "Headphone jack");
	}
	if (bUseHDMI)
	{
		m_pHDMI = Start (new CHDMISoundBaseDevice (m_pInterrupt, m_nSampleRate), "HDMI");
	}

	return m_pPWM != nullptr || m_pHDMI != nullptr;
}

CSoundBaseDevice *CAudio::Start (CSoundBaseDevice *pDevice, const char *pName)
{
	if (!pDevice->AllocateQueue (AUDIO_QUEUE_MSECS))
	{
		CLogger::Get ()->Write (FromAudio, LogError, "%s: cannot allocate sound queue", pName);
		delete pDevice;
		return nullptr;
	}

	pDevice->SetWriteFormat (SoundFormatSigned16, 2);

	if (!pDevice->Start ())
	{
		CLogger::Get ()->Write (FromAudio, LogError, "%s: cannot start sound", pName);
		delete pDevice;
		return nullptr;
	}

	CLogger::Get ()->Write (FromAudio, LogNotice, "%s sound at %u Hz", pName, m_nSampleRate);
	return pDevice;
}

void CAudio::Flush (void)
{
	if (m_nBufferFrames == 0)
	{
		return;
	}

	// Write() consumes as much as fits in each queue; the rest is dropped.
	unsigned nBytes = m_nBufferFrames * 2 * sizeof (s16);
	if (m_pPWM != nullptr)
	{
		m_pPWM->Write (m_Buffer, nBytes);
	}
	if (m_pHDMI != nullptr)
	{
		m_pHDMI->Write (m_Buffer, nBytes);
	}
	m_nBufferFrames = 0;
}
