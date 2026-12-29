package main

import (
	"fmt"
	"slices"
	"sort"
	"strings"
	"time"
)

type Stage struct {
	Analysis                                                                      *TeamAnalysis
	Formation                                                                     string
	FirstPack, RepeatPack                                                         []Reward
	Captain, Kicker, Power                                                        int
	Tactics                                                                       []int
	ID, Name, Description, Team, Condition, Weather, TimeOfDay, Asset, Badge, Kit string
	First, Repeat, Limit, Attempts, Goals, Margin, Stadium, Minutes, Difficulty   int
	Against                                                                       *int
	Daily, Home, Extra                                                            bool
	Requires                                                                      []string
	Squad                                                                         []Slot
}

func card(t Target) *Form {
	x := state.Items[t.ID]
	if x == nil || x.Disabled || x.Kind != "players" || t.Rev < 1 || t.Rev > len(x.Versions) {
		return nil
	}
	return &x.Versions[t.Rev-1]
}
func normal() []Target {
	out := []Target{}
	for _, x := range state.Items {
		if x.Kind != "players" || x.Disabled || len(x.Versions) == 0 {
			continue
		}
		f := x.Versions[len(x.Versions)-1]
		if f.Series == "普通" && (f.Stars == 4 || f.Stars == 5) {
			out = append(out, Target{x.ID, len(x.Versions), 6 - f.Stars})
		}
	}
	sort.Slice(out, func(i, j int) bool { return out[i].ID < out[j].ID })
	return out
}
func refund(f *Form) int64 {
	if f.Stars == 4 {
		return int64(max(14000, (f.ValueEUR*85+500)/1000))
	}
	return int64(max(38000, (f.ValueEUR+5)/10))
}
func (f *Form) pool() (string, string) {
	f.Ordinary = normal()
	w, n4, total := 0, 0, 0
	var base, targets int64
	for _, t := range f.Ordinary {
		w += t.Units
		if t.Units == 2 {
			n4++
		}
		base += int64(t.Units) * refund(card(t))
	}
	if n4 == 0 || n4 == len(f.Ordinary) {
		return "", "缺少现役四星或五星普通母本，不能发布"
	}
	seen := map[string]bool{}
	for j, t := range f.Targets {
		x := card(t)
		if x == nil || x.Series == "普通" || seen[t.ID] || t.Units < 1 || t.Units > 10000000 {
			return "", fmt.Sprintf("目标卡 %d 模板重复、概率或修订无效", j+1)
		}
		seen[t.ID] = true
		total += t.Units
		targets += int64(t.Units) * refund(x)
	}
	r := 10000000 - total
	if total < 1 || r < w {
		return "", "目标至少一张，普通区剩余概率不能低于总权重"
	}
	price := (targets+int64(r)*base/int64(w))/10000000 + 1
	if f.Price < price || f.Price > 1000000000 || f.Ten != 0 && (f.Ten < price*10-9 || f.Ten > 10000000000 || f.Ten*1000000 <= targets+int64(r)*base/int64(w)) {
		return "", fmt.Sprintf("回收预检未通过，单抽至少 €%d，十连须高于回收额的十倍", price)
	}
	return fmt.Sprintf("目标 %.5f%% · 四星 %d 张 / 五星 %d 张 · 五星单张 %d/%d，四星两倍 · 建议单价 ≥ €%d", float64(total)/1e5, n4, len(f.Ordinary)-n4, r, 10000000*w, price), ""
}
func frozen(f Form) string {
	st := slices.Clone(f.Stages)
	for j := range st {
		s := &st[j]
		s.Team = ""
		s.Formation = ""
		s.Analysis = nil
		s.Squad = nil
		s.Captain = 0
		s.Kicker = 0
		s.Tactics = nil
		s.Power = 0
		s.Description = ""
		s.Asset = ""
		s.Kit = ""
		s.Badge = ""
		s.Name = ""
	}
	sort.Slice(st, func(i, j int) bool { return st[i].ID < st[j].ID })
	return hash(st, f.Bonus, f.AllPack)
}
func (f *Form) event() (string, string) {
	if len(f.Stages) > 100 || len(f.Stages) == 0 || f.Bonus < 0 || f.Bonus > 100000000 || f.Asset == "" {
		return "", "请检查封面、关卡与全通奖励"
	}
	if !pack(f.AllPack) {
		return "", "全通奖励无效"
	}
	f.Stages = slices.Clone(f.Stages)
	graph := map[string][]string{}
	first, extra := f.Bonus, 0
	earned := map[string]int{}
	repeat := map[string]int{}
	for _, r := range f.AllPack {
		earned[r.Item] += r.Amount
	}
	for j, s := range f.Stages {
		prefix := fmt.Sprintf("第 %d 关 · ", j+1)
		if _, ok := graph[s.ID]; ok || s.ID == "" || s.Name == "" || s.Team == "" || s.Asset != "" && (!assetExists(s.Asset) || !strings.HasSuffix(s.Asset, "-event")) || s.Badge != "" && (!assetExists(s.Badge) || !strings.HasSuffix(s.Badge, "-badge")) {
			return "", prefix + "检查标识、名称、球队和素材"
		}
		graph[s.ID] = s.Requires
		if !slices.Contains([]int{6, 8, 10, 12, 15}, s.Minutes) || s.Stadium < 1 || s.Stadium > 5 || s.Difficulty < 1 || s.Difficulty > 7 || s.Weather == "" || s.TimeOfDay == "" || !slices.Contains([]string{"获胜", "不败", "完赛"}, s.Condition) || min(s.Goals, s.Margin, s.Attempts) < 0 || s.Against != nil && *s.Against < 0 {
			return "", prefix + "赛制或通关条件错误"
		}
		if !pack(s.FirstPack) || !pack(s.RepeatPack) || len(s.RepeatPack) > 0 && s.Limit == 0 || s.First == 0 && len(s.FirstPack) == 0 || s.First < 0 || s.First > 1e8 || s.Repeat < 0 || s.Repeat > 1e8 || s.Limit < 0 || s.Limit > 10000 || s.Repeat > 0 && s.Limit == 0 {
			return "", prefix + "重复奖励必须有上限"
		}
		if msg := f.Stages[j].lineup(); msg != "" {
			return "", prefix + msg
		}
		first += s.First
		limit := s.Limit
		if s.Attempts > 0 {
			limit = min(limit, max(0, s.Attempts-1))
		}
		if s.Daily {
			days := int(((f.End.Unix()-1+28800)/86400)-(f.Start.Unix()+28800)/86400) + 1
			next := s.Limit
			if s.Attempts > 0 {
				next = min(next, s.Attempts)
			}
			limit += max(0, days-1) * next
		}
		extra += limit * s.Repeat
		for _, r := range s.FirstPack {
			earned[r.Item] += r.Amount
		}
		for _, r := range s.RepeatPack {
			repeat[r.Item] += r.Amount * limit
		}
	}
	visited := map[string]int{}
	var visit func(string) bool
	visit = func(k string) bool {
		deps, ok := graph[k]
		if !ok || visited[k] == 1 {
			return false
		}
		if visited[k] == 2 {
			return true
		}
		visited[k] = 1
		for _, d := range deps {
			if !visit(d) {
				return false
			}
		}
		visited[k] = 2
		return true
	}
	for k := range graph {
		if !visit(k) {
			return "", "关卡存在循环、自引用或跨活动依赖"
		}
	}
	earned["欧元"] += first
	repeat["欧元"] += extra
	for k, v := range earned {
		repeat[k] += v
	}
	return fmt.Sprintf("%d 关 · 首轮 %s · 全期最多 %s", len(graph), encoded(earned), encoded(repeat)), ""
}
func check(i *Item, f *Form, now time.Time) (string, string) {
	if strings.TrimSpace(f.Name) == "" || f.Asset != "" && !assetExists(f.Asset) {
		return "", "请填写名称并检查素材"
	}
	if f.Asset != "" && (i.Kind == "players" && len(f.Asset) != 64 || i.Kind == "pools" && !strings.HasSuffix(f.Asset, "-banner") || i.Kind == "events" && !strings.HasSuffix(f.Asset, "-event")) {
		return "", "素材用途与内容类型不一致"
	}
	switch i.Kind {
	case "players":
		if f.Asset != "" && f.Series != "" && f.Series != seriesFromKey(f.Asset) {
			return "", "卡面系列与球员系列不一致"
		}
		return f.player(i)
	case "rules":
		bounds := map[string]int{"青训周期（天）": 365, "训练升级费用（欧元）": 10000000, "每级自由点": 10}
		if f.Value < 1 || f.Value > bounds[f.Name] || f.Name == "青训周期（天）" && f.Value < 90 {
			return "", "参数不存在或越界"
		}
		for _, x := range state.Items {
			if x.ID != i.ID && x.Kind == "rules" && len(x.Versions) > 0 && x.Versions[0].Name == f.Name {
				return "", "请修订已有参数"
			}
		}
		return fmt.Sprintf("%s → %d · 仅用于后续新业务", f.Name, f.Value), ""
	}
	if f.Notice.IsZero() {
		f.Notice = f.Start
	}
	if f.Notice.After(f.Start) || !f.Start.Before(f.End) || !now.Before(f.End) || f.End.Sub(f.Start) > 3660*24*time.Hour {
		return "", "档期无效"
	}
	if len(i.Versions) > 0 {
		old := i.Versions[len(i.Versions)-1]
		if !now.Before(old.Start) {
			if !f.Start.Equal(old.Start) || f.End.Before(old.End) || i.Kind == "events" && frozen(*f) != frozen(old) {
				return "", "开放后不可缩短、变更起点或改关卡进度与奖励，请复制新建"
			}
		}
	}
	if i.Kind == "pools" {
		return f.pool()
	}
	return f.event()
}
func references(id string, now time.Time) []string {
	var out []string
	for _, x := range state.Items {
		if x.Ended || x.Paused || len(x.Versions) == 0 || x.Kind != "events" && x.Kind != "pools" {
			continue
		}
		f := x.Versions[len(x.Versions)-1]
		if now.Before(f.End) {
			found := false
			for _, group := range [][]Target{f.Ordinary, f.Targets} {
				for _, t := range group {
					if t.ID == id {
						found = true
					}
				}
			}
			for _, stage := range f.Stages {
				for _, slot := range stage.Squad {
					if slot.ID == id {
						found = true
					}
				}
			}
			if found {
				out = append(out, f.Name)
			}
		}
	}
	return out
}

func available(v Form) bool {
	if v.Asset != "" && !assetExists(v.Asset) {
		return false
	}
	for _, list := range [][]Target{v.Targets, v.Ordinary} {
		for _, t := range list {
			if card(t) == nil {
				return false
			}
		}
	}
	for _, s := range v.Stages {
		for _, x := range s.Squad {
			if card(Target{ID: x.ID, Rev: x.Rev}) == nil {
				return false
			}
		}
	}
	return true
}
