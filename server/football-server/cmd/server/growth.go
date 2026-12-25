package main

import "math"

func gain(p float64, bp int) float64 {
	return (min(p, 4) + .60*min(max(0, p-4), 4) + .24*min(max(0, p-8), 8) + .05*max(0, p-16)) * float64(bp) / 10000
}
func (f *Form) deepAt(out []float64, g *[31]float64, bt int) {
	for j, l := range links {
		x := f.D[j]
		if j < 128 || j > 147 {
			x = clip(x + (g[l[0]]+.35*g[l[1]])*float64(f.Mul)/10000 + .8*float64(bt))
		}
		out[j] = float64(float32(x))
	}
}

// Candidate order and strict thresholds are part of the replay contract.
func (f *Form) optimize(role string, bt, budget int, alloc []float64) {
	keys := []int{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 26, 27, 28}
	if role == "GK" {
		keys = []int{5, 6, 14, 15, 16, 17, 22, 23, 24, 25, 26, 27, 29}
	}
	var g [31]float64
	var scratch [232]float64
	var initial [30]float64
	copy(initial[:], alloc)
	for i, p := range alloc {
		g[i] = gain(p, f.Growth[i])
	}
	can := func(k int) bool {
		return f.Growth[k] > 0 && math.Round(f.V[k]+g[k]*float64(f.Mul)/10000+.6*float64(bt)) < 99
	}
	change := func(k int, d float64) { alloc[k] += d; g[k] = gain(alloc[k], f.Growth[k]) }
	score := func() float64 { f.deepAt(scratch[:], &g, bt); return roleScore(role, scratch[:]) }
	for range budget {
		base := score()
		best := -1
		bestGain := 1e-6
		for _, k := range keys {
			if !can(k) {
				continue
			}
			change(k, 1)
			delta := score() - base
			change(k, -1)
			if delta > bestGain {
				bestGain = delta
				best = k
			}
		}
		if best < 0 {
			break
		}
		change(best, 1)
	}
	for range 500 {
		cur := score()
		improved := false
		for _, from := range keys {
			if alloc[from] <= initial[from] {
				continue
			}
			for _, to := range keys {
				if from == to || !can(to) {
					continue
				}
				change(from, -1)
				change(to, 1)
				if score() > cur+1e-5 {
					improved = true
					break
				}
				change(from, 1)
				change(to, -1)
			}
			if improved {
				break
			}
		}
		if !improved {
			break
		}
	}
}
func (f Form) simulate(level, bt int) H { return f.grow(level, bt, f.Pos, 0) }
func (f Form) grow(level, bt int, role string, fame int) H {
	alloc := make([]float64, 30)
	remaining := (level - 1) * f.Points
	if f.Plan == "手动" && level > 1 {
		copy(alloc, f.Manual)
	}
	if f.Plan == "按位置推荐" {
		f.optimize(role, bt, remaining/2, alloc)
	}
	var g [31]float64
	var capped []string
	vs := make([]int, 30)
	for j, p := range alloc {
		remaining -= int(p) * 2
		g[j] = gain(p, f.Growth[j])
		x := math.Round(f.V[j] + g[j]*float64(f.Mul)/10000 + .6*float64(bt))
		vs[j] = int(clip(x))
		if x > 99 {
			capped = append(capped, visible[j])
		}
	}
	d := make([]float64, 232)
	f.deepAt(d, &g, bt)
	ovr := calibrated(roleScore(f.Pos, d), f.Offset)
	value, wage := f.valuation(ovr, level, fame)
	return H{"等级": level, "突破": bt, "总评": ovr, "加点": alloc, "剩余半点": remaining, "展示": vs, "封顶": capped, "D": d, "身价": value, "月薪": wage}
}
