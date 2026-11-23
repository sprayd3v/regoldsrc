# One shared object contains the JNI bridge, SDL2's Android runtime, the engine
# and every engine-side interface implementation. SDL2 itself stays a separate
# shared library so ART loads it (and runs its JNI_OnLoad) before SDL_main.
cmake_minimum_required( VERSION 3.20 FATAL_ERROR )

add_library(
	regoldsrc SHARED
	jni_bridge.cpp
	steam_stubs.cpp
	commandline_stub.cpp
	vgui1_stubs.cpp
	"${SRCDIR}/common/android_support.cpp"
	"${SRCDIR}/common/android_support.h"
)

target_include_directories(
	regoldsrc PRIVATE
	"${SRCDIR}"
	"${SRCDIR}/common"
	"${SRCDIR}/public"
	"${SRCDIR}/engine"
	"${SRCDIR}/external/sdl2-src/include"
)

target_link_libraries(
	regoldsrc PRIVATE
	hw
	GameUI
	vgui2
	vgui2_controls
	vgui2_surfacelib
	filesystem_stdio
	tier1
	tier0
	freetype
	SDL2
	GLESv1_CM
	dl
	log
)

set_property( TARGET regoldsrc PROPERTY FOLDER "Android" )

# Only the bridge library is packaged: all GoldSrc modules are linked into it.
set( REGOLDSRC_ANDROID_LIBS regoldsrc SDL2 CACHE INTERNAL "" )
