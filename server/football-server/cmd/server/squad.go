package main

import (
	"fmt"
	"math"
	"slices"
)

type Reward struct {
	Item   string
	Amount int
}

func pack(rs []Reward) bool {
	for _, r := range rs {
		if !slices.Contains([]string{"欧元", "小经验书", "中经验书", "大经验书", "技能特训券"}, r.Item) || r.Amount < 1 || r.Amount > 100000000 {
			return false
		}
	}
	return true
}

type AuraLink struct {
	From, To int
	Gain     float64
}
type TeamAnalysis struct {
	Attack, Midfield, Defense, Keeper, Chemistry float64
	Links                                        []AuraLink
}
type Slot struct {
	Fame            int
	Trained         []string
	Fit             int
	Chemistry, Aura float64

	ID, Pos, Instruction, Plan                       string
	Rev, Level, BT, Stars, Energy, Arrow, Score, OVR int
	X, Y                                             float64
	Manual                                           []float64
	OverrideV, OverrideD                             map[string]float64
	D, V                                             []float64
	Skills, Traits                                   []string
}

func (s *Stage) lineup() string {
	if len(s.Squad) < 18 || len(s.Squad) > 20 {
		return "需 11 名首发和 7–9 名替补"
	}
	if len(s.Tactics) != 4 || s.Captain < 0 || s.Captain > 10 || s.Kicker < 0 || s.Kicker > 10 {
		return "请设置战术、队长和主罚人"
	}
	for _, v := range s.Tactics {
		if v < 0 || v > 100 {
			return "战术滑块越界"
		}
	}
	seen := map[string]bool{}
	bench := false
	var fit [11]float64
	var zone [11]int
	var chem, count [3]float64
	s.Squad = slices.Clone(s.Squad)
	if msg := s.geometry(); msg != "" {
		return msg
	}
	for j := range s.Squad {
		x := &s.Squad[j]
		v := card(Target{ID: x.ID, Rev: x.Rev})
		pos := slices.Index(roles, x.Pos)
		if v == nil || seen[v.Person] || pos < 0 || len(v.D) != 232 || len(v.Growth) != 30 {
			return fmt.Sprintf("槽位 %d 模板失效、位置错误或人物重复", j+1)
		}
		seen[v.Person] = true
		if j == 0 && (v.Pos != "GK" || x.Pos != "GK") || j > 0 && j < 11 && x.Pos == "GK" {
			return "首发第一个槽位须为唯一门将"
		}
		if j >= 11 && v.Pos == "GK" && x.Pos == "GK" {
			bench = true
		}
		if x.Fame < 0 || x.Stars < 1 || x.Stars > 5 || x.Level < 1 || x.Level > levelCap(v.Cap, x.Stars, x.BT, x.Fame) || x.BT < 0 || x.BT > 5 || x.Energy < 0 || x.Energy > 100 || x.Arrow < 1 || x.Arrow > 5 || x.X < 0 || x.X > 100 || x.Y < 0 || x.Y > 100 {
			return "星级、等级、突破、体能、箭头或坐标越界"
		}
		base := *v
		base.Plan = x.Plan
		base.Manual = x.Manual
		if x.Plan == "手动" {
			sum := 0.
			if len(x.Manual) != 30 {
				return "加点方案缺失"
			}
			for n, p := range x.Manual {
				if p < 0 || p != math.Trunc(p) || p > 0 && v.Growth[n] == 0 {
					return "非法加点"
				}
				sum += p
			}
			if sum*2 > float64((x.Level-1)*v.Points) {
				return "超出可用点数"
			}
		}
		if x.Skills != nil || x.Traits != nil {
			if x.Skills != nil {
				base.Innate = x.Skills
			}
			if x.Traits != nil {
				base.AI = x.Traits
			}
			base.Learn = nil
			base.Plan = "未分配"
			if _, msg := base.player(state.Items[x.ID]); msg != "" {
				return msg
			}
			base.Plan = x.Plan
		}
		base.Offset = v.Offset
		base.Stars = x.Stars
		sim := base.grow(x.Level, x.BT, x.Pos, x.Fame)
		x.D = sim["D"].([]float64)
		vs := sim["展示"].([]int)
		x.V = make([]float64, 30)
		for n, v := range vs {
			x.V[n] = float64(v)
		}
		if !applyOverrides(x.V, x.OverrideV) {
			return "展示覆盖无效"
		}
		var delta [31]float64
		for n, v := range x.V {
			delta[n] = v - float64(vs[n])
		}
		for n, l := range links {
			x.D[n] = clip(x.D[n] + delta[l[0]] + .35*delta[l[1]])
		}
		if !applyOverrides(x.D, x.OverrideD) {
			return "底层覆盖无效"
		}
		for n, d := range x.D {
			x.D[n] = float64(float32(d))
		}
		x.OVR = calibrated(roleScore(v.Pos, x.D), v.Offset)
		x.Score = 0
		x.Aura = 0
		x.Chemistry = 0
		x.Fit = hotZone(v, x.Pos, x.Trained)
		if x.Fit < 0 {
			return "热区特训须为至多两个不同的相邻位置"
		}
		if j >= 11 {
			continue
		}
		if pos >= 4 {
			zone[j] = 1
		}
		if pos >= 9 {
			zone[j] = 2
		}
		fit[j] = []float64{.7, .82, .92, 1}[x.Fit]
		if j == 0 {
			continue
		}
		z := zone[j]
		c := (fit[j] - .85) / .15
		m := []float64{0, .85, .92, 1, 1.1, 1.2}[x.Stars]
		if c >= 0 {
			c *= m
		} else {
			c /= m
		}
		chem[z] += c
		count[z]++
	}
	if !bench {
		return "替补必须包含门将"
	}
	team, n := 0., 0.
	for j, c := range count {
		if c > 0 {
			chem[j] /= c
			team += chem[j]
			n++
		}
	}
	team /= max(1, n)
	s.Analysis = &TeamAnalysis{Chemistry: team}
	var line [3]float64
	sum := 0
	for j := range 11 {
		x := &s.Squad[j]
		aura := 0.
		for k, y := range s.Squad[:11] {
			if k == j {
				continue
			}
			if y.Stars == 2 && math.Hypot(x.X-y.X, x.Y-y.Y) <= 26 {
				aura += .003
			}
			if zone[k] == zone[j] {
				delta := []float64{0, 0, 0, .008, .018, .032}[y.Stars]
				aura += delta
				if delta >= .008 {
					s.Analysis.Links = append(s.Analysis.Links, AuraLink{k, j, delta})
				}
			}
		}
		z := zone[j]
		local := chem[z]
		if count[z] == 0 {
			local = team
		}
		x.Chemistry = max(-1.2, min(1.35, .65*local+.35*team))
		x.Aura = min(.08, aura)
		x.Score = int(clip(math.Round(clip(roleScore(x.Pos, x.D)*fit[j]*(1+x.Aura)) + 4.5*x.Chemistry)))
		if j == 0 {
			s.Analysis.Keeper = float64(x.Score)
		} else {
			line[z] += float64(x.Score)
		}
		sum += x.Score
	}
	s.Analysis.Attack = line[0] / max(1, count[0])
	s.Analysis.Midfield = line[1] / max(1, count[1])
	s.Analysis.Defense = line[2] / max(1, count[2])
	s.Power = max(400, min(2500, int(math.Round(1000*float64(sum)/660))))
	return ""
}
