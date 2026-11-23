# CMake toolchain for building regoldsrc for Android arm64.
#
# Usage:
#   cmake -S . -B build-android -G Ninja `
#      -DCMAKE_TOOLCHAIN_FILE=android-toolchain.cmake `
#      -DCMAKE_BUILD_TYPE=Release
#
# The NDK can be supplied with -DCMAKE_ANDROID_NDK=<path> or ANDROID_NDK_HOME.
# The default below matches the Android SDK used by the regoldsrc build scripts.
# -----------------------------------------------------------------------------

set( CMAKE_SYSTEM_NAME Android )
set( CMAKE_SYSTEM_VERSION 26 )
set( CMAKE_ANDROID_ARCH_ABI arm64-v8a )
set( CMAKE_ANDROID_STL_TYPE c++_static )
set( CMAKE_ANDROID_EXCEPTIONS ON )
set( CMAKE_ANDROID_RTTI ON )

if( NOT CMAKE_ANDROID_NDK )
	if( DEFINED ENV{ANDROID_NDK_HOME} )
		set( CMAKE_ANDROID_NDK "$ENV{ANDROID_NDK_HOME}" )
	elseif( DEFINED ENV{ANDROID_NDK_ROOT} )
		set( CMAKE_ANDROID_NDK "$ENV{ANDROID_NDK_ROOT}" )
	elseif( EXISTS "C:/Users/uuup/Tools/android-sdk/ndk/27.2.12479018" )
		set( CMAKE_ANDROID_NDK "C:/Users/uuup/Tools/android-sdk/ndk/27.2.12479018" )
	endif()
endif()

if( NOT CMAKE_ANDROID_NDK )
	message( FATAL_ERROR "Android NDK not found. Pass -DCMAKE_ANDROID_NDK=<path> or set ANDROID_NDK_HOME." )
endif()

# SDL2's Android CMake logic still looks for the legacy ANDROID_NDK variable.
file( TO_CMAKE_PATH "${CMAKE_ANDROID_NDK}" ANDROID_NDK )
set( ANDROID_NDK "${ANDROID_NDK}" CACHE PATH "Android NDK root" FORCE )

# The GoldSrc code base relies on a few MSVC/GNU extensions:
#  - anonymous structs in unions (fms-extensions)
#  - __FUNCTION__ used inside string literal concatenations
#  - executable stacks are not needed, keep the linker strict
set( CMAKE_C_FLAGS_INIT "-fms-extensions -Wno-unused-command-line-argument" )
set( CMAKE_CXX_FLAGS_INIT "-fms-extensions -Wno-unused-command-line-argument -Wno-invalid-offsetof -Wno-gnu-anonymous-struct -Wno-nested-anon-types" )

# Legacy GoldSrc code uses the C++98 `register` storage class specifier, which
# became an error in C++17. C++14 keeps it as a deprecated warning.
set( CMAKE_CXX_STANDARD 14 )
set( CMAKE_CXX_STANDARD_REQUIRED ON )

set( CMAKE_EXE_LINKER_FLAGS_INIT "-Wl,--no-undefined" )
set( CMAKE_SHARED_LINKER_FLAGS_INIT "-Wl,--no-undefined" )
