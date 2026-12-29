package main

import (
	"bytes"
	"encoding/json"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"github.com/gin-gonic/gin"
)

func TestLocalIndexAndClientAPI(t *testing.T) {
	tmp := t.TempDir()
	cardsDir := filepath.Join(tmp, "card_art.tsv")
	key := strings.Repeat("a", 64)
	manifest := key + "\tMoment\t现役球员/Moment/M1.jpeg\t\n" +
		strings.Repeat("b", 64) + "\t普通\t普通卡/Premier_League/Aaron Test.png\t1\n" +
		strings.Repeat("c", 64) + "\t普通\t普通卡/General/Player A_Celtic FC.png\t2\n"
	if err := os.WriteFile(cardsDir, []byte(manifest), 0600); err != nil {
		t.Fatal(err)
	}
	t.Chdir(tmp)
	os.MkdirAll("data", 0700)

	t.Setenv("ADMIN_PASSWORD", "test-root-012345")
	load()

	previous, prior := localIdx, specialCards
	t.Cleanup(func() { localIdx, specialCards = previous, prior })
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
	state.Items["p-moment"] = &Item{ID: "p-moment", Kind: "players", Versions: []Form{{Name: "M1", Asset: key, Series: "Moment", Pos: "CMF", D: d, V: v, Player: Player{Person: "m1", Stars: 5, OVR: 91, ValueEUR: 500000}}}}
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

	if detail["art_key"] != key || detail["art_url"] != nil || bytes.Contains(w.Body.Bytes(), []byte("/api/v1/media/")) {
		t.Fatal("expected identifiers only")
	}
	if !assetExists(key) || seriesFromKey(key) != "Moment" {
		t.Fatal("special binding missing")
	}
	results, n, _, _ := queryAssetsPaginated("Moment", "", "local_index", "", "card", "", 0, 10)
	if n != 1 || results[0].ID != key {
		t.Fatal("picker catalog missing")
	}
	for _, id := range []string{generalCard.ID, key} {
		for _, suffix := range []string{"?w=180", "?format=png"} {
			w = httptest.NewRecorder()
			r.ServeHTTP(w, httptest.NewRequest("GET", "/api/v1/media/"+id+suffix, nil))
			if w.Code != 404 {
				t.Fatalf("unexpected card media status %d", w.Code)
			}
		}
	}
	old := map[string]any{"art_url": "/api/v1/media/" + key + "?w=360"}
	migrateCardKeys(map[string]any{"owned_players": []any{old}})
	if old["art_key"] != key || old["art_url"] != nil {
		t.Fatal("legacy key missing")
	}
}
