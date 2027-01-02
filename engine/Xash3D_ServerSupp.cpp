// Xash3D_ServerSupp.cpp
//
// Xash3D / GoldSrc static HTTP server-list support and the in-engine server
// browser used by Android (and available as the "xash_serverbrowser" console
// command everywhere).
//
// The list source follows Xash3D FWGS' static HTTP protocol
// (Documentation/protocol/http-server-list.md):
//   GET <base>/v1/servers/<gamedir>
//   "ip <address>" = Xash3D server (protocol 49)
//   "gs <address>" = GoldSrc server (protocol 48)
//
// The gamedir comes from the active mod (valve -> HL, cstrike -> CS 1.6),
// so Counter-Strike opens the Counter-Strike server list instead of valve's.

#include "quakedef.h"
#include "cmd.h"
#include "vgui_int.h"
#include "android_support.h"

#include <vgui/ISurface.h>
#include <vgui/IVGui.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/Frame.h>
#include <vgui_controls/Label.h>
#include <vgui_controls/ListPanel.h>
#include <KeyValues.h>

#include <vector>
#include <string>
#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cctype>

#ifdef _WIN32
#include <winsock.h>
typedef int XashSockLen;
#ifndef SHUT_RDWR
#define SHUT_RDWR SD_BOTH
#endif
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
typedef socklen_t XashSockLen;
#endif

// ---------------------------------------------------------------------------
// Backend: static HTTP server list + UDP A2S_INFO probing
// ---------------------------------------------------------------------------

struct XashServerInfo
{
	char name[160];
	char map[64];
	char gamedir[64];
	char description[160];
	char address[96];
	char version[64];
	int protocol;
	int players;
	int maxPlayers;
	int bots;
	int ping;
	int password;
	int secure;
};

enum XashSuppState
{
	XASH_SUPP_IDLE = 0,
	XASH_SUPP_FETCHING = 1,
	XASH_SUPP_QUERYING = 2,
	XASH_SUPP_DONE = 3,
};

struct XashPendingServer
{
	std::string address;
	struct sockaddr_in sa;
	double sendTime;
	double lastQueryTime;
	int sends;
	bool responded;
	bool challengeSeen;
	unsigned int challenge;
	XashServerInfo info;
};

#ifdef _WIN32
typedef SOCKET XashSocket;
#define XASH_INVALID_SOCKET INVALID_SOCKET
static bool XashSocketWouldBlock( void )
{
	int err = WSAGetLastError();
	return err == WSAEWOULDBLOCK || err == WSAEINPROGRESS || err == WSAEINTR;
}
static bool XashSocketInProgress( void )
{
	int err = WSAGetLastError();
	return err == WSAEWOULDBLOCK || err == WSAEINPROGRESS || err == WSAEINVAL;
}
static bool XashSocketInterrupted( void )
{
	return WSAGetLastError() == WSAEINTR;
}
static void XashCloseSocket( XashSocket s )
{
	if( s != XASH_INVALID_SOCKET )
		closesocket( s );
}
static bool XashSetNonBlocking( XashSocket s )
{
	u_long one = 1;
	return ioctlsocket( s, FIONBIO, &one ) == 0;
}
#else
typedef int XashSocket;
#define XASH_INVALID_SOCKET (-1)
static bool XashSocketWouldBlock( void )
{
	return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS;
}
static bool XashSocketInProgress( void )
{
	return errno == EINPROGRESS || errno == EWOULDBLOCK || errno == EAGAIN;
}
static bool XashSocketInterrupted( void )
{
	return errno == EINTR;
}
static void XashCloseSocket( XashSocket s )
{
	if( s != XASH_INVALID_SOCKET )
		close( s );
}
static bool XashSetNonBlocking( XashSocket s )
{
	int flags = fcntl( s, F_GETFL, 0 );
	if( flags < 0 )
		return false;
	return fcntl( s, F_SETFL, flags | O_NONBLOCK ) == 0;
}
#endif

static const char* const kStaticListBaseUrl = "http://xash.su/server-list/v1/servers/";

// Fallback addresses from FWGS/server-list when the HTTP list is unreachable.
// "gs" rows are GoldSrc protocol-48 servers; "ip" rows are Xash3D protocol-49.
static const char* const kFallbackValveServers[] =
{
	"104.239.127.57:27015",
	"195.20.109.104:27015",
	"82.67.199.14:27015",
	"84.30.105.111:27023",
};

static const char* const kFallbackCStrikeServers[] =
{
	"104.234.65.245:27300",
	"131.196.196.196:27020",
	"176.118.222.43:27016",
	"177.54.201.194:27015",
	"188.82.25.32:27015",
};

static XashSuppState g_State = XASH_SUPP_IDLE;
static char g_StatusText[256] = "Ready";
static int g_Revision = 0;
static int g_LastResponded = 0;
static int g_LastCandidateCount = 0;
static std::vector<XashServerInfo> g_Servers;
static std::vector<XashPendingServer> g_Pending;
static std::vector<std::string> g_AddressCandidates;

// HTTP state
static XashSocket g_HttpSock = XASH_INVALID_SOCKET;
static bool g_HttpConnectPending = false;
static bool g_HttpConnected = false;
static bool g_HttpSentRequest = false;
static bool g_HttpDone = false;
static bool g_HttpFailed = false;
static double g_HttpStartTime = 0.0;
static double g_HttpLastDataTime = 0.0;
static std::string g_HttpHost = "xash.su";
static std::string g_HttpPath = "/server-list/v1/servers/valve";
static std::string g_ActiveGameDir = "valve";

static const char* XashGetActiveGameDir( void )
{
	if( !Q_stricmp( com_gamedir, "cstrike_beta" ) )
		return "cstrike";

	if( com_gamedir[0] )
		return com_gamedir;

	return "valve";
}
static std::string g_HttpResponse;
static std::string g_HttpBody;

