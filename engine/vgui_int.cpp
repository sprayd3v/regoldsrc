#include "quakedef.h"
#include "vgui_EngineSurface.h"
#include "vgui_int.h"

extern void Xash3D_ServerSupp_Init( void );
extern void Xash3D_ServerSupp_Shutdown( void );

void VGui_Startup()
{
	VGuiWrap_Startup();
	VGuiWrap2_Startup();
	Xash3D_ServerSupp_Init();
}

void VGui_Shutdown()
{
	Xash3D_ServerSupp_Shutdown();
	VGuiWrap_Shutdown();
	VGuiWrap2_Shutdown();
	EngineSurface::freeEngineSurface();
}

void VGui_CallEngineSurfaceAppHandler( void* event, void* userData )
{
	if( !VGuiWrap2_CallEngineSurfaceAppHandler( event, userData ) )
		VGuiWrap_CallEngineSurfaceAppHandler( event, userData );
}

void* VGui_GetPanel()
{
	return VGuiWrap_GetPanel();
}

void VGui_ReleaseMouse()
{
	VGuiWrap_ReleaseMouse();
	VGuiWrap2_ReleaseMouse();
}

void VGui_GetMouse()
{
	VGuiWrap_GetMouse();
	VGuiWrap2_GetMouse();
}

void VGui_SetVisible( int state )
{
	VGuiWrap_SetVisible( state );
	VGuiWrap2_SetVisible( state );
}

void VGui_Paint()
{
	if( VGuiWrap2_UseVGUI1() )
	{
		VGuiWrap_Paint( VGuiWrap2_IsGameUIVisible() == 0 );
	}
	else
	{
		VGuiWrap_Paint( false );
	}
	
	VGuiWrap2_Paint();
}

int VGui_GameUIKeyPressed()
{
	return VGuiWrap2_GameUIKeyPressed();
}

int VGui_Key_Event( int down, int keynum, const char* pszCurrentBinding )
{
	return VGuiWrap2_Key_Event( down, keynum, pszCurrentBinding ) != 0;
}

#if !defined(WIN32) && !defined(__ANDROID__)
#ifdef WIN32
#pragma pack( push )
#pragma pack( 1 )
#endif

struct
#ifndef WIN32
	__attribute__( ( packed ) ) __attribute__( ( aligned( 2 ) ) )
#endif
	BITMAPFILEHEADER
{
	uint16 bfType;
	uint32 bfSize;
	uint16 bfReserved1;
	uint16 bfReserved2;
	uint32 bfOffBits;
};

#ifdef WIN32
#pragma pack( pop )
#endif

struct BITMAPINFOHEADER
{
	uint32 biSize;
	int32 biWidth;
	int32 biHeight;
	uint16 biPlanes;
	uint16 biBitCount;
	uint32 biCompression;
	uint32 biSizeImage;
	int32 biXPelsPerMeter;
	int32 biYPelsPerMeter;
	uint32 biClrUsed;
	uint32 biClrImportant;
};
#endif

struct BMPQuad
{
	byte b, g, r, reserved;
};

/*struct BITMAPINFO
{
	BITMAPINFOHEADER    bmiHeader;
	BMPQuad             bmiColors[ 1 ];
};*/
#define BMP_TYPE 0x4D42

int VGui_LoadBMP(FileHandle_t file, byte* buffer, int bufsize, int* width, int* height)
{
	if( !buffer || !width || !height || bufsize < 4 )
		return 0;

	BITMAPFILEHEADER bmfHeader = {};
	const int fileSize = static_cast<int>( FS_Size( file ) );
	const int minHeaderSize = static_cast<int>( sizeof( BITMAPFILEHEADER ) + sizeof( BITMAPINFOHEADER ) );

	if( fileSize < minHeaderSize ||
		FS_Read( &bmfHeader, sizeof( bmfHeader ), 1, file ) != static_cast<int>( sizeof( bmfHeader ) ) ||
		bmfHeader.bfType != BMP_TYPE )
	{
		FS_Close( file );
		return 0;
	}

	const int dibSize = fileSize - static_cast<int>( sizeof( BITMAPFILEHEADER ) );
	if( dibSize < static_cast<int>( sizeof( BITMAPINFOHEADER ) ) || dibSize > 64 * 1024 * 1024 )
	{
		FS_Close( file );
		return 0;
	}

	char* pDIB = static_cast<char*>( malloc( dibSize ) );
	if( !pDIB )
	{
		FS_Close( file );
		return 0;
	}

	if( FS_Read( pDIB, dibSize, 1, file ) != dibSize )
	{
		free( pDIB );
		FS_Close( file );
		return 0;
	}

	BITMAPINFO* pInfo = reinterpret_cast<BITMAPINFO*>( pDIB );
	const BITMAPINFOHEADER& header = pInfo->bmiHeader;

	int w = static_cast<int>( header.biWidth );
	int h = static_cast<int>( header.biHeight );
	const bool topDown = h < 0;
	if( h < 0 )
		h = -h;

	// The old code trusted every header field and the ignored bufsize, so a
	// bad logo BMP could write far past the caller's 512x512 RGBA buffer.
	if( header.biSize < sizeof( BITMAPINFOHEADER ) || w <= 0 || h <= 0 ||
		w > 4096 || h > 4096 || header.biPlanes != 1 ||
		header.biBitCount != 8 || header.biCompression != 0 ||
		static_cast<long long>( w ) * h * 4 > bufsize )
	{
		free( pDIB );
		FS_Close( file );
		return 0;
	}

	const int headerBytes = static_cast<int>( header.biSize );
	const int pixelOffset = static_cast<int>( bmfHeader.bfOffBits ) -
		static_cast<int>( sizeof( BITMAPFILEHEADER ) );
	const int paletteBytes = 256 * static_cast<int>( sizeof( RGBQUAD ) );
	const int rowBytes = ( ( w + 3 ) / 4 ) * 4;

	if( pixelOffset < headerBytes + paletteBytes ||
		pixelOffset < 0 || pixelOffset > dibSize ||
		static_cast<long long>( pixelOffset ) + static_cast<long long>( rowBytes ) * h > dibSize )
	{
		free( pDIB );
		FS_Close( file );
		return 0;
	}

	RGBQUAD* pPalette = reinterpret_cast<RGBQUAD*>( pDIB + headerBytes );
	const byte* src = reinterpret_cast<const byte*>( pDIB + pixelOffset );

	for( int y = 0; y < h; ++y )
	{
		const int srcRow = topDown ? y : ( h - y - 1 );
		const byte* row = src + rowBytes * srcRow;

		for( int x = 0; x < w; ++x )
		{
			const byte index = row[ x ];
			byte* dst = buffer + 4 * ( x + y * w );

			dst[ 0 ] = pPalette[ index ].rgbRed;
			dst[ 1 ] = pPalette[ index ].rgbGreen;
			dst[ 2 ] = pPalette[ index ].rgbBlue;
			dst[ 3 ] = 0xFF;
		}
	}

	*width = w;
	*height = h;

	free( pDIB );
	FS_Close( file );
	return 1;
}
