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

Talons
------
A Talons-inspired flying game is installed in /bin/Talons.nwo.
Source: /home/HolyC/examples/Talons.HC

Run it from the shell with:
  Talons

Controls:
  Up/Down     change altitude
  Left/Right  turn
  Enter       start / restart
  Esc         exit

Catch 10 fish without flying into the mountains. The best time is kept
during the current run. The game uses GrRect, GrLine, GrCircle, GrTri,
GrPrint, GrInt, Flush, PollKey and Sleep.

Current limits
--------------
- HolyC subset (not full TempleOS/HolyC)
- No preprocessor/#include
- No classes/asm blocks/full pointer syntax
- No full HolyC graphics API bindings yet (basic Gr* helpers available)
- Simple heap for MAlloc/Free/Mem* (not raw hardware memory map)
