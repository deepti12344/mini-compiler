# MiniLang sample program

# Factorial of 5
let n = 5;
let fact = 1;
while (n > 0) {
    fact = fact * n;
    n = n - 1;
}
print fact;

# Sum of 1..10
let i = 1;
let sum = 0;
while (i < 11) {
    sum = sum + i;
    i = i + 1;
}
print sum;

# Branching
if (sum == 55) { print 1; } else { print 0; }
print (2 + 3) * 4 - -2;
