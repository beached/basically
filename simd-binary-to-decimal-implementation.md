# SIMD Binary-to-Decimal Conversion: As Implemented in `std.BigInt`

## ELI5 Explanation

The traditional approach is to repeatedly divide the number by 10, taking off one digit at a time. Each division has to wait for the previous one to finish. More optimized versions extract several digits at once.

This algorithm does something different.

**It already knows how much each position in the binary number is worth in decimal.**

## 1. Look up what each position is worth

Imagine converting the binary number `1101`.

Each position has a known value:

| Binary position | Decimal value | Binary digit |
| ---: | ---: | ---: |
| 3 | 8 | 1 |
| 2 | 4 | 1 |
| 1 | 2 | 0 |
| 0 | 1 | 1 |

Multiply each digit by what its position is worth and add them:

```text
8 + 4 + 0 + 1 = 13
```

That's essentially what the algorithm does, except it handles **32 binary digits at a time** instead of one.

## 2. Break the decimal values into columns

Imagine adding these decimal numbers:

```text
    1234
    5678
  + 9012
  ------
```

Instead of adding them from right to left and carrying as you go, add every column independently:

```text
    15    8   11   14
```

These aren't valid decimal digits yet, but they represent the correct total.

**Because the columns are independent, the processor can calculate them all at once using SIMD.**

The algorithm does this using groups of eight decimal digits rather than individual digits.

## 3. Clean up the carries

Now move the excess value from each column into the neighbouring columns:

```text
    15    8   11   14

           ↓

     1    5    9    2    4
```

The result is `15924`.

The algorithm breaks up the large carries in parallel, leaving only very small carries to clean up at the end.

## 4. Write the digits

Since everything is now stored in groups of eight decimal digits, each group can be turned directly into eight text characters and written to the output. The highest group is written without unnecessary leading zeros.

## 5. For really large numbers, divide the work

If the number is too large, cut it into smaller pieces, convert each piece independently, and put them back together using multiplication and addition.

This avoids having to build an enormous conversion table.

## Why it is fast

The traditional repeated-division approach is like having one person repeatedly peel digits off a number.

This approach is like giving several people different columns of an addition problem, having them calculate their columns simultaneously, and then performing a quick cleanup at the end.

## Summary
A number is stored in binary, and printing it needs decimal digits. The usual method divides the whole number by a power of ten over and over, and each division waits for the one before. This implementation multiplies instead.

1. **Cut** the binary number into 32-bit chunks.
2. **Look up** what each chunk position is worth, written in decimal. These weights form a table that is computed once, while compiling.
3. **Multiply and add.** Each decimal position of the answer is the sum of every chunk times its weight. These sums do not depend on each other, so eight are computed at once in a vector register.
4. **Carry.** Each sum is far larger than one decimal position, so it is split into the part that stays and the parts that belong one and two positions up. After that split, what remains to carry is very small.
5. **Large numbers** are cut in half at a power of two. Each half is converted on its own, and then `high * 2^k + low` is computed entirely in decimal. No large division is ever done.

The digits are kept eight at a time, as limbs of radix 10^8. That radix fits in 27 bits, so a product of two limbs fits easily in 64 bits, and thousands of small products can be added before anything overflows.

| Size of the number | Method |
| --- | --- |
| Up to 3 binary limbs (192 bits) | Repeated division by 10^19 |
| 4 to 64 binary limbs | One matrix multiplication |
| Over 64 binary limbs (4,096 bits) | Divide and conquer over the matrix method |

Measured on one AVX-512 machine, it is faster than GMP 's `mpz_get_str` up to roughly 1,000 limbs, about 1.4 times slower at 16,384 and 1.8 times at 65,536.

---

## 1. Notation

| Symbol | Meaning |
| --- | --- |
| `D = 10^8` | Output radix |
| `B = 2^32` | Input chunk radix |
| `b[i]` | 32-bit chunk `i` of the input, least significant first |
| `n` | Number of chunks, at most 128 in one matrix conversion |
| `m` | Number of decimal limbs that `n` chunks can need, at most 155 |
| `P[i][j]` | Decimal limb `j` of `B^i` |

The source is `lib/std/bigint.bas`. The conversion works on the magnitude, and the sign is written afterwards.

---

