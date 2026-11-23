// Minimal Steam API stubs for Android. The engine and GameUI guard every
// Steam call behind interface checks, so returning null/no-op is sufficient.
class ISteamApps;
class ISteamHTTP;
class CCallbackBase;

extern "C" ISteamApps* SteamApps()
{
	return nullptr;
}

extern "C" ISteamHTTP* SteamHTTP()
{
	return nullptr;
}

extern "C" void SteamAPI_RegisterCallResult( CCallbackBase*, unsigned long long )
{
}

extern "C" void SteamAPI_UnregisterCallResult( CCallbackBase*, unsigned long long )
{
}

class ISteamUser;

extern "C" ISteamUser* SteamUser()
{
	return nullptr;
}

// Windows-only voice capture backends are excluded from the Android build.
class IVoiceRecord;
class IMixerControls;

IVoiceRecord* CreateVoiceRecord_DSound( int )
{
	return nullptr;
}

IVoiceRecord* CreateVoiceRecord_WaveIn( int )
{
	return nullptr;
}

IMixerControls* GetMixerControls()
{
	return nullptr;
}

class ISteamFriends;
class ISteamGameServer;

extern "C" ISteamFriends* SteamFriends()
{
	return nullptr;
}

extern "C" ISteamGameServer* SteamGameServer()
{
	return nullptr;
}

extern "C" bool SteamAPI_Init()
{
	return false;
}

extern "C" void SteamAPI_Shutdown()
{
}

extern "C" void SteamAPI_RunCallbacks()
{
}

extern "C" void SteamAPI_RegisterCallback( void*, int )
{
}

extern "C" void SteamAPI_UnregisterCallback( void* )
{
}

extern "C" bool SteamGameServer_Init( unsigned int, unsigned short, unsigned short, unsigned short, int, const char* )
{
	return false;
}

extern "C" void SteamGameServer_Shutdown()
{
}

extern "C" void SteamGameServer_RunCallbacks()
{
}
