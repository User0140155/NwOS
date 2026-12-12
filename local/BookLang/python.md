# Python on NwOS

NwOS ships a Python 3 subset as an installable package. The runtime is a
static ELF64 program at `/bin/python`; it is not linked into the kernel.

```text
nw install python
python /home/python/hello.py
```

The package also installs a license and example programs under
`/home/python/`. This book describes the syntax that the NwOS runtime
actually supports. It is a practical subset, not a complete CPython port.

## Running code

```text
python                       interactive REPL, exit() to leave
python script.py             run a file
python script.py one two     sys.argv is ['script.py', 'one', 'two']
python3 script.py            same runtime, alternate name
python -c "print(1 + 2)"     run one line from the command line
run script.py                launch a .py file directly
```

Relative paths resolve against the shell's current directory. Absolute paths
work as expected:

```text
python /home/python/hello.py
cd /home/python
python hello.py
```

## Comments and literals

```python
# a comment runs to the end of the line

42          # integer
3.14        # float
"Hello from NwOS"  # a string
'also a string'
```

`True`, `False` and `None` are ordinary names in the runtime.

Integer literals are decimal. `hex`, `oct` and `bin` produce strings, for
example `hex(255)` is `"0xff"`.

Strings support single or double quotes and the usual escapes:

```python
print("tab:\there")
print("quote: \"ok\"")
print('newline:\nnext line')
```

Raw strings and triple-quoted strings are not part of the subset. Build
multi-line text with `\n`.

## Variables

Names are created by assignment. There is no declaration and no type
annotation.

```python
name = "NwOS"
count = 3
ratio = count / 2
enabled = True
```

Multiple assignment and swapping work:

```python
a, b = 1, 2
a, b = b, a
x = y = 0
```

## Numbers and operators

```python
a = 7
b = 2

print(a + b)    # 9
print(a - b)    # 5
print(a * b)    # 14
print(a / b)    # 3.5
print(a // b)   # 3   floor division
print(a % b)    # 1   remainder
print(a ** b)   # 49  power

print(-a)       # unary minus
print(+a)       # unary plus
```

Comparisons return `True` or `False`:

```python
print(a == b)
print(a != b)
print(a < b)
print(a <= b)
print(a > b)
print(a >= b)
print(a is b)
print(a is not b)
```

Boolean operators:

```python
print(True and False)   # False
print(True or False)    # True
print(not True)         # False
```

Membership:

```python
print("w" in "NwOS")       # True
print(3 not in [1, 2, 3])  # False
```

## Strings

Strings are indexed from zero and support slicing with `[start:stop:step]`.

```python
s = "NwOS"
print(s[0])       # N
print(s[1:3])     # wO
print(s[-1])      # S
print(s[:2])      # Nw
print(s[2:])      # OS
print(s[::-1])    # SOwN
print(len(s))     # 4
```

Common methods:

```python
text = "  hello world  "
print(text.strip())        # hello world
print(text.upper())
print(text.lower())
print("a,b,c".split(","))  # ['a', 'b', 'c']
print("-".join(["a", "b"]))# a-b
print("abc".startswith("ab"))
print("abc".endswith("bc"))
print("abc".find("b"))     # 1
print("abc".replace("b", "X"))
```

Formatting uses concatenation, `%` or `.format()`:

```python
name = "NwOS"
count = 3
print("Hello, " + name)
print("%s has %d items" % (name, count))
print("{} has {} items".format(name, count))
```

f-strings are not supported.

## Lists

A list is an ordered, mutable sequence written with square brackets.

```python
items = [10, 20, 30]
items.append(40)
items[0] = 11
print(items)          # [11, 20, 30, 40]
print(items[1])       # 20
print(items[-1])      # 40
print(items[1:3])     # [20, 30]
print(len(items))     # 4
```

Useful methods and operations:

```python
items.insert(1, 15)
items.remove(30)
last = items.pop()
items.sort()
items.reverse()
print(items.index(20))
print(20 in items)
print([1, 2] + [3, 4])   # [1, 2, 3, 4]
print([0] * 3)           # [0, 0, 0]
```

Comprehensions such as `[x * 2 for x in items]` are not supported. Use a
loop and `append`.

