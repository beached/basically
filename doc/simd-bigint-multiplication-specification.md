# BigInt multiplication: scalar default, SIMD with deferred carry normalization

**Project:** Basically / std.BigInt\
**Status:** Implemented in `lib/std/bigint.bas`.  Section 10 gives the state of each step, and section 13 where the implementation differs.\
**Date:** 2026-12-28\
**Revision:** v5 (changes from v4 are listed in Appendix B)

## 1. Summary

Schoolbook multiplication is the base case under Karatsuba, Toom-Cook and squaring. This document specifies that base case as three tiers with identical results:

| Tier | Requires | Kernel | Role |
| --- | --- | --- | --- |
| 0 | Nothing beyond a 64×64→128 multiply | Scalar rows on 64-bit limbs | Default everywhere, and the reference |
| 1 | x86-64 with BMI2 and ADX, or AArch64 | Assembly rows, of 12 limbs or more | Used when compiled for such a CPU |
| 2 | AVX-512 IFMA | Radix 2^52, deferred carries | Operands of 12 to 256 limbs, when compiled for such a CPU |

Karatsuba, then Toom-3, recurse above these (section 8).

**AVX-512 is never assumed.** The tier is chosen while compiling (`std.target.has`, `std.target.arch`), not at run time, and each build is complete without the tiers it lacks.  All tiers give identical results.

Tier 2 removes carry propagation from the inner loop:

1. Map each pair of input digits to a product and a destination column.
2. Sum each column independently, without normalizing.
3. Split every column into a remainder and a carry, and add each carry to the next column.
4. Resolve the remaining single-bit carries with a mask operation.
5. Pack the digits back into 64-bit limbs.

This works because carries come from keeping a canonical representation, not from generating partial products. It costs extra partial products, because SIMD digits are narrower than 64 bits. In prototype measurements (sections 9.1 to 9.4) only the IFMA kernel clearly repaid that cost. AVX2 and SSE2 kernels did not beat MULX/ADX.

"Map-reduce-normalize multiplication" is a descriptive name, not a claim of novelty.

## 2. Notation and representation

Magnitudes are little-endian: index zero is least significant.

```text
X = sum_i a[i] * B^i,   0 <= a[i] < B,   0 <= i < n
Y = sum_j b[j] * B^j,   0 <= b[j] < B,   0 <= j < m
```

| Symbol | Meaning |
| --- | --- |
| `w`, `B`, `M` | Bits per internal digit, radix `2^w`, digit mask `B-1` |
| `n, m` | Operand lengths in internal digits |
| `q` | `min(n,m)`, the most products in any column |
| `L` | `n+m`, the most digits in a canonical product |
| `N` | Operand length in 64-bit storage limbs |
| `S[k]` | Raw sum of column `k` |
| `u[k]` | Current, possibly unnormalized, coefficient |
| `W`, `C` | Vector lanes (8 for 512-bit); columns computed per pass (`C` is a multiple of `W`) |

Requirements:

* Public BigInt storage stays canonical 64-bit limbs. Any other radix is internal to one operation.
* Signs are handled outside the magnitude kernels. A zero operand returns canonical zero immediately.
* The raw convolution has `L-1` columns. Allocate `L`, with the last starting at zero.
* **Canonical digits are a precondition for `L` columns being enough.** See section 5.3 for the exception.

Pseudocode uses mathematical integers unless a width is stated.

## 3. Tiers 0 and 1: scalar multiplication

```text
ScalarRows(r, a, b):                      // B = 2^64
    r[0 .. n-1] = 0
    for j in 0 .. m-1:
        carry = 0
        for i in 0 .. n-1:
            t = a[i]*b[j] + r[i+j] + carry     // at most B^2 - 1, so fits 128 bits
            r[i+j] = t mod B
            carry  = t div B
        endfor
        r[n+j] = carry
    endfor
```

The bound is exact: `(B-1)^2 + 2(B-1) = B^2 - 1`.

