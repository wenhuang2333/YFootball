package main

import (
	"bytes"
	"encoding/json"
	"net/http/httptest"
	"os"
	"path/filepath"
	"testing"

	"github.com/gin-gonic/gin"
)

func setupLeagueV2Router(t *testing.T) *gin.Engine {
	t.Helper()
	abs, _ := filepath.Abs("../../../../YFootball2027Unreal/Content")
	t.Setenv("YF_UE_CONTENT_DIR", abs)
	t.Chdir(t.TempDir())
	_ = os.Mkdir("data", 0700)
	t.Setenv("ADMIN_PASSWORD", "")
	t.Setenv("DATABASE_URL", "")
	t.Setenv("LOCAL_TEST", "1")
	t.Setenv("APP_ENV", "dev")
	load()
	leaguesV2 = nil
	initStandardPoolSeed()
	initLeagueV2Catalog()
	if len(leaguesV2) != 12 {
		t.Fatalf("expected 12 core leagues, got %d", len(leaguesV2))
	}
	gin.SetMode(gin.TestMode)
	r := gin.New()
	registerClientAPI(r)
	return r
}

func doJSON(r *gin.Engine, method, path, tok string, body any) *httptest.ResponseRecorder {
	var buf bytes.Buffer
	if body != nil {
		_ = json.NewEncoder(&buf).Encode(body)
	}
	req := httptest.NewRequest(method, path, &buf)
	req.Header.Set("Content-Type", "application/json")
	if tok != "" {
		req.Header.Set("Authorization", "Bearer "+tok)
	}
	w := httptest.NewRecorder()
	r.ServeHTTP(w, req)
	return w
}

