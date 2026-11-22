#!/usr/bin/env bash
# Build MinGW-w64 GCC cross toolchains on Linux for targeting old Windows.
#
# The result matches the Windows-hosted toolchains in COMPILING.md:
# - x86_32: like MinGW-Builds (niXman) i686-posix-dwarf-msvcrt.
# - x86_64: like WinLibs (Brecht Sanders) x86_64-posix-seh-msvcrt.
#
# Usage: build_mingw_toolchain_linux_x86.sh [x86_32] [x86_64]
# With no arguments, both are built. i686 is accepted as an alias of x86_32.
# Environment:
#   TOOLCHAINS_DIR  Install root (default: ~/Toolchains). Toolchains go to
#                   mingw32 (x86_32) and mingw64 (x86_64) inside it.
#   WORK_DIR        Sources and build trees (default: $TOOLCHAINS_DIR/build).
#   JOBS            Parallel jobs (default: number of CPUs).
#
# Required host packages (Debian/Ubuntu):
#   build-essential texinfo bison flex m4 libgmp-dev libmpfr-dev libmpc-dev
#   libisl-dev zlib1g-dev libzstd-dev curl xz-utils bzip2

set -euo pipefail

BINUTILS_VERSION=2.47
GCC_VERSION=16.2.0
MINGW_VERSION=14.0.0

BINUTILS_URL="https://ftp.gnu.org/gnu/binutils/binutils-$BINUTILS_VERSION.tar.xz"
GCC_URL="https://ftp.gnu.org/gnu/gcc/gcc-$GCC_VERSION/gcc-$GCC_VERSION.tar.xz"
MINGW_URL="https://downloads.sourceforge.net/project/mingw-w64/mingw-w64/mingw-w64-release/mingw-w64-v$MINGW_VERSION.tar.bz2"

# SHA-256 of the release archives. Update these together with the versions.
BINUTILS_SHA256=154ab23b60070e8f27013c22977f1129425d67d1e8acd6e13010e617811e4cff
GCC_SHA256=e6738e29597f733270731aa90600f37ffdc045079dfc27ec7e8192cc81085c3e
MINGW_SHA256=6eaf921d9eb987d3820b364ea9775bc19b965ec81490b6fdd716526c28e1995c