* **Tier 0** uses `unsigned __int128` where available, or the compiler's equivalent (`_umul128` with carry intrinsics on MSVC x64, `__umulh` on MSVC ARM64). It is also the reference implementation for testing.
* **Tier 1** uses MULX with the two independent carry chains provided by ADCX and ADOX.  It is written as inline assembly in `__BigMulAddRow`, unrolled by four, counting with `LEA` and `JRCXZ` so that neither flag is touched.  Rows shorter than 12 limbs use the Tier 0 loop.
* **AArch64** has one carry flag, so its assembly row takes `MUL`, `UMULH` and two additions for each limb in turn.  It has been run under an emulator, and not timed.
* The kernels write through raw pointers (`Handle`), which the assembly needs.
* Put the longer operand in the inner loop.
* `r` must not overlap `a` or `b`.

Prefer the row form to a column-wise (Comba) loop in portable C++. The Comba prototype was slower at every size measured.

## 4. Column accumulation as map and reduce

```text
Map(i,j)   = (i+j, a[i]*b[j])
S[k]       = sum_(i+j=k) a[i]*b[j]
X*Y        = sum_k S[k]*B^k
```

This is an exact discrete convolution. The `S[k]` are a redundant representation of the product, not canonical digits.

Do not materialize key-value pairs. Compute `C` adjacent columns per pass, broadcasting one operand and sliding a window over the other:

```text
for k = 0, C, 2C, ... while k < L:
    acc[0 .. C-1] = 0
    for i in max(0, k-(m-1)) .. min(n-1, k+C-1):
        acc += Broadcast(a[i]) * b[k-i .. k-i+C-1]
    endfor
    emit acc as columns k .. k+C-1
endfor
```

* **Padding:** the window reads `b` from index `-(C-1)` to `m+C-2`. Provide `C-1` zero digits on each side.
* **Operand choice:** broadcast the shorter operand and slide along the longer one. The useful share of lanes is about `m/(m+C-1)`, where `m` is the length of the operand being slid along. Large tiles therefore waste work on short operands.
* **Independent accumulators:** use enough of them to cover the multiply-add latency. Computing several vectors of columns per broadcast does this without a final reduction.

## 5. Accumulation bounds

All bounds assume a UInt64 accumulator that starts at zero and holds only the stated products. Doubled square terms, fused offsets or nonzero starting values need their own proof. Splitting one sum over several registers does not raise the bound on the final sum.

### 5.1 Radix 2^52 with IFMA (Tier 2)

With `F = 2^52`, VPMADD52LUQ and VPMADD52HUQ split each product as `p = lo + F*hi` and accumulate the halves:

```text
Lo[k] = sum lo(a[i]*b[j])
Hi[k] = sum hi(a[i]*b[j])
S[k]  = Lo[k] + Hi[k-1]
```

| Accumulator | Sufficient maximum `q` |
| --- | ---: |
| `Lo` or `Hi` separately | 4096 |
| Combined `S`, or both halves in one lane | 2048 |

Two layouts are valid:

| | Separate streams | Direct shifted accumulation |
| --- | --- | --- |
| Second-operand windows | One, shared | Two, offset by one digit |
| Recombination | Shift `Hi` up one lane per tile | Element-wise add |
| Extra padding | None | One more zero digit below `b` |
| Prototype status | Tested | Not tested |

Separate streams are what is implemented.  Direct accumulation has not been tried.  Operands have at most 256 limbs, or 316 digits, well inside these limits.

### 5.2 Radix 2^51 with IFMA (optional)

The hardware split stays at 52 bits. Because `2^52 = 2B`, correct for it once per column:

```text
S[k] = Lo[k] + (Hi[k-1] << 1)
```

In general, for a split at `t` bits and radix `2^w` with `t >= w`, shift `Hi` left by `t-w`. Do not add unscaled high halves into a common radix-2^51 accumulator.

| Input digits | Sufficient `q` for combined `S` |
| --- | ---: |
| Canonical 51-bit | 2730 |
| Noncanonical, up to 52 bits | 1365 |

