package main

import (
	"math"
	"slices"
	"strconv"
	"strings"
)

var roles = append(slices.Clone(positions), "LWB", "RWB")
var adjacent = map[string]string{
	"GK": "", "CB": "LB RB DMF", "LB": "CB LMF LWB", "RB": "CB RMF RWB",
	"LWB": "LB LMF", "RWB": "RB RMF", "DMF": "CB CMF", "CMF": "DMF AMF LMF RMF",
	"LMF": "LB LWB CMF LWF", "RMF": "RB RWB CMF RWF", "AMF": "CMF SS LWF RWF CF",
	"LWF": "LMF AMF SS CF", "RWF": "RMF AMF SS CF", "SS": "AMF LWF RWF CF", "CF": "SS LWF RWF AMF",
}
var fameThreshold = [15]int{0, 80, 200, 380, 640, 1000, 1480, 2100, 2900, 3900, 5150, 6700, 8600, 10950, 13850}

func levelCap(cap, star, bt, fame int) int {
	stage := 0
	for stage < 4+2*star && fame >= fameThreshold[stage+1] {
		stage++
	}
	return min(99, cap+bt+[15]int{0, 2, 4, 6, 9, 12, 15, 19, 23, 27, 32, 38, 45, 53, 63}[stage])
}
func hotZone(f *Form, role string, trained []string) int {
	if len(trained) > 2 || len(trained) == 2 && trained[0] == trained[1] {
		return -1
	}
	for _, k := range trained {
		if !slices.Contains(strings.Fields(adjacent[f.Pos]), k) {
			return -1
		}
	}
	if (role == "GK") != (f.Pos == "GK") {
		return 0
	}
	if slices.Contains(trained, role) {
		return 3
	}
	if n, ok := f.Familiar[role]; ok {
		return n
	}
	if len(f.Familiar) == 0 && role == f.Pos {
		return 3
	}
	best := 0
	for _, k := range strings.Fields(adjacent[role]) {
		if slices.Contains(trained, k) {
			return 2
		}
		best = max(best, min(2, f.Familiar[k]))
	}
	return best
}
func infer(x, y float64, forward bool) string {
	flank := func(left, mid, right string) string {
		if y < 32 {
			return left
		}
		if y > 68 {
			return right
		}
		return mid
	}
	switch {
	case x <= 8 && math.Abs(y-50) <= 18:
		return ""
	case x < 34:
		return flank("LB", "CB", "RB")
	case x < 46:
		return flank("LWB", "DMF", "RWB")
	case x < 58:
		return flank("LMF", "CMF", "RMF")
	case x < 72:
		return flank("LWF", "AMF", "RWF")
	case forward:
		return flank("LWF", "SS", "RWF")
	default:
		return flank("LWF", "CF", "RWF")
	}
}
func (s *Stage) geometry() string {
	g := &s.Squad[0]
	g.X = 5
	g.Y = 50
	var counts [4]int
	for j := 1; j < 11; j++ {
		x := &s.Squad[j]
		forward := false
		for k := 1; k < 11; k++ {
			if k == j {
				continue
			}
			y := s.Squad[k]
			if math.Hypot(x.X-y.X, x.Y-y.Y) < 6 {
				return "外场球员间距不可小于 6"
			}
			if y.X > x.X && y.X >= 72 && y.Y >= 32 && y.Y <= 68 {
				forward = true
			}
		}
		role := infer(x.X, x.Y, forward)
		if role == "" {
			return "外场球员进入门将保留区"
		}
		for _, shape := range formations {
			if a := shape[j]; a.X == x.X && a.Y == x.Y && a.Role == x.Pos {
				role = x.Pos
				break
			}
		}
		x.Pos = role
		switch role {
		case "CB", "LB", "RB", "LWB", "RWB":
			counts[0]++
		case "DMF", "CMF", "LMF", "RMF":
			counts[1]++
		case "AMF", "SS":
			counts[2]++
		default:
			counts[3]++
		}
	}
	lines := []string{}
	for _, n := range counts {
		if n > 0 {
			lines = append(lines, strconv.Itoa(n))
		}
	}
	s.Formation = strings.Join(lines, "-")
	return ""
}
