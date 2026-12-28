#-----------------------------------------------------------------------------
# CMAKELISTS.TXT
#
# SanyaSho (2025)
#-----------------------------------------------------------------------------

cmake_minimum_required( VERSION 3.20 FATAL_ERROR )

set( CMAKE_POSITION_INDEPENDENT_CODE ON )

project( GLQuake CXX C )

set( CMAKE_CONFIGURATION_TYPES "Debug;Release" CACHE STRING "" FORCE )

if( ANDROID )
	# Legacy GoldSrc sources still use the C++98 `register` keyword.
	set( CMAKE_CXX_STANDARD 14 )
else()
	set( CMAKE_CXX_STANDARD 17 )
endif()
set( CMAKE_CXX_STANDARD_REQUIRED ON )
set( CMAKE_CXX_VISIBILITY_PRESET hidden )

set_property( GLOBAL PROPERTY USE_FOLDERS ON )

set( SRCDIR "${CMAKE_CURRENT_LIST_DIR}" )
set( GAMEDIR "${SRCDIR}/game" )

link_directories(
	"${SRCDIR}/lib"

	"${SRCDIR}/lib/public"
)

include( "cmake/feature_flags.cmake" )
include( "cmake/srcgrp.cmake" )

include( "cmake/base.cmake" )
include( "cmake/simpleinstall.cmake" )
include( "external/external.cmake" )

if( ANDROID )
	# All GoldSrc modules are linked into one libregoldsrc.so. Object libraries
	# guarantee that every translation unit (including interface registrations
	# in static constructors) is present in the final shared object.
	set( REGOLDSRC_LIB_TYPE OBJECT )
	set( REGOLDSRC_STATIC_LIB_TYPE OBJECT )
else()
	set( REGOLDSRC_LIB_TYPE SHARED )
	# Helper modules (tier1, VGUI controls, font surfaces) are internal static
	# libraries on desktop platforms. Building them as DLLs leaves every symbol
	# unresolved and produces an empty import library without dllexport marks.
	set( REGOLDSRC_STATIC_LIB_TYPE STATIC )
endif()

if( ANDROID )
	# The NDK enables -Werror=format-security by default; legacy GoldSrc code
	# passes runtime strings to printf-style functions. Downgrade to a warning
	# so the port can compile while keeping the rest of the strict flags.
	add_compile_options( -Wno-error=format-security )

	# The GoldSrc code base identifies this platform as LINUX inside public
	# headers. Keep WIN32 undefined so the POSIX/SDL paths are selected.
	add_compile_definitions(
		LINUX
		NO_MALLOC_OVERRIDE
		stricmp=strcasecmp
		_stricmp=strcasecmp
		strnicmp=strncasecmp
		_strnicmp=strncasecmp
		wcsicmp=wcscasecmp
		_wcsicmp=wcscasecmp
		wcsnicmp=wcsncasecmp
		_wcsnicmp=wcsncasecmp
	)

	# compat/ supplies the minimal Win32 types/macros that the shared engine
	# sources still reference via <windows.h>, <mmsystem.h>, etc.
	include_directories( "${SRCDIR}/compat" )

	# FreeType backs VGUI's font rendering on Android.
	add_subdirectory( "${SRCDIR}/external/freetype-src" "${CMAKE_BINARY_DIR}/freetype-build" EXCLUDE_FROM_ALL )

	# SDL headers are needed by the global Win32 compatibility header even for
	# targets that do not link SDL directly (tier0, tier1, filesystem, ...).
	set( SDL_SHARED ON CACHE BOOL "" FORCE )
	set( SDL_STATIC OFF CACHE BOOL "" FORCE )
	set( SDL_TEST OFF CACHE BOOL "" FORCE )
	set( SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE )
	add_subdirectory( "${SRCDIR}/external/sdl2-src" "${CMAKE_BINARY_DIR}/sdl2-build" EXCLUDE_FROM_ALL )
	include_directories(
		"${SRCDIR}/external/sdl2-src/include"
		"${CMAKE_BINARY_DIR}/sdl2-build/include/SDL2"
	)

	# These names are prebuilt Windows import libraries in the original tree.
	# Provide empty interface targets so CMake links succeed; the Android code
	# paths do not call into them.
	foreach( stub IN ITEMS vstdlib vgui game_controls )
		if( NOT TARGET ${stub} )
			add_library( ${stub} INTERFACE )
		endif()
	endforeach()
endif()

include( "cmake/projects.cmake" )

if( ANDROID )
	add_subdirectory( "android" )

	# bzip2 is used by the reliable network channel. Build only the static
	# library so no extra shared objects need to be packaged.
	set( ENABLE_APP OFF CACHE BOOL "" FORCE )
	set( ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE )
	set( ENABLE_TESTS OFF CACHE BOOL "" FORCE )
	set( ENABLE_DOCS OFF CACHE BOOL "" FORCE )
	set( ENABLE_LIB_ONLY ON CACHE BOOL "" FORCE )
	set( ENABLE_STATIC_LIB ON CACHE BOOL "" FORCE )
	set( ENABLE_SHARED_LIB OFF CACHE BOOL "" FORCE )
	add_subdirectory( "${SRCDIR}/external/bzip2" "${CMAKE_BINARY_DIR}/bzip2-build" EXCLUDE_FROM_ALL )
	target_link_libraries( hw PRIVATE bz2_static )
endif()