The prototype ran at about the same speed as radix 2^52. Its only benefit is one spare bit for Karatsuba or Toom evaluation sums.

### 5.3 Noncanonical inputs need a guard digit

`L = n+m` digits are enough only when each operand's **value** is below `B^n` or `B^m`. Limiting each coefficient to 52 bits does not guarantee that. If every radix-2^51 coefficient is `2^52-1`, the operand is about `2*B^n` and the product about `4*B^L`, which needs `L+1` digits. The zero-carry assertions in section 6 would then fail.

A kernel that accepts noncanonical input must do one of the following:

* allocate and process `L+1` columns, which is always enough for 52-bit coefficients in radix 2^51; or
* require and check that each operand's value is below `B^n` or `B^m`.

IFMA ignores source bits above bit 51, so coefficients wider than 52 bits must be normalized first.

### 5.4 Radix 2^32 and 2^28 (not selected; retained for reference)

These do not need IFMA, but did not beat Tier 1 without AVX-512 (section 9). Their bounds are kept for future targets.

**Radix 2^28, one accumulator per column:**

| `w` | 24 | 26 | 27 | 28 | 29 | 30 | 31 | 32 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Maximum `q` | 65536 | 4096 | 1024 | 256 | 64 | 16 | 4 | 1 |

At `w=28` the limit is 112 storage limbs, beyond the likely Karatsuba threshold.

**Radix 2^32, split accumulation.** The direct form extracts both halves of every product and takes five instructions per vector. This equivalent form takes four:

```text
T[k] += p            // modulo 2^64; may wrap
H[k] += p >> 32

Lo[k] = T[k] - (H[k] << 32)      // modulo 2^64, once per column
S[k]  = Lo[k] + H[k-1]
```

It is exact: `sum(p) = Lo + 2^32*H`, so the subtraction gives `Lo` modulo `2^64`, and `Lo < 2^64`. Separate sums fit for `q <= 2^32+1`, and the combined sum for `q <= 2^31`.

## 6. Normalization

### 6.1 Parallel split and readdition

```text
r[k] = u[k] & M
c[k] = u[k] >> w
next[0] = r[0]
next[k] = r[k] + c[k-1]       for k > 0
```

Since `u[k] = r[k] + B*c[k]`, each round preserves the value exactly. All columns in a round are independent, but every read must see the previous round's values.

Example, `123 × 456` in radix 10, most significant digit first:

```text
Columns:             0     4    13    28    27    18
Remainders:          0     4     3     8     7     8
Shifted carries:     0     1     2     2     1     0
Next:                0     5     5    10     8     8
Next:                0     5     6     0     8     8      -> 56088
```

**Termination:** `sum(next) = sum(u) - (B-1)*sum(c)`, so the coefficient sum falls whenever a carry is nonzero. Repeating the round until no carries remain is correct, but a long carry run can take `Θ(L)` rounds. Use that loop only as a test oracle.

**Top column:** the product is below `B^L` for canonical inputs and all coefficients are nonnegative, so no carry can leave column `L-1`. Assert this.

### 6.2 Contraction to single-bit carries

If `0 <= u[k] <= U`, the next round is bounded by `(B-1) + floor(U/B)`.

| Representation | Rounds needed | Bound afterwards |
| --- | ---: | --- |
| `S < B^2` (radix 2^32, 2^51, 2^52) | 1 | `2B-2` |
| Radix 2^28 from any UInt64 | 2 | `B-1+256` |

### 6.3 Resolving single-bit carries

**Precondition: every `u[k] <= 2B-2`.** The bound `u[k] < 2B` is not sufficient: `2B-1` plus an incoming carry gives an outgoing carry of two.

```text
G[k] = (u[k] >= B)
P[k] = (u[k] == B-1)
e[k+1]   = G[k] OR (P[k] AND e[k])
digit[k] = ((u[k] & M) + e[k]) & M
```

Compute `G` and `P` from the unmasked `u[k]`. With one bit per lane, bit 0 being the least significant, a whole block resolves at once:

```text
into     = (((G << 1) | incoming) + P) XOR P
outgoing = bit(into, W)
```

The mask arithmetic needs at least `W+1` bits.

Blocks combine associatively, which allows a parallel prefix scan if columns are ever produced by several threads. For lower block 1 and higher block 2:

```text
G_12 = G_2 OR (P_2 AND G_1)
P_12 = P_2 AND P_1
```

### 6.4 Fused tile normalization (Tier 2 default)

Normalize each tile as soon as its columns are complete, from least to most significant:

```text
raw_carry = 0            // carry vector from the previous tile; may be many bits wide
bit_carry = 0            // zero or one

for each tile S:
    c = S >> w
    t = (S & M) + ShiftUpOneLane(c, raw_carry)
    raw_carry = last lane of c

    assert all(t <= 2B-2)
    G = Mask(t >= B)
    P = Mask(t == B-1)
    into = (((G << 1) | bit_carry) + P) XOR P
    digits = (t + LaneBits(into)) & M
    bit_carry = bit(into, W)

    emit digits
endfor

assert raw_carry == 0 and bit_carry == 0
```

`raw_carry` and `bit_carry` are different quantities, and both must cross tile boundaries. For a partial final tile, compute through the zero-padded lanes, or mask to the valid lanes and take both carries from the last valid lane.

**Radix 2^28** needs a second contraction stage with its own boundary state:

```text
c1 = S >> 28
t1 = (S & M) + ShiftUpOneLane(c1, raw_carry_1)       // t1 < B^2
c2 = t1 >> 28                                       // at most 256
t2 = (t1 & M) + ShiftUpOneLane(c2, raw_carry_2)      // at most B-1+256
```

Then continue with `G` and `P` from `t2`.

**No speculative rounds.** v3 allowed extra parallel rounds before the mask step. In the prototype, random 64-limb inputs produced a carry after contraction in 6 of 7.4 million radix-2^28 tiles, 1 of 6.4 million radix-2^32 tiles and 0 of 4 million radix-2^52 tiles. None rippled further. The mask step costs a fixed few instructions and also handles adversarial inputs, so extra rounds have nothing to gain.

### 6.5 Scalar normalization

A kernel without wide vectors can normalize sequentially:

```text
carry = 0
for k in 0 .. L-1:
    t = S[k] + carry
    digit[k] = t & M
    carry = t >> w
endfor
```

At `w=28`, `q=256`, this cannot overflow: `256*(B-1)^2 + 2^36 < 2^64`. Check the same condition for any other radix and `q`.

### 6.6 Signed coefficients

These proofs assume **nonnegative** coefficients. Recursive subtraction or signed Toom interpolation must use canonical magnitude operations, or supply a separate signed proof.

## 7. Tier 2 implementation

### 7.1 Feature detection

`std.target.has( "avx512ifma" )` is a compile-time constant, so there is no detection or dispatch when the program runs.  The two instructions are declared in Basically as the LLVM intrinsics `llvm.x86.avx512.vpmadd52l.uq.512` and `vpmadd52h.uq.512`; the compiler needed no change.  VBMI is not required.

### 7.2 Packing

16 digits are exactly 13 limbs (832 bits), so both conversions work in groups of that size, with `std.simd` shuffles and per-lane shifts on 64-bit lanes.  Digit `k` of a group starts at bit `52k`:

```text
digit = ((x[L] >> s) | (x[L+1] << (64-s))) mod 2^52        L = 52k div 64,  s = 52k mod 64
```

Limb `j` of a group starts at bit `64j`, and takes bits of up to three digits:

```text
limb = (D[d] >> o) | (D[d+1] << (52-o)) | (D[d+2] << (104-o))        d = 64j div 52,  o = 64j mod 52
```

Shifts that could reach 64 are made in two steps.  Source limbs are loaded with `std.simd.load_partial`.  A last group that does not fit the result is stored to the stack and copied, so nothing is written past the product.

The vector conversions are 5 to 6 times as fast as the scalar loops they replaced, and made the kernel about 30% faster from 14 to 64 limbs.

