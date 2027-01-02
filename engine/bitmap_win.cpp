/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*
*	This product contains software technology licensed from Id
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc.
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/

// bitmap_win.cpp - BMP Loading

#include "winsani_in.h"
#include <winlite.h>
#include "winsani_out.h"
#include "quakedef.h"

void LoadBMP8(FileHandle_t hFile, byte** pPalette, int* nPalette, byte** pImage, int* nWidth, int* nHeight)
{
	RGBQUAD rgrgbPalette[256];
	byte* pPaletteBase = nullptr;
	byte* pOutput = nullptr;
	byte* pTempImage = nullptr;

	BITMAPINFOHEADER bmih;
	BITMAPFILEHEADER bmfh;

	*pImage = nullptr;
	*pPalette = nullptr;
	if (nPalette)
		*nPalette = 0;

	if (nWidth)
		*nWidth = 0;
	if (nHeight)
		*nHeight = 0;

	if (FS_Read(&bmfh, sizeof(BITMAPFILEHEADER), 1, hFile) == sizeof(BITMAPFILEHEADER) && !bmfh.bfReserved1 && !bmfh.bfReserved2)
	{
		if (bmfh.bfSize <= FS_Size(hFile) && FS_Read(&bmih, sizeof(bmih), 1, hFile) == sizeof(bmih)
			&& bmih.biSize == sizeof(bmih)
			&& bmih.biPlanes == 1
			&& bmih.biBitCount == 8
			&& !bmih.biCompression
			&& bmih.biWidth > 0 && bmih.biWidth <= 4096
			&& bmih.biHeight > 0 && bmih.biHeight <= 4096)
		{
			if (!bmih.biClrUsed)
			{
				bmih.biClrUsed = 256;
			}
			else
			{
				if (bmih.biClrUsed > 256)
					goto GetOut;
			}

			if (FS_Read(rgrgbPalette, sizeof(DWORD) * bmih.biClrUsed, 1, hFile) != (int)(sizeof(DWORD) * bmih.biClrUsed))
				goto GetOut;

			const int filePos = FS_Tell(hFile);
			if (bmfh.bfSize < (DWORD)filePos)
				goto GetOut;

			const unsigned int cbBmpBitsa = bmfh.bfSize - (DWORD)filePos;
			if (cbBmpBitsa < 4)
				goto GetOut;

			const DWORD biTrueWidth = ((bmih.biWidth + 3) & ~3);
			const DWORD biPixelCount = biTrueWidth * (DWORD)bmih.biHeight;

			if (biTrueWidth == 0 || biPixelCount < biTrueWidth || biPixelCount > cbBmpBitsa)
				goto GetOut;

			pPaletteBase = (byte*)Mem_Malloc(768);
			if (!pPaletteBase)
				goto GetOut;

			*pPalette = pPaletteBase;
			Q_memset(pPaletteBase, 0, 768);

			byte* pTempPal = pPaletteBase;
			for (DWORD i = 0; i < bmih.biClrUsed; i++)
			{
				pTempPal[0] = rgrgbPalette[i].rgbRed;
				pTempPal[1] = rgrgbPalette[i].rgbGreen;
				pTempPal[2] = rgrgbPalette[i].rgbBlue;
				pTempPal += 3;
			}

			pOutput = (byte*)Mem_Malloc(cbBmpBitsa);
			if (!pOutput)
				goto GetOut;

			if (FS_Read(pOutput, cbBmpBitsa, 1, hFile) != (int)cbBmpBitsa)
				goto GetOut;

			pTempImage = (byte*)Mem_Malloc(biPixelCount);
			if (!pTempImage)
				goto GetOut;

			*pImage = pTempImage;

			byte* pCurrOutput = &pOutput[biTrueWidth * (bmih.biHeight - 1)];

			for (int i = 0; i < bmih.biHeight; i++)
			{
				memcpy(pTempImage, pCurrOutput, biTrueWidth);

				pCurrOutput -= biTrueWidth;
				pTempImage += biTrueWidth;
			}

			Mem_Free(pOutput);
			pOutput = nullptr;

			if (nWidth)
				*nWidth = bmih.biWidth;
			if (nHeight)
				*nHeight = bmih.biHeight;
		}
	}

GetOut:
	if (!pOutput)
	{
		// success path already freed pOutput; only clean up on errors
	}
	else
	{
		Mem_Free(pOutput);
	}

	if (*pImage == nullptr && *pPalette != nullptr)
	{
		Mem_Free(*pPalette);
		*pPalette = nullptr;
	}
	else if (*pImage == nullptr && pPaletteBase != nullptr)
	{
		*pPalette = nullptr;
	}

	if (hFile)
		FS_Close(hFile);
}

byte* LoadBMP16(FileHandle_t fin, qboolean is15bit)
{
	return NULL;
}