## 2. The matrix identity

```text
X = sum_i b[i] * B^i
  = sum_i b[i] * sum_j P[i][j] * D^j
  = sum_j ( sum_i P[i][j] * b[i] ) * D^j
  = sum_j A[j] * D^j
```

`A = P^T b` is a matrix times a vector. The `A[j]` are not yet decimal limbs, as each can be close to 2^64. Carry normalization turns them into limbs without changing `X`.

Every entry is nonnegative, so the input with all bits set makes every column and every carry as large as they can be at once. That one input bounds them all.

### 2.1 The table

`B^i` has about `1.2 * i` decimal limbs of radix `D`, so the matrix is triangular. It is stored by tiles of 8 columns. Each tile starts at the first row where its first column is nonzero, and holds its rows one after another, 8 weights of 32 bits each.

| Quantity | Value |
| --- | --- |
| Rows | 128 |
| Columns | 155 |
| Nonzero weights | 9,853 |
| Stored weights, with tile padding | 10,304 |
| Table size | 41,216 bytes |

The table is a `const`, generated during compilation by repeatedly multiplying a decimal number by `2^32`. It adds roughly half a second to compiling a program that imports `std.bigint`.

---

## 3. Accumulation

For each tile of 8 columns, one vector holds the 8 sums:

```text
sums = 0
others = 0
for i = first row of the tile, in steps of 4
    sums   += weights[i]     * broadcast(b[i])
    others += weights[i + 1] * broadcast(b[i + 1])
    sums   += weights[i + 2] * broadcast(b[i + 2])
    others += weights[i + 3] * broadcast(b[i + 3])
endfor
sums += others
```

Both factors are below 2^32, so the compiler emits `vpmuludq`, a 32 by 32 to 64 bit multiply. A full 64-bit vector multiply is much slower on the machine measured. Two accumulators keep the additions from waiting on each other.

### 3.1 Overflow

With all bits set, the largest column plus the carry from below, carried serially, is:

| Chunks in one pass | Peak | Fits in 64 bits |
| ---: | ---: | --- |
| 83 | 18,369,509,992,868,129,971 (99.6% of the limit) | Yes |
| 84 | 18,662,125,991,934,214,671 | No |

So up to 83 chunks (41 binary limbs) are summed in one pass. From 84 to 128 chunks, rows 0 to 63 and rows 64 up are summed separately. Their largest columns are 74% and 86% of the limit. The two sums are never added to each other as they are: each is split first (section 4).

---

## 4. Normalization

### 4.1 Splitting each sum

For each sum `s`:

```text
q  = s / D            r  = s - q * D          (stays in column j)
q1 = q / D            q0 = q - q1 * D         (goes to column j + 1)
                                              (q1 goes to column j + 2)

column[j] = r[j] + q0[j - 1] + q1[j - 2]
```

The shifts by one and two columns are vector shuffles that take the top lanes of the previous tile. With two passes, the pieces of both are added: `r`, `q0` and `q1` are each summed over the passes.

The top column has nothing above it to lose, since `X < D^m`.

### 4.2 Division without a divide instruction

`D = 2^8 * 390625`, so both divisions remove the 8 bits first and multiply by a rounded-up reciprocal of 390625.

**First quotient**, for any `s < 2^64`:

```text
M  = 0xABCC77118461CF = ceil(2^74 / 390625)
q  = MulHigh64(s >> 8, M) >> 10
```

With `e = 390625 * M - 2^74 = 4591` and `y = s >> 8 < 2^56`, `e * y < 2^74`, so `floor(y * M / 2^74) = floor(y / 390625) = floor(s / D)`. The result is exact with no correction.

`MulHigh64` is built from four 32 by 32 multiplies:

```text
first  = xh * ml + ((xl * ml) >> 32)
second = xl * mh + (first & 0xFFFFFFFF)
high   = xh * mh + (first >> 32) + (second >> 32)

ml = 293888463,  mh = 11258999
```

**Second quotient**, for `q <= (2^64 - 1) / D < 2^38`:

```text
K  = 1441151881 = ceil(2^49 / 390625)
q1 = ((q >> 8) * K) >> 49
```

Here `e = 390625 * K - 2^49 = 94313`, and `e * (q >> 8) < 2^49`, so this too is exact. One 32-bit multiply is enough.

