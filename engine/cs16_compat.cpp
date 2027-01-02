// cs16_compat.cpp
//
// Compatibility layer for the FWGS cs16-client (Counter-Strike 1.6 client)
// running on regoldsrc. cs16-client is written for Xash3D FWGS and expects two
// optional extension interfaces besides the classic GoldSrc client API:
//
//   HUD_GetRenderInterface(37, render_api_t *, render_interface_t *)
//   HUD_MobilityInterface(mobile_engfuncs_t *)
//
// Only a small subset of the render API is actually used by cs16-client
// (texture creation/loading/binding for the radar, sniper scope and spectator
// GUI, texture dimensions for aspect correction, Host_Error and
// R_ClearAllDecals). The structs below mirror the ABI of Xash3D's
// common/render_api.h (interface version 37) and engine/mobility_int.h
// (version 2) field by field.

#include "quakedef.h"
#include "client.h"
#include "filesystem.h"
#include "glquake.h"
#include "gl_model.h"
#include "gl_vidnt.h"
#include "vid.h"
#include "tmessage.h"
#include "cmd.h"
#include "host.h"
#include "sys.h"
#include "android_support.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int CS16_GLGetTextureWidth( int texnum );
extern int CS16_GLGetTextureHeight( int texnum );
extern const char* CS16_GLGetTextureName( int texnum );
extern int CS16_GLFindTexture( const char* name );
extern void CS16_GLFreeTexture( int texnum );
extern void R_ClearAllDecals( qboolean includePermanent );

// ---------------------------------------------------------------------------
// render_api_t (Xash3D interface version 37) - ABI compatible layout
// ---------------------------------------------------------------------------
typedef void (*cs16_fn_t)( void );

struct cs16_render_api_t
{
	cs16_fn_t RenderGetParm;
	cs16_fn_t GetDetailScaleForTexture;
	cs16_fn_t GetExtraParmsForTexture;
	cs16_fn_t GetLightStyle;
	cs16_fn_t GetDynamicLight;
	cs16_fn_t GetEntityLight;
	cs16_fn_t LightToTexGamma;
	cs16_fn_t GetFrameTime;
	cs16_fn_t R_SetCurrentEntity;
	cs16_fn_t R_SetCurrentModel;
	cs16_fn_t R_FatPVS;
	cs16_fn_t R_StoreEfrags;
	cs16_fn_t GL_FindTexture;
	cs16_fn_t GL_TextureName;
	cs16_fn_t GL_TextureData;
	cs16_fn_t GL_LoadTexture;
	cs16_fn_t GL_CreateTexture;
	cs16_fn_t GL_LoadTextureArray;
	cs16_fn_t GL_CreateTextureArray;
	cs16_fn_t GL_FreeTexture;
	cs16_fn_t DrawSingleDecal;
	cs16_fn_t R_DecalSetupVerts;
	cs16_fn_t R_EntityRemoveDecals;
	cs16_fn_t AVI_LoadVideo;
	cs16_fn_t AVI_GetVideoInfo;
	cs16_fn_t AVI_GetVideoFrameNumber;
	cs16_fn_t AVI_GetVideoFrame;
	cs16_fn_t AVI_UploadRawFrame;
	cs16_fn_t AVI_FreeVideo;
	cs16_fn_t AVI_IsActive;
	cs16_fn_t AVI_StreamSound;
	cs16_fn_t AVI_Reserved0;
	cs16_fn_t AVI_Reserved1;
	cs16_fn_t GL_Bind;
	cs16_fn_t GL_SelectTexture;
	cs16_fn_t GL_LoadTextureMatrix;
	cs16_fn_t GL_TexMatrixIdentity;
	cs16_fn_t GL_CleanUpTextureUnits;
	cs16_fn_t GL_TexGen;
	cs16_fn_t GL_TextureTarget;
	cs16_fn_t GL_TexCoordArrayMode;
	cs16_fn_t GL_GetProcAddress;
	cs16_fn_t GL_UpdateTexSize;
	cs16_fn_t GL_Reserved0;
	cs16_fn_t GL_Reserved1;
	cs16_fn_t GL_DrawParticles;
	cs16_fn_t EnvShot;
	cs16_fn_t SPR_LoadExt;
	cs16_fn_t LightVec;
	cs16_fn_t StudioGetTexture;
	cs16_fn_t GetOverviewParms;
	cs16_fn_t GetFileByIndex;
	cs16_fn_t pfnSaveFile;
	cs16_fn_t R_Reserved0;
	cs16_fn_t pfnMemAlloc;
	cs16_fn_t pfnMemFree;
	cs16_fn_t pfnGetFilesList;
	cs16_fn_t pfnFileBufferCRC32;
	cs16_fn_t COM_CompareFileTime;
	cs16_fn_t Host_Error;
	cs16_fn_t pfnGetModel;
	cs16_fn_t pfnTime;
	cs16_fn_t Cvar_Set;
	cs16_fn_t S_FadeMusicVolume;
	cs16_fn_t SetRandomSeed;
	cs16_fn_t R_ClearAllDecals;
};

