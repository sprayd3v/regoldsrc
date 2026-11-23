// Android has no process command line from the launcher. Provide the tier0
// ICommandLine singleton used by VGUI and tier1 so those code paths stay
// functional with an empty (or JNI-supplied) argument set.
#include "tier0/icommandline.h"

#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

namespace
{
class CAndroidCommandLine final : public ICommandLine
{
public:
	void CreateCmdLine( const char* commandline ) override
	{
		m_Args.clear();
		m_Full = commandline ? commandline : "";

		const char* p = m_Full.c_str();
		while( *p )
		{
			while( *p == ' ' || *p == '\t' )
			{
				++p;
			}

			if( !*p )
			{
				break;
			}

			const char* start = p;
			while( *p && *p != ' ' && *p != '\t' )
			{
				++p;
			}

			m_Args.push_back( std::string( start, p ) );
		}
	}

	void CreateCmdLine( int argc, char** argv ) override
	{
		m_Args.clear();
		m_Full.clear();

		for( int i = 0; i < argc; ++i )
		{
			if( !argv[ i ] )
			{
				continue;
			}

			if( !m_Full.empty() )
			{
				m_Full += ' ';
			}

			m_Full += argv[ i ];
			m_Args.push_back( argv[ i ] );
		}
	}

	const char* GetCmdLine() const override
	{
		return m_Full.c_str();
	}

	const char* CheckParm( const char* psz, const char** ppszValue ) const override
	{
		const int index = FindParm( psz );
		if( index == 0 )
		{
			return nullptr;
		}

		if( ppszValue )
		{
			*ppszValue = index < (int)m_Args.size() ? m_Args[ index ].c_str() : "";
		}

		return m_Args[ index - 1 ].c_str();
	}

	void RemoveParm( const char* parm ) override
	{
		for( size_t i = 0; i < m_Args.size(); )
		{
			if( parm && m_Args[ i ] == parm )
			{
				m_Args.erase( m_Args.begin() + i );
			}
			else
			{
				++i;
			}
		}

		RebuildFull();
	}

	void AppendParm( const char* pszParm, const char* pszValues ) override
	{
		if( !pszParm )
		{
			return;
		}

		m_Args.push_back( pszParm );
		if( pszValues && *pszValues )
		{
			m_Args.push_back( pszValues );
		}

		RebuildFull();
	}

	const char* ParmValue( const char* psz, const char* pDefaultVal ) const override
	{
		const int index = FindParm( psz );
		if( index > 0 && index < (int)m_Args.size() )
		{
			return m_Args[ index ].c_str();
		}

		return pDefaultVal ? pDefaultVal : "";
	}

	int ParmValue( const char* psz, int nDefaultVal ) const override
	{
		const char* value = ParmValue( psz, nullptr );
		return value && *value ? atoi( value ) : nDefaultVal;
	}

	float ParmValue( const char* psz, float flDefaultVal ) const override
	{
		const char* value = ParmValue( psz, nullptr );
		return value && *value ? (float)atof( value ) : flDefaultVal;
	}

	int ParmCount() const override
	{
		return (int)m_Args.size();
	}

	int FindParm( const char* psz ) const override
	{
		if( !psz )
		{
			return 0;
		}

		for( size_t i = 0; i < m_Args.size(); ++i )
		{
			if( m_Args[ i ] == psz )
			{
				return (int)i + 1;
			}
		}

		return 0;
	}

	const char* GetParm( int nIndex ) const override
	{
		if( nIndex < 1 || nIndex > (int)m_Args.size() )
		{
			return "";
		}

		return m_Args[ nIndex - 1 ].c_str();
	}

private:
	void RebuildFull()
	{
		m_Full.clear();

		for( size_t i = 0; i < m_Args.size(); ++i )
		{
			if( i )
			{
				m_Full += ' ';
			}

			m_Full += m_Args[ i ];
		}
	}

	std::string m_Full;
	std::vector< std::string > m_Args;
};
}

ICommandLine* CommandLine()
{
	static CAndroidCommandLine instance;
	return &instance;
}
