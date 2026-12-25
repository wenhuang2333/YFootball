package main

import (
	"testing"
	"time"
)

func TestRating(t *testing.T) {
	d := make([]float64, 232)
	for i := range d {
		d[i] = 60
	}
	if rating("CF", d) != 60 {
		t.Fatal()
	}
	d[0] = 80
	if rating("CF", d) != 62 {
		t.Fatal()
	}
	if len(visible) != 30 || len(deep) != 232 || len(links) != 232 {
		t.Fatalf("schema sizes: V=%d D=%d links=%d", len(visible), len(deep), len(links))
	}
	for _, pos := range []string{"GK", "CB", "LB", "RB", "LWB", "RWB", "DMF", "CMF", "AMF", "LMF", "RMF", "LWF", "RWF", "SS", "CF"} {
		d60 := make([]float64, 232)
		for i := range d60 {
			d60[i] = 60
		}
		if rating(pos, d60) != 60 {
			t.Fatalf("all-60 rating failed for %s: %d", pos, rating(pos, d60))
		}
	}
}
func TestProbability(t *testing.T) {
	state.Items = map[string]*Item{"p": {Kind: "players", Versions: []Form{{Person: "p"}}}}
	for j, k := range []string{"a", "b"} {
		state.Items[k] = &Item{ID: k, Kind: "players", Versions: []Form{{Series: "普通", Player: Player{Stars: 4 + j}}}}
	}
	now := time.Now()
	f := Form{Price: 50000, Name: "test", Start: now, Notice: now, End: now.Add(time.Hour), Targets: []Target{{"p", 1, 9999997}}}
	i := &Item{Kind: "pools"}
	if _, e := check(i, &f, now); e != "" {
		t.Fatal(e)
	}
	f.Targets[0].Units++
	if _, e := check(i, &f, now); e == "" {
		t.Fatal()
	}
}
