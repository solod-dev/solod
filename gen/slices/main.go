// Command slices generates test vectors for so/slices by running Go's
// slices sorting functions. The inputs follow the Bentley-McIlroy patterns
// in Go's sort_test.go (Copyright 2009 The Go Authors, BSD license).
//
// The sort vectors are hashes: the C test rebuilds each input with the same
// generator and compares the hashes of its results. The float vectors hold
// whole slices, because the order of NaNs and zeros of different signs
// depends on the algorithm.
//
// Usage: go run ./slices <outdir>
package main

import (
	"cmp"
	"fmt"
	"math"
	"os"
	"path/filepath"
	"slices"
	"strings"
)

// rng is a 64-bit LCG. The C test uses the same one.
type rng struct{ s uint64 }

func (r *rng) next() uint64 {
	r.s = r.s*6364136223846793005 + 1442695040888963407
	return r.s >> 33
}

func (r *rng) intn(n int) int { return int(r.next() % uint64(n)) }

// hash is FNV-1a over the values as 32-bit words.
func hash(vs []int) uint64 {
	h := uint64(14695981039346656037)
	for _, v := range vs {
		h ^= uint64(uint32(v))
		h *= 1099511628211
	}
	return h
}

const (
	sawtooth = iota
	random
	stagger
	plateau
	shuffle
	ndist
)

const (
	copyMode = iota
	reverse
	reverseFirstHalf
	reverseSecondHalf
	sorted
	dither
	nmode
)

// pattern returns the Bentley-McIlroy input for dist with n and m.
func pattern(n, m, dist int) []int {
	r := rng{uint64(n)<<32 | uint64(m)<<8 | uint64(dist)}
	data := make([]int, n)
	j, k := 0, 1
	for i := range data {
		switch dist {
		case sawtooth:
			data[i] = i % m
		case random:
			data[i] = r.intn(m)
		case stagger:
			data[i] = (i*m + i) % n
		case plateau:
			data[i] = min(i, m)
		case shuffle:
			if r.intn(m) != 0 {
				j += 2
				data[i] = j
			} else {
				k += 2
				data[i] = k
			}
		}
	}
	return data
}

// modify returns data changed by mode.
func modify(data []int, mode int) []int {
	n := len(data)
	out := make([]int, n)
	switch mode {
	case copyMode:
		copy(out, data)
	case reverse:
		for i := range n {
			out[i] = data[n-i-1]
		}
	case reverseFirstHalf:
		for i := 0; i < n/2; i++ {
			out[i] = data[n/2-i-1]
		}
		copy(out[n/2:], data[n/2:])
	case reverseSecondHalf:
		copy(out[:n/2], data[:n/2])
		for i := n / 2; i < n; i++ {
			out[i] = data[n-(i-n/2)-1]
		}
	case sorted:
		copy(out, data)
		slices.Sort(out)
	case dither:
		for i := range n {
			out[i] = data[i] + i%5
		}
	}
	return out
}

type pair struct{ key, id int }

func cmpKey(a, b pair) int { return cmp.Compare(a.key, b.key) }

func ids(ps []pair) []int {
	out := make([]int, len(ps))
	for i, p := range ps {
		out[i] = p.id
	}
	return out
}

// sortRows returns {n, m, dist, mode, input, sort, sort_func, sort_stable_func}
// rows, with the hashes of the input keys, the keys sorted by slices.Sort,
// and the ids of (key, id) pairs sorted by key with SortFunc and
// SortStableFunc.
func sortRows() []string {
	sizes := []int{1, 2, 5, 12, 13, 20, 21, 49, 50, 51, 100, 128, 129, 1025}
	var rows []string
	for _, n := range sizes {
		for m := 1; m < 2*n; m *= 2 {
			for dist := range ndist {
				data := pattern(n, m, dist)
				for mode := range nmode {
					keys := modify(data, mode)
					sortedKeys := slices.Clone(keys)
					slices.Sort(sortedKeys)
					ps := make([]pair, n)
					for i, k := range keys {
						ps[i] = pair{k, i}
					}
					unstable := slices.Clone(ps)
					slices.SortFunc(unstable, cmpKey)
					stable := slices.Clone(ps)
					slices.SortStableFunc(stable, cmpKey)
					rows = append(rows, fmt.Sprintf("{%d, %d, %d, %d, %#x, %#x, %#x, %#x},",
						n, m, dist, mode, hash(keys), hash(sortedKeys), hash(ids(unstable)), hash(ids(stable))))
				}
			}
		}
	}
	return rows
}

