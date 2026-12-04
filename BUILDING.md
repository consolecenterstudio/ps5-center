# Build PS5 Center 1.0.0 on macOS

The public source includes the frozen TV app, the engine it shares with PS5 Backup Center, vendored dependencies and the package assets. The source export adapts the internal compiler paths to environment variables. A clean build of this public wrapper is still to be validated.

Required tools are LLVM 18, the community PS5 payload SDK, ps5-native-tool, Python 3 with Pillow, zsh, make and Rust 1.100.0 with rust-src (for the shared engine). Point SDK to the payload SDK root, LLVM to the LLVM bin directory and PS5_NATIVE_TOOL to the native linker/signer executable. On macOS, preserve the DYLD_LIBRARY_PATH needed by your LLVM installation.

The engine's Rust cross-build uses build-std for FreeBSD 11. In a dedicated Rust 1.100.0 toolchain, apply engine/third_party/kraken-mount/ps5/prepare-rust-std.py with RUSTUP_TOOLCHAIN=1.100.0 before building. It modifies that toolchain's rust-src to adapt the directory-entry ABI. Use an isolated toolchain if other projects use Rust 1.100.0.

Run ./build.sh -j 4. It builds the shared engine, then the PS5 Center TV app, and assembles out/center/PPSA99951.zip with the package assets. Building does not install or launch anything on a console. Official frozen release binaries are available on the GitHub Release.