### 4.3 The remaining carry

| | One pass | Two passes |
| --- | ---: | ---: |
| Largest `column[j]`, at most | 200,001,834 | 400,002,949 |
| Largest carry | 2 | 4 |

The last pass is serial and needs only comparisons and subtractions:

```text
carry = 0
for j = 0 to m - 1
    v = column[j] + carry
    carry = 0
    while v >= D
        v -= D
        carry += 1
    endwhile
    out[j] = v
endfor
```

---

## 5. Divide and conquer

Above 64 binary limbs, with `s = 64 * 2^t` the largest such split below the size:

```text
X = high * 2^(64 * s) + low

Decimal(X) = Decimal(high) * Power[t] + Decimal(low)
Power[t]   = decimal limbs of 2^(4096 * 2^t)
```

```text
function DecimalOf(limbs)
    if limbs.size <= 64
        return MatrixConvert(limbs)
    endif
    s = largest 64 * 2^t below limbs.size
    low  = DecimalOf(limbs[0 .. s])
    high = DecimalOf(limbs[s ..])
    if high is zero
        return low
    endif
    return high * Power[t] + low        (all in radix D)
endfunction
```

`Power[0]`, which is `2^4096`, is a `const` of 155 limbs. Each later power is the square of the one before, computed when a conversion needs it.

### 5.1 Multiplication in radix D

**Basic**, when the shorter operand is below 320 limbs. Column `k` of a product is `sum_i x[k - i] * y[i]`. The shorter operand `x` is copied into a buffer with 24 zeros on each side, so that no column has to test where it starts or ends.

```text
for k = 0 in steps of 24
    first = second = third = 0
    for each i that reaches these columns
        f = broadcast(y[i])
        first  += x[k - i      .. k - i + 7]  * f
        second += x[k - i + 8  .. k - i + 15] * f
        third  += x[k - i + 16 .. k - i + 23] * f
    endfor
    store the 24 sums
endfor
one serial carry pass
```

A column adds at most 319 products below `D^2`, which is 17% of the 64-bit limit.

**Basic square.** Column `k` of a square is twice the products `x[i] * x[k - i]` with `i < k - i`, plus `x[k/2]^2`, so only half the rows are read. Rows near the middle of a 24-column tile count in some lanes and not others, which lane masks select.

**Karatsuba**, from 320 limbs:

```text
z0 = xl * yl
z2 = xh * yh
z1 = (xl + xh) * (yl + yh) - z0 - z2
product = z0 + z1 * D^half + z2 * D^(2 * half)
```

**Toom-3**, from 1,600 limbs. With `R = D^k` and `a = a0 + a1 R + a2 R^2`, the product is a polynomial of degree four, found from five products a third of the size:

```text
v0 = a0 * b0                              c0 = v0
v1 = (a0 + a1 + a2) * (b0 + b1 + b2)      c4 = vinf
vm = (a0 - a1 + a2) * (b0 - b1 + b2)
v2 = (a0 + 2 a1 + 4 a2) * (b0 + 2 b1 + 4 b2)
vinf = a2 * b2

odd  = (v1 - vm) / 2            = c1 + c3
even = (v1 + vm) / 2            = c0 + c2 + c4
c2   = even - c0 - c4
u    = (v2 - c0 - 4 (c2 + 4 c4)) / 2   = c1 + 4 c3
c3   = (u - odd) / 3
c1   = odd - c3
```

Only `vm` can be negative, and every other intermediate value is zero or more. Halving needs no carry chain: a limb becomes `x[i] / 2 + (x[i + 1] mod 2) * D / 2`. Exact division by 3 is also vectorized: since `D mod 3 = 1`, what the limbs above limb `i` leave over is the sum of their own remainders modulo 3, so eight limbs are divided at once.

A much longer operand is cut into pieces the size of the shorter one. Squaring has the same three tiers.

Both thresholds were measured. The Karatsuba one is nearly flat from 160 up. Toom-3 gains nothing below about 4,096 binary limbs and costs 10 to 20% if started much earlier.

### 5.2 Addition and subtraction in radix D

Carries are resolved for 8 limbs at once with two bit masks.

