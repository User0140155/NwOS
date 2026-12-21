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

Talons controls: Up/Down altitude, Left/Right turn, Enter start/restart,
Esc exit. Catch 10 fish by flying low (above ground < 25) over them. Red tiles
are ground higher than you - do not crash. Best time is kept during the run.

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
- No preprocessor/#include
- No classes/asm blocks/full pointer syntax
- No full HolyC graphics API bindings yet (basic Gr* helpers available)
- Simple heap for MAlloc/Free/Mem* (not raw hardware memory map)
