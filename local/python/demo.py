def fib(n):
    a = 0
    b = 1
    out = []
    for i in range(n):
        out.append(a)
        temp = a + b
        a = b
        b = temp
    return out

numbers = fib(10)
print("fib:", numbers)
print("sum:", sum(numbers))

squares = {}
for n in range(1, 6):
    squares[n] = n * n
print("squares:", squares)

words = ["banana", "apple", "cherry"]
words.sort()
print("sorted:", words)

for pair in enumerate(words):
    print(pair[0], pair[1].upper(), len(pair[1]))

text = "NwOS Python"
print(text.replace("Python", "runtime"))
print("%s has %d characters" % (text, len(text)))
