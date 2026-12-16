SanpCorners - rounded window corners (9,6,4,3,2,2,1,1,1 - the stock top-corner curve)
Build (WSL):  bash build_corners.sh   -> Desktop\SanpCorners_<n>.iso.  Install: mount it, in CLine run  Execute <volume>:Update.  Undo: Execute <volume>:Restore.
How: Intuition's shape hook already asks the window decoration for the window outline.  If the decoration gives an outline (round top) the patch trims the 2 bottom corners; if it gives none (square theme) it makes a plain outline and trims all 4.
Only NewRectRegion/ClearRectRegion on valid rectangles.  No DOS/file access, no allocation of its own, a few bytes of stack, no Decoration changes.
Windows narrower than 60, shorter than 40, as wide as the screen (maximised) or backdrop windows keep square corners; 
The build also checks that input.device has a 256 KB stack and raises it if not.  Backups are *.precorner.  Untested on AROS: take a VMware snapshot first.
corner_test.c tests the exact corner code on Linux against a mock region (shape, symmetry, bounds, tiny/maximised/backdrop windows).
