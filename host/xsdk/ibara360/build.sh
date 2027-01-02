#!/bin/sh
# Builds ibara.bin, ibarablk.bin, ibaraarr.bin (Arrange) and the launcher, ibara360.xex, with xsdk. The games are .xex
# images too, under the names source/launch.c starts: Aurora lists every .xex, and only the launcher is to be there.
# Runs inside the container: build.sh [target ...]. README.md, "Building", has the docker command.
# The build folder is the volume (the generated sources compile several times faster there than on /p); each image,
# its ELF and its symbol list land in host/xsdk/ibara360/out. No target: all four. A fresh volume's whole build takes
# about 30 minutes.
set -e
B=/b/build
O=/p/host/xsdk/ibara360/out
mkdir -p "$B" "$O"
cmake -S /p/host/xsdk/ibara360 -B "$B" -G Ninja -DCMAKE_TOOLCHAIN_FILE=/xsdk/cmake/xsdk.cmake \
	-DXSDK_TOOLCHAIN=/opt/xsdk-gcc -DCMAKE_BUILD_TYPE=None
T="${*:-ibara ibarablk ibaraarr ibara360}"
cmake --build "$B" -j "${JOBS:-6}" --target $T
for t in $T; do
	if [ "$t" = ibara360 ]; then n=$t.xex; else n=$t.bin; fi
	cp "$B/$t.xex" "$O/$n"
	cp "$B/$t" "$O/$t.elf"
	echo "== $t"
	/opt/xsdk-gcc/bin/powerpc-xsdk-elf-objdump -h "$O/$t.elf" | awk '$2 ~ /^\.(text|rodata|rdata|data|bss)/'
	/opt/xsdk-gcc/bin/powerpc-xsdk-elf-nm -n --defined-only "$O/$t.elf" > "$O/$t.syms"
done
ls -l "$O"
