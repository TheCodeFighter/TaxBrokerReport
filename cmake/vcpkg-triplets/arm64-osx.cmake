# The vcpkg triplet arm64-osx, plus the macOS version the programs are built for. Without it vcpkg
# builds its libraries for the macOS of the build machine, and the linker warns for every one
# (libxml2: "built for newer macOS version") that the programs are linked for 11.0.
set(VCPKG_TARGET_ARCHITECTURE arm64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)

set(VCPKG_CMAKE_SYSTEM_NAME Darwin)
set(VCPKG_OSX_ARCHITECTURES arm64)
set(VCPKG_OSX_DEPLOYMENT_TARGET "11.0")