// UDP query state
static XashSocket g_QuerySock = XASH_INVALID_SOCKET;
static double g_QueryStartTime = 0.0;

static double XashNow( void )
{
	using namespace std::chrono;
	return duration<double>( steady_clock::now().time_since_epoch() ).count();
}

static bool XashStringEndsWith( const std::string& value, const std::string& suffix )
{
	return value.size() >= suffix.size() &&
		value.compare( value.size() - suffix.size(), suffix.size(), suffix ) == 0;
}

static std::string XashTrim( const std::string& s )
{
	size_t start = 0;
	while( start < s.size() && (unsigned char)s[start] <= ' ' )
		start++;
	size_t end = s.size();
	while( end > start && (unsigned char)s[end - 1] <= ' ' )
		end--;
	return s.substr( start, end - start );
}

static std::string XashLower( const std::string& s )
{
	std::string out = s;
	for( size_t i = 0; i < out.size(); ++i )
		out[i] = (char)tolower( (unsigned char)out[i] );
	return out;
}

static std::string XashAddressKey( const std::string& s )
{
	std::string out;
	for( size_t i = 0; i < s.size(); ++i )
	{
		if( isspace( (unsigned char)s[i] ) )
			continue;
		out.push_back( (char)tolower( (unsigned char)s[i] ) );
	}
	return out;
}

static bool XashAddAddressCandidate( const std::string& raw )
{
	std::string addr = XashTrim( raw );
	if( addr.size() < 3 || addr.size() > 90 )
		return false;
	// Addresses are "host:port" or bare "host".
	if( addr.find( ':' ) == std::string::npos )
		addr += ":27015";

	const std::string key = XashAddressKey( addr );
	for( size_t i = 0; i < g_AddressCandidates.size(); ++i )
	{
		if( XashAddressKey( g_AddressCandidates[i] ) == key )
			return false;
	}
	g_AddressCandidates.push_back( addr );
	return true;
}

static bool XashResolveAddress( const std::string& address, struct sockaddr_in& out )
{
	std::string host = address;
	int port = 27015;

	size_t colon = address.rfind( ':' );
	if( colon != std::string::npos )
	{
		host = address.substr( 0, colon );
		port = atoi( address.c_str() + colon + 1 );
		if( port <= 0 || port > 65535 )
			port = 27015;
	}

	if( host.size() >= 2 && host.front() == '[' && host.back() == ']' )
		host = host.substr( 1, host.size() - 2 );

	memset( &out, 0, sizeof( out ) );
	out.sin_family = AF_INET;
	out.sin_port = htons( (unsigned short)port );

	unsigned long ip = inet_addr( host.c_str() );
	if( ip != INADDR_NONE )
	{
		out.sin_addr.s_addr = ip;
		return true;
	}

	struct hostent* he = gethostbyname( host.c_str() );
	if( !he || !he->h_addr_list || !he->h_addr_list[0] || he->h_length < 4 )
		return false;

	memcpy( &out.sin_addr, he->h_addr_list[0], 4 );
	return true;
}

static void XashCloseHttp( void )
{
	if( g_HttpSock != XASH_INVALID_SOCKET )
		XashCloseSocket( g_HttpSock );
	g_HttpSock = XASH_INVALID_SOCKET;
	g_HttpConnectPending = false;
	g_HttpConnected = false;
	g_HttpSentRequest = false;
}

static void XashCloseQuerySocket( void )
{
	if( g_QuerySock != XASH_INVALID_SOCKET )
		XashCloseSocket( g_QuerySock );
	g_QuerySock = XASH_INVALID_SOCKET;
}

static void XashStartHttpFetch( void )
{
	XashCloseHttp();
	g_HttpDone = false;
	g_HttpFailed = false;
	g_HttpResponse.clear();
	g_HttpBody.clear();
	g_HttpStartTime = XashNow();
	g_HttpLastDataTime = g_HttpStartTime;

	g_ActiveGameDir = XashGetActiveGameDir();
	std::string url = std::string( kStaticListBaseUrl ) + g_ActiveGameDir;
	const char* scheme = strstr( url.c_str(), "://" );
	if( !scheme )
	{
		g_HttpFailed = true;
		return;
	}
	const char* hostStart = scheme + 3;
	const char* pathStart = strchr( hostStart, '/' );
	std::string hostPort = pathStart ? std::string( hostStart, pathStart - hostStart ) : std::string( hostStart );
	g_HttpPath = pathStart ? std::string( pathStart ) : std::string( "/" );
	g_HttpHost = hostPort;

	size_t colon = hostPort.find( ':' );
	if( colon != std::string::npos )
	{
		g_HttpHost = hostPort.substr( 0, colon );
	}

	struct hostent* he = gethostbyname( g_HttpHost.c_str() );
	if( !he || !he->h_addr_list || !he->h_addr_list[0] || he->h_length < 4 )
	{
		Android_Log( 6, "XASH_SB HTTP resolve failed host=%s", g_HttpHost.c_str() );
		g_HttpFailed = true;
		return;
	}

	g_HttpSock = socket( AF_INET, SOCK_STREAM, IPPROTO_TCP );
	if( g_HttpSock == XASH_INVALID_SOCKET )
	{
		g_HttpFailed = true;
		return;
	}
	if( !XashSetNonBlocking( g_HttpSock ) )
	{
		XashCloseHttp();
		g_HttpFailed = true;
		return;
	}

	struct sockaddr_in sa;
	memset( &sa, 0, sizeof( sa ) );
	sa.sin_family = AF_INET;
	sa.sin_port = htons( 80 );
	memcpy( &sa.sin_addr, he->h_addr_list[0], 4 );

	int rc = connect( g_HttpSock, (struct sockaddr*)&sa, sizeof( sa ) );
	if( rc == 0 )
	{
		g_HttpConnected = true;
	}
	else if( XashSocketInProgress() )
	{
		g_HttpConnectPending = true;
	}
	else
	{
		Android_Log( 6, "XASH_SB HTTP connect failed errno=%d", errno );
		XashCloseHttp();
		g_HttpFailed = true;
		return;
	}

	Android_Log( 4, "XASH_SB HTTP GET http://%s%s (gamedir=%s)", g_HttpHost.c_str(), g_HttpPath.c_str(), g_ActiveGameDir.c_str() );
}

