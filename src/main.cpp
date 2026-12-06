//
// main.cpp
//
#include "kernel.h"
#include <circle/startup.h>

int main (void)
{
	// CKernel is too big for the 128 KiB kernel stack (it holds the
	// emulator state and the frame buffer copy), so it lives on the heap.
	// It is never destroyed: some Circle destructors are not implemented.
	CKernel *pKernel = new CKernel;
	if (pKernel == nullptr)
	{
		halt ();
		return EXIT_HALT;
	}

	if (!pKernel->Initialize ())
	{
		pKernel->BlinkFailedStage ();	// never returns
	}

	pKernel->Run ();

	halt ();
	return EXIT_HALT;
}
