//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: POSIX CPU capability detection.
//
//=============================================================================//

#if defined( __x86_64__ ) || defined( __i386__ )

#define cpuid(in,a,b,c,d)\
  asm("cpuid": "=a" (a), "=b" (b), "=c" (c), "=d" (d) : "a" (in));

bool CheckMMXTechnology( void )
{
	unsigned long eax, ebx, edx, unused;
	cpuid( 1, eax, ebx, unused, edx );
	return ( edx & 0x800000 ) != 0;
}

bool CheckSSETechnology( void )
{
	unsigned long eax, ebx, edx, unused;
	cpuid( 1, eax, ebx, unused, edx );
	return ( edx & 0x2000000L ) != 0;
}

bool CheckSSE2Technology( void )
{
	unsigned long eax, ebx, edx, unused;
	cpuid( 1, eax, ebx, unused, edx );
	return ( edx & 0x04000000 ) != 0;
}

bool Check3DNowTechnology( void )
{
	unsigned long eax, unused;
	cpuid( 0x80000000, eax, unused, unused, unused );

	if( eax > 0x80000000L )
	{
		cpuid( 0x80000001, unused, unused, unused, eax );
		return ( eax & 1 << 31 ) != 0;
	}
	return false;
}

tchar* GetProcessorVendorId()
{
	static char unused;
	static int unused2, unused3;
	static tchar VendorID[ 13 ];

	_EAX = 0;
	asm( "cpuid" );
	unused = 0;

	*( int* ) VendorID = _EBX;

	unused2 = _EDX;
	unused3 = _ECX;

	return VendorID;
}

#else // ARM / other non-x86 POSIX targets

bool CheckMMXTechnology( void ) { return false; }
bool CheckSSETechnology( void ) { return false; }
bool CheckSSE2Technology( void ) { return false; }
bool Check3DNowTechnology( void ) { return false; }

tchar* GetProcessorVendorId()
{
#if defined( __aarch64__ ) || defined( __arm__ )
	static tchar VendorID[] = "ARM";
#else
	static tchar VendorID[] = "POSIX";
#endif
	return VendorID;
}

#endif
