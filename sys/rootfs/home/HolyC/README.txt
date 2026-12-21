HolyC in NwOS (NwOS HolyC compiler)
===================================

This is a small HolyC compiler written in C for NwOS.
It compiles HolyC source (.HC) to NwOS bytecode (.nwo), which runs in the existing NWO VM.
It is NOT the original TempleOS compiler. It is a HolyC-style subset made for NwOS.

Where files are
---------------
- Host compiler sources: compiler/HolyC/
- Host build script:      compiler/HolyC/build.sh
- Host binary:            compiler/HolyC/holyc
- OS shell command:       holyc
- Editor build key:       F5 (auto-detects .HC and .nw)

How to compile
--------------

Outside NwOS (host):
  ./compiler/HolyC/build.sh
  ./compiler/HolyC/holyc path/file.HC -o sys/rootfs/bin/prog.nwo

Inside NwOS shell:
  holyc file.HC -o file.nwo

In editor (nano/text editor):
  open a .HC file and press F5
  output will be created next to source as .nwo

Minimal Hello World (works now)
-------------------------------
File: hi.HC

U0 main()
{
     "Hello, World!\n";
}
main;

Notes:
- U0 means a function with no return value (like void).
- A string literal used as a statement prints text.
- `main;` at top level calls main (HolyC style).

Supported language subset (current)
-----------------------------------
Types (basic): U0, I64, I32, I16, I8, U64, U32, U16, U8, Bool, F64
(Internally mapped to NWO VM int/float/char/bool slots.)

Functions:
  U0 foo() { ... }
  I64 add(I64 a, I64 b) { return a + b; }

Variables:
  I64 x = 10;
  U8 c = 'A';
  Bool ok = TRUE;

Expressions:
  + - * / %  == != < > <= >=  && || !  & | ^ << >>  ~  unary -

Control flow:
  if (cond) { ... } else { ... }
  while (cond) { ... }
  do { ... } while (cond);
  for (I64 i = 0; i < 10; i = i + 1) { ... }
  return; / return value;
  break; continue;

Comments:
  // line comment
  /* block comment */

Strings / printing:
  "Hello\n";            prints string
  "Hello, World!\n";    prints with newline
  "a is {}\n", a;       prints variable/value ({} placeholder)
  "a is \{\}\n";         prints literal braces: a is {}

Current limitations (important)
-------------------------------
- This is an early subset, not full HolyC.
- No #include preprocessor support yet.
- Number input: GetI64() (see README2.txt).
- No classes and no HolyC asm blocks yet; a growing set of Gr* graphics helpers is available.
- Print() formatting support is limited (prefer plain string statements for now).
- for-loop post expression supports common forms (i++, i--, i = ..., i += ...).
- Globals are limited; prefer locals inside functions.
- One source file per compile command (no linker/multi-file build like big NwC projects).

Examples
--------
See /home/HolyC/examples/:
  hi.HC        - hello world
  math.HC      - variables and arithmetic
  loop.HC      - while/for loop
  ifelse.HC    - conditions
  graphics.HC  - graphics and WindowLoop
  Talons.HC    - Talons-inspired flying game source

How it works (inside)
---------------------
1. Lexer reads HolyC source and splits it into tokens (keywords, names, numbers, strings, symbols).
2. Parser reads tokens and understands HolyC-style declarations/statements.
3. Code generator emits NwOS NWO bytecode (.nwo, NWOB format) directly.
4. NwOS runs the .nwo using the existing NWO VM/loader (same runtime target as NwC output).

Because it targets the same .nwo VM format as NwC, HolyC programs can run in NwOS without a new VM.