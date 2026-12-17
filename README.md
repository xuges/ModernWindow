# ModernWindow

This is a DEMO that make modern Windows 10/11 window using classic Win32 API.

Features:

- Drag move

- Border resize

- Window shadow

- Snap windows

- Snap layouts

  

Run on Windows11:

![](doc/win11.gif)

Run on Windows10:

![](doc/win10.gif)



Comparison with other implementations:

![](doc/diff.gif)

Difference:

- Border highlight color (Settings enabled)
- Thick Frame (Outside window resize)

## Windows 11 frame repaint check

Keep `WS_CAPTION` in the window style and remove the caption height in
`WM_NCCALCSIZE`. Without the style bit, the default `WM_NCPAINT` handler
can paint a white or gray strip over the top of the client area as the
window moves back onto the screen.

Run this check from Command Prompt in the build output directory on a
visible Windows 11 desktop. Keep the window unobstructed.

```bat
start /wait "" ModernWindow.exe --check-frame
echo %ERRORLEVEL%
```

The demo briefly opens a window and checks three dark pixels near the
top center of the client area before and after a full non-client repaint.
Exit code 0 means all three survived, 1 means the frame overwrote a pixel,
and 2 means the check could not run or establish a valid sample.

This checks the window DC. To check desktop composition, launch the demo
normally, drag it partly off the left and bottom edges of the screen, and
bring it back. Watch the top edge for a flashing strip.
