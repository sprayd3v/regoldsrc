//=============================================================================
// GameUI/bitmap_posix.h
//
// Minimal bitmap/GDI structures used by OptionsSubMultiplayer.cpp on Android.
// The file format is identical on every platform; these are just the Win32
// structure definitions and GlobalAlloc helpers that the Win32 SDK provides.
//=============================================================================
#ifndef GAMEUI_BITMAP_POSIX_H
#define GAMEUI_BITMAP_POSIX_H

#include <stdlib.h>

#pragma pack( push, 1 )

struct RGBQUAD
{
	unsigned char rgbBlue;
	unsigned char rgbGreen;
	unsigned char rgbRed;
	unsigned char rgbReserved;
};

struct BITMAPINFOHEADER
{
	unsigned int biSize;
	int biWidth;
	int biHeight;
	unsigned short biPlanes;
	unsigned short biBitCount;
	unsigned int biCompression;
	unsigned int biSizeImage;
	int biXPelsPerMeter;
	int biYPelsPerMeter;
	unsigned int biClrUsed;
	unsigned int biClrImportant;
};

struct BITMAPINFO
{
	BITMAPINFOHEADER bmiHeader;
	RGBQUAD bmiColors[ 256 ];
};

typedef BITMAPINFO *LPBITMAPINFO;

struct BITMAPFILEHEADER
{
	unsigned short bfType;
	unsigned int bfSize;
	unsigned short bfReserved1;
	unsigned short bfReserved2;
	unsigned int bfOffBits;
};

#pragma pack( pop )

typedef void *HGLOBAL;
typedef char *LPSTR;

#define GMEM_MOVEABLE 0x0002
#define GMEM_ZEROINIT 0x0040

inline HGLOBAL GlobalAlloc( unsigned int flags, size_t bytes )
{
	( void )flags;
	return malloc( bytes );
}

inline LPSTR GlobalLock( HGLOBAL h )
{
	return static_cast<LPSTR>( h );
}

inline void GlobalUnlock( HGLOBAL h )
{
	( void )h;
}

inline void GlobalFree( HGLOBAL h )
{
	free( h );
}

#endif // GAMEUI_BITMAP_POSIX_H
