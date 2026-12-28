package main

import (
	"encoding/json"
	"os"
	"testing"

	"github.com/gin-gonic/gin"
)

func TestSquadNumberRoundTrip(t *testing.T) {
	t.Chdir(t.TempDir())
	if err := os.Mkdir("data", 0700); err != nil {
		t.Fatal(err)
	}
	t.Setenv("ADMIN_PASSWORD", "")
	t.Setenv("DATABASE_URL", "")
	t.Setenv("LISTEN_ADDR", "127.0.0.1:12344")
	load()
	gin.SetMode(gin.TestMode)
	r := gin.New()
	registerClientAPI(r)
	w := doJSONReq(r, "POST", "/api/v1/auth/register", map[string]any{
		"username": "kit_profile_test", "password": "kit-2027-bench", "club_name": "青训测试"}, "")
	var session struct{ Token string }
	if w.Code != 200 || json.Unmarshal(w.Body.Bytes(), &session) != nil || session.Token == "" {
		t.Fatalf("registration %d", w.Code)
	}
	cards := []any{}
	for i := 0; i < 14; i++ {
		cards = append(cards, map[string]any{"id": 17, "shirt_number": i + 1})
	}
	first := cards[0].(map[string]any)
	first["shirt_number"] = 97
	cards[1].(map[string]any)["shirt_number"] = 97
	cards[3].(map[string]any)["shirt_number"] = 21.5
	cards[4].(map[string]any)["shirt_number"] = 101
	cards[11].(map[string]any)["shirt_number"] = 1
	cards[12].(map[string]any)["shirt_number"] = 88
	cs := map[string]any{"owned_players": cards, "starting_xi": []int{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}, "bench_indices": []int{11, 12}, "preserve_bench_vacancies": true}
	read := func() []int {
		t.Helper()
		put := doJSONReq(r, "PUT", "/api/v1/player/state", map[string]any{"club_state": cs}, session.Token)
		if put.Code != 200 {
			t.Fatal(put.Code)
		}
		get := doJSONReq(r, "GET", "/api/v1/player/state", nil, session.Token)
		var response struct {
			State struct {
				Cards []struct {
					Shirt int `json:"shirt_number"`
				} `json:"owned_players"`
				Manual bool `json:"preserve_bench_vacancies"`
			} `json:"club_state"`
		}
		if get.Code != 200 || json.Unmarshal(get.Body.Bytes(), &response) != nil || len(response.State.Cards) != 14 || !response.State.Manual {
			t.Fatal("round trip failed")
		}
		seen := map[int]bool{}
		var numbers []int
		for i, c := range response.State.Cards {
			n := c.Shirt
			if n < 0 || n > 99 || n > 0 && seen[n] || i < 12 && n == 0 {
				t.Fatal("invalid shirt", i, n)
			}
			seen[n] = true
			numbers = append(numbers, n)
		}
		return numbers
	}
	if n := read(); n[0] != 97 || n[11] != 1 || n[12] != 88 || n[13] != 0 {
		t.Fatal(n)
	}
	cs["bench_indices"] = []int{11}
	first["shirt_number"] = 88
	if n := read(); n[0] != 88 || n[1] != 97 || n[12] != 0 {
		t.Fatal(n)
	}
	cs["bench_indices"] = []int{11, 12}
	if n := read(); n[0] != 88 || n[12] == 0 || n[12] == 88 {
		t.Fatal(n)
	}
}
