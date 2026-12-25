package main

import (
	"fmt"
	"math"
	"slices"
	"strconv"
	"strings"
)

type Player struct {
	Plan                                                                                    string
	Manual                                                                                  []float64
	Person, English, Nation, Club, Season, Intro, Foot, Seed, Ink                           string
	History, Academy                                                                        bool
	Height, Weight, Age, Weak, Usage, Health, Stability, Cap, Points, Mul, Stars, SourceOVR int
	Familiar                                                                                map[string]int
	Raw                                                                                     map[string]float64
	Innate, Learn, AI                                                                       []string
	Growth                                                                                  []int
	OverrideV, OverrideD                                                                    map[string]float64
	Offset                                                                                  float64
	OVR, ValueEUR, Salary                                                                   int
	Zone                                                                                    string
	ArtMode                                                                                 string      `json:",omitempty"`
	LayoutKey                                                                               string      `json:",omitempty"`
	OvrSafe                                                                                 *OvrSafe    `json:",omitempty"`
	SeriesMeta                                                                              *SeriesMeta `json:",omitempty"`
}

var positions = strings.Fields("CF SS LWF RWF AMF CMF LMF RMF DMF LB RB CB GK")

func dictionary() H {
	return H{"positions": positions, "roles": roles, "adjacent": adjacent, "fields": fields, "skills": skills, "traits": traits, "effects": effects, "V": visible, "D": deep}
}
func clip(x float64) float64 { return max(1, min(99, x)) }
func applyOverrides(xs []float64, over map[string]float64) bool {
	for k, x := range over {
		n, e := strconv.Atoi(k)
		if e != nil || n < 0 || n >= len(xs) || strconv.Itoa(n) != k || x != clip(x) {
			return false
		}
		xs[n] = x
	}
	return true
}
func (f *Form) player(i *Item) (string, string) {
	if f.Person == "" || f.Nation == "" || f.Season == "" || f.Code == "" || f.English == "" || f.Height < 155 || f.Height > 215 || f.Weight < 50 || f.Weight > 115 || f.Age < 15 || f.Age > 45 || f.Foot != "L" && f.Foot != "R" {
		return "", "请检查身份、身高、体重、年龄和惯用脚"
	}
	if f.ArtMode == "" {
		f.ArtMode = "FULL_ART"
	}
	if !slices.Contains(validArtMode, f.ArtMode) {
		return "", "art_mode 须为 FULL_ART 或 COMPOSITE"
	}
	if f.OvrSafe != nil && !f.OvrSafe.valid() {
		return "", "ovr_safe 坐标越界"
	}
	if msg := validateSeriesMeta(f.SeriesMeta); msg != "" {
		return "", msg
	}
	if f.Series == "普通" {
		if f.History || f.Academy || f.Stars < 1 || f.Stars > 5 || f.SourceOVR < 1 || f.SourceOVR > 99 {
			return "", "普通母本须为现役，填写来源总评与星级"
		}
	} else {
		f.Stars = 5
		if f.Asset == "" || f.History && (f.Academy || !slices.Contains([]string{"Time", "History", "Glory", "King"}, f.Series)) || !f.History && f.Series != "Moment" && f.Series != "Critical" {
			return "", "目标卡须有卡面，系列须符合现役或历史身份，历史卡禁止青训"
		}
	}
	if len(i.Versions) > 0 {
		v := i.Versions[0]
		if v.Person != f.Person || v.Series != f.Series || v.Code != f.Code || v.History != f.History {
			return "", "请复制新卡，发行身份不可修改"
		}
	}
	for _, x := range state.Items {
		if x.Kind == "players" && x.ID != i.ID && len(x.Versions) > 0 {
			v := x.Versions[0]
			if v.Person == f.Person && (v.History != f.History || v.Series == f.Series && v.Code == f.Code) {
				return "", "人物身份冲突或重复发行"
			}
		}
	}
	pos := slices.Index(positions, f.Pos)
	if pos < 0 || len(f.Familiar) != 13 || f.Familiar[f.Pos] != 3 {
		return "", "主位置适应度须为 3"
	}
	for _, k := range positions {
		if x, ok := f.Familiar[k]; !ok || x < 0 || x > 3 {
			return "", "位置适应度缺失或越界"
		}
	}
	for _, v := range []int{f.Weak, f.Usage, f.Health, f.Stability} {
		if v < 1 || v > 5 {
			return "", "逆足、抗伤、稳定范围为 1–5"
		}
	}
	if f.Cap < 1 || f.Cap > 99 || f.Points < 0 || f.Points > 12 || f.Mul < 0 || f.Mul > 20000 || len(f.Growth) != 30 {
		return "", "成长配置不完整或越界"
	}
	for _, v := range f.Growth {
		if v < 0 || v > 20000 {
			return "", "成长系数须为 0–20000"
		}
	}
	for k := range fields {
		if v := f.Raw[k]; v != clip(v) {
			return "", k + " 须为 1–99"
		}
	}
	flags := map[string]float64{}
	for n, group := range [][]string{f.Innate, f.AI, f.Learn} {
		for _, k := range group {
			if _, ok := flags[k]; ok || n == 1 && !slices.Contains(traits, k) || n != 1 && !slices.Contains(skills, k) || strings.HasPrefix(k, "守门员") && f.Pos != "GK" {
				return "", "重复或不适用的技能 " + k
			}
			flags[k] = 1
			if n == 2 {
				flags[k] = 0
			}
		}
	}
	if f.Plan != "" && f.Plan != "未分配" && f.Plan != "按位置推荐" && f.Plan != "手动" {
		return "", "加点方案无效"
	}
	if f.Plan == "手动" {
		if len(f.Manual) != 30 {
			return "", "请填写 30 项分配"
		}
		total := 0.
		for j, v := range f.Manual {
			if v < 0 || math.Trunc(v) != v || v > 0 && f.Growth[j] == 0 {
				return "", "分配须为非负整数且成长项可用"
			}
			total += v
		}
		if total*2 > float64((f.Cap-1)*f.Points) {
			return "", "手动加点超出基础等级上限预算"
		}
	}
	f.D, f.V = derive(f.Raw, func(s string) float64 { return flags[s] }, max(20, clip(50+float64(f.Height-180)*2)), max(20, clip(50+float64(f.Weight-76)*1.8)), float64(50+12*(f.Weak-1)))
	// Only one +8 per tendency, even when multiple traits match it.
	matched := map[int]bool{}
	for n, j := range []int{0, 4, 1, 6, 0, 3, 10} {
		if flags[traits[n]] > 0 && !matched[j] {
			f.D[128+j] += 8
			matched[j] = true
		}
	}
	var delta [31]float64
	for j, x := range f.V {
		f.V[j] = math.Floor(clip(x) + 1e-9)
		delta[j] = -f.V[j]
	}
	if !applyOverrides(f.V, f.OverrideV) {
		return "", "展示覆盖越界"
	}
	for j, x := range f.V {
		delta[j] += x
	}
	for j, l := range links {
		f.D[j] = clip(clip(f.D[j]) + delta[l[0]] + .35*delta[l[1]])
	}
	if !applyOverrides(f.D, f.OverrideD) {
		return "", "底层覆盖越界"
	}
	for j, x := range f.D {
		f.D[j] = float64(float32(x))
	}
	f.OVR = rating(f.Pos, f.D)
	f.Offset = 0
	if f.ArtMode == "" {
		f.ArtMode = "FULL_ART"
	}
	if !slices.Contains(validArtMode, f.ArtMode) {
		return "", "art_mode 须为 FULL_ART 或 COMPOSITE"
	}
	if f.OvrSafe != nil && !f.OvrSafe.valid() {
		return "", "ovr_safe 坐标越界"
	}
	if msg := validateSeriesMeta(f.SeriesMeta); msg != "" {
		return "", msg
	}
	if f.Series == "普通" {
		f.Offset = float64(f.SourceOVR) - roleScore(f.Pos, f.D)
		f.OVR = f.SourceOVR
	}
	f.Zone = "ATT"
	if pos >= 4 {
		f.Zone = "MID"
	}
	if pos >= 9 {
		f.Zone = "DEF"
	}
	if pos == 12 {
		f.Zone = "GK"
	}
	f.ValueEUR, f.Salary = f.valuation(f.OVR, 1, 0)
	return fmt.Sprintf("基础总评 %d · %s · 身价 €%d · 月薪 €%d", f.OVR, f.Zone, f.ValueEUR, f.Salary), ""
}

func (f Form) valuation(ovr, level, fame int) (int, int) {
	zone := map[string]float64{"ATT": 1, "MID": .88, "DEF": .78, "GK": .55}[f.Zone]
	age := 1.15
	for j, a := range []int{22, 26, 30, 34} {
		if f.Age >= a {
			age = []float64{1.05, .9, .72, .55}[j]
		}
	}
	mv := math.Round(4.8*math.Exp((float64(ovr-50)+min(7.5, 3*math.Log1p(float64(level-1)/8)))/5.95)*zone*age*[]float64{0, .85, .92, 1, 1.1, 1.25}[f.Stars]*(1+min(.25, float64(fame)/55000))) * 500
	f.ValueEUR = int(mv)
	salary := (.52*min(mv, 120000) + .24*max(0, mv-120000)) / 12
	if f.Stars == 5 {
		salary *= 1.08
	}
	f.Salary = int(math.Round(salary/100) * 100)
	return f.ValueEUR, f.Salary
}