static bool XashPumpHttpConnect( void )
{
	if( !g_HttpConnectPending || g_HttpSock == XASH_INVALID_SOCKET )
		return g_HttpConnected;

	fd_set writefds;
	FD_ZERO( &writefds );
	FD_SET( g_HttpSock, &writefds );
	struct timeval tv;
	tv.tv_sec = 0;
	tv.tv_usec = 0;
#ifdef _WIN32
	int rc = select( 0, NULL, &writefds, NULL, &tv );
#else
	int rc = select( g_HttpSock + 1, NULL, &writefds, NULL, &tv );
#endif
	if( rc <= 0 )
		return false;

	int soError = 0;
	XashSockLen optLen = sizeof( soError );
	getsockopt( g_HttpSock, SOL_SOCKET, SO_ERROR, (char*)&soError, &optLen );
	if( soError != 0 )
	{
		Android_Log( 6, "XASH_SB HTTP connect error=%d", soError );
		g_HttpFailed = true;
		XashCloseHttp();
		return false;
	}
	g_HttpConnectPending = false;
	g_HttpConnected = true;
	return true;
}

static void XashPumpHttp( void )
{
	if( g_HttpDone || g_HttpFailed )
		return;

	const double now = XashNow();
	if( now - g_HttpStartTime > 6.0 || now - g_HttpLastDataTime > 4.0 )
	{
		Android_Log( 6, "XASH_SB HTTP timeout" );
		g_HttpFailed = true;
		XashCloseHttp();
		return;
	}

	if( !g_HttpConnected )
	{
		if( !XashPumpHttpConnect() )
			return;
	}

	if( !g_HttpSentRequest )
	{
		char request[768];
		int len = snprintf( request, sizeof( request ),
			"GET %s HTTP/1.0\r\n"
			"Host: %s\r\n"
			"User-Agent: Xash3D-FWGS/Android\r\n"
			"Accept: */*\r\n"
			"Connection: close\r\n"
			"\r\n",
			g_HttpPath.c_str(), g_HttpHost.c_str() );
		int sent = send( g_HttpSock, request, len, 0 );
		if( sent < 0 )
		{
			if( XashSocketWouldBlock() )
				return;
			g_HttpFailed = true;
			XashCloseHttp();
			return;
		}
		g_HttpSentRequest = true;
	}

	char buffer[1024];
	for( int i = 0; i < 8; ++i )
	{
		int n = recv( g_HttpSock, buffer, sizeof( buffer ), 0 );
		if( n > 0 )
		{
			g_HttpResponse.append( buffer, n );
			g_HttpLastDataTime = now;
			continue;
		}
		if( n == 0 )
		{
			g_HttpDone = true;
			break;
		}
		if( XashSocketWouldBlock() )
			break;
		if( XashSocketInterrupted() )
			continue;
		Android_Log( 6, "XASH_SB HTTP recv error errno=%d", errno );
		g_HttpFailed = true;
		break;
	}

	// Parse headers as soon as available.
	size_t headerEnd = g_HttpResponse.find( "\r\n\r\n" );
	if( headerEnd == std::string::npos )
	{
		if( g_HttpDone )
			g_HttpFailed = true;
		return;
	}

	std::string headerBlock = g_HttpResponse.substr( 0, headerEnd );
	std::string headersLower = XashLower( headerBlock );

	// Require HTTP 200.
	size_t firstLineEnd = headerBlock.find( "\r\n" );
	std::string statusLine = firstLineEnd == std::string::npos ? headerBlock : headerBlock.substr( 0, firstLineEnd );
	if( statusLine.find( " 200" ) == std::string::npos )
	{
		Android_Log( 6, "XASH_SB HTTP status not 200: %s", statusLine.c_str() );
		g_HttpFailed = true;
		XashCloseHttp();
		return;
	}

	std::string body = g_HttpResponse.substr( headerEnd + 4 );
	bool chunked = headersLower.find( "transfer-encoding: chunked" ) != std::string::npos;

	long contentLength = -1;
	size_t clPos = headersLower.find( "content-length:" );
	if( clPos != std::string::npos )
	{
		contentLength = atol( headersLower.c_str() + clPos + 15 );
	}

	if( chunked )
	{
		// Decode chunks until the terminating 0-length chunk arrives.
		std::string decoded;
		size_t pos = 0;
		bool complete = false;
		while( true )
		{
			size_t eol = body.find( "\r\n", pos );
			if( eol == std::string::npos )
				break;
			std::string sizeLine = body.substr( pos, eol - pos );
			size_t semi = sizeLine.find( ';' );
			if( semi != std::string::npos )
				sizeLine = sizeLine.substr( 0, semi );
			unsigned long chunkSize = strtoul( sizeLine.c_str(), NULL, 16 );
			pos = eol + 2;
			if( chunkSize == 0 )
			{
				complete = true;
				break;
			}
			if( body.size() < pos + chunkSize + 2 )
				break;
			decoded.append( body, pos, chunkSize );
			pos += chunkSize + 2;
		}
		if( complete )
		{
			g_HttpBody = decoded;
			g_HttpDone = true;
		}
	}
	else if( contentLength >= 0 )
	{
		if( (long)body.size() >= contentLength )
		{
			g_HttpBody = body.substr( 0, (size_t)contentLength );
			g_HttpDone = true;
		}
	}
	else if( g_HttpDone )
	{
		g_HttpBody = body;
	}
}

