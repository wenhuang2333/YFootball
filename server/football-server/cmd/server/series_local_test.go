package main

import (
	"bytes"
	"encoding/json"
	"image"
	"image/color"
	"image/png"
	"net/http/httptest"
	"os"
	"path/filepath"
	"testing"
	"time"

	"github.com/gin-gonic/gin"
)

func makeTinyPNG(t *testing.T, path string, w, h int) {
	t.Helper()
	if err := os.MkdirAll(filepath.Dir(path), 0700); err != nil {
		t.Fatal(err)
	}
	img := image.NewRGBA(image.Rect(0, 0, w, h))
	for y := range h {
		for x := range w {
			img.Set(x, y, color.RGBA{R: 20, G: 30, B: 80, A: 255})
		}
	}
	var buf bytes.Buffer
	if err := png.Encode(&buf, img); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(path, buf.Bytes(), 0600); err != nil {
		t.Fatal(err)
	}
}

func TestLocalIndexAndClientAPI(t *testing.T) {
	tmp := t.TempDir()
	cardsDir := filepath.Join(tmp, "cards")
	makeTinyPNG(t, filepath.Join(cardsDir, "Premier_League", "Aaron Test.png"), 90, 120)
	makeTinyPNG(t, filepath.Join(cardsDir, "General", "Player A_Celtic FC.png"), 90, 120)
	makeTinyPNG(t, filepath.Join(cardsDir, "code", "ignored.png"), 90, 120)
	makeTinyPNG(t, filepath.Join(cardsDir, "样板与模板", "ignored.png"), 90, 120)
	makeTinyPNG(t, filepath.Join(cardsDir, "空模板", "ignored.png"), 90, 120)
	makeTinyPNG(t, filepath.Join(cardsDir, "默认肖像.png"), 90, 90)
	os.WriteFile(filepath.Join(cardsDir, "General", ".DS_Store"), []byte("x"), 0600)

	t.Chdir(tmp)
	os.MkdirAll("data", 0700)
	t.Setenv("LOCAL_CARD_DIR", cardsDir)
	t.Setenv("ADMIN_PASSWORD", "test-root-012345")
	load()

	idx, err := rescanLocalCards(cardsDir)
	if err != nil {
		t.Fatal(err)
	}
	if len(idx.Items) != 2 {
		t.Fatalf("expected 2 indexed cards, got %d", len(idx.Items))
	}
	var generalCard LocalCard
	for _, it := range idx.Items {
		if it.Folder == "General" {
			generalCard = it
		}
	}
	if generalCard.Name != "Player A" || generalCard.ClubHint != "Celtic FC" {
		t.Fatalf("unexpected club parse: %+v", generalCard)
	}

	// Seed a published player, a draft-only player, a future unannounced pool, and an open pool.
	now := time.Now().UTC()
	d := make([]float64, 216)
	v := make([]float64, 26)
	for i := range d {
		d[i] = 72
	}
	for i := range v {
		v[i] = 75
	}
	state.Items["p-norm4"] = &Item{ID: "p-norm4", Kind: "players", Versions: []Form{{Name: "N4", Series: "普通", Pos: "CF", Asset: generalCard.ID, D: d, V: v, Player: Player{Person: "n4", Stars: 4, OVR: 78, ValueEUR: 100000}}}}
	state.Items["p-norm5"] = &Item{ID: "p-norm5", Kind: "players", Versions: []Form{{Name: "N5", Series: "普通", Pos: "GK", D: d, V: v, Player: Player{Person: "n5", Stars: 5, OVR: 85, ValueEUR: 300000}}}}
	state.Items["p-moment"] = &Item{ID: "p-moment", Kind: "players", Versions: []Form{{Name: "M1", Series: "Moment", Pos: "CMF", D: d, V: v, Player: Player{Person: "m1", Stars: 5, OVR: 91, ValueEUR: 500000}}}}
	state.Items["p-draft"] = &Item{ID: "p-draft", Kind: "players", Draft: &Form{Name: "SECRET_DRAFT", Series: "King", Pos: "CF"}}
	state.Items["pool-hidden"] = &Item{ID: "pool-hidden", Kind: "pools", Versions: []Form{{Name: "HIDDEN_POOL", Notice: now.Add(time.Hour), Start: now.Add(2 * time.Hour), End: now.Add(3 * time.Hour)}}}
	state.Items["pool-open"] = &Item{ID: "pool-open", Kind: "pools", Versions: []Form{{
		Name: "OPEN_POOL", Notice: now.Add(-time.Hour), Start: now.Add(-time.Minute), End: now.Add(time.Hour),
		Price: 50000, Ten: 450000,
		Ordinary: []Target{{ID: "p-norm4", Rev: 1, Units: 2}, {ID: "p-norm5", Rev: 1, Units: 1}},
		Targets:  []Target{{ID: "p-moment", Rev: 1, Units: 120000}},
	}}}

	r := gin.New()
	r.Any("/admin/api/v1/*path", handle)
	registerClientAPI(r)

	// /api/v1/cards excludes drafts and strips 216 deep array.
	w := httptest.NewRecorder()
	r.ServeHTTP(w, httptest.NewRequest("GET", "/api/v1/cards?series=Moment", nil))
	if w.Code != 200 || bytes.Contains(w.Body.Bytes(), []byte("SECRET_DRAFT")) || !bytes.Contains(w.Body.Bytes(), []byte("M1")) {
		t.Fatalf("client cards failed: %d %s", w.Code, w.Body.String())
	}

	w = httptest.NewRecorder()
	r.ServeHTTP(w, httptest.NewRequest("GET", "/api/v1/cards/p-moment", nil))
	if w.Code != 200 {
		t.Fatalf("card detail failed: %d %s", w.Code, w.Body.String())
	}
	var detail map[string]any
	json.Unmarshal(w.Body.Bytes(), &detail)
	if _, hasDeep := detail["D"]; hasDeep {
		t.Fatal("client detail leaked 216 deep array D")
	}
	if detail["ovr_kind"] != "base_ovr" || detail["art_mode"] != "FULL_ART" {
		t.Fatalf("unexpected detail meta: %+v", detail)
	}

	// /api/v1/pools hides unannounced pool and returns exact fractions on open pool.
	w = httptest.NewRecorder()
	r.ServeHTTP(w, httptest.NewRequest("GET", "/api/v1/pools", nil))
	if w.Code != 200 || bytes.Contains(w.Body.Bytes(), []byte("HIDDEN_POOL")) || !bytes.Contains(w.Body.Bytes(), []byte("OPEN_POOL")) {
		t.Fatalf("client pools failed: %d %s", w.Code, w.Body.String())
	}
	w = httptest.NewRecorder()
	r.ServeHTTP(w, httptest.NewRequest("GET", "/api/v1/pools/pool-hidden", nil))
	if w.Code != 404 {
		t.Fatalf("unannounced pool leaked: %d", w.Code)
	}
	w = httptest.NewRecorder()
	r.ServeHTTP(w, httptest.NewRequest("GET", "/api/v1/pools/pool-open", nil))
	if w.Code != 200 || !bytes.Contains(w.Body.Bytes(), []byte("9880000/30000000")) {
		t.Fatalf("pool detail fraction missing: %d %s", w.Code, w.Body.String())
	}

	// /api/v1/media serves local card as WebP and caches it.
	w = httptest.NewRecorder()
	r.ServeHTTP(w, httptest.NewRequest("GET", "/api/v1/media/"+generalCard.ID+"?w=180", nil))
	if w.Code != 200 || w.Header().Get("Content-Type") != "image/webp" {
		t.Fatalf("media webp failed: %d %s", w.Code, w.Header().Get("Content-Type"))
	}
}