### 7.3 Vector width

Only 512 bits is implemented.

### 7.4 Interface and buffers

Digits and columns are in fixed arrays on the stack, with a smaller set for operands of up to 64 limbs, as clearing the large one costs more.  The kernel does not allocate.  Columns are summed 16 at a time and carried as in section 6.4, one pass for each eight.

## 8. Karatsuba, Toom-Cook and squaring

Recursion is on 64-bit limbs.  An unbalanced product cuts the longer operand into pieces the length of the shorter one.  Operands of equal length are compared, and squared if they are the same number.

### 8.1 Karatsuba

With each operand split at half its length, `X = X1 B^k + X0`:

```text
z0 = X0 Y0
z2 = X1 Y1
z1 = (X0 + X1)(Y0 + Y1) - z0 - z2
XY = z2 B^(2k) + z1 B^k + z0
```

Squaring is the same with three squares.  `z0` and `z2` are written straight into the result.  The two sums and the middle product are allocated at each step.

### 8.2 Toom-3

Each operand is cut into three parts of `ceil(n/3)` limbs (the top one may be shorter) and read as a polynomial in `t = B^part`:

```text
X(t) = x2 t^2 + x1 t + x0
```

The product `C = XY` has coefficients `c0 .. c4`.  It is evaluated at `0, 1, -1, 2, infinity`, with five multiplications of a third of the length, three fewer limbs per step than Karatsuba's nine of nine.  `c0 = v(0)` and `c4 = v(inf)` go straight into the result.  The rest:

```text
odd = (v(1) - v(-1)) / 2                 ' c1 + c3
c2  = (v(1) + v(-1)) / 2 - c0 - c4
w   = (v(2) - c0 - 4 c2 - 16 c4) / 2     ' c1 + 4 c3
c3  = (w - odd) / 3
c1  = odd - c3
```

`v(-1)` can be negative, so its magnitude and sign are kept apart.  Every other value is non-negative.

**Exact division by 3** needs no division.  From the lowest limb, each limb of the quotient is `(limb - borrow)` times the inverse of 3 modulo `B`, 12297829382473034411.  The next borrow is what three times that quotient limb has above the limb.

### 8.3 Squaring

**Tiers 0 and 1** form each product of two different limbs once, then double the whole and add the squares, both in one pass.

**Tier 2** sums only the products with `j > i`, doubles the four column vectors, and adds the squares:

```text
S[c] = 2 * sum_{i<j, i+j=c} (...) + (x[c/2]^2 if c is even)
```

Where some lanes of a group have `j > i` and others do not, a lane mask clears the others.  The doubled sum has the same number of terms as a full column, so the bounds of section 5 hold.  Against using the general kernel for squares, this took about 20 to 40% off from 32 limbs up.

`pow_mod` squares through the same code.

### 8.4 Thresholds

In limbs.  Each is the length from which the method is used:

| Method | IFMA | ADX only | Neither |
| --- | ---: | ---: | ---: |
| IFMA columns, multiply and square | 12 to 256 | | |
| Karatsuba multiply | 257 | 64 | 32 |
| Karatsuba square | 257 | 96 | 64 |
| Toom-3 multiply | 800 | 300 | 200 |
| Toom-3 square | 1100 | 400 | 200 |

"Neither" includes AArch64.  The IFMA column was tuned on one machine, an i7-1185G7.  The other two were tuned on the same machine, compiled for those CPU types, and AArch64 has not been tuned.

## 9. Measurements

### 9.1 Conditions

* **Machine:** virtualized Intel Xeon with AVX-512 IFMA and VBMI, about 2.5 GHz effective, GCC 13.3, `-O3`.
* **Timing:** best of 25–30 samples on random `N×N` inputs, preallocated output, including packing and normalization. Repeat runs differed by up to about 15%, and occasionally more.
* **Correctness:** results matched GMP `mpn_mul` in every case: 39,000 in the AVX-512 build, 21,150 in the AVX2 build and 18,300 in the SSE2 build. Inputs were random, all-ones, sparse and long runs of ones.
* **These ratios do not transfer to other CPUs.** In particular, this Xeon probably has two 512-bit multiply units and client parts such as the i7-1185G7 probably have one. Nothing here was measured on Tiger Lake, AMD or ARM.