static void XashParseStaticListBody( const std::string& body )
{
	// Format: <directive> <address> per line, comments start with # or //
	size_t pos = 0;
	int addedGs = 0;
	int addedIp = 0;
	while( pos < body.size() )
	{
		size_t eol = body.find( '\n', pos );
		if( eol == std::string::npos )
			eol = body.size();
		std::string line = XashTrim( body.substr( pos, eol - pos ) );
		pos = eol + 1;

		if( line.empty() || line[0] == '#' || ( line.size() >= 2 && line[0] == '/' && line[1] == '/' ) )
			continue;

		// Tokenize: directive then address (strip quotes).
		char directive[32] = {};
		char addressToken[256] = {};
		if( sscanf( line.c_str(), "%31s %255s", directive, addressToken ) != 2 )
			continue;

		std::string addr = addressToken;
		if( addr.size() >= 2 && addr.front() == '"' && addr.back() == '"' )
			addr = addr.substr( 1, addr.size() - 2 );
		std::string dirLower = XashLower( directive );

		if( dirLower == "gs" )
		{
			// GoldSrc protocol 48 server (directly joinable).
			if( XashAddAddressCandidate( addr ) )
				addedGs++;
		}
		else if( dirLower == "ip" )
		{
			// Xash3D protocol 49 server (listed and probed; join needs the
			// protocol-49 client stack, see JoinSelected).
			if( XashAddAddressCandidate( addr ) )
				addedIp++;
		}
	}
	Android_Log( 4, "XASH_SB static list parsed: gs=%d ip=%d total_candidates=%d gamedir=%s",
		addedGs, addedIp, (int)g_AddressCandidates.size(), g_ActiveGameDir.c_str() );
}

static void XashSendQueriesToPending( XashPendingServer& server, bool includeChallenge )
{
	if( g_QuerySock == XASH_INVALID_SOCKET )
		return;

	static const unsigned char sourceQuery[] = {
		0xFF, 0xFF, 0xFF, 0xFF,
		'T','S','o','u','r','c','e',' ','E','n','g','i','n','e',' ','Q','u','e','r','y', 0
	};
	static const unsigned char detailsQuery[] = {
		0xFF, 0xFF, 0xFF, 0xFF,
		'd','e','t','a','i','l','s', 0
	};

	if( includeChallenge )
	{
		// Source A2S_INFO challenge: append the 4-byte challenge little-endian.
		unsigned char packet[ sizeof( sourceQuery ) + 4 ];
		memcpy( packet, sourceQuery, sizeof( sourceQuery ) );
		packet[ sizeof( sourceQuery ) + 0 ] = (unsigned char)( server.challenge & 0xFF );
		packet[ sizeof( sourceQuery ) + 1 ] = (unsigned char)( ( server.challenge >> 8 ) & 0xFF );
		packet[ sizeof( sourceQuery ) + 2 ] = (unsigned char)( ( server.challenge >> 16 ) & 0xFF );
		packet[ sizeof( sourceQuery ) + 3 ] = (unsigned char)( ( server.challenge >> 24 ) & 0xFF );
		sendto( g_QuerySock, (const char*)packet, (int)sizeof( packet ), 0,
			(const struct sockaddr*)&server.sa, sizeof( server.sa ) );
	}
	else
	{
		sendto( g_QuerySock, (const char*)sourceQuery, (int)sizeof( sourceQuery ), 0,
			(const struct sockaddr*)&server.sa, sizeof( server.sa ) );
		sendto( g_QuerySock, (const char*)detailsQuery, (int)sizeof( detailsQuery ), 0,
			(const struct sockaddr*)&server.sa, sizeof( server.sa ) );
	}
}

static void XashBeginQuerying( void )
{
	XashCloseHttp();
	XashCloseQuerySocket();
	g_Pending.clear();
	g_Servers.clear();
	g_Revision++;

	g_QuerySock = socket( AF_INET, SOCK_DGRAM, IPPROTO_UDP );
	if( g_QuerySock == XASH_INVALID_SOCKET )
	{
		g_State = XASH_SUPP_DONE;
		snprintf( g_StatusText, sizeof( g_StatusText ), "Network unavailable (UDP socket failed)" );
		g_Revision++;
		return;
	}
	XashSetNonBlocking( g_QuerySock );

	for( size_t i = 0; i < g_AddressCandidates.size(); ++i )
	{
		XashPendingServer p;
		memset( &p, 0, sizeof( p ) );
		p.address = g_AddressCandidates[i];
		if( !XashResolveAddress( p.address, p.sa ) )
		{
			Android_Log( 6, "XASH_SB could not resolve %s", p.address.c_str() );
			continue;
		}
		memset( &p.info, 0, sizeof( p.info ) );
		snprintf( p.info.address, sizeof( p.info.address ), "%s", p.address.c_str() );
		p.responded = false;
		p.sends = 0;
		p.sendTime = 0.0;
		p.lastQueryTime = -1000.0;
		g_Pending.push_back( p );
	}

	g_LastCandidateCount = (int)g_Pending.size();
	g_LastResponded = 0;
	g_QueryStartTime = XashNow();
	g_State = XASH_SUPP_QUERYING;
	snprintf( g_StatusText, sizeof( g_StatusText ), "Querying %d server(s)...", g_LastCandidateCount );
	Android_Log( 4, "XASH_SB querying %d candidates", g_LastCandidateCount );

	if( g_Pending.empty() )
	{
		g_State = XASH_SUPP_DONE;
		snprintf( g_StatusText, sizeof( g_StatusText ), "No server addresses available" );
		XashCloseQuerySocket();
		g_Revision++;
	}
}