// mobility_int.h, MOBILITY_API_VERSION 2
struct cs16_mobile_engfuncs_t
{
	int version;
	void (*pfnVibrate)( float life, char flags );
	void (*pfnEnableTextInput)( int enable );
	void (*pfnTouchAddClientButton)( const char *name, const char *texture, const char *command, float x1, float y1, float x2, float y2, unsigned char *color, int round, float aspect, int flags );
	void (*pfnTouchAddDefaultButton)( const char *name, const char *texturefile, const char *command, float x1, float y1, float x2, float y2, unsigned char *color, int round, float aspect, int flags );
	void (*pfnTouchHideButtons)( const char *name, unsigned char hide );
	void (*pfnTouchRemoveButton)( const char *name );
	void (*pfnTouchSetClientOnly)( unsigned char state );
	void (*pfnTouchResetDefaultButtons)( void );
	int (*pfnDrawScaledCharacter)( int x, int y, int number, int r, int g, int b, float scale );
	void (*pfnSys_Warn)( const char *format, ... );
	void *(*pfnGetNativeObject)( const char *obj );
	void (*pfnSetCustomClientID)( const char *id );
	char *(*pfnParseFile)( char *data, char *buf, const int size, unsigned int flags, int *len );
};

static cs16_render_api_t g_CS16RenderAPI;
static cs16_mobile_engfuncs_t g_CS16MobileAPI;

// ---------------------------------------------------------------------------
// Image loading (uncompressed/RLE true-color TGA, 24/32 bpp)
// ---------------------------------------------------------------------------
static unsigned short CS16_ReadU16( const unsigned char* p )
{
	return (unsigned short)( p[0] | ( p[1] << 8 ) );
}

static bool CS16_LoadTGABuffer( const unsigned char* file, size_t fileSize, unsigned char** outRgba, int* outW, int* outH )
{
	*outRgba = NULL;
	*outW = *outH = 0;

	if( !file || fileSize < 18 )
		return false;

	const int idLength = file[0];
	const int colorMapType = file[1];
	const int imageType = file[2];
	const int width = CS16_ReadU16( file + 12 );
	const int height = CS16_ReadU16( file + 14 );
	const int bpp = file[16];
	const int descriptor = file[17];
	const int bppBytes = bpp / 8;

	if( colorMapType != 0 || ( imageType != 2 && imageType != 10 ) || ( bppBytes != 3 && bppBytes != 4 ) )
		return false;
	if( width <= 0 || height <= 0 || width > 1024 || height > 1024 )
		return false;

	const size_t pixelCount = (size_t)width * (size_t)height;
	const size_t dataOffset = 18 + (size_t)idLength;
	if( dataOffset >= fileSize )
		return false;

	unsigned char* rgba = (unsigned char*)Mem_Malloc( pixelCount * 4 );
	if( !rgba )
		return false;

	const unsigned char* src = file + dataOffset;
	const unsigned char* end = file + fileSize;
	const bool topOrigin = ( descriptor & 0x20 ) != 0;

	auto StorePixel = [&]( size_t index, const unsigned char* s )
	{
		const int x = (int)( index % (size_t)width );
		const int y = (int)( index / (size_t)width );
		const int dy = topOrigin ? y : ( height - 1 - y );
		unsigned char* d = rgba + ( (size_t)dy * (size_t)width + (size_t)x ) * 4;
		d[0] = s[2];
		d[1] = s[1];
		d[2] = s[0];
		d[3] = ( bppBytes == 4 ) ? s[3] : 255;
	};

	size_t pixel = 0;
	if( imageType == 2 )
	{
		while( pixel < pixelCount && (size_t)( end - src ) >= (size_t)bppBytes )
		{
			StorePixel( pixel++, src );
			src += bppBytes;
		}
	}
	else
	{
		while( pixel < pixelCount && src < end )
		{
			const unsigned char packet = *src++;
			const int count = ( packet & 0x7F ) + 1;
			if( packet & 0x80 )
			{
				if( (size_t)( end - src ) < (size_t)bppBytes )
					break;
				for( int i = 0; i < count && pixel < pixelCount; i++ )
					StorePixel( pixel++, src );
				src += bppBytes;
			}
			else
			{
				for( int i = 0; i < count && pixel < pixelCount; i++ )
				{
					if( (size_t)( end - src ) < (size_t)bppBytes )
						break;
					StorePixel( pixel++, src );
					src += bppBytes;
				}
			}
		}
	}

	if( pixel < pixelCount )
	{
		Mem_Free( rgba );
		return false;
	}

	*outRgba = rgba;
	*outW = width;
	*outH = height;
	return true;
}

