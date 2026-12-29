package main

import (
	"bytes"
	"encoding/json"
	"github.com/gin-gonic/gin"
	"strings"

	"net/http/httptest"
	"os"
	"testing"
)

func TestFlow(t *testing.T) {
	t.Chdir(t.TempDir())
	os.Mkdir("data", 0700)
	load()
	t.Setenv("ADMIN_PASSWORD", "test-root-012345")
	change(Change{User: "viewer", Password: "viewer-012345", Permissions: []string{"content.read"}})
	r := gin.New()
	r.Any("/admin/api/v1/*path", handle)
	token := ""
	call := func(path string, p any, rev string, status int) H {
		t.Helper()
		b, ok := p.([]byte)
		if !ok {
			b, _ = json.Marshal(p)
		}
		req := httptest.NewRequest("POST", "/admin/api/v1/"+path, bytes.NewReader(b))
		req.Header.Set("Authorization", "Bearer "+token)
		req.Header.Set("If-Match", rev)
		req.Header.Set("X-Idempotency-Key", id())
		req.Header.Set("Content-Type", "application/json")
		w := httptest.NewRecorder()
		r.ServeHTTP(w, req)
		if w.Code != status {
			t.Fatalf("%s %d %s", path, w.Code, w.Body.String())
		}
		var out H
		json.Unmarshal(w.Body.Bytes(), &out)
		return out
	}
	call("assets", nil, "", 401)
	token = call("auth/login", H{"User": "viewer", "Password": "viewer-012345"}, "", 200)["token"].(string)
	call("assets", nil, "", 403)
	token = call("auth/login", H{"User": "admin", "Password": "test-root-012345"}, "", 200)["token"].(string)
	asset := strings.Repeat("a", 64)
	previous := specialCards
	specialCards = map[string]AssetMeta{asset: {ID: asset, Series: "Moment", Name: "test.png", Purpose: "card"}}
	t.Cleanup(func() { specialCards = previous })
	f := Form{Name: "Test", Pos: "CF", Asset: asset, Series: "Moment", Code: "001", Player: Player{Person: "test", English: "Test", Nation: "CN", Season: "2026", Height: 180, Weight: 75, Age: 23, Foot: "R", Weak: 3, Usage: 3, Stability: 3, Health: 3, Cap: 35, Points: 6, Mul: 13000, Familiar: map[string]int{}, Raw: map[string]float64{}, Growth: make([]int, 30)}}
	for k := range fields {
		f.Raw[k] = 60
	}
	for _, k := range positions {
		f.Familiar[k] = 0
	}
	f.Familiar["CF"] = 3
	body := H{"Form": f}
	k := call("players/new/draft", body, "0", 200)["ID"].(string)
	prefix := "players/" + k + "/"
	call(prefix+"draft", body, "0", 409)
	digest := call(prefix+"preview", H{}, "1", 200)["digest"]
	redis := setupTestRedis(t)
	call(prefix+"publish", H{"Reason": "test", "Digest": "bad"}, "1", 409)
	call(prefix+"publish", H{"Reason": "test", "Digest": digest}, "1", 200)
	dispatch()
	if !redis.Exists("yf::{catalog}:stream") {
		t.Fatal("publication did not reach redis stream")
	}
	load()
	ordinary := f
	ordinary.Series = "普通"
	ordinary.Asset = ""
	ordinary.Stars = 4
	ordinary.Person = "standard-a"
	ordinary.SourceOVR = 76
	ordinary.Growth = nil
	ordinary.Cap = 0
	other := ordinary
	other.Person = "standard-b"
	other.Stars = 5
	bad := H{"Rows": []Form{ordinary, ordinary}}
	report := call("players/import-preview", bad, "", 200)
	if len(report["issues"].([]any)) != 1 {
		t.Fatal("duplicate not caught")
	}
	batch := H{"Rows": []Form{ordinary, other}, "Reason": "test"}
	batch["Digest"] = call("players/import-preview", batch, "", 200)["digest"]
	call("players/import", batch, "", 200)
	if len(normal()) != 2 {
		t.Fatal("ordinary roster")
	}
	call("players/import", batch, "", 409)
	change(Change{User: "publisher", Password: "test-reviewer", Permissions: []string{"content.read", "player.commit", "asset.write"}})
	f.Name = "Revised"
	body["Form"] = f
	call(prefix+"draft", body, "2", 200)
	token = call("auth/login", H{"User": "publisher", "Password": "test-reviewer"}, "", 200)["token"].(string)
	call(prefix+"draft", body, "3", 403)
	d2 := call(prefix+"preview", H{}, "3", 200)["digest"]
	call(prefix+"publish", H{"Digest": d2, "Reason": "test"}, "3", 200)
	if state.Items[k].Versions[0].Name != "Test" {
		t.Fatal("history overwritten")
	}
	state.Items[k].Versions[1].D[0] = 77
	if state.Items[k].Versions[0].D[0] == 77 {
		t.Fatal("shared snapshot")
	}
	if len(state.Items[k].Versions) != 2 {
		t.Fatal()
	}
}