struct XashPacketReader
{
	const unsigned char* data;
	size_t size;
	size_t pos;
	bool ok;

	XashPacketReader( const unsigned char* d, size_t s, size_t start )
		: data( d ), size( s ), pos( start ), ok( true ) {}

	unsigned char ReadU8( void )
	{
		if( pos >= size ) { ok = false; return 0; }
		return data[pos++];
	}
	unsigned short ReadU16( void )
	{
		unsigned short lo = ReadU8();
		unsigned short hi = ReadU8();
		return (unsigned short)( lo | ( hi << 8 ) );
	}
	bool ReadString( char* out, size_t outSize )
	{
		if( outSize == 0 ) outSize = 1;
		size_t start = pos;
		while( pos < size && data[pos] != 0 )
			pos++;
		if( pos >= size )
		{
			ok = false;
			out[0] = 0;
			return false;
		}
		size_t len = pos - start;
		if( len >= outSize )
			len = outSize - 1;
		memcpy( out, data + start, len );
		out[len] = 0;
		pos++; // skip NUL
		return true;
	}
	std::string ReadStringStd( void )
	{
		char tmp[512];
		if( !ReadString( tmp, sizeof( tmp ) ) )
			return std::string();
		return std::string( tmp );
	}
};

static bool XashParseSourceInfo( const unsigned char* buf, size_t len, XashServerInfo& out )
{
	// 4 bytes 0xFFFFFFFF, 'I', protocol, name, map, folder, game,
	// short id, players, maxplayers, bots, type, os, password, secure, version
	XashPacketReader r( buf, len, 5 );
	int protocol = r.ReadU8();
	if( !r.ok ) return false;

	char name[160] = {}, map[64] = {}, gamedir[64] = {}, desc[160] = {}, version[64] = {};
	if( !r.ReadString( name, sizeof( name ) ) ) return false;
	if( !r.ReadString( map, sizeof( map ) ) ) return false;
	if( !r.ReadString( gamedir, sizeof( gamedir ) ) ) return false;
	if( !r.ReadString( desc, sizeof( desc ) ) ) return false;

	(void)r.ReadU16(); // app id (0 on Xash3D)
	int players = r.ReadU8();
	int maxPlayers = r.ReadU8();
	int bots = r.ReadU8();
	(void)r.ReadU8(); // server type
	(void)r.ReadU8(); // environment
	int password = r.ReadU8();
	int secure = r.ReadU8();
	if( !r.ok ) return false;
	if( r.pos < len )
		r.ReadString( version, sizeof( version ) ); // optional version string

	if( !name[0] )
		return false;

	snprintf( out.name, sizeof( out.name ), "%s", name );
	snprintf( out.map, sizeof( out.map ), "%s", map );
	snprintf( out.gamedir, sizeof( out.gamedir ), "%s", gamedir );
	snprintf( out.description, sizeof( out.description ), "%s", desc );
	snprintf( out.version, sizeof( out.version ), "%s", version );
	out.protocol = protocol;
	out.players = players;
	out.maxPlayers = maxPlayers;
	out.bots = bots;
	out.password = password != 0;
	out.secure = secure != 0;
	return true;
}

static bool XashParseGoldSrcDetailed( const unsigned char* buf, size_t len, XashServerInfo& out )
{
	// 4 bytes 0xFFFFFFFF, 'm', address, name, map, folder, game,
	// players(u8), maxplayers(u8), protocol(u8), type, os, password, ...
	XashPacketReader r( buf, len, 5 );
	char addr[96] = {}, name[160] = {}, map[64] = {}, gamedir[64] = {}, desc[160] = {};
	if( !r.ReadString( addr, sizeof( addr ) ) ) return false;
	if( !r.ReadString( name, sizeof( name ) ) ) return false;
	if( !r.ReadString( map, sizeof( map ) ) ) return false;
	if( !r.ReadString( gamedir, sizeof( gamedir ) ) ) return false;
	if( !r.ReadString( desc, sizeof( desc ) ) ) return false;
	int players = r.ReadU8();
	int maxPlayers = r.ReadU8();
	int protocol = r.ReadU8();
	if( !r.ok ) return false;
	int password = 0;
	if( r.pos < len )
	{
		(void)r.ReadU8(); // dedicated/listen/proxy
		(void)r.ReadU8(); // os
		password = r.ReadU8();
		(void)r.ReadU8(); // mod
	}
	if( !name[0] )
		return false;

	snprintf( out.name, sizeof( out.name ), "%s", name );
	snprintf( out.map, sizeof( out.map ), "%s", map );
	snprintf( out.gamedir, sizeof( out.gamedir ), "%s", gamedir );
	snprintf( out.description, sizeof( out.description ), "%s", desc );
	snprintf( out.version, sizeof( out.version ), "%s", "GoldSrc query" );
	out.protocol = protocol;
	out.players = players;
	out.maxPlayers = maxPlayers;
	out.bots = 0;
	out.password = password != 0;
	out.secure = 0;
	return true;
}

static XashPendingServer* XashFindPendingByAddress( const struct sockaddr_in& from )
{
	for( size_t i = 0; i < g_Pending.size(); ++i )
	{
		if( g_Pending[i].sa.sin_addr.s_addr == from.sin_addr.s_addr &&
			g_Pending[i].sa.sin_port == from.sin_port )
			return &g_Pending[i];
	}
	return NULL;
}