static int CS16_CreateRGBA( const char* name, int width, int height, const unsigned char* rgba )
{
	if( !rgba || width <= 0 || height <= 0 )
		return 0;

	char identifier[128];
	Q_strncpy( identifier, name, sizeof( identifier ) - 1 );
	identifier[sizeof( identifier ) - 1] = 0;

	return GL_LoadTexture( identifier, GLT_SPRITE, width, height, const_cast<unsigned char*>( rgba ), 0, TEX_TYPE_RGBA, NULL );
}

static int CS16_LoadTextureFromFile( const char* name )
{
	FileHandle_t f = FS_Open( name, "rb" );
	if( !f )
		return 0;

	const unsigned int size = FS_Size( f );
	if( size == 0 || size > 4 * 1024 * 1024 )
	{
		FS_Close( f );
		return 0;
	}

	unsigned char* data = (unsigned char*)Mem_Malloc( size );
	if( !data )
	{
		FS_Close( f );
		return 0;
	}

	const int read = FS_Read( data, (int)size, 1, f );
	FS_Close( f );
	if( read <= 0 )
	{
		Mem_Free( data );
		return 0;
	}

	unsigned char* rgba = NULL;
	int w = 0, h = 0;
	const bool ok = CS16_LoadTGABuffer( data, size, &rgba, &w, &h );
	Mem_Free( data );
	if( !ok )
		return 0;

	const int texnum = CS16_CreateRGBA( name, w, h, rgba );
	Mem_Free( rgba );
	return texnum;
}

// ---------------------------------------------------------------------------
// render_api_t callbacks
// ---------------------------------------------------------------------------
static intptr_t CS16_RenderGetParm( int parm, int arg )
{
	switch( parm )
	{
	case 1: return CS16_GLGetTextureWidth( arg );   // PARM_TEX_WIDTH
	case 2: return CS16_GLGetTextureHeight( arg );  // PARM_TEX_HEIGHT
	case 21: return ( vid.width * 3 > vid.height * 4 ) ? 1 : 0; // PARM_WIDESCREEN
	case 22: return 1;                              // PARM_FULLSCREEN
	case 23: return vid.width;                      // PARM_SCREEN_WIDTH
	case 24: return vid.height;                     // PARM_SCREEN_HEIGHT
	case 25: return ( cls.state == ca_active ) ? 1 : 0; // PARM_CLIENT_INGAME
	case 27: return 0;                              // PARM_ACTIVE_TMU
	case 28: return 0;                              // PARM_LIGHTSTYLEVALUE
#ifdef __ANDROID__
	case 29: return 1;                              // PARM_MAX_IMAGE_UNITS
	case 34: return 2;                              // PARM_GL_CONTEXT_TYPE = GLES_1_X
	case 35: return 0;                              // PARM_GLES_WRAPPER
#else
	case 29: return gl_mtexable;
	case 34: return 0;                              // PARM_GL_CONTEXT_TYPE = GL
	case 35: return 0;
#endif
	case 30: return ( cls.state == ca_active ) ? 1 : 0; // PARM_CLIENT_ACTIVE
	case 32: return 0;                              // PARM_DEDICATED_SERVER
	case 37: return 255;                            // PARM_WATER_ALPHA
	default: return 0;
	}
}

static int CS16_GL_FindTexture( const char* name )
{
	return CS16_GLFindTexture( name );
}

static const char* CS16_GL_TextureName( unsigned int texnum )
{
	return CS16_GLGetTextureName( (int)texnum );
}

