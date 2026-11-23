// Android CD audio stub. The Miles Sound System used by cd.cpp is not
// available on Android; background music remains disabled, while all engine
// entry points stay defined so snd_dma/SND next to it links cleanly.
#include "cd.h"
#include "cvardef.h"

namespace
{
class CNullCDAudio final : public ICDAudio
{
public:
	int Init() override { return 0; }
	void Shutdown() override {}
	void Play( int, bool ) override {}
	void PlayFile( const char*, bool ) override {}
	void Pause() override {}
	void Resume() override {}
	void Frame() override {}
	void MP3_Resume_Audio() override {}
	void MP3_Suspend_Audio() override {}
};

CNullCDAudio g_NullCDAudio;
}

ICDAudio* cdaudio = &g_NullCDAudio;

void CD_Command_f() {}
void MP3_Command_f() {}
void PrimeMusicStream( char*, int ) {}

void CDAudio_Init() {}
void CDAudio_Shutdown() {}
void CDAudio_Play( int, int ) {}
void CDAudio_Pause() {}
void CDAudio_Resume() {}
void MP3_Resume_Audio() {}
void MP3_Suspend_Audio() {}