func fbits(fs []float64) string {
	parts := make([]string, len(fs))
	for i, f := range fs {
		parts[i] = fmt.Sprintf("%#x", math.Float64bits(f))
	}
	return strings.Join(parts, ", ")
}

// floatRows returns {n, input, sorted, min, max} rows of float64 bits for
// slices drawn from a pool of special values.
func floatRows() []string {
	pool := []float64{
		math.NaN(), math.Inf(-1), math.Inf(1), math.Copysign(0, -1), 0,
		-1, 1, -0.5, 0.5, 2, math.SmallestNonzeroFloat64,
	}
	r := rng{42}
	var rows []string
	for _, n := range []int{1, 2, 3, 5, 8, 13, 20, 30, 51, 60, 100, 200} {
		for range 3 {
			in := make([]float64, n)
			for i := range in {
				in[i] = pool[r.intn(len(pool))]
			}
			out := slices.Clone(in)
			slices.Sort(out)
			rows = append(rows, fmt.Sprintf("{%d, (const uint64_t[]){%s}, (const uint64_t[]){%s}, %#x, %#x},",
				n, fbits(in), fbits(out), math.Float64bits(slices.Min(in)), math.Float64bits(slices.Max(in))))
		}
	}
	// Zeros only: the order of -0.0 and 0.0 is up to the algorithm.
	for _, n := range []int{2, 7, 13, 40, 100} {
		in := make([]float64, n)
		for i := range in {
			in[i] = math.Copysign(0, float64(r.intn(2)*2-1))
		}
		out := slices.Clone(in)
		slices.Sort(out)
		rows = append(rows, fmt.Sprintf("{%d, (const uint64_t[]){%s}, (const uint64_t[]){%s}, %#x, %#x},",
			n, fbits(in), fbits(out), math.Float64bits(slices.Min(in)), math.Float64bits(slices.Max(in))))
	}
	return rows
}

// heapInput makes pdqsort fall back to heapsort: it runs out of bad pivot
// choices while more than 12 elements are left. Found by hill climbing over
// permutations; the McIlroy adversary from Go's tests does not get pdqsort
// that far.
var heapInput = []int{
	2, 6, 10, 9, 13, 0, 14, 15, 13, 1, 10, 8, 7, 9, 11, 15, 7, 4, 10, 9, 2, 10,
	3, 15, 6, 13, 3, 4, 3, 2, 12, 0, 12, 7, 1, 5, 14, 4, 11, 3, 0, 8, 14, 5, 5, 8,
	9, 12, 15, 5, 11, 6, 6, 11, 8, 0, 1, 7, 2, 1, 4, 12, 13, 14,
}

// heapRows returns heapInput and the ids of (key, id) pairs made from it
// and sorted by key with SortFunc, as {keys, ids}. The keys repeat, so the
// ids show the exact order.
func heapRows() []string {
	ps := make([]pair, len(heapInput))
	for i, k := range heapInput {
		ps[i] = pair{k, i}
	}
	slices.SortFunc(ps, cmpKey)
	join := func(vs []int) string {
		parts := make([]string, len(vs))
		for i, v := range vs {
			parts[i] = fmt.Sprint(v)
		}
		return strings.Join(parts, ", ")
	}
	return []string{fmt.Sprintf("{%s},\n{%s},", join(heapInput), join(ids(ps)))}
}

func write(dir, name string, rows []string) {
	head := "// Code generated by gen/slices from Go's slices. DO NOT EDIT.\n"
	data := head + strings.Join(rows, "\n") + "\n"
	if err := os.WriteFile(filepath.Join(dir, name), []byte(data), 0o644); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}

func main() {
	dir := os.Args[1]
	if err := os.MkdirAll(dir, 0o755); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	write(dir, "sort.inc", sortRows())
	write(dir, "float.inc", floatRows())
	write(dir, "heap.inc", heapRows())
}
