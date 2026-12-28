package main

import (
	"bytes"
	"encoding/json"
	"net/http/httptest"
	"os"
	"reflect"
	"testing"
	"time"

	"github.com/gin-gonic/gin"
)

func doJSONReq(r *gin.Engine, method, path string, body any, token string) *httptest.ResponseRecorder {
	var buf bytes.Buffer
	if body != nil {
		json.NewEncoder(&buf).Encode(body)
	}
	req := httptest.NewRequest(method, path, &buf)
	req.Header.Set("Content-Type", "application/json")
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	w := httptest.NewRecorder()
	r.ServeHTTP(w, req)
	return w
}

func TestPlayerAuthStateGachaAndEventSettle(t *testing.T) {
	t.Chdir(t.TempDir())
	os.Mkdir("data", 0700)
	t.Setenv("ADMIN_PASSWORD", "")
	t.Setenv("DATABASE_URL", "")
	t.Setenv("LISTEN_ADDR", "127.0.0.1:12344")
	load()
	initStandardPoolSeed()

	gin.SetMode(gin.TestMode)
	r := gin.New()
	registerClientAPI(r)

	// Unauthenticated state request fails 401
	if w := doJSONReq(r, "GET", "/api/v1/player/state", nil, ""); w.Code != 401 {
		t.Fatalf("expected 401 unauth, got %d %s", w.Code, w.Body.String())
	}

	// Register
	w := doJSONReq(r, "POST", "/api/v1/auth/register", map[string]any{
		"username":  "alice",
		"password":  "pass1234",
		"club_name": "红魔青训",
	}, "")
	if w.Code != 200 {
		t.Fatalf("register failed: %d %s", w.Code, w.Body.String())
	}
	var regResp struct {
		Token    string `json:"token"`
		Revision int    `json:"revision"`
	}
	json.Unmarshal(w.Body.Bytes(), &regResp)
	if regResp.Token == "" {
		t.Fatal("missing token")
	}

	// Login again
	w = doJSONReq(r, "POST", "/api/v1/auth/login", map[string]any{"username": "alice", "password": "pass1234"}, "")
	if w.Code != 200 {
		t.Fatalf("login failed: %d %s", w.Code, w.Body.String())
	}

	// Save club state
	w = doJSONReq(r, "PUT", "/api/v1/player/state", map[string]any{
		"club_state": map[string]any{
			"user_club_name_cn": "红魔青训",
			"balance_eur":       500000,
			"stadium_level":     2,
			"owned_players":     []any{},
		},
	}, regResp.Token)
	if w.Code != 200 {
		t.Fatalf("put state failed: %d %s", w.Code, w.Body.String())
	}

	// Authoritative normal 10-pull (idempotent)
	pullBody := map[string]any{
		"pool_id":         "normal",
		"count":           10,
		"zone":            "ATT",
		"idempotency_key": "pull-key-1",
	}
	w1 := doJSONReq(r, "POST", "/api/v1/gacha/pull", pullBody, regResp.Token)
	if w1.Code != 200 {
		t.Fatalf("gacha pull failed: %d %s", w1.Code, w1.Body.String())
	}
	var g1 struct {
		BalanceEur int64 `json:"balance_eur"`
		Results    []any `json:"results"`
	}
	json.Unmarshal(w1.Body.Bytes(), &g1)
	if len(g1.Results) != 10 || g1.BalanceEur >= 500000 {
		t.Fatalf("unexpected gacha result: len=%d bal=%d", len(g1.Results), g1.BalanceEur)
	}
	w2 := doJSONReq(r, "POST", "/api/v1/gacha/pull", pullBody, regResp.Token)
	var g2 struct {
		BalanceEur int64 `json:"balance_eur"`
	}
	json.Unmarshal(w2.Body.Bytes(), &g2)
	if g2.BalanceEur != g1.BalanceEur {
		t.Fatalf("idempotency violated: %d vs %d", g1.BalanceEur, g2.BalanceEur)
	}

	// Add a published event with 1 stage & test idempotent settle
	now := time.Now().UTC()
	state.Items["ev1"] = &Item{
		ID:   "ev1",
		Kind: "events",
		Versions: []Form{{
			Name:   "测试杯",
			Notice: now.Add(-time.Hour),
			Start:  now.Add(-time.Hour),
			End:    now.Add(time.Hour),
			Bonus:  25000,
			Stages: []Stage{{
				ID:        "s1",
				Name:      "揭幕战",
				Condition: "获胜",
				First:     10000,
				Repeat:    3000,
				Limit:     2,
			}},
		}},
	}
	settle := map[string]any{"stage_id": "s1", "goals_for": 2, "goals_against": 0, "completed": true, "idempotency_key": "ev-k1"}
	ew1 := doJSONReq(r, "POST", "/api/v1/events/ev1/settle", settle, regResp.Token)
	if ew1.Code != 200 {
		t.Fatalf("event settle failed: %d %s", ew1.Code, ew1.Body.String())
	}
	var er1 struct {
		Passed     bool  `json:"passed"`
		FirstClear bool  `json:"first_clear"`
		AllClear   bool  `json:"all_clear"`
		RewardEur  int64 `json:"reward_eur"`
	}
	json.Unmarshal(ew1.Body.Bytes(), &er1)
	if !er1.Passed || !er1.FirstClear || !er1.AllClear || er1.RewardEur != 35000 {
		t.Fatalf("unexpected settle: %+v", er1)
	}
	// Repeat settle with new key gives repeat only (3000)
	settle2 := map[string]any{"stage_id": "s1", "goals_for": 1, "goals_against": 0, "completed": true, "idempotency_key": "ev-k2"}
	ew2 := doJSONReq(r, "POST", "/api/v1/events/ev1/settle", settle2, regResp.Token)
	var er2 struct {
		FirstClear   bool  `json:"first_clear"`
		RepeatReward bool  `json:"repeat_reward"`
		RewardEur    int64 `json:"reward_eur"`
	}
	json.Unmarshal(ew2.Body.Bytes(), &er2)
	if er2.FirstClear || !er2.RepeatReward || er2.RewardEur != 3000 {
		t.Fatalf("unexpected repeat settle: %+v", er2)
	}

	// The earlier receipt must not start exposing the next game's progress.
	replay := doJSONReq(r, "POST", "/api/v1/events/ev1/settle", settle, regResp.Token)
	if replay.Code != 200 || !bytes.Equal(replay.Body.Bytes(), ew1.Body.Bytes()) {
		t.Fatal("first receipt changed after a second match")
	}

	// A return from extra time uses the same receipt on retry, but a changed
	// shoot-out cannot reuse that receipt. Stage goal targets exclude kicks.
	check := func(key string, forGoals, againstGoals, pf, pa, code int, pass bool) {
		t.Helper()
		body := map[string]any{"stage_id": "s1", "goals_for": forGoals, "goals_against": againstGoals, "completed": true, "idempotency_key": key}
		if pf >= 0 {
			body["shootout"] = map[string]int{"for": pf, "against": pa}
		}
		w := doJSONReq(r, "POST", "/api/v1/events/ev1/settle", body, regResp.Token)
		var row struct {
			Passed bool `json:"passed"`
		}
		if w.Code != code || (code == 200 && (json.Unmarshal(w.Body.Bytes(), &row) != nil || row.Passed != pass)) {
			t.Fatalf("settle %s %d %s", key, w.Code, w.Body.String())
		}
	}
	check("draw", 1, 1, -1, 0, 200, false)
	check("pk", 1, 1, 4, 3, 200, true)
	check("pk", 1, 1, 4, 3, 200, true)
	check("pk", 1, 1, 3, 4, 409, false)
	check("lost", 1, 1, 3, 4, 200, false)
	check("tie", 1, 1, 3, 3, 400, false)
	check("impossible", 1, 1, 5, 2, 400, false)
	check("sudden", 1, 1, 8, 7, 200, true)
	check("sudden-invalid", 1, 1, 8, 6, 400, false)
	for _, incomplete := range []map[string]any{
		{"for": 1}, {"against": 1}, {"for": 4, "against": -1},
	} {
		body := map[string]any{"stage_id": "s1", "completed": true, "shootout": incomplete}
		if w := doJSONReq(r, "POST", "/api/v1/events/ev1/settle", body, regResp.Token); w.Code != 400 {
			t.Fatalf("accepted malformed shootout %+v", incomplete)
		}
	}
	// Re-open the on-disk fixture with an empty process state.
	state = State{}
	load()
	reopened := doJSONReq(r, "POST", "/api/v1/events/ev1/settle", settle, regResp.Token)
	var initial, restored H
	if reopened.Code != 200 || json.Unmarshal(ew1.Body.Bytes(), &initial) != nil ||
		json.Unmarshal(reopened.Body.Bytes(), &restored) != nil || !reflect.DeepEqual(initial, restored) {
		t.Fatal("first receipt changed across reload")
	}
	// Confirm a prior successful receipt is still available even when
	// the activity closes between the first POST and the reconnect.
	state.Items["ev1"].Ended = true
	check("pk", 1, 1, 4, 3, 200, true)
	check("late", 1, 1, 4, 3, 409, false)
	state.Items["ev1"].Ended = false
	check("not-draw", 1, 2, 4, 3, 400, false)
	stage := &state.Items["ev1"].Versions[0].Stages[0]
	stage.Condition = "不败"
	check("unbeaten", 1, 1, 3, 4, 200, false)
	stage.Margin = 1
	check("margin", 1, 1, 4, 3, 200, false)
	stage.Margin = 0
	stage.Goals = 2
	check("goals", 1, 1, 4, 3, 200, false)

	// Logout revokes token
	doJSONReq(r, "POST", "/api/v1/auth/logout", nil, regResp.Token)
	if w := doJSONReq(r, "GET", "/api/v1/player/state", nil, regResp.Token); w.Code != 401 {
		t.Fatalf("expected 401 after logout, got %d", w.Code)
	}
}
