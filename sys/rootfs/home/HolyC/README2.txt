HolyC in NwOS - how it works + builtins
======================================

What this is
------------
This HolyC is a small HolyC-style compiler written in C for NwOS.
It does NOT use TempleOS code. It compiles .HC source into .nwo (NWOB bytecode)
that runs on the existing NwOS NWO VM (same runtime target as NwC).

Compile
-------
Host:
  ./compiler/HolyC/build.sh
  ./compiler/HolyC/holyc file.HC -o file.nwo

Inside NwOS:
  holyc file.HC -o file.nwo

Editor:
  Open a .HC file and press F5.

Minimal example
---------------
U0 main() {
    "Hello, World!\n";
}
main;

Printing and {}
--------------
String statements print text:
  "Hello\n";

Placeholders print values:
  I64 a = 4;
  "a is {}\n", a;

Literal braces:
  "a is \{\}\n";

Built-in functions (current)
----------------------------
Math:
  Abs(x)          absolute value (int/float)
  Sqrt(x)         square root (float result)
  Pow(x,y)        power (integer exponent)
  Sin(x)          sine (x in degrees), returns value
  Cos(x)          cosine (x in degrees), returns value
  Sin(dst, angle) store sin(angle) into dst (HolyC-style statement form)
  Cos(dst, angle) store cos(angle) into dst (HolyC-style statement form)
  Min(a,b)        smaller value
  Max(a,b)        larger value
  Clamp(v,lo,hi)  clamp value to range
  Sgn(x)          sign: -1, 0, 1
  Rand(max)       pseudo-random integer in [0, max)

Conversions:
  ToI64(x)        convert to integer
  ToF64(x)        convert to float
  ToBool(x)       convert to bool (0/1)

Strings:
  StrLen(s)           length
  StrCmp(a,b)         compare (0 means equal)
  StrNCmp(a,b,n)      compare first n chars
  StrEq(a,b)          string equality (bool)
  StrCopy(dst,src)    copy src bytes into dst buffer (dst is MAlloc ptr)
  StrCat(a,b)         returns concatenated string
  StrFind(s,sub)      index of sub in s, or -1
  StrPrint(a,b,...)   print values in order

Memory (simple heap in VM):
  MAlloc(size)        allocate bytes, returns pointer (int handle)
  Free(ptr)           free allocation
  MSize(ptr)          allocated size
  MemSet(ptr,val,size) fill memory
  MemCopy(dst,src,size) copy memory

Console / input / graphics:
  Cls()               clear screen
  PutStr(s)           print value/string
  PutChar(c)          print char/value
  Sleep(ms)           sleep milliseconds
  GetKey()            wait for key (returns key code)
  PollKey()           non-blocking key poll
  Flush()             present the current graphics frame
  WindowLoop;         keep the frame open until Ctrl+C / cancel
  GrLine(x,y,x2,y2,color)  draw line
  GrRect(x,y,w,h,color)    draw filled rectangle
  GrPrint(x,y,color,str)   draw text at position
  GrInt(x,y,color,value)   draw integer at position
  GrPlot(x,y,color)        draw one pixel
  GrCircle(x,y,r,color)    draw circle outline
  GrEllipse(x,y,w,h,c1,c2,alpha)  draw gradient ellipse
  GrTri(x1,y1,x2,y2,x3,y3,color)  draw filled triangle
  GrBubble(x,y,w,h)        draw glass bubble
  GrGradient(x,y,w,h,c1,c2) draw gradient rectangle
  GrCube3D(cx,cy,size,rotX,rotY,rotZ,color)
  GrLine3D(x1,y1,z1,x2,y2,z2,color)
  GrPyramid3D(cx,cy,size,rotX,rotY,rotZ,color)

Key codes used by games:
  KEY_ESC = 255, KEY_ENTER = 256
  KEY_UP = 259, KEY_DOWN = 260, KEY_LEFT = 261, KEY_RIGHT = 262

Example:
U0 main() {
    GrLine(5, 5, 20, 20, 0xFF1010);
    WindowLoop;
}
main;