static void XashPumpQueries( void )
{
	if( g_State != XASH_SUPP_QUERYING )
		return;

	const double now = XashNow();

	// Query/retry.
	for( size_t i = 0; i < g_Pending.size(); ++i )
	{
		XashPendingServer& p = g_Pending[i];
		if( p.responded )
			continue;
		if( p.sends == 0 || ( now - p.lastQueryTime ) > 0.55 )
		{
			if( p.challengeSeen )
				XashSendQueriesToPending( p, true );
			else
				XashSendQueriesToPending( p, false );
			if( p.sends == 0 )
				p.sendTime = now;
			p.lastQueryTime = now;
			p.sends++;
			if( p.sends > 4 )
				break; // don't spam; timeout will finish
		}
	}

	// Drain responses.
	for( int guard = 0; guard < 64; ++guard )
	{
		unsigned char buf[2048];
		struct sockaddr_in from;
		XashSockLen fromLen = sizeof( from );
		int n = recvfrom( g_QuerySock, (char*)buf, sizeof( buf ), 0,
			(struct sockaddr*)&from, &fromLen );
		if( n < 0 )
		{
			if( XashSocketWouldBlock() || XashSocketInterrupted() )
				break;
			break;
		}
		if( n < 5 || buf[0] != 0xFF || buf[1] != 0xFF || buf[2] != 0xFF || buf[3] != 0xFF )
			continue;

		XashPendingServer* p = XashFindPendingByAddress( from );
		if( !p || p->responded )
			continue;

		const double ping = ( now - p->sendTime ) * 1000.0;
		const unsigned char type = buf[4];
		bool parsed = false;

		if( type == 'A' && n >= 9 )
		{
			// Challenge from Source-protocol info request.
			p->challenge = (unsigned int)buf[5] |
				((unsigned int)buf[6] << 8) |
				((unsigned int)buf[7] << 16) |
				((unsigned int)buf[8] << 24);
			p->challengeSeen = true;
			p->lastQueryTime = -1000.0; // send challenged query next tick
			continue;
		}
		else if( type == 'I' )
		{
			parsed = XashParseSourceInfo( buf, (size_t)n, p->info );
		}
		else if( type == 'm' )
		{
			parsed = XashParseGoldSrcDetailed( buf, (size_t)n, p->info );
		}

		if( parsed )
		{
			// Force canonical queried address (GoldSrc details carries server's
			// own string which might be "ip:port" differently formatted).
			snprintf( p->info.address, sizeof( p->info.address ), "%s", p->address.c_str() );
			p->info.ping = ( ping < 0.0 ? 0 : ( ping > 9999.0 ? 9999 : (int)( ping + 0.5 ) ) );
			p->responded = true;
			g_LastResponded++;
			Android_Log( 4, "XASH_SB server %s '%s' map=%s %d/%d ping=%dms proto=%d",
				p->info.address, p->info.name, p->info.map, p->info.players,
				p->info.maxPlayers, p->info.ping, p->info.protocol );
		}
	}

	bool allDone = true;
	for( size_t i = 0; i < g_Pending.size(); ++i )
	{
		if( !g_Pending[i].responded )
		{
			allDone = false;
			break;
		}
	}

	const double elapsed = now - g_QueryStartTime;
	if( !allDone && elapsed < 3.0 )
	{
		snprintf( g_StatusText, sizeof( g_StatusText ),
			"Querying servers... %d/%d responded", g_LastResponded, g_LastCandidateCount );
		return;
	}

	// Collect responsive servers, sort by player count then ping then name.
	g_Servers.clear();
	for( size_t i = 0; i < g_Pending.size(); ++i )
	{
		if( g_Pending[i].responded )
			g_Servers.push_back( g_Pending[i].info );
	}

	std::sort( g_Servers.begin(), g_Servers.end(), []( const XashServerInfo& a, const XashServerInfo& b )
	{
		if( a.players != b.players )
			return a.players > b.players;
		if( a.ping != b.ping )
			return a.ping < b.ping;
		return Q_strcasecmp( a.name, b.name ) < 0;
	} );

	XashCloseQuerySocket();
	g_Pending.clear();
	g_State = XASH_SUPP_DONE;
	g_Revision++;
	if( g_Servers.empty() )
	{
		snprintf( g_StatusText, sizeof( g_StatusText ),
			"No servers responded (%d tried)", g_LastCandidateCount );
	}
	else
	{
		snprintf( g_StatusText, sizeof( g_StatusText ),
			"Found %d server(s) (%d tried)", (int)g_Servers.size(), g_LastCandidateCount );
	}
	Android_Log( 4, "XASH_SB query done: %s", g_StatusText );
}

static void XashServerSupp_Refresh( void )
{
	XashCloseQuerySocket();
	XashCloseHttp();
	g_Servers.clear();
	g_Pending.clear();
	g_AddressCandidates.clear();
	g_LastResponded = 0;
	g_LastCandidateCount = 0;
	g_Revision++;

	g_ActiveGameDir = XashGetActiveGameDir();
	const bool bCStrikeList = !Q_stricmp( g_ActiveGameDir.c_str(), "cstrike" ) ||
		!Q_stricmp( g_ActiveGameDir.c_str(), "czero" );
	const char* const* fallback = bCStrikeList ? kFallbackCStrikeServers : kFallbackValveServers;
	const size_t fallbackCount = bCStrikeList
		? sizeof( kFallbackCStrikeServers ) / sizeof( kFallbackCStrikeServers[0] )
		: sizeof( kFallbackValveServers ) / sizeof( kFallbackValveServers[0] );
	for( size_t i = 0; i < fallbackCount; ++i )
		XashAddAddressCandidate( fallback[i] );

	g_State = XASH_SUPP_FETCHING;
	snprintf( g_StatusText, sizeof( g_StatusText ), "Fetching server list..." );
	Android_Log( 4, "XASH_SB refresh start" );
	XashStartHttpFetch();
	if( g_HttpFailed )
	{
		Android_Log( 6, "XASH_SB HTTP unavailable; using built-in Xash3D list" );
		XashBeginQuerying();
	}
}