### 9.2 Without AVX-512

Nanoseconds, by operand length in 64-bit limbs. SIMD rows show the best variant at each size.

| Kernel | 8 | 16 | 32 | 64 | 128 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Tier 1, MULX/ADX | 31 | 107 | 417 | 1719 | 7500 |
| Tier 0, `__int128` rows | 44 | 168 | 685 | 2454 | 9864 |
| Best AVX2 (2^28 or 2^32) | 132 | 286 | 849 | 2484 | 8772 |
| Best SSE2 (2^28 or 2^32) | 167 | 430 | 1175 | 3712 | 16691 |

AVX2 reached Tier 0 at about 64 limbs and never clearly beat Tier 1. SSE2 lost throughout. These kernels used scalar packing and normalization, which penalizes small sizes most.

### 9.3 With AVX-512

A separate build and run, so the Tier 1 row differs slightly.

| Kernel | 8 | 16 | 32 | 64 | 128 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Tier 1, MULX/ADX | 35 | 118 | 461 | 1886 | 8267 |
| 2^28, 512-bit | 87 | 193 | 488 | 1508 | – |
| 2^32 five-instruction split, 512-bit | 97 | 229 | 651 | 2249 | 8222 |
| 2^32 four-instruction split, 512-bit | 85 | 193 | 539 | 1608 | 6402 |
| **2^52 IFMA, 512-bit** | 57 | 94 | 219 | 548 | 1822 |
| 2^52 IFMA, 256-bit | 85 | 139 | 441 | 1256 | 4231 |

IFMA overtook Tier 1 at roughly 12–16 limbs and was about 3.4 times as fast at 64. Below the crossover, setup and unused lanes dominate.

### 9.4 Why narrower SIMD loses

| Radix | Products relative to 64-bit scalar | Core vector instructions per 8 products |
| --- | ---: | ---: |
| 2^28 | 5.22× | 2 |
| 2^32, four-instruction split | 4.00× | 4 |
| 2^51 IFMA | 1.57× | 2 |
| 2^52 IFMA | 1.51× | 2 |

Four AVX2 lanes barely offset four to five times the products, while MULX/ADX already handles carries cheaply (about 1.2 cycles per limb product here). These counts omit loads, broadcasts, padding, packing and normalization, and are not cycle predictions.

| Useful lanes, 8-column tiles, equal operands | N=4 | N=8 | N=16 | N=32 | N=64 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2^28 | 60% | 74% | 85% | 91% | 95% |
| 2^52 | 52% | 60% | 76% | 85% | 92% |

### 9.5 Complexity

Accumulation is `Θ(n·m)`; packing and normalization are `O(L)` for every input. SIMD changes constants, not the schoolbook exponent.

### 9.6 This implementation

i7-1185G7, clang 22, `-O2`, best of five runs, a new result allocated each time.  The i7-1185G7 changes clock speed, so compare only figures from one table.

| Limbs | Multiply | GMP | Square | GMP |
| ---: | ---: | ---: | ---: | ---: |
| 8 | 74 ns | 46 ns | 64 ns | 35 ns |
| 16 | 131 ns | 148 ns | 118 ns | 92 ns |
| 32 | 264 ns | 453 ns | 219 ns | 308 ns |
| 64 | 720 ns | 1,378 ns | 514 ns | 944 ns |
| 128 | 2.6 µs | 4.3 µs | 1.6 µs | 2.6 µs |
| 256 | 9.1 µs | 12.0 µs | 5.2 µs | 8.0 µs |
| 1,024 | 97 µs | 87 µs | 61 µs | 59 µs |
| 4,096 | 0.87 ms | 0.58 ms | 0.56 ms | 0.44 ms |
| 16,384 | 6.6 ms | 2.9 ms | 4.5 ms | 1.9 ms |

