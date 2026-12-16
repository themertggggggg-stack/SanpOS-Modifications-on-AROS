#!/bin/bash
# Build WinMax in Ubuntu WSL (run from this folder)
TC=$HOME/arosbuilds/toolchain-core-x86_64/x86_64-aros-gcc
D=$HOME/arosbuilds/core-pc-x86_64/bin/pc-x86_64/AROS/Development
cd "$(dirname "$0")"
sed -i 's/\r$//' *.c 2>/dev/null
$TC -O2 -Wall -Wno-pointer-sign -B$D/lib/ -I$D/include -I$D/include/aros/stdc -I$D/include/aros/posixc winmax.c -o WinMax && echo "OK -> WinMax" || echo "BUILD FAILED (paste the errors)"
