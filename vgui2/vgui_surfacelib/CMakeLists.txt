#-----------------------------------------------------------------------------
# VGUI2_SURFACELIB.CMAKE
#
# SanyaSho (2025)
#-----------------------------------------------------------------------------

cmake_minimum_required( VERSION 3.20 FATAL_ERROR )

set( VGUI2_SURFACELIB_SOURCE_FILES )
BEGIN_SRC( VGUI2_SURFACELIB_SOURCE_FILES "Source Files" )
	SRC_GRP(
		SOURCES
		"FontAmalgam.cpp"
		"FontManager.cpp"
		"$<$<NOT:$<BOOL:${ANDROID}>>:Win32Font.cpp>"
		"$<$<BOOL:${ANDROID}>:linuxfont.cpp>"
	)
END_SRC( VGUI2_SURFACELIB_SOURCE_FILES "Source Files" )

set( VGUI2_SURFACELIB_HEADER_FILES )
BEGIN_SRC( VGUI2_SURFACELIB_HEADER_FILES "Header Files" )
	SRC_GRP(
		SOURCES
		#TODO(SanyaSho): Fill this!
	)
END_SRC( VGUI2_SURFACELIB_HEADER_FILES "Header Files" )

add_library(
	vgui2_surfacelib ${REGOLDSRC_STATIC_LIB_TYPE}
	${VGUI2_SURFACELIB_SOURCE_FILES} ${VGUI2_SURFACELIB_HEADER_FILES}
)
set_property(
	TARGET vgui2_surfacelib
	PROPERTY FOLDER "Static Libraries"
)

target_link_libraries(
	vgui2_surfacelib PUBLIC

	tier0
	tier1
)

target_include_directories(
	vgui2_surfacelib PRIVATE

	"${SRCDIR}" # FIXME(SanyaSho): Some headers want to include "public/"

	"${SRCDIR}/public"
	"${SRCDIR}/public/tier1"
	"${SRCDIR}/public/tier0"
	"${SRCDIR}/public/vgui"
	"${SRCDIR}/public/vgui_controls"
	"${SRCDIR}/common"
	$<$<BOOL:${ANDROID}>:${SRCDIR}/external/freetype-src/include>
)

target_compile_definitions(
	vgui2_surfacelib PRIVATE

	VGUI2_SURFACELIB
	NO_MALLOC_OVERRIDE
	MINMAX
	ALTERNATE_LE
)

if( ANDROID )
	target_link_libraries( vgui2_surfacelib PUBLIC freetype )
endif()
