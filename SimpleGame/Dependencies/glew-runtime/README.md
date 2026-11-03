# GLEW runtime

`Win32/glew32.dll` and `x64/glew32.dll` are the existing repository binaries,
copied from `Release/glew32.dll` and `x64/Release/glew32.dll` respectively.
The build copies the matching DLL from this dependency folder, so a checkout
does not depend on files from a previous build. The GLEW license notice is in
`../glew.h`.