static int CS16_GL_LoadTexture( const char* name, const unsigned char* buf, size_t size, int flags )
{
	(void)buf;
	(void)size;
	(void)flags;

	if( !name || !*name )
		return 0;

	if( !Q_stricmp( name, "*white" ) )
	{
		unsigned char pixels[4 * 4 * 4];
		memset( pixels, 255, sizeof( pixels ) );
		return CS16_CreateRGBA( "*white", 4, 4, pixels );
	}
	if( !Q_stricmp( name, "*black" ) )
	{
		unsigned char pixels[4 * 4 * 4];
		memset( pixels, 0, sizeof( pixels ) );
		return CS16_CreateRGBA( "*black", 4, 4, pixels );
	}

	return CS16_LoadTextureFromFile( name );
}

static int CS16_GL_CreateTexture( const char* name, int width, int height, const void* buffer, int flags )
{
	(void)flags;
	if( !name || !buffer || width <= 0 || height <= 0 )
		return 0;

	return CS16_CreateRGBA( name, width, height, (const unsigned char*)buffer );
}

static void CS16_GL_FreeTexture( unsigned int texnum )
{
	CS16_GLFreeTexture( (int)texnum );
}

static void CS16_GL_SelectTexture( int tmu )
{
	if( tmu <= 0 )
		GL_SelectTexture( TEXTURE0_SGIS );
	else if( tmu == 1 )
		GL_SelectTexture( TEXTURE1_SGIS );
	else
		GL_SelectTexture( TEXTURE2_SGIS );
}

static void CS16_GL_Bind( int tmu, unsigned int texnum )
{
	if( tmu > 0 )
		CS16_GL_SelectTexture( tmu );
	GL_Bind( (int)texnum );
}

static void CS16_Host_Error( const char* error, ... )
{
	char buffer[1024];
	va_list va;
	va_start( va, error );
	vsnprintf( buffer, sizeof( buffer ), error ? error : "Host_Error", va );
	va_end( va );
	Host_Error( "%s", buffer );
}

static void CS16_R_ClearAllDecals( qboolean includePermanent )
{
	R_ClearAllDecals( includePermanent );
}

static float CS16_GetFrameTime( void )
{
	return (float)host_frametime;
}

// ---------------------------------------------------------------------------
// mobile_engfuncs_t callbacks
// ---------------------------------------------------------------------------
static void CS16_Mob_Vibrate( float life, char flags )
{
	(void)life;
	(void)flags;
}

static void CS16_Mob_EnableTextInput( int enable )
{
	(void)enable;
}

static void CS16_Mob_TouchAddButton( const char* name, const char* texture, const char* command,
	float x1, float y1, float x2, float y2, unsigned char* color, int round, float aspect, int flags )
{
	(void)name; (void)texture; (void)command; (void)x1; (void)y1; (void)x2; (void)y2;
	(void)color; (void)round; (void)aspect; (void)flags;
}

static void CS16_Mob_TouchHideButtons( const char* name, unsigned char hide )
{
	(void)name; (void)hide;
}

static void CS16_Mob_TouchRemoveButton( const char* name )
{
	(void)name;
}

static void CS16_Mob_TouchSetClientOnly( unsigned char state )
{
	(void)state;
}

static void CS16_Mob_TouchResetDefaultButtons( void )
{
}

static int CS16_Mob_DrawScaledCharacter( int x, int y, int number, int r, int g, int b, float scale )
{
	(void)scale;
	return TextMessageDrawCharacter( x, y, number, r, g, b );
}

static void CS16_Mob_Sys_Warn( const char* format, ... )
{
	char buffer[1024];
	va_list va;
	va_start( va, format );
	vsnprintf( buffer, sizeof( buffer ), format ? format : "", va );
	va_end( va );
	Con_Printf( "%s", buffer );
	Android_Log( 6, "CS16CLIENT: %s", buffer );
}

static void* CS16_Mob_GetNativeObject( const char* obj )
{
	// "MenuFactory" is not provided (Counter-Strike team/class/buy menus are
	// implemented by the engine VGUI2 panel); "WindowInsets" is optional.
	(void)obj;
	return NULL;
}

static void CS16_Mob_SetCustomClientID( const char* id )
{
	(void)id;
}

