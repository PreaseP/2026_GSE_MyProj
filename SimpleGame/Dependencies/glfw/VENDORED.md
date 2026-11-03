# Vendored GLFW

- Upstream: https://github.com/glfw/glfw/releases/tag/3.4 (`7b6aead`).
- Archive: `https://codeload.github.com/glfw/glfw/zip/refs/tags/3.4`.
- Archive SHA-256: `a133ddc3d3c66143eba9035621db8e0bcf34dba1ee9514a9e23e96afd39fd57a`.

`include/`, `src/`, `LICENSE.md` and `README.md` are unmodified upstream files.
This subset contains the GLFW 3.4 public headers and the common, Null and Win32
sources selected by upstream `src/CMakeLists.txt` for a Windows static build.
`Win32.props` is this repository's MSBuild integration. It compiles the C sources
into SimpleGame with `_GLFW_WIN32` and the application's toolset and CRT, without
precompiled headers. No CMake invocation, package download or GLFW DLL is needed
to build or run the game.