## Tuples

A tuple is an immutable sequence written with commas.

```python
point = (3, 4)
x, y = point
print(point[0])
print(len(point))
```

A one-element tuple needs a trailing comma: `(1,)`.

## Dictionaries

A dictionary maps hashable keys to values.

```python
ages = {"alice": 30, "bob": 25}
print(ages["alice"])
ages["carol"] = 41
ages["bob"] = 26

print("alice" in ages)
print(len(ages))
print(ages.keys())
print(ages.values())
print(ages.items())
```

Use `for key in ages:` to iterate over keys. `.get()` may not be available in
every build; test it before relying on it, or use `in` first.

## Sets

Set literals and the `set()` builtin are not part of the documented subset.
Use a list or a dictionary when you need uniqueness, or filter manually.

## Conditionals

```python
n = 5

if n < 0:
    print("negative")
elif n == 0:
    print("zero")
else:
    print("positive")
```

A conditional expression is supported:

```python
label = "even" if n % 2 == 0 else "odd"
```

Indentation defines blocks. Use four spaces consistently; do not mix tabs and
spaces in one block.

## Loops

```python
for i in range(5):
    print(i)              # 0 1 2 3 4

for i in range(2, 10, 2):
    print(i)              # 2 4 6 8

items = ["a", "b", "c"]
for item in items:
    print(item)

for index, item in enumerate(items):
    print(index, item)

while n > 0:
    n = n - 1
    if n == 2:
        continue
    if n == 0:
        break
```

`break`, `continue` and `pass` work. `enumerate` and `zip` are available.

## Functions

```python
def greet(name):
    return "Hello, " + name

print(greet("NwOS"))


def add(a, b):
    return a + b

print(add(2, 3))
```

Recursion, `global` and early `return` are supported:

```python
def factorial(n):
    if n <= 1:
        return 1
    return n * factorial(n - 1)

counter = 0

def bump():
    global counter
    counter = counter + 1

bump()
print(counter)
```

The runtime does not support default arguments, keyword arguments, `*args`,
`**kwargs`, decorators or `lambda`. Pass every argument explicitly.

## Modules

Only built-in modules can be imported:

```python
import math
import random
import time
import sys
import os

print(math.sqrt(16))
print(math.floor(3.7))
print(math.pi)

random.seed(1)
print(random.randint(1, 6))

print(sys.argv)
print(sys.platform)
```

`from math import sqrt` also works for built-in modules. Importing another
`.py` file as a module is not supported.

## Files

```python
f = open("notes.txt", "w")
f.write("hello\n")
f.close()

f = open("notes.txt", "r")
text = f.read()
f.close()
print(text)
```

Modes are `"r"`, `"w"` and `"a"`. File objects provide `read`, `readline`,
`write`, `writelines` and `close`. The `with` statement is not supported, so
close files explicitly.

Paths are relative to the current directory or absolute:

```python
f = open("/home/notes.txt", "w")
```

## Input and output

```python
name = input("Name: ")
print("Hello,", name)
```

`print` accepts multiple arguments and separates them with a space. A
trailing `end=` argument is not supported; call `print()` to end a line.

## Errors

The runtime reports Python-style errors with a line number, for example
`NameError`, `TypeError`, `IndexError`, `ValueError`, `FileNotFoundError`,
`MemoryError` or `SyntaxError`.

`try` / `except` / `finally` and `raise` are not implemented. Validate input
before using it:

```python
text = input("number: ")
if text.isdigit():
    value = int(text)
    print(value * 2)
else:
    print("not a number")
```

## Differences from CPython

Not supported in the NwOS subset:

- `class`, inheritance and user-defined exceptions
- `try` / `except` / `finally` / `raise`
- `with`
- `lambda`, decorators
- comprehensions and generator expressions
- f-strings
- default, keyword and variadic function arguments
- importing user modules
- threads, subprocesses and sockets
- set literals

If a script uses one of these, rewrite it with plain loops and functions.

## A complete example

```python
import math

def area(radius):
    return math.pi * radius * radius

def table(limit):
    for r in range(1, limit + 1):
        print("r={} area={}".format(r, area(r)))

table(3)
```

Save it as `area.py` and run:

```text
python area.py
```