static void XashServerSupp_Tick( void )
{
	if( g_State == XASH_SUPP_FETCHING )
	{
		XashPumpHttp();
		if( g_HttpDone )
		{
			Android_Log( 4, "XASH_SB HTTP list bytes=%d", (int)g_HttpBody.size() );
			XashParseStaticListBody( g_HttpBody );
			XashCloseHttp();
			XashBeginQuerying();
		}
		else if( g_HttpFailed )
		{
			Android_Log( 6, "XASH_SB HTTP failed; using built-in Xash3D list" );
			XashCloseHttp();
			XashBeginQuerying();
		}
	}
	else if( g_State == XASH_SUPP_QUERYING )
	{
		XashPumpQueries();
	}
}

static void XashServerSupp_Shutdown( void )
{
	XashCloseHttp();
	XashCloseQuerySocket();
	g_Pending.clear();
	g_Servers.clear();
	g_AddressCandidates.clear();
	g_State = XASH_SUPP_IDLE;
}

// ---------------------------------------------------------------------------
// VGUI2 server browser dialog
// ---------------------------------------------------------------------------

class CXashServerBrowserDialog : public vgui2::Frame
{
	DECLARE_CLASS_SIMPLE( CXashServerBrowserDialog, vgui2::Frame );

public:
	CXashServerBrowserDialog( vgui2::Panel* parent );
	~CXashServerBrowserDialog() override {}

	void Activate() override;
	void OnThink() override;
	void OnCommand( const char* command ) override;
	void OnClose() override;
	void PerformLayout() override;

private:
	void RefreshServers( void );
	void RebuildList( void );
	void UpdateControls( void );
	void JoinSelected( void );

	vgui2::Button* m_pXashTab;
	vgui2::Label* m_pHeader;
	vgui2::ListPanel* m_pList;
	vgui2::Label* m_pStatus;
	vgui2::Button* m_pRefresh;
	vgui2::Button* m_pJoin;
	vgui2::Button* m_pClose;
	int m_LastRevision;
	int m_LastCount;
	XashSuppState m_LastState;
	char m_LastStatus[256];
};

CXashServerBrowserDialog::CXashServerBrowserDialog( vgui2::Panel* parent )
	: BaseClass( parent, "Xash3DServerBrowser", false )
{
	m_LastRevision = -1;
	m_LastCount = -1;
	m_LastState = XASH_SUPP_IDLE;
	m_LastStatus[0] = 0;

	SetSizeable( false );
	SetBounds( 0, 0, 640, 420 );
	SetTitle( "Servers", true );

	// Category / section tab: pressing it shows/refreshes the list.
	m_pXashTab = new vgui2::Button( this, "Xash3DTab", "Internet", this, "SelectXash3D" );
	m_pHeader = new vgui2::Label( this, "Xash3DHeader", "Server Browser" );
	m_pHeader->SetContentAlignment( vgui2::Label::a_west );

	m_pList = new vgui2::ListPanel( this, "XashServerList" );
	m_pList->AddColumnHeader( 0, "name", "Server", 250, 0 );
	m_pList->AddColumnHeader( 1, "map", "Map", 100, 0 );
	m_pList->AddColumnHeader( 2, "players", "Players", 64, 0 );
	m_pList->AddColumnHeader( 3, "ping", "Ping", 50, 0 );
	m_pList->AddColumnHeader( 4, "address", "Address", 150, 0 );
	m_pList->SetEmptyListText( "No servers yet - press Refresh" );
	m_pList->SetMultiselectEnabled( false );

	m_pStatus = new vgui2::Label( this, "XashServerStatus", "Ready" );
	m_pStatus->SetContentAlignment( vgui2::Label::a_west );

	m_pRefresh = new vgui2::Button( this, "XashRefreshButton", "Refresh", this, "Refresh" );
	m_pJoin = new vgui2::Button( this, "XashJoinButton", "Join", this, "Join" );
	m_pClose = new vgui2::Button( this, "XashCloseButton", "Close", this, "Close" );

	InvalidateLayout( false, true );
}

void CXashServerBrowserDialog::Activate( void )
{
	BaseClass::Activate();
	MoveToCenterOfScreen();
	RefreshServers();
}

void CXashServerBrowserDialog::RefreshServers( void )
{
	m_LastRevision = -1;
	m_LastCount = -1;
	XashServerSupp_Refresh();
	UpdateControls();
	RebuildList();
}

void CXashServerBrowserDialog::RebuildList( void )
{
	m_pList->RemoveAll();

	for( int i = 0; i < (int)g_Servers.size(); ++i )
	{
		const XashServerInfo& s = g_Servers[i];
		char itemName[64];
		snprintf( itemName, sizeof( itemName ), "xash_server_%d", i );

		KeyValues* kv = new KeyValues( itemName );
		kv->SetString( "name", s.name );
		kv->SetString( "map", s.map );

		char players[32];
		snprintf( players, sizeof( players ), "%d/%d", s.players, s.maxPlayers );
		kv->SetString( "players", players );

		char ping[32];
		if( s.ping > 0 )
			snprintf( ping, sizeof( ping ), "%d", s.ping );
		else
			snprintf( ping, sizeof( ping ), "LAN" );
		kv->SetString( "ping", ping );

		kv->SetString( "address", s.address );
		m_pList->AddItem( kv, (unsigned int)i, false, false );
	}

	if( g_Servers.empty() )
	{
		if( g_State == XASH_SUPP_DONE )
			m_pList->SetEmptyListText( "No servers responded - press Refresh to retry" );
		else
			m_pList->SetEmptyListText( "Loading servers..." );
	}
	else
	{
		m_pList->SetEmptyListText( "No servers yet - press Refresh" );
		int firstItem = m_pList->GetItemIDFromRow( 0 );
		if( firstItem != m_pList->InvalidItemID() )
			m_pList->SetSingleSelectedItem( firstItem );
	}

	m_LastCount = (int)g_Servers.size();
	m_LastRevision = g_Revision;
}