static void CS16_InitRenderAPI( void )
{
	memset( &g_CS16RenderAPI, 0, sizeof( g_CS16RenderAPI ) );
	g_CS16RenderAPI.RenderGetParm = (cs16_fn_t)CS16_RenderGetParm;
	g_CS16RenderAPI.GetFrameTime = (cs16_fn_t)CS16_GetFrameTime;
	g_CS16RenderAPI.GL_FindTexture = (cs16_fn_t)CS16_GL_FindTexture;
	g_CS16RenderAPI.GL_TextureName = (cs16_fn_t)CS16_GL_TextureName;
	g_CS16RenderAPI.GL_LoadTexture = (cs16_fn_t)CS16_GL_LoadTexture;
	g_CS16RenderAPI.GL_CreateTexture = (cs16_fn_t)CS16_GL_CreateTexture;
	g_CS16RenderAPI.GL_FreeTexture = (cs16_fn_t)CS16_GL_FreeTexture;
	g_CS16RenderAPI.GL_Bind = (cs16_fn_t)CS16_GL_Bind;
	g_CS16RenderAPI.GL_SelectTexture = (cs16_fn_t)CS16_GL_SelectTexture;
	g_CS16RenderAPI.Host_Error = (cs16_fn_t)CS16_Host_Error;
	g_CS16RenderAPI.R_ClearAllDecals = (cs16_fn_t)CS16_R_ClearAllDecals;
}

static void CS16_InitMobileAPI( void )
{
	memset( &g_CS16MobileAPI, 0, sizeof( g_CS16MobileAPI ) );
	g_CS16MobileAPI.version = 2;
	g_CS16MobileAPI.pfnVibrate = CS16_Mob_Vibrate;
	g_CS16MobileAPI.pfnEnableTextInput = CS16_Mob_EnableTextInput;
	g_CS16MobileAPI.pfnTouchAddClientButton = CS16_Mob_TouchAddButton;
	g_CS16MobileAPI.pfnTouchAddDefaultButton = CS16_Mob_TouchAddButton;
	g_CS16MobileAPI.pfnTouchHideButtons = CS16_Mob_TouchHideButtons;
	g_CS16MobileAPI.pfnTouchRemoveButton = CS16_Mob_TouchRemoveButton;
	g_CS16MobileAPI.pfnTouchSetClientOnly = CS16_Mob_TouchSetClientOnly;
	g_CS16MobileAPI.pfnTouchResetDefaultButtons = CS16_Mob_TouchResetDefaultButtons;
	g_CS16MobileAPI.pfnDrawScaledCharacter = CS16_Mob_DrawScaledCharacter;
	g_CS16MobileAPI.pfnSys_Warn = CS16_Mob_Sys_Warn;
	g_CS16MobileAPI.pfnGetNativeObject = CS16_Mob_GetNativeObject;
	g_CS16MobileAPI.pfnSetCustomClientID = CS16_Mob_SetCustomClientID;
	g_CS16MobileAPI.pfnParseFile = NULL;
}

// Called by the client loader for Counter-Strike modules. Mirrors what the
// Xash3D engine does at client load time.
void ClientDLL_CS16CompatInit( void* hClientDLL )
{
	if( !hClientDLL )
		return;

	typedef int (*pfnGetRenderInterface_t)( int version, void* renderfuncs, void* callback );
	typedef int (*pfnMobilityInterface_t)( void* mobileapi );

	pfnGetRenderInterface_t pfnGetRenderInterface =
		(pfnGetRenderInterface_t)Sys_GetProcAddress( hClientDLL, "HUD_GetRenderInterface" );
	pfnMobilityInterface_t pfnMobilityInterface =
		(pfnMobilityInterface_t)Sys_GetProcAddress( hClientDLL, "HUD_MobilityInterface" );

	int renderOk = 0;
	int mobileOk = 0;

	if( pfnGetRenderInterface )
	{
		unsigned char callback[ 128 ];
		memset( callback, 0, sizeof( callback ) );
		CS16_InitRenderAPI();
		renderOk = pfnGetRenderInterface( 37, &g_CS16RenderAPI, callback );
	}

	if( pfnMobilityInterface )
	{
		CS16_InitMobileAPI();
		mobileOk = pfnMobilityInterface( &g_CS16MobileAPI ) == 0 ? 1 : 0;
	}

	Android_Log( 4, "CS16 compat: HUD_GetRenderInterface=%s HUD_MobilityInterface=%s render=%d mobile=%d",
		pfnGetRenderInterface ? "yes" : "no", pfnMobilityInterface ? "yes" : "no", renderOk, mobileOk );
}