TOOLCHAINS_DIR="${TOOLCHAINS_DIR:-$HOME/Toolchains}"
WORK_DIR="${WORK_DIR:-$TOOLCHAINS_DIR/build}"
JOBS="${JOBS:-$(nproc)}"
ARCHES=("$@")
if [ ${#ARCHES[@]} -eq 0 ]; then
	ARCHES=(x86_32 x86_64)
fi

case "$TOOLCHAINS_DIR$WORK_DIR" in
*" "*)
	echo "ERROR: Toolchain and work paths must not contain spaces." >&2
	exit 1
	;;
esac

for tool in gcc g++ make m4 makeinfo bison flex curl tar sha256sum; do
	if ! command -v "$tool" >/dev/null; then
		echo "ERROR: '$tool' is missing. Install the host packages listed at the top of this script." >&2
		exit 1
	fi
done

download() {
	local url="$1" file="$2" sha256="$3"
	if [ ! -f "$file" ]; then
		curl -fL --retry 3 -o "$file.part" "$url"
		mv "$file.part" "$file"
	fi
	if ! echo "$sha256  $file" | sha256sum -c --quiet -; then
		echo "ERROR: Checksum mismatch for $file. Delete it and retry, or update the pinned hash." >&2
		exit 1
	fi
}

extract() {
	local file="$1" dir="$2"
	if [ ! -d "$dir" ]; then
		mkdir "$dir.part"
		tar -xf "$file" -C "$dir.part" --strip-components=1
		mv "$dir.part" "$dir"
	fi
}

mkdir -p "$WORK_DIR/src"
cd "$WORK_DIR/src"
download "$BINUTILS_URL" "binutils-$BINUTILS_VERSION.tar.xz" "$BINUTILS_SHA256"
download "$GCC_URL" "gcc-$GCC_VERSION.tar.xz" "$GCC_SHA256"
download "$MINGW_URL" "mingw-w64-v$MINGW_VERSION.tar.bz2" "$MINGW_SHA256"
extract "binutils-$BINUTILS_VERSION.tar.xz" "binutils-$BINUTILS_VERSION"
extract "gcc-$GCC_VERSION.tar.xz" "gcc-$GCC_VERSION"
extract "mingw-w64-v$MINGW_VERSION.tar.bz2" "mingw-w64-v$MINGW_VERSION"
SRC="$WORK_DIR/src"

build_arch() {
	local arch="$1"
	local target prefix crt_flags win32_winnt
	local -a gcc_flags
	case "$arch" in
	x86_32 | i686)
		arch=x86_32
		target=i686-w64-mingw32
		prefix="$TOOLCHAINS_DIR/mingw32"
		crt_flags=(--enable-lib32 --disable-lib64)
		win32_winnt=0xa00
		# MinGW-Builds i686-posix-dwarf.
		gcc_flags=(
			--disable-sjlj-exceptions --with-dwarf2 --with-arch=i686 --with-tune=generic --enable-tls
			--enable-version-specific-runtime-libs --enable-libstdcxx-filesystem-ts=yes
			--disable-libssp --disable-libstdcxx-pch
			"--with-pkgversion=i686-posix-dwarf-msvcrt, Godot NT Linux build"
		)
		;;
	x86_64)
		arch=x86_64
		target=x86_64-w64-mingw32
		prefix="$TOOLCHAINS_DIR/mingw64"
		crt_flags=(--disable-lib32 --enable-lib64)
		win32_winnt=0x601
		# WinLibs x86_64-posix-seh-msvcrt.
		gcc_flags=(
			--disable-sjlj-exceptions --disable-libunwind-exceptions --with-tune=generic
			--disable-version-specific-runtime-libs --disable-default-ssp --enable-libssp
			--enable-libstdcxx-pch --enable-__cxa_atexit --enable-clocale=generic --disable-libstdcxx-backtrace
			"--with-pkgversion=x86_64-posix-seh-msvcrt, Godot NT Linux build"
		)
		;;
	*)
		echo "ERROR: Unknown architecture '$arch'. Use x86_32 or x86_64." >&2
		exit 1
		;;
	esac

	local build="$WORK_DIR/build-$arch"
	rm -rf "$build" "$prefix"
	mkdir -p "$build" "$prefix"
	export PATH="$prefix/bin:$PATH"

	echo "=== [$arch] binutils $BINUTILS_VERSION"
	mkdir -p "$build/binutils" && cd "$build/binutils"
	"$SRC/binutils-$BINUTILS_VERSION/configure" --target="$target" --prefix="$prefix" --with-sysroot="$prefix" \
		--disable-multilib --disable-nls --disable-werror --disable-gdb --disable-gprofng
	make -j"$JOBS"
	make install

	echo "=== [$arch] mingw-w64 $MINGW_VERSION headers"
	mkdir -p "$build/headers" && cd "$build/headers"
	"$SRC/mingw-w64-v$MINGW_VERSION/mingw-w64-headers/configure" --host="$target" --prefix="$prefix/$target" \
		--with-default-msvcrt=msvcrt --with-default-win32-winnt="$win32_winnt"
	make install
	# GCC looks for the target headers and libraries in <sysroot>/mingw.
	ln -sfn "$target" "$prefix/mingw"

	local -a common_gcc_flags=(
		--target="$target" --prefix="$prefix" --with-sysroot="$prefix"
		--enable-languages=c,c++,lto --enable-threads=posix --enable-lto --enable-checking=release
		--disable-multilib --disable-nls --disable-rpath --disable-win32-registry --disable-werror
		--disable-symvers --disable-libstdcxx-debug --enable-fully-dynamic-string --enable-libstdcxx-time=yes
		--enable-mingw-wildcard --enable-libatomic --enable-libgomp --enable-graphite --with-system-zlib
	)

	echo "=== [$arch] GCC $GCC_VERSION compilers"
	mkdir -p "$build/gcc" && cd "$build/gcc"
	"$SRC/gcc-$GCC_VERSION/configure" "${common_gcc_flags[@]}" "${gcc_flags[@]}"
	make -j"$JOBS" all-gcc
	make install-gcc

	echo "=== [$arch] mingw-w64 $MINGW_VERSION CRT"
	mkdir -p "$build/crt" && cd "$build/crt"
	"$SRC/mingw-w64-v$MINGW_VERSION/mingw-w64-crt/configure" --host="$target" --prefix="$prefix/$target" \
		--with-sysroot="$prefix" --with-default-msvcrt=msvcrt "${crt_flags[@]}"
	make -j"$JOBS"
	make install

	echo "=== [$arch] winpthreads $MINGW_VERSION"
	mkdir -p "$build/winpthreads" && cd "$build/winpthreads"
	"$SRC/mingw-w64-v$MINGW_VERSION/mingw-w64-libraries/winpthreads/configure" --host="$target" \
		--prefix="$prefix/$target" --enable-static --enable-shared
	make -j"$JOBS"
	make install

	echo "=== [$arch] GCC $GCC_VERSION runtime libraries"
	cd "$build/gcc"
	make -j"$JOBS"
	make install

	echo "=== [$arch] Installed to $prefix"
	"$prefix/bin/$target-gcc" -v 2>&1 | tail -1
}

for arch in "${ARCHES[@]}"; do
	(build_arch "$arch")
done
