package main

import (
	"encoding/json"
	"testing"
)

func TestExchangePurchase(t *testing.T) {
	r := setupLeagueV2Router(t)
	t.Setenv("STARTER_DB_PATH", resolveUEContentPath("Data/starter_database.json"))
	auth := H{"username": "visitor72", "password": "password123"}
	token := ""
	api := func(method, path string, body H, status int) H {
		t.Helper()
		w := doJSON(r, method, "/api/v1/"+path, token, body)
		var out H
		if w.Code != status || json.Unmarshal(w.Body.Bytes(), &out) != nil {
			t.Fatalf("%s %v %.160s", path, w.Code, w.Body.String())
		}
		return out
	}
	token = api("POST", "auth/register", auth, 200)["token"].(string)
	pick := api("POST", "player/select-club", H{"club_id": "100", "league_id": clubsV2Map["100"].LeagueID, "home_venue": "wembley"}, 200)
	pay := func(id string, rev any, status int) H {
		return api("POST", "player/exchange", H{"venue": id, "revision": rev}, status)
	}
	rev := pick["revision"]
	pay("bad", rev, 400)
	pay("old_trafford", rev, 400)
	got := pay("san_siro", rev, 200)
	pay("san_siro", rev, 409)
	again := pay("san_siro", got["revision"], 200)
	if again["revision"] != got["revision"] || again["balance_eur"] != float64(370000) || again["total_spent_eur"] != float64(10000) {
		t.Fatal(again)
	}
	cs := api("GET", "player/state", nil, 200)["club_state"].(map[string]any)
	if len(cs["ledger_history"].([]any)) != 1 {
		t.Fatal("missing receipt")
	}
	cs["venue_passes"] = []any{"munich"}
	cs["balance_eur"] = 9999
	saved := api("PUT", "player/state", H{"club_state": cs, "revision": got["revision"]}, 200)
	pay("munich", saved["revision"], 400)
	reloaded := api("POST", "auth/login", auth, 200)["club_state"].(map[string]any)
	passes := reloaded["venue_passes"].([]any)
	if len(passes) != 1 || passes[0] != "san_siro" || reloaded["balance_eur"] != float64(9999) || reloaded["home_venue"] != "old_trafford" {
		t.Fatal("bad save")
	}
}