Notes:
- Pointers are integer handles managed by the NWO VM heap for HolyC.
- This is a small safe subset, not raw TempleOS physical-memory access.
- Sin/Cos use degrees (same as NwOS VM math).

Ring0 / Hlt
-----------
In NwOS, .nwo HolyC programs run inside the NWO VM in kernel context.
So normal HolyC programs already run in ring 0 context of the OS VM.

Supported statements:
  Ringzero;   marker/no-op for HolyC style ring0 entry
  Hlt;        executes CPU halt instruction (ASM HLT opcode)

Example:
U0 main() {
    Ringzero;
    Hlt;
}
main;

How the compiler works
----------------------
1. Lexer: reads .HC text into tokens (keywords, identifiers, numbers, strings, symbols).
2. Parser: parses HolyC-style functions/statements/expressions (subset).
3. Codegen: emits NWOB v3 bytecode directly (same format NwC/NWO VM uses).
4. Runtime: nwo_run loads and executes the bytecode in the NWO VM.

Games written in HolyC
----------------------
Sources:  /sys/nwsys/games/*.HC
Binaries: /sys/nwsys/games/bin/*.nwo   (compiled with: holyc X.HC -o bin/X.nwo)

Ported: Guess, GuessHard, Rps, Coin, Dice, HigherLower, MathQuiz, TicTacToe,
Slots and Talons. They start from the "games" menu; Talons also from the shell:
  Talons

Talons is a 3D flight game with a free camera: Up/Down pitch, Left/Right roll
(you can fly upside down), A/D turn flat, Enter start/restart, Esc exit. Follow the river and catch 10 fish by
swooping low (altitude < 110) over them. Do not hit the hills or the trees.

Reading a number
----------------
  I64 n = GetI64();      // reads a line, returns it as a number
                         // (prints its own "> " prompt; text gives 0)
  I64 k = GetKey();      // one key: 'a'..'z', '0'..'9' are ASCII; 255 = Esc, 256 = Enter

TempleOS-style functions
------------------------
  Print("n=%d s=%s c=%c 100%%\n", n, str, ch);   formatted print (%d %i %u %s %c;
                                                  %x prints decimal)
  "text {}\n", x;       the {} form (native NwOS HolyC)
  Yield;                 let the OS breathe (Sleep 1 ms)
  GetChar() / ScanChar() = GetKey() / PollKey()
  DocClear               = Cls()
  AbsI64 MinI64 MaxI64 ClampI64 SignI64   = Abs Min Max Clamp Sgn
  tS() / Uptime()        seconds since boot
  Hour() Minute() Second()   wall clock
  PrintTime;             prints HH:MM:SS
  RandU8() RandU16()     random 0..255 / 0..65535
  MouseX() MouseY() MouseButtons()   (also MsX/MsY/MsButtons)
  TextColor(c) / Color(c)    console text color 0..15
  (a function you define yourself with one of these names always wins)

Ctrl+C stops any running program, including WindowLoop and games.
Graphics colors are 24-bit RGB (0xRRGGBB): 15 is almost black, use 0xFFFFFF.

VM facts worth knowing
----------------------
- Sin(deg)/Cos(deg) take INTEGER degrees and return value * 256.
- Mixed int/float arithmetic is integer; {} prints floats truncated.
  Prefer I64 and fixed point.
- Globals work (declared before main runs) and may have initializers.
- Functions may be called before they are defined.
- && and || always evaluate both sides.

Current limits
--------------
- HolyC subset (not full TempleOS/HolyC)
- No arrays yet
- No classes/asm blocks/full pointer syntax
- No full HolyC graphics API bindings yet (basic Gr* helpers available)
- Simple heap for MAlloc/Free/Mem* (not raw hardware memory map)


=== Several files, #include and #define ===

  #include "talons/world.HC"     path is relative to the including file;
                                 every file is included only once
  #define SPEED 18               constant
  #define SQ(x) ((x)*(x))        macro with parameters ('\' continues a line)
  #undef, #ifdef, #ifndef, #if 0/1/NAME, #else, #endif

  Several inputs can also be given at once (they are joined in order):
      holyc lib.HC main.HC -o bin/app.nwo
  Limits: 64 KiB per file, 256 KiB after expansion, 256 macros.
  Errors are reported as file:line.

=== 3D (CPU renderer, 640x360 stretched to the screen) ===

  World: x, y on the ground, z is altitude. Angles in degrees, integers only.

  MeshBegin;  ... Tri3D() calls ...  MeshEnd;
        stores a static scene (up to 8192 triangles)
  Tri3D(x0,y0,z0, x1,y1,z1, x2,y2,z2, color);
        outside MeshBegin/MeshEnd it draws into the current frame at once
        color 0xRRGGBB, add 0x1000000 for a speckled (leaf) surface
  Camera3D(x, y, z, yaw, pitch, roll);
  Clear3D(skycolor);      start a frame
  DrawMesh;               draw the stored scene
  Show3D;                 copy the 3D picture to the screen
  Then draw text with GrPrint etc. and call Flush.

  Frame:  Camera3D(...); Clear3D(0x66FFFF); DrawMesh; Show3D; Flush;

Talons (holyc Talons.HC -o bin/Talons.nwo) is a complete example made of
Talons.HC and the files in talons/.

=== Buttons, held keys, screen size ===

  GrButton(x, y, width, height, Function, 0xRRGGBB);
  GrButton(x, y, width, height, Function, 0xRRGGBB, "label");
        draws a button; Function (no parameters) is called when it is
        clicked with the left mouse button.
  Either finish with WindowLoop (it waits for clicks; Esc, Ctrl+C or
  CloseWindow leave it):

      U0 Hello() { GrPrint(100, 200, 0xFFFFFF, "Hello!"); }
      U0 Quit()  { CloseWindow; }
      U0 main()
      {
          GrButton(100, 100, 160, 40, Hello, 0xFFCC33, "Hello");
          GrButton(280, 100, 160, 40, Quit,  0xCC3030, "Quit");
          WindowLoop;
      }
      main;

  or call GrButton again and again in your own loop (Flush after you change
  the picture; flushing every time makes the mouse pointer blink).
  Cls() removes all buttons. Up to 32 GrButton places, 64 buttons on screen.

  KeyDown(k)   1 while the key is held (arrows 259..262, letters, digits, ' ')
  GrWidth()  GrHeight()   screen size in pixels

=== Free camera and pointers ===

  Camera3D(x, y, z);       move the camera, keep its orientation
  Fov3D(degrees);          set horizontal FOV (clamped to 60..120 degrees)
  Rotate3D(pitch, roll, yaw);  turn it, in 1/16 degree: nose up, right wing
                           down, flat turn to the left
  Forward3D(0..2)          where it looks (x, y, z) * 1024
  MouseCursor(0 / 1)       hide / show the mouse pointer while the program runs

  Shell:  mouse -cursor = false      (true by default)
  /etc/cursors/cursor.conf:  templeos_cursor=0 brings back the underscore

Files and command line arguments
  ArgCount()          number of arguments
  ArgStr(i)           argument i as a string (0 is the first)
  FOpen(path)         open a file for reading, returns its size or -1
  FByte(offset)       byte at offset, -1 past the end
  PutChar(c), %c      print a character by its code

Functions may return strings. "(void)" and "(U0)" mean no parameters.
Arrays such as U8 buf[64] are NOT supported yet.

Applications (sources in /sys/nwsys/apps)
  disasm <file>   wc <file>   gcalc   clock   Paint
Games: Talons, Varoom (and the "games" menu)

Keys in the console and editor
  F7 or Alt+7         insert random words (kernel/words_data.h)
  Shift+F7 or Alt+8   song (kernel/music_data.h), any key stops; console only


NwEngine models
---------------
Make and paint a model with the command  NwEngine ship.obj  (H = help,
S = save: ship.obj + ship.mtl + ship.png).  In a 3D program:

  h = NeLoad("ship.obj");                load; returns a handle, or -1
  NeDraw(h, x, y, z, yaw, scale);        draw: z is height, scale is the
                                         size of one model unit
  NeFree(h);                             release it

Use it between Clear3D and Show3D, together with Camera3D and Tri3D.
Up to 16 models can be loaded at once.
Example: /home/HolyC/examples/engine.HC