void CXashServerBrowserDialog::UpdateControls( void )
{
	if( m_LastState != g_State || Q_strcmp( m_LastStatus, g_StatusText ) != 0 )
	{
		m_pStatus->SetText( g_StatusText );
		snprintf( m_LastStatus, sizeof( m_LastStatus ), "%s", g_StatusText );
		m_LastState = g_State;
	}

	bool busy = ( g_State == XASH_SUPP_FETCHING || g_State == XASH_SUPP_QUERYING );
	m_pRefresh->SetEnabled( !busy );
	m_pJoin->SetEnabled( !g_Servers.empty() && !busy );
}

void CXashServerBrowserDialog::OnThink( void )
{
	BaseClass::OnThink();

	XashServerSupp_Tick();

	if( g_Revision != m_LastRevision )
		RebuildList();

	UpdateControls();
}

void CXashServerBrowserDialog::JoinSelected( void )
{
	if( m_pList->GetSelectedItemsCount() <= 0 )
	{
		m_pStatus->SetText( "Select a server first" );
		return;
	}

	int itemID = m_pList->GetSelectedItem( 0 );
	unsigned int index = m_pList->GetItemUserData( itemID );
	if( index >= g_Servers.size() )
		return;

	XashServerInfo info = g_Servers[index];

	if( info.protocol == 49 )
	{
		m_pStatus->SetText( "Xash3D protocol 49 server - this GoldSrc 48 client can only join protocol 48 servers" );
		Android_Log( 6, "XASH_SB cannot join Xash3D protocol 49 server %s (%s)", info.address, info.name );
		return;
	}

	char command[192];
	snprintf( command, sizeof( command ), "connect %s\n", info.address );
	Android_Log( 4, "XASH_SB join %s (%s)", info.address, info.name );

	// Hide the browser; keep the GameUI loading overlay alive until the engine
	// reports a successful connection.
	SetVisible( false );
	Cbuf_AddText( command );
}

void CXashServerBrowserDialog::OnCommand( const char* command )
{
	if( !Q_stricmp( command, "SelectXash3D" ) || !Q_stricmp( command, "Refresh" ) )
	{
		RefreshServers();
		return;
	}
	if( !Q_stricmp( command, "Join" ) )
	{
		JoinSelected();
		return;
	}
	if( !Q_stricmp( command, "Close" ) )
	{
		OnClose();
		return;
	}
	BaseClass::OnCommand( command );
}

void CXashServerBrowserDialog::OnClose( void )
{
	BaseClass::OnClose();
	SetVisible( false );
}

void CXashServerBrowserDialog::PerformLayout( void )
{
	BaseClass::PerformLayout();

	int wide, tall;
	GetSize( wide, tall );

	const int margin = 12;
	const int top = 34;
	const int bottomBar = 42;

	m_pXashTab->SetBounds( margin, top, 120, 30 );
	m_pHeader->SetBounds( margin + 132, top + 3, wide - margin * 2 - 132, 24 );

	const int listTop = top + 38;
	const int listHeight = tall - listTop - bottomBar - margin;
	if( listHeight < 80 )
		return;

	m_pList->SetBounds( margin, listTop, wide - margin * 2, listHeight );

	int statusWidth = wide - margin * 2 - 3 * 92 - 16;
	if( statusWidth < 80 )
		statusWidth = 80;
	m_pStatus->SetBounds( margin, tall - bottomBar + 2, statusWidth, 24 );

	int bx = wide - margin - 3 * 86 - 8;
	m_pRefresh->SetBounds( bx, tall - bottomBar + 2, 86, 28 );
	m_pJoin->SetBounds( bx + 86 + 4, tall - bottomBar + 2, 86, 28 );
	m_pClose->SetBounds( bx + 2 * ( 86 + 4 ), tall - bottomBar + 2, 86, 28 );
}

static CXashServerBrowserDialog* g_pServerBrowserDialog = nullptr;

static void XashServerBrowser_Open_f( void )
{
	if( !g_pServerBrowserDialog )
		g_pServerBrowserDialog = new CXashServerBrowserDialog( NULL );

	g_pServerBrowserDialog->Activate();
}

static void XashServerBrowser_Refresh_f( void )
{
	XashServerSupp_Refresh();
}

void Xash3D_ServerSupp_Init( void )
{
#ifdef _WIN32
	static bool s_wsaInit = false;
	if( !s_wsaInit )
	{
		WSADATA wsa;
		WSAStartup( MAKEWORD( 1, 1 ), &wsa );
		s_wsaInit = true;
	}
#endif
	Cmd_AddCommand( const_cast<char*>( "xash_serverbrowser" ), XashServerBrowser_Open_f );
	Cmd_AddCommand( const_cast<char*>( "xash_serverlist_refresh" ), XashServerBrowser_Refresh_f );
	Android_Log( 4, "XASH_SB commands registered" );
}

void Xash3D_ServerSupp_Shutdown( void )
{
	for( size_t i = 0; i < g_Pending.size(); ++i )
		Android_Log( 4, "XASH_SB shutdown pending=%s", g_Pending[i].address.c_str() );
	XashServerSupp_Shutdown();
}
