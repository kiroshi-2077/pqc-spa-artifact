"""Exhaustive checks of a finite-field verification model, no crypto or network code.
Run with Python 3.10+ using only its standard library.
"""

from fractions import Fraction
from itertools import combinations, product
from math import comb


def dot(row, vector, q):
    return sum(a * b for a, b in zip(row, vector, strict=True)) % q


def apply(matrix, vector, q):
    return tuple(dot(row, vector, q) for row in matrix)


def exhaustive_projection():
    q, m, d, t = 3, 3, 2, 2
    matrix = ((1, 0), (0, 1), (1, 2))
    columns = tuple(zip(*matrix, strict=True))
    vectors = list(product(range(q), repeat=d))
    targets = list(product(range(q), repeat=m))
    packets = list(product(vectors, targets))
    truth = {(x, y) for x, y in packets if apply(matrix, x, q) == y}
    survives = dict.fromkeys(packets, 0)
    # Same x but different y. The first three residuals are independent.
    zero = (0, 0)
    independent = [(zero, y) for y in ((1, 0, 0), (0, 1, 0), (0, 0, 1))]
    # Different packets with the same nonzero residual.
    correlated = [(v, ((v[0] + 1) % q, v[1], (v[0] + 2 * v[1]) % q))
                  for v in vectors[:3]]
    valid = (zero, (0, 0, 0))
    unique_hit = independent[:1] + [valid] + correlated
    mixed = unique_hit + [valid]
    trials = 0
    fallback = [0, 0]
    for projection in product(targets, repeat=t):
        # Offline projection of the fixed matrix.
        small = tuple(tuple(dot(row, col, q) for col in columns) for row in projection)
        left = {x: apply(small, x, q) for x in vectors}
        right = {y: apply(projection, y, q) for y in targets}
        candidates = {(x, y) for x, y in packets if left[x] == right[y]}
        assert truth <= candidates
        for packet in candidates:
            survives[packet] += 1
        for j, batch in enumerate((independent, correlated)):
            assert not truth.intersection(batch)
            fallback[j] += any(packet in candidates for packet in batch)
        for batch in (independent, correlated, unique_hit, mixed):
            positions = [i for i, p in enumerate(batch, 1) if p in candidates]
            verified = [i for i in positions if batch[i - 1] in truth]
            assert verified == [i for i, p in enumerate(batch, 1) if p in truth]
            # Integer moments after taking the per-packet indicator.
            def moments(indices):
                return tuple(sum(i**h for i in indices) for h in range(3))
            s0, s1, s2 = moments(positions)
            block1 = moments([i for i in positions if i <= 2])
            block2 = moments([i for i in positions if i > 2])
            assert (s0, s1, s2) == tuple(a + b for a, b in zip(block1, block2))
            assert (s0 * s2 == s1 * s1) == (len(positions) <= 1)
            if s0 == 1:
                assert s1 == positions[0]
        trials += 1
    assert trials == q**(m*t)
    assert all(c == (trials if p in truth else trials // q**t)
               for p, c in survives.items())
    assert fallback == [trials - (q**t - 1)**3, trials // q**t]
    print(f'{trials} projections x {len(packets)} packets = {trials*len(packets)} checks')
    print(f'{len(truth)} valid packets, zero misses, zero wrong final results')
    print(f'Each invalid packet passes {trials // q**t}/{trials} projections')
    print(f'All-invalid batches, fallback for independent / identical residuals: '
          f'{fallback[0]}/{trials} and {fallback[1]}/{trials}')


def check_invertible_prefixes():
    # In dimension three over F_2, an invertible matrix induces a permutation
    # of the eight vectors. Check all 512 matrices, including singular ones.
    q, m = 2, 3
    vectors = list(product(range(q), repeat=m))
    counts = {v: [0] * (m + 1) for v in vectors[1:]}
    trials = 0
    for matrix in product(vectors, repeat=m):
        transformed = {v: apply(matrix, v, q) for v in vectors}
        if len(set(transformed.values())) != q**m:
            continue
        trials += 1
        assert transformed[vectors[0]] == vectors[0]
        for v, prefix_counts in counts.items():
            for j in range(m + 1):
                prefix_counts[j] += not any(transformed[v][:j])
    assert trials == 168
    for prefix_counts in counts.values():
        for j, count in enumerate(prefix_counts):
            assert Fraction(count, trials) == Fraction(q**(m-j) - 1, q**m - 1)
    print(f'{trials} invertible matrices, all nonzero residuals and prefixes checked')


def check_balanced_buckets():
    # Exhaust every partition obtained by varying the labels of balanced buckets.
    # Fix a row and a batch. Only the other labels in the row's bucket matter.
    checks = 0
    for size in range(2, 14):
        for rank in range(1, size + 1):
            if size % rank:
                continue
            neighbors = size // rank - 1
            layouts = list(combinations(range(1, size), neighbors))
            for n in range(1, size):
                hits = [sum(j <= n for j in labels) for labels in layouts]
                assert max(hits) == min(n, neighbors)
                assert Fraction(sum(hits), len(hits)) == Fraction(n * neighbors, size - 1)
                fail = Fraction(sum(h > 0 for h in hits), len(hits))
                assert fail == 1 - Fraction(comb(size - 1 - neighbors, n), comb(size - 1, n))
                assert fail >= Fraction(n*(size-rank), rank*(size-1) + n*(size-rank))
                checks += 1
    print(f'{checks} balanced-bucket cases checked')


def example():
    n, q, m, d, t = 2**20, 257, 256, 1024, 8
    print(f'Example union bound: {n/q**t:.6g}, less than 2^-44: {n*2**44 < q**t}')
    print(f'Per packet: {t*(d+m)} field multiplications for all rows vs {d*m} full')
    print(f'Expected rows per invalid packet at most {q/(q-1):.7f}')


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run without -O to enable checks')
    exhaustive_projection()
    check_invertible_prefixes()
    check_balanced_buckets()
    example()
