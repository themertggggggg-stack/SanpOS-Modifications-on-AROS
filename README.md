# SanpOS Modifications on AROS

Changes that SanpOS makes to [AROS](https://aros.org) (the AROS Research Operating System), and the
SanpOS Workbench add-ons that go with them. SanpOS is an AROS x86_64 (ABIv11) distribution.

**Status: alpha. Mostly untested on real hardware. Use a virtual machine.**

## What is in here

| Folder | What it is | Licence |
|---|---|---|
| `aros/kernel-task-resource` | Fix for the task list crash in `rom/task/task_execfuncs.c` | APL 1.1 |
| `aros/input-device` | 256 KB stack for `input.device` | APL 1.1 |
| `aros/intuition-corners` | Rounded window corners (`rom/intuition/intuition_misc.c`) | APL 1.1 |
| `aros/intuition-winfx` | Window effects (`rom/intuition/winfx.c`) | APL 1.1 |
| `aros/decoration` | Window Decoration changes (`workbench/c/Decoration`) | APL 1.1 |
| `aros/acpi-embedded-controller` | ACPI embedded controller support | APL 1.1 |
| `aros/network-e1000` | e1000 network driver transmit fix | APL 1.1 |
| `aros/workbench-library` | Workbench library change for the browser | APL 1.1 |
| `aros/wanderer` | Wanderer: toolbar, CLine menu, right-click select, icon shadows, RAM volume, snapshot | APL 1.1 |
| `SanpOSWBmodifier` | Top bar, side launcher, quick search, widgets, tray, WinMax | PolyForm Noncommercial 1.0.0 (the Launcher: APL 1.1) |

Everything under `aros/` is derived from AROS source and is under the **AROS Public License 1.1**.
`SanpOSWBmodifier` is SanpOS original work under **PolyForm Noncommercial 1.0.0** (source-available:
free to use, study and change for noncommercial purposes; not for sale). Its `launcher.c` and
`launcherprefs.c` are derived from BoingIconBar and stay under the APL.

See `LICENSES.txt`, `AROS-MODIFICATIONS.txt` and the `licenses/` folder.

## How the AROS changes are applied

Each folder has a script or patch that changes an AROS source tree. The patches are written against
the AROS tree used for SanpOS (AROS master, 2026-10). Run the scripts from WSL/Linux against a clone
of https://github.com/aros-development-team/AROS . Read each script first; they edit files in place.
The kernel and Intuition changes are installed with an update CD built by the `build_*.sh` scripts
(first take a snapshot of your virtual machine).

## Not included

* Upstream AROS work (Mesa, USB, Bluetooth, Wi-Fi) that SanpOS only backported. That is AROS Development Team work.
* Built programs and disc images.