```text
sums = x + y                       8 lanes
g = bits(sums >= D)                lanes that make a carry
p = bits(sums == D - 1)            lanes that pass one on
into = (((g << 1) | carry_in) + p) ^ p
sums += bit i of into, in lane i
sums -= D where sums >= D
carry_out = (into >> 8) & 1
```

A lane can't both make and pass on a carry, so one integer addition ripples every carry through every run of passing lanes. Subtraction is the same, with `g = bits(x < y)`, `p = bits(x == y)`, and `D` added back to the lanes that went below zero.

### 5.3 Cost

With `n` limbs the recursion costs `O(n^1.585)` with Karatsuba multiplication, and `O(n^1.465)` once Toom-3 dominates. Repeated division is `O(n^2)`.

---

## 6. Writing the text

The number of characters is known once the top limb is known, so the `String` is allocated once and filled in place. `to_chars` writes straight into the caller 's array the same way, with no `String` in between; into a view it goes through a byte buffer. No validity or UTF-8 check is needed, as every byte is a digit or `-`.

Every limb below the top one is exactly 8 digits. They are formed inside one 64-bit register, without a loop:

```text
x = (v / 10000) | ((v % 10000) << 32)          two halves of 4 digits
q = ((x * 10486) >> 20) & mask                 x / 100, in each half
x = q | ((x - q * 100) << 16)                  four pairs of digits
q = ((x * 103) >> 10) & mask                   x / 10, in each pair
x = q | ((x - q * 10) << 8)                    eight digits, one per byte
x |= 0x3030303030303030                        to ASCII
```

The first digit lands in the lowest byte, so one little-endian store writes all eight in order.

---

## 7. Measurements

i7-1185G7, clang 22, `-O2`, nanoseconds per conversion to text, 2026-12-27. Expect several percent of run-to-run noise. The rows from 256 limbs up are from a separate run and are rounded.

| Binary limbs | `std.BigInt` | GMP `mpz_get_str` |
| ---: | ---: | ---: |
| 1 | 33 | 47 |
| 4 | 104 | 142 |
| 16 | 325 | 775 |
| 32 | 640 | 1,732 |
| 64 | 1,782 | 4,247 |
| 256 | 20,000 | 27,000 |
| 1,024 | 209,000 | 218,000 |
| 4,096 | 2,210,000 | 1,790,000 |
| 16,384 | 17,500,000 | 12,800,000 |
| 65,536 | 142,000,000 | 79,000,000 |

FLINT 3.4.0 's `fmpz_get_str` calls GMP, so it times the same.

### What each step bought

| Change | Effect |
| --- | --- |
| Matrix in place of division, 32 limbs | 4,635 to 790 ns |
| Divide and conquer, 16,384 limbs | 608 to 63 ms |
| Tiled multiply, 16,384 limbs | 41 to 31 ms |
| Vector split in the carry and unrolled sums, 64 limbs | 2,372 to 1,758 ns |
| Vector add and subtract, 16,384 limbs | 31 to 21 ms |
| Toom-3, 65,536 limbs | 178 to 142 ms |
| Dedicated squaring for the powers | 4 to 7% from 1,024 limbs up |
| `to_chars` writing in place, 16 limbs | 453 to 213 ns |

### What did not help

* A branch-free scalar add. The compiler had already removed the branch, and the limit was each limb waiting for the one before.
* Writing the multiply 8 lanes wide, one row at a time. The compiler had already vectorized that loop 4 wide.
* The split of section 4.1 written as scalar code, which cost more divisions per limb.

---

## 8. Limits and what is left

* All timings are from one AVX-512 machine. The code compiles for narrower vectors, but it has not been measured there, and the carry split may not pay off.
* At large sizes the multiply decides the speed. A higher Toom variant, or an FFT, would be the next step.
* The powers of two above `2^4096` are computed again in each conversion, as the language has no global variables to keep them in.
* Digit writing and copying the binary limbs are still scalar.
* Other output bases are not supported.

---

## 9. Related documents

* `simd-binary-to-decimal-complete-specification.md`: the positional-weight matrix, the overflow certificate, and the reciprocal and carry reduction used here.
* `simd-binary-to-decimal-divide-and-conquer-alternative.md`: the recursive destination-radix conversion of its section 6 is what section 5 here follows. Its block-wise parallel carry trees are not used.
