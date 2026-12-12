"""Small self-test for the NwOS Python 3 runtime subset."""

print("== NwOS Python self-test ==")

# Numbers and expressions
a = 7
b = 3
print("numbers:", a + b, a - b, a * b, a / b, a // b, a % b, a ** b)
print("compare:", a > b, a >= b, a == b, a != b, a < b, a <= b)
print("logic:", True and False, True or False, not False)
print("ternary:", "yes" if a > b else "no")
print("and value:", 0 and "unused", "left" or "right")

# Lists
items = [3, 1, 2]
items.append(4)
items.insert(0, 0)
print("list:", items, len(items), items[0], items[-1])
print("slice:", items[1:3], items[:2], items[-2:], items[::-1])
items.sort()
print("sorted:", items)
items.reverse()
print("reversed:", items)
print("in:", 3 in items, 9 in items)
print("concat:", [1, 2] + [3], [1, 2] * 2)
print("pop:", items.pop(), items)

# Dictionaries
scores = {"alice": 10, "bob": 20}
scores["carol"] = 30
print("dict:", scores, scores["bob"], scores.get("dave", -1))
print("keys:", scores.keys())
print("values:", scores.values())
print("items:", scores.items())
print("dict in:", "alice" in scores, "dave" in scores)
scores.update({"dave": 40})
print("dict update:", len(scores))

# Strings
text = "  NwOS Python Runtime  "
print("str:", text.strip())
print("str ops:", text.strip().upper(), text.strip().lower())
print("split:", "a,b,c".split(","))
print("join:", "-".join(["a", "b", "c"]))
print("replace:", "a-b-c".replace("-", "+"))
print("find:", "banana".find("nan"), "banana".count("a"))
print("starts/ends:", "banana".startswith("ba"), "banana".endswith("na"))
print("index:", "abcdef"[1], "abcdef"[1:4])
print("format:", "{} is {}".format("NwOS", 2))
print("percent:", "%s v%d" % ("NwOS", 2))

# Functions and recursion
def fib(n):
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)

print("fib:", fib(10))

# Loops and unpacking
total = 0
for i in range(1, 6):
    total += i
print("range sum:", total)

for i in range(5):
    if i == 1:
        continue
    if i == 4:
        break
    print("loop:", i)

words = ["pear", "apple", "fig"]
for index, word in enumerate(words):
    print("enumerate:", index, word)

left, right = 1, 2
left, right = right, left
print("swap:", left, right)

for ch in "abc":
    print("char:", ch)

# Builtins
print("builtins:", abs(-5), min(3, 1, 2), max(3, 1, 2), sum([1, 2, 3]))
print("sorted:", sorted([3, 1, 2]), list(reversed([1, 2, 3])))
print("all/any:", all([True, True]), any([False, True]))
print("zip:", list(zip([1, 2], ["a", "b"])))
print("convert:", int("42"), float("1.5"), str(99), bool(0))
print("base:", hex(255), oct(8), bin(5))
print("ord/chr:", ord("A"), chr(66))

# Imports
import math
import random
print("math:", math.sqrt(81), math.floor(3.9), math.ceil(3.1))
print("math const:", math.pi > 3 and math.pi < 4)
random.seed(1)
print("random:", random.randint(1, 1))

# Files
handle = open("/home/python/selftest.txt", "w")
handle.write("hello file\n")
handle.close()
handle = open("/home/python/selftest.txt", "r")
print("file:", handle.read().strip())
handle.close()

print("== self-test complete ==")
