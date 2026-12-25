package main

import (
	"math"
	"slices"
	"testing"
)

func TestLocalAccount(t *testing.T) {
	t.Setenv("ADMIN_PASSWORD", "")
	t.Setenv("LISTEN_ADDR", "127.0.0.1:12344")
	t.Setenv("DATABASE_URL", "")
	if rootName() != "111" || rootPassword() != "111" || !allowed("111", "access.manage") {
		t.Fatal("missing local account")
	}
	t.Setenv("LISTEN_ADDR", ":12344")
	if localTest() || allowed("111", "access.manage") {
		t.Fatal("test credentials on external listener")
	}
}
func TestKernelVectors(t *testing.T) {
	if calibrated(76.75, 78-74.20) != 81 || levelCap(35, 5, 0, 13850) != 98 || levelCap(15, 1, 2, 10000) != 32 || levelCap(35, 5, 5, 13850) != 99 {
		t.Fatal("calibration / fame")
	}
	if gain(4, 12500) != 5 || math.Abs(gain(17, 10000)-8.37) > 1e-9 {
		t.Fatal("gain")
	}
	f := Form{Pos: "CF", D: make([]float64, 232), V: make([]float64, 30), Player: Player{Stars: 5, Points: 3, Mul: 13000, Zone: "ATT", Growth: make([]int, 30), Plan: "按位置推荐"}}
	for j := range f.D {
		f.D[j] = 60
	}
	for j := range f.V {
		f.V[j] = 60
		f.Growth[j] = 10000
	}
	out := f.simulate(8, 2)
	d := out["D"].([]float64)
	if out["剩余半点"].(int) != 1 || !slices.Equal(d[128:148], f.D[128:148]) || !slices.Equal(d, f.simulate(8, 2)["D"].([]float64)) {
		t.Fatal("snapshot / remainder")
	}
	alloc := out["加点"].([]float64)
	base := roleScore(f.Pos, d)
	f.Plan = "手动"
	f.Manual = alloc
	for j, p := range alloc {
		if p == 0 {
			continue
		}
		for k := range 22 {
			alloc[j]--
			alloc[k]++
			if roleScore(f.Pos, f.simulate(8, 2)["D"].([]float64)) > base+1e-5 {
				t.Fatal("improving transfer")
			}
			alloc[j]++
			alloc[k]--
		}
	}
	f.Manual = make([]float64, 30)
	f.Manual[5] = 4
	f.Growth[5] = 12500
	d = f.simulate(8, 0)["D"].([]float64)
	for j, l := range links {
		want := 60.
		if l[0] == 5 {
			want += 6.5
		}
		if l[1] == 5 {
			want += 2.275
		}
		if math.Abs(d[j]-want) > 1e-5 {
			t.Fatalf("D%d: got %f want %f", j, d[j], want)
		}
	}
}
func TestAttrV2ParityVector(t *testing.T) {
	r := map[string]float64{}
	for k := range fields {
		r[k] = 60
	}
	r["FWP"], r["DAW"], r["DEN"], r["GKSAV"] = 91, 47, 52, 40
	r["SHP"], r["STR"], r["JMP"], r["FIN"] = 89, 82, 70, 86
	flags := map[string]float64{"重炮手": 1, "一脚射门": 1}
	d, v := derive(r, func(s string) float64 { return flags[s] }, max(20, clip(50+(195-180)*2)), max(20, clip(50+(87-76)*1.8)), 50+12*3)
	for j := range d {
		d[j] = float64(float32(clip(d[j])))
	}
	wantD := []float64{82.85, 75.5, 81.45, 87.35, 53.5, 53.5, 54.15, 53.5, 56.0, 61.5, 56.4, 56.0, 49.0, 50.0, 50.0, 50.0}
	for i, w := range wantD {
		if math.Abs(d[216+i]-w) > 1e-3 {
			t.Fatalf("D[%d] got %f want %f", 216+i, d[216+i], w)
		}
	}
	wantV := []int{82, 53, 57, 49}
	for i, w := range wantV {
		got := int(math.Floor(clip(v[26+i]) + 1e-9))
		if got != w {
			t.Fatalf("V[%d] got %d want %d", 26+i, got, w)
		}
	}
	if math.Abs(roleScore("CF", d)-67.2932) > 1e-3 {
		t.Fatalf("CF roleScore got %.4f want 67.2932", roleScore("CF", d))
	}
}
func TestPositions(t *testing.T) {
	for name, shape := range formations {
		s := Stage{Squad: make([]Slot, 11)}
		for j, a := range shape {
			s.Squad[j] = Slot{Pos: a.Role, X: a.X, Y: a.Y}
		}
		if err := s.geometry(); err != "" {
			t.Fatal(name, err)
		}
		for j, a := range shape {
			if s.Squad[j].Pos != a.Role {
				t.Fatal(name, j)
			}
		}
	}
	if infer(8, 32, false) != "" || infer(72, 68, true) != "SS" || infer(34, 31, false) != "LWB" || infer(46, 32, false) != "CMF" {
		t.Fatal("role boundary")
	}
	f := Form{Pos: "LB", Player: Player{Familiar: map[string]int{"LB": 3, "LMF": 1}}}
	if hotZone(&f, "LWB", nil) != 2 || hotZone(&f, "LWB", []string{"LWB"}) != 3 || hotZone(&f, "GK", nil) != 0 || hotZone(&f, "CF", []string{"CF"}) != -1 {
		t.Fatal("hot zones")
	}
}
