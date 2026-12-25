package main

import (
	"fmt"
	"os"
	"strings"
	"testing"
	"time"
)

func TestOperations(t *testing.T) {
	t.Chdir(t.TempDir())
	os.Mkdir("data", 0700)
	load()
	now := time.Date(2026, 12, 19, 13, 0, 0, 0, time.UTC)
	stage := Stage{ID: "one", Name: "关卡", Team: "Test", Condition: "获胜", Weather: "晴", TimeOfDay: "夜间", Stadium: 1, Minutes: 10, Difficulty: 4, Tactics: []int{50, 50, 50, 50}, FirstPack: []Reward{{"小经验书", 2}}, RepeatPack: []Reward{{"小经验书", 1}}, Limit: 1, Daily: true}
	for n := range 18 {
		k := fmt.Sprint("id", n)
		pos := "CF"
		if n == 0 || n == 11 {
			pos = "GK"
		}
		v := Form{Pos: pos, Series: "普通", Player: Player{Person: k, Stars: 5, Cap: 35, Familiar: map[string]int{pos: 3}, Growth: make([]int, 30)}, V: make([]float64, 30), D: make([]float64, 232)}
		for j := range v.D {
			v.D[j] = 60
		}
		for j := range v.V {
			v.V[j] = 60
		}
		state.Items[k] = &Item{ID: k, Kind: "players", Versions: []Form{v}}
		var ax, ay float64
		if n < 11 {
			anchor := formations["4-3-3"][n]
			ax, ay = anchor.X, anchor.Y
		}
		stage.Squad = append(stage.Squad, Slot{X: ax, Y: ay, ID: k, Rev: 1, Pos: pos, Level: 1, Stars: 5, Energy: 100, Arrow: 3})
	}
	f := Form{Name: "比赛", Start: now, End: now.Add(4 * time.Hour), Notice: now, Stages: []Stage{stage}, Asset: "cover-event"}
	msg, err := f.event()
	if err != "" || !strings.Contains(msg, "小经验书\":4") || f.Stages[0].Power == 0 {
		t.Fatalf("%s %s", err, msg)
	}
	f.Stages[0].Requires = []string{"one"}
	if _, err = f.event(); err == "" {
		t.Fatal("cycle")
	}
	f.Stages[0].Requires = nil
	f.Stages[0].Squad[2].ID = "id1"
	if _, err = f.event(); err == "" {
		t.Fatal("duplicate")
	}
	f.Stages[0].Squad[2].ID = "id2"
	i := &Item{ID: "e", Kind: "events", Versions: []Form{f}}
	state.Items["e"] = i
	if len(references("id1", now)) != 1 {
		t.Fatal("reference")
	}
	i.Paused = true
	state.Items["id1"].Disabled = true
	if available(f) || len(references("id1", now)) > 0 {
		t.Fatal("resume invalid")
	}
	f.End = f.End.Add(time.Hour)
	next, _, e := schedulePreview(i, f, "extend", "admin", now)
	if e != "" || next.End != f.End || frozen(next) != frozen(f) {
		t.Fatal("extension")
	}
	if observe(next, next.End) != "已结束" {
		t.Fatal("boundary")
	}
	if err := backup(t.TempDir()); err != nil {
		t.Fatal(err)
	}
}
func TestRevoke(t *testing.T) {
	t.Chdir(t.TempDir())
	load()
	p := Change{User: "operator", Password: "test-password", Permissions: []string{"content.read", "content.edit"}}
	if change(p) != "" || allowed(p.User, "player.commit") {
		t.Fatal("role")
	}
	sessions["old"] = Session{User: p.User}
	p.Revision = 1
	p.Disabled = true
	p.Password = ""
	if change(p) != "" || allowed(p.User, "content.read") || sessions["old"].User != "" {
		t.Fatal("revoke")
	}
}
