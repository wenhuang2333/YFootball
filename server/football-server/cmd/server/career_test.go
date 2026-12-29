package main

import (
	"encoding/json"
	"fmt"
	"testing"
)

func TestSevenGroundsAndFirstWin(t *testing.T) {
	r := setupLeagueV2Router(t)
	t.Setenv("STARTER_DB_PATH", resolveUEContentPath("Data/starter_database.json"))
	initStandardPoolSeed()
	prior, oldSpecial := localIdx, specialCards
	t.Cleanup(func() { localIdx, specialCards = prior, oldSpecial })
	if idx, err := rescanLocalCards(resolveUEContentPath("Data/card_art.tsv")); err != nil || len(idx.Items) == 0 || len(specialCards) == 0 {
		t.Fatalf("shipped card index unavailable: %v", err)
	}
	post := func(route, tok string, p H, status int) H {
		t.Helper()
		method := "POST"
		if route == "player/state" {
			method = "PUT"
		}
		w := doJSON(r, method, "/api/v1/"+route, tok, p)
		var out H
		if w.Code != status || json.Unmarshal(w.Body.Bytes(), &out) != nil {
			t.Fatalf("%s %d %.200s", route, w.Code, w.Body.String())
		}
		return out
	}
	for i, club := range []string{"100", "109", "108", "119", "121", "127", "173"} {
		auth := post("auth/register", "", H{"username": fmt.Sprintf("stadium%d", i), "password": "password123"}, 200)
		tok := auth["token"].(string)
		pick := H{"club_id": club, "league_id": clubsV2Map[club].LeagueID, "home_venue": "bad"}
		post("player/select-club", tok, pick, 400)
		pick["home_venue"] = "maracana"
		cs := post("player/select-club", tok, pick, 200)["club_state"].(map[string]any)
		want := []string{"old_trafford", "bernabeu", "camp_nou", "san_siro", "san_siro", "munich", "maracana"}[i]
		if cs["home_venue"] != want {
			t.Fatal(club, cs["home_venue"])
		}
		seen := map[any]bool{}
		for _, item := range cs["owned_players"].([]any) {
			card := item.(map[string]any)
			if card["star"] != float64(3) || card["is_placeholder"] == true || seen[card["id"]] {
				t.Fatal(card)
			}
			seen[card["id"]] = true
		}
		if len(seen) != 23 {
			t.Fatal(len(seen))
		}
		if club != "173" {
			continue
		}
		free := H{"pool_id": "normal", "count": 10, "free_only": true, "idempotency_key": "ten"}
		sample := cs["owned_players"].([]any)[0].(map[string]any)
		sample["server_card_id"] = "unissued"
		post("player/state", tok, H{"club_state": cs}, 409)
		delete(sample, "server_card_id")
		cs["home_venue"] = "wembley"
		cs["first_win_ten"] = "ready"
		cs["balance_eur"] = 0
		post("player/state", tok, H{"club_state": cs}, 200)
		post("gacha/pull", tok, free, 409)
		cs["total_matches_won"] = 1
		cs["last_match"] = H{"id": "cup", "goals_for": 1, "goals_against": 1, "kicks_for": 4, "kicks_against": 3}
		post("player/state", tok, H{"club_state": cs}, 200)
		out := post("gacha/pull", tok, free, 200)
		if out["first_win_ten"] != "spent" || len(out["results"].([]any)) != 10 {
			t.Fatal("ten")
		}
		if post("gacha/pull", tok, free, 200)["revision"] != out["revision"] {
			t.Fatal("replay")
		}
		post("player/state", tok, H{"club_state": cs, "revision": int(out["revision"].(float64)) - 1}, 409)
		login := post("auth/login", "", H{"username": fmt.Sprintf("stadium%d", i), "password": "password123"}, 200)
		saved := login["club_state"].(map[string]any)
		if saved["first_win_ten"] != "spent" || saved["home_venue"] != "maracana" || len(saved["owned_players"].([]any)) <= 23 {
			t.Fatal("account was rolled back")
		}
		free["idempotency_key"] = "again"
		post("gacha/pull", tok, free, 409)
	}
}