**The GMP column is a generic build.**  It is Ubuntu's `libgmp10` 6.3.0, which contains no `MULX`, `ADCX`, `ADOX` or `VPMADD52`.  A GMP built for this CPU should be faster, so these figures flatter this implementation; how much has not been measured.

Before this work, with Karatsuba over Tier 0, a multiply took about 940 ns at 32 limbs, 10 µs at 128 and 2.9 ms at 4,096.

## 10. Implementation plan

| Step | State |
| --- | --- |
| 1. **Tier 0** and the reference tests in section 11 | Done; the tests are not yet checked against all of section 11 |
| 2. **Tier 1** | Done, chosen while compiling |
| 3. **Karatsuba and dedicated squaring** on 64-bit limbs | Done, and Toom-3 |
| 4. **Tier 2**, radix 2^52 with separate streams and fused normalization | Done, tuned on the i7-1185G7 only |
| 5. **Tier 2 recursion** in the internal radix, if packing is a significant cost | Not done.  With vector packing it is about 2 to 4% of a multiply at 128 to 256 limbs |
| 6. **Investigate only with evidence:** direct shifted accumulation, IFMA squaring, radix 2^51, AVX-IFMA, NEON | IFMA squaring done; the rest not |

### Open decisions

| Question | Answer |
| --- | --- |
| Must MSVC be supported? | Does not arise: the code is Basically, built by its own compiler |
| Is ARM64 a target? | Yes, with its own assembly row.  Not timed or tuned |
| Is constant evaluation required? | Not decided |
| Support AVX-IFMA (256-bit IFMA without AVX-512)? | Not yet |

## 11. Validation

### 11.1 Correctness

Run every test against every tier the machine supports, by forcing the tier. Compare with Tier 0 and an independent exact implementation.

**Whole multiplication**

* Zero, one, single-bit values, all-ones, powers of two, and all sign combinations.
* Every length from 1 to beyond the largest threshold, including unbalanced pairs and all vector tail lengths.
* Lengths just below, at and above each dispatch threshold and each accumulator limit.
* Guard regions around the destination and scratch to detect overreads and overwrites. Include destinations with no spare space.

**Normalization**

* `u` values of 0, `B-2`, `B-1`, `B` and `2B-2`, with both incoming carries.
* `u = 2B-1` with an incoming carry: confirm rejection, or a further contraction round.
* Every generate/propagate/kill combination for 1–8 lanes.
* `[B, B-1, ..., B-1, 0]` across tile boundaries and into partial tiles.
* Tiles whose raw carry and bit carry differ.
* Agreement with the iterative loop from section 6.1.

**Tier 2**

* Column sums at the permitted maximum.
* Packing against a scalar bit-by-bit reference, for every partial group length.
* If noncanonical input is accepted, all coefficients at `2^52-1`, confirming the guard digit from section 5.3.

`verify_spec_v4.py` checks the arithmetic claims in this document using exact integers. It is not in the repository.

**What is tested now:** `tests/programs/std/bigint/bigint_multiply.bas`; random and all-ones operands compared with Python, compiled for Tier 2, Tier 1 and Tier 0; squares compared with general products for 1 to 299 limbs; AddressSanitizer, which does not look inside the assembly. Guard regions and the normalization cases above have not been written as tests.

### 11.2 Benchmarks

* Report end-to-end time, plus packing, accumulation and normalization separately.
* Sweep `N` = 1, 2, 4, 8, 16, 32, 64, 128 and 256, and sample densely near thresholds.
* Cover balanced, unbalanced, squaring, sparse and long-carry inputs, plus mixed sizes to expose dispatch costs.
* Record CPU, compiler, flags, measured frequency and selected tier.
* **Check the GMP build.** The Ubuntu package tested contained no MULX code and was about 35% slower than Tier 1 at 64 limbs. Compare against a build tuned for the CPU.
* Do not compare a preallocated kernel with an API that allocates without saying so.

