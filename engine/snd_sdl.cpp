#include "quakedef.h"
#include "sound.h"
#include "winquake.h"

#include <SDL2/SDL.h>
#include <string.h>
#include <stdlib.h>

qboolean g_fUseDInput = false;

void SetMouseEnable(qboolean fEnable)
{
	//Nothing since HL25
}

//--------------------------------------------------------------------------
// SDL_Audio backend for the SNDDMA_* interface (Android/Linux).
// Replaces the DirectSound implementation in snd_win.cpp.
//--------------------------------------------------------------------------
dma_t dma;

static SDL_AudioDeviceID s_audioDev = 0;
static Uint32 s_submittedBytes = 0;

qboolean SNDDMA_Init(void)
{
	SDL_AudioSpec want, have;
	memset(&want, 0, sizeof(want));
	want.freq = 22050;
	want.format = AUDIO_S16SYS;
	want.channels = 1;
	want.samples = 2048;
	want.callback = NULL;

	s_audioDev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
	if (s_audioDev == 0)
	{
		Con_Printf(const_cast<char*>("SDL audio init failed: %s\n"), SDL_GetError());
		return false;
	}

	memset((void*)&dma, 0, sizeof(dma));
	dma.speed = have.freq;
	dma.channels = have.channels;
	dma.samplebits = 16;
	dma.samples = have.samples;
	dma.submission_chunk = 1;
	dma.samplepos = 0;
	dma.buffer = (unsigned char*)calloc(1, (size_t)dma.samples * dma.channels * 2);
	if (!dma.buffer)
	{
		SDL_CloseAudioDevice(s_audioDev);
		s_audioDev = 0;
		return false;
	}

	s_submittedBytes = 0;

	// The common mixer in snd_mix.cpp/snd_dma.cpp writes through shm, not
	// through the backend-local dma object. Windows' DirectSound backend does
	// this in SNDDMA_Init; the SDL backend must do it as well.
	shm = &dma;

	SDL_PauseAudioDevice(s_audioDev, 0);
	return true;
}

int SNDDMA_GetDMAPos(void)
{
	if (!s_audioDev)
		return 0;
	int bytesPerSample = dma.channels * 2;
	if (bytesPerSample <= 0)
		return 0;
	Uint32 queued = SDL_GetQueuedAudioSize(s_audioDev);
	int played = (int)(s_submittedBytes / (Uint32)bytesPerSample) - (int)(queued / (Uint32)bytesPerSample);
	if (played < 0)
		played = 0;
	dma.samplepos = dma.samples > 0 ? (played % dma.samples) : 0;
	return dma.samplepos;
}

void SNDDMA_Submit(void)
{
	if (!s_audioDev || !dma.buffer)
		return;
	int bytes = dma.samples * dma.channels * 2;
	if (bytes <= 0)
		return;
	SDL_QueueAudio(s_audioDev, dma.buffer, (Uint32)bytes);
	s_submittedBytes += (Uint32)bytes;
}

void SNDDMA_Shutdown(void)
{
	if (s_audioDev)
	{
		SDL_CloseAudioDevice(s_audioDev);
		s_audioDev = 0;
	}
	if (dma.buffer)
	{
		free(dma.buffer);
		dma.buffer = NULL;
	}
	shm = NULL;
}
