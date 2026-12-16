SanpKernel - fixes the crash at the start of PdfCraft / CADCraft / LightCraft / VectorCraft (Illegal address access in GetTaskEntry)
Cause: task.resource's task list gets corrupted (a task removes its entry while the list is being cleaned).  The fix is in rom/task/task_execfuncs.c.
Why it did not work before: SanpOS boots rom/boot/pc/kernel.GZ.  The older update CDs looked for a plain "kernel" file, did not find it and changed nothing.
This one packs the kernel the same way the AROS build does and replaces kernel.gz (backup: kernel.gz.prekfix).
Build (WSL): bash build_kernel_update.sh -> Desktop\SanpKernel_<n>.iso.  Install: mount it, in CLine: Execute <volume>:Update.  Undo: Execute <volume>:Restore.
The build checks that the fix is inside the kernel and inside the unpacked kernel.gz.  Untested on AROS: take a VMware snapshot first.