### 11.3 Side channels

Tier selection, size thresholds and early exits depend on public sizes or on data. This is not a constant-time primitive and must not be used on secret integers without separate review.

## 12. References

* P. G. Comba (1990), *Exponentiation Cryptosystems on the IBM PC*. https://bitsavers.trailing-edge.com/pdf/ibm/IBM_Systems_Journal/294/ibmsj2904E.pdf
* C. S. Wallace (1964), *A Suggestion for a Fast Multiplier*. https://doi.org/10.1109/PGEC.1964.263830
* *Fast Multi-Precision Multiplication for Public-Key Cryptography on Embedded Microprocessors* (CHES 2011). https://www.iacr.org/archive/ches2011/69170459/69170459.pdf
* T. Edamatsu and D. Takahashi (2019), *Accelerating Large Integer Multiplication Using Intel AVX-512IFMA*. https://doi.org/10.1007/978-3-030-38991-8_5
* GNU MP manual, basecase multiplication. https://gmplib.org/manual/Basecase-Multiplication
* VPMULUDQ measurements. https://uops.info/html-instr/VPMULUDQ_ZMM_ZMM_ZMM.html
* Intel instruction reference. https://cdrdv2-public.intel.com/874240/325462-090-sdm-vol-1-2abcd-3abcd-4.pdf
* GCC x86 options. https://gcc.gnu.org/onlinedocs/gcc/x86-Options.html
* Basically's binary-to-decimal conversion notes. https://github.com/beached/basically/blob/develop/doc/simd-binary-to-decimal-implementation.md

## 13. Where the implementation differs

* Tiers are chosen while compiling, not at run time, and cannot be forced in one build.
* The destination is written through raw pointers for the assembly rows.
* IFMA is used up to 256 limbs, the lengths Karatsuba leaves to it.
* Printing does not use any of this: it multiplies in radix 10^8 (see `simd-binary-to-decimal-implementation.md`).
* Toom-3 and Karatsuba allocate their working arrays at each step, with no single scratch buffer.

## Appendix A. Ideas considered and deferred

* **Lookup tables for carry states.** Four columns with an incoming carry fit a 512-entry byte table. The mask formula in section 6.3 already resolves eight lanes in a few instructions.
* **Subdividing digits to 8 or 4 bits.** This adds carry positions and makes propagation runs more likely, while masks and shifts are already cheap.
* **Splitting each column into several digit streams at once.** For radix 2^28, three streams can still leave a carry of two, so another round is needed. The two-stage form in section 6.4 is simpler.
* **Separate normalization sweeps.** These suit columns produced by several threads. Use the block combination in section 6.3 if that is ever needed.

## Appendix B. Changes

### From v4

The document now describes the implementation: compile-time tiers, the AArch64 row, vector packing, IFMA squaring, Toom-3, thresholds, measurements, and the state of the plan and the tests.

### From v3

**Corrections**

* Noncanonical radix-2^51 input can need `L+1` digits; v3 assumed `L` (section 5.3).
* Packing groups are eight digits per `w` bytes for every radix, not `lcm(64,w)` bits (section 7.2).
* v3 suggested radix 2^32 might win on small leaves. It lost to scalar there (section 9).

**Changed decisions**

* Scalar 64-bit multiplication is the default, and AVX-512 is optional.
* Radix 2^28 is no longer the primary portable kernel.
* Karatsuba and squaring come before SIMD work.
* Speculative normalization rounds are removed.
* Fused normalization is the Tier 2 default.

**Added**

* Four-instruction radix-2^32 split, and a complete two-stage fused pipeline for radix 2^28.
* Operand-choice rule, padding sizes and lane-use figures.
* Feature-detection table, prototype measurements and open decisions.

**Removed or condensed**

* The hypothetical Tiger Lake timing table, replaced by measurements.
* Repeated radix ratio comparisons, the uniform-residue probability model and the detailed lookup-table design.
* v3's summary of earlier Python checks, replaced by `verify_spec_v4.py`.
