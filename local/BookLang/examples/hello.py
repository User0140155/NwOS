# BookLang example: a small Python program for NwOS.
# Run with: python hello.py

import sys

def greet(name):
    return "Hello, " + name + "!"

def squares(limit):
    result = []
    for n in range(1, limit + 1):
        result.append(n * n)
    return result

print(greet("NwOS"))
print("argv:", sys.argv)
print("squares:", squares(5))

total = 0
for value in squares(5):
    total = total + value
print("sum of squares:", total)
