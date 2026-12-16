#!/bin/bash
# Applies the SanpOS ACPI patch (EC + AcpiOsExecute) to ~/arosbuilds/AROS, then builds acpica.library.
cd ~/arosbuilds/AROS || exit 1
P="$(cd "$(dirname "$0")" && pwd)/sanpos_acpi_ec.patch"
sed -i 's/\r$//' "$P"
if git apply --check "$P" 2>/dev/null; then git apply "$P" && echo "patched"; 
elif git apply --check -R "$P" 2>/dev/null; then echo "already patched";
else echo "PATCH DOES NOT APPLY CLEANLY - send me: git status --short arch/all-native/acpica"; exit 1; fi
cd ~/arosbuilds/core-pc-x86_64 || exit 1
make kernel-acpica-sharedlib 2>&1 | tail -15