func TestLeagueV2SelectionLockAndMultiUser(t *testing.T) {
	r := setupLeagueV2Router(t)

	// 1. Public catalog: 6 selectable top leagues, 12 total
	w := doJSON(r, "GET", "/api/v1/leagues", "", nil)
	if w.Code != 200 {
		t.Fatalf("GET /leagues status %d: %s", w.Code, w.Body.String())
	}
	var lRes struct {
		Total int `json:"total"`
	}
	_ = json.Unmarshal(w.Body.Bytes(), &lRes)
	if lRes.Total != 6 {
		t.Fatalf("expected 6 selectable leagues, got %d", lRes.Total)
	}

	// 2. Crest static files exist (CSL league + Man City + Bayern)
	for _, cp := range []string{"/api/v1/static/leagues/130.png", "/api/v1/static/clubs/173.png", "/api/v1/static/clubs/127.png"} {
		wc := doJSON(r, "GET", cp, "", nil)
		if wc.Code != 200 || wc.Body.Len() < 100 {
			t.Fatalf("crest %s failed: status=%d len=%d", cp, wc.Code, wc.Body.Len())
		}
	}

	invalid := doJSON(r, "POST", "/api/v1/auth/register", "", map[string]any{
		"username": "invalid_stadium", "password": "password123", "home_venue": "/Game/Unknown",
	})
	if invalid.Code != 400 {
		t.Fatal("registration accepted an unknown venue")
	}
	// 3. Register user1 -> unselected -> select Shanghai Port (130/20478)
	wu1 := doJSON(r, "POST", "/api/v1/auth/register", "", map[string]any{"username": "mgr_csl", "password": "password123", "home_venue": "bernabeu"})
	if wu1.Code != 200 {
		t.Fatalf("register failed: %d %s", wu1.Code, wu1.Body.String())
	}
	var reg1 struct {
		Token string         `json:"token"`
		User  map[string]any `json:"user"`
	}
	_ = json.Unmarshal(wu1.Body.Bytes(), &reg1)
	if sel, _ := reg1.User["club_selected"].(bool); sel {
		t.Fatalf("expected club_selected=false before selection")
	}

	ws := doJSON(r, "POST", "/api/v1/player/select-club", reg1.Token, map[string]any{"league_id": "130", "club_id": "20478"})
	if ws.Code != 200 {
		t.Fatalf("select-club failed: %d %s", ws.Code, ws.Body.String())
	}
	var selRes struct {
		User      map[string]any `json:"user"`
		ClubState map[string]any `json:"club_state"`
	}
	_ = json.Unmarshal(ws.Body.Bytes(), &selRes)
	if selRes.ClubState["home_venue"] != "bernabeu" {
		t.Fatal("registration venue lost during club selection")
	}
	if selRes.User["club_id"] != "20478" || selRes.User["club_locked"] != true {
		t.Fatalf("unexpected bound user: %+v", selRes.User)
	}
	if selRes.ClubState["user_comp_badge"] != "ACLE" {
		t.Fatalf("expected Shanghai Port ACLE badge, got %v", selRes.ClubState["user_comp_badge"])
	}
	if int64(selRes.ClubState["balance_eur"].(float64)) != 380000 {
		t.Fatalf("expected uniform balance 380000, got %v", selRes.ClubState["balance_eur"])
	}
	owned := selRes.ClubState["owned_players"].([]any)
	if len(owned) < 20 {
		t.Fatalf("expected full Shanghai Port squad, got %d", len(owned))
	}

	// Older clients can save a club without the new field.
	delete(selRes.ClubState, "home_venue")
	put := doJSON(r, "PUT", "/api/v1/player/state", reg1.Token, map[string]any{"club_state": selRes.ClubState})
	login := doJSON(r, "POST", "/api/v1/auth/login", "", map[string]any{"username": "mgr_csl", "password": "password123"})
	var restored struct {
		ClubState map[string]any `json:"club_state"`
	}
	if put.Code != 200 || login.Code != 200 || json.Unmarshal(login.Body.Bytes(), &restored) != nil || restored.ClubState["home_venue"] != "bernabeu" {
		t.Fatal("venue not restored after old client sync and login")
	}

	// 4. Re-selecting while locked -> 409
	wLock := doJSON(r, "POST", "/api/v1/player/select-club", reg1.Token, map[string]any{"league_id": "113", "club_id": "173"})
	if wLock.Code != 409 {
		t.Fatalf("expected 409 on locked re-select, got %d", wLock.Code)
	}

	// 5. Two different users can both select Manchester City (113/173)
	wu2 := doJSON(r, "POST", "/api/v1/auth/register", "", map[string]any{"username": "mgr_city1", "password": "password123", "league_id": "113", "club_id": "173"})
	wu3 := doJSON(r, "POST", "/api/v1/auth/register", "", map[string]any{"username": "mgr_city2", "password": "password123", "league_id": "113", "club_id": "173"})
	if wu2.Code != 200 || wu3.Code != 200 {
		t.Fatalf("multi-user same club should succeed: %d / %d", wu2.Code, wu3.Code)
	}

	// 6. Season endpoint returns standings with UCL/UEL/UECL/REL zones and active cups
	var r2 struct{ Token string `json:"token"` }
	_ = json.Unmarshal(wu2.Body.Bytes(), &r2)
	wSea := doJSON(r, "GET", "/api/v1/player/season", r2.Token, nil)
	if wSea.Code != 200 {
		t.Fatalf("GET /player/season failed: %d %s", wSea.Code, wSea.Body.String())
	}
	var sea struct {
		ActiveCups []map[string]any `json:"active_cups"`
		Standings  []StandingsRowV2 `json:"standings"`
	}
	_ = json.Unmarshal(wSea.Body.Bytes(), &sea)
	if len(sea.Standings) != 20 {
		t.Fatalf("expected 20 EPL standings rows, got %d", len(sea.Standings))
	}
	hasUCL := false
	for _, cp := range sea.ActiveCups {
		if cp["comp_id"] == "901" {
			hasUCL = true
		}
	}
	if !hasUCL {
		t.Fatalf("Manchester City should participate in UCL 901, got %+v", sea.ActiveCups)
	}

	// 7. Advance matchday 1 -> league plays & standings mutate
	wAdv := doJSON(r, "POST", "/api/v1/player/season/advance-day", r2.Token, map[string]any{})
	if wAdv.Code != 200 {
		t.Fatalf("advance-day failed: %d %s", wAdv.Code, wAdv.Body.String())
	}
	var adv struct {
		Matchday  int              `json:"matchday"`
		Standings []StandingsRowV2 `json:"standings"`
	}
	_ = json.Unmarshal(wAdv.Body.Bytes(), &adv)
	if adv.Matchday != 2 {
		t.Fatalf("expected matchday 2, got %d", adv.Matchday)
	}
	playedSum := 0
	for _, row := range adv.Standings {
		playedSum += row.Played
	}
	if playedSum != 20 {
		t.Fatalf("expected 20 total played slots after EPL round 1, got %d", playedSum)
	}
}
