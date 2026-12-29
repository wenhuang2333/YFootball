package main

import (
	"crypto/rand"
	"encoding/json"
	"fmt"
	"math/big"
	mrand "math/rand"
	"net/http"
	"os"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"time"

	"github.com/gin-gonic/gin"
	"golang.org/x/crypto/bcrypt"
)

type PlayerUser struct {
	Username      string                               `json:"username"`
	ClubName      string                               `json:"club_name"`
	LeagueID      string                               `json:"league_id,omitempty"`
	ClubID        string                               `json:"club_id,omitempty"`
	ClubLocked    bool                                 `json:"club_locked,omitempty"`
	PasswordHash  string                               `json:"password_hash"`
	CreatedAt     time.Time                            `json:"created_at"`
	Revision      int                                  `json:"revision"`
	ClubState     map[string]any                       `json:"club_state"`
	ZonePity      int                                  `json:"zone_pity"`
	FiveStarPity  int                                  `json:"five_star_pity"`
	EventProgress map[string]map[string]*StageProgress `json:"event_progress"`
	Receipts      map[string]PlayerReceipt             `json:"receipts"`
}

type StageProgress struct {
	Cleared       bool `json:"cleared"`
	FirstClaimed  bool `json:"first_claimed"`
	RepeatClaimed int  `json:"repeat_claimed"`
	Attempts      int  `json:"attempts"`
	AllClaimed    bool `json:"all_claimed,omitempty"`
}

type PlayerReceipt struct {
	Hash   string    `json:"hash"`
	Result H         `json:"result"`
	At     time.Time `json:"at"`
}

type PlayerSession struct {
	Username string    `json:"username"`
	Until    time.Time `json:"until"`
}

type SeedCard struct {
	ID       int            `json:"id"`
	NameCN   string         `json:"name_cn"`
	NameEN   string         `json:"name_en"`
	ClubCN   string         `json:"club_cn"`
	LeagueCN string         `json:"league_cn"`
	Pos      string         `json:"pos"`
	Zone     string         `json:"zone"`
	Age      int            `json:"age"`
	HeightCm int            `json:"height_cm"`
	WeightKg int            `json:"weight_kg"`
	Foot     string         `json:"foot"`
	OVR      int            `json:"ovr"`
	Star     int            `json:"star"`
	CardFile string         `json:"card_file"`
	Skills   []string       `json:"skills"`
	AITraits []string       `json:"ai_traits"`
	Stats    map[string]int `json:"stats"`
}

var (
	playerNameRe   = regexp.MustCompile(`^[a-zA-Z0-9_.-]{3,32}$`)
	playerAttempts = map[string][]time.Time{}
	normalPoolSeed []SeedCard
)

func initStandardPoolSeed() {
	candidates := []string{
		os.Getenv("STARTER_DB_PATH"),
		"../../YFootball2027Unreal/Content/Data/starter_database.json",
		"../../../YFootball2027Unreal/Content/Data/starter_database.json",
		"data/starter_database.json",
	}
	for _, p := range candidates {
		if p == "" {
			continue
		}
		abs, err := filepath.Abs(p)
		if err != nil {
			continue
		}
		raw, err := os.ReadFile(abs)
		if err != nil {
			continue
		}
		var doc struct {
			Players []SeedCard `json:"players"`
		}
		if json.Unmarshal(raw, &doc) == nil && len(doc.Players) > 0 {
			normalPoolSeed = doc.Players
			return
		}
	}
	// Minimal built-in fallback if running isolated without UE content folder
	zones := []string{"ATT", "MID", "DEF", "GK"}
	posMap := map[string]string{"ATT": "CF", "MID": "CMF", "DEF": "CB", "GK": "GK"}
	for i := 0; i < 40; i++ {
		z := zones[i%4]
		ovr := 64 + (i % 24)
		star := 1 + (ovr-60)/6
		if star > 5 {
			star = 5
		}
		normalPoolSeed = append(normalPoolSeed, SeedCard{
			ID:       i + 1,
			NameCN:   fmt.Sprintf("球员 %s-%02d", z, i+1),
			NameEN:   fmt.Sprintf("Player_%02d", i+1),
			ClubCN:   "星火竞技 FC",
			LeagueCN: "欧洲超级联赛",
			Pos:      posMap[z],
			Zone:     z,
			Age:      20 + i%12,
			HeightCm: 175 + i%20,
			WeightKg: 68 + i%18,
			Foot:     "R",
			OVR:      ovr,
			Star:     star,
			CardFile: fmt.Sprintf("card_%03d.png", (i%10)+1),
			Stats:    map[string]int{"speed": ovr, "dribbling": ovr, "short_pass": ovr, "finishing": ovr - 4, "tackling": ovr - 6, "gk_reflexes": 42},
		})
	}
}

func defaultClubState(clubName string) map[string]any {
	if clubName == "" {
		clubName = "未选定俱乐部"
	}
	return map[string]any{
		"initialized":       false,
		"club_selected":     false,
		"user_club_id":      "",
		"user_league_id":    "",
		"user_club_name_cn": clubName,
		"balance_eur":       int64(380000),
		"stadium_level":     1,
		"season_no":         1,
		"season_year":       2026,
		"calendar_day":      1,
		"matchday":          1,
		"round_index":       0,
		"zone_pity":         0,
		"five_star_pity":    0,
		"active_formation":  0,
	}
}

func ensureDemoPlayerIfLocal() {
	if !localTest() {
		return
	}
	mu.Lock()
	defer mu.Unlock()
	if state.PlayerUsers == nil {
		state.PlayerUsers = map[string]*PlayerUser{}
	}
	dirty := false
	for _, acct := range []struct{ user, pass, club string }{
		{"222", "222", "星火竞技 FC"},
		{"demo", "demo", "星火竞技 FC"},
	} {
		if _, ok := state.PlayerUsers[acct.user]; ok {
			continue
		}
		b, err := bcrypt.GenerateFromPassword([]byte(acct.pass), bcrypt.MinCost)
		if err != nil {
			continue
		}
		state.PlayerUsers[acct.user] = &PlayerUser{
			Username:      acct.user,
			ClubName:      acct.club,
			PasswordHash:  string(b),
			CreatedAt:     time.Now().UTC(),
			Revision:      1,
			ClubState:     defaultClubState(acct.club),
			EventProgress: map[string]map[string]*StageProgress{},
			Receipts:      map[string]PlayerReceipt{},
		}
		dirty = true
	}
	if dirty {
		_ = save()
	}
}

func registerPlayerAPI(g *gin.RouterGroup) {
	g.POST("/auth/register", playerRegister)
	g.POST("/auth/login", playerLogin)
	g.POST("/auth/logout", playerLogout)
	g.GET("/auth/me", playerMe)
	g.GET("/player/state", playerGetState)
	g.PUT("/player/state", playerPutState)
	g.POST("/player/exchange", playerExchange)
	g.POST("/gacha/pull", playerGachaPull)
	g.POST("/events/:id/settle", playerEventSettle)
}

func playerTokenFromHeader(c *gin.Context) string {
	h := c.GetHeader("Authorization")
	if strings.HasPrefix(h, "Bearer ") {
		return strings.TrimSpace(strings.TrimPrefix(h, "Bearer "))
	}
	return ""
}

func requirePlayerLocked(c *gin.Context, now time.Time) (*PlayerUser, string, bool) {
	raw := playerTokenFromHeader(c)
	if raw == "" {
		fail(c, http.StatusUnauthorized, "请先登录游戏账号")
		return nil, "", false
	}
	key := hash("player:" + raw)
	sess, ok := state.PlayerSessions[key]
	if !ok || !sess.Until.After(now) {
		delete(state.PlayerSessions, key)
		fail(c, http.StatusUnauthorized, "登录已过期，请重新登录")
		return nil, "", false
	}
	u := state.PlayerUsers[sess.Username]
	if u == nil {
		delete(state.PlayerSessions, key)
		fail(c, http.StatusUnauthorized, "账号不存在，请重新登录")
		return nil, "", false
	}
	if u.EventProgress == nil {
		u.EventProgress = map[string]map[string]*StageProgress{}
	}
	if u.Receipts == nil {
		u.Receipts = map[string]PlayerReceipt{}
	}
	if u.ClubState == nil {
		u.ClubState = defaultClubState(u.ClubName)
	}
	migrateCardKeys(u.ClubState)
	return u, key, true
}

func issuePlayerSessionLocked(u *PlayerUser, now time.Time) (string, time.Time) {
	tok := id() + id()
	exp := now.Add(72 * time.Hour)
	state.PlayerSessions[hash("player:"+tok)] = PlayerSession{
		Username: u.Username,
		Until:    exp,
	}
	return tok, exp
}

func knownVenue(id string) bool {
	switch id {
	case "old_trafford", "bernabeu", "camp_nou", "munich", "san_siro", "wembley", "maracana":
		return true
	}
	return false
}

func homeVenue(cs map[string]any) string {
	if id, ok := cs["home_venue"].(string); ok && knownVenue(id) {
		return id
	}
	return "old_trafford"
}

func playerRegister(c *gin.Context) {
	var p struct {
		HomeVenue string `json:"home_venue"`
		Username  string `json:"username"`
		Password  string `json:"password"`
		ClubName  string `json:"club_name"`
		LeagueID  string `json:"league_id"`
		ClubID    string `json:"club_id"`
	}
	if err := c.ShouldBindJSON(&p); err != nil {
		fail(c, 400, "注册信息格式不正确")
		return
	}
	if p.HomeVenue == "" {
		p.HomeVenue = "old_trafford"
	}
	if !knownVenue(p.HomeVenue) {
		fail(c, 400, "未知主场")
		return
	}
	uname := strings.ToLower(strings.TrimSpace(p.Username))
	if !playerNameRe.MatchString(uname) {
		fail(c, 400, "账号需为 3–32 位字母、数字、下划线或点号")
		return
	}
	minPass := 8
	if localTest() {
		minPass = 4
	}
	if len(p.Password) < minPass || len(p.Password) > 72 {
		fail(c, 400, fmt.Sprintf("密码长度需为 %d–72 位", minPass))
		return
	}
	club := strings.TrimSpace(p.ClubName)
	if club == "" {
		club = "未选定俱乐部"
	}
	if len([]rune(club)) > 24 {
		fail(c, 400, "俱乐部名称最多 24 个字符")
		return
	}

	cost := 10
	if localTest() {
		cost = bcrypt.MinCost
	}
	pwHash, err := bcrypt.GenerateFromPassword([]byte(p.Password), cost)
	if err != nil {
		fail(c, 500, "密码加密失败")
		return
	}

	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	if _, exists := state.PlayerUsers[uname]; exists {
		fail(c, 409, "该账号已被注册")
		return
	}
	u := &PlayerUser{
		Username:      uname,
		ClubName:      club,
		PasswordHash:  string(pwHash),
		CreatedAt:     now,
		Revision:      1,
		ClubState:     defaultClubState(club),
		EventProgress: map[string]map[string]*StageProgress{},
		Receipts:      map[string]PlayerReceipt{},
	}
	u.ClubState["home_venue"] = p.HomeVenue
	// 可选：注册时直接携带 league_id + club_id 完成选队并锁定
	if strings.TrimSpace(p.LeagueID) != "" && strings.TrimSpace(p.ClubID) != "" {
		if err := bindClubToUserLocked(u, strings.TrimSpace(p.LeagueID), strings.TrimSpace(p.ClubID), p.HomeVenue); err != nil {
			fail(c, 400, err.Error())
			return
		}
	}
	state.PlayerUsers[uname] = u
	migrateCardKeys(u.ClubState)
	tok, exp := issuePlayerSessionLocked(u, now)
	if save() != nil {
		load()
		fail(c, 500, "存档写入失败")
		return
	}
	c.JSON(http.StatusOK, H{
		"token":           tok,
		"expires":         exp,
		"user":            userSummaryH(u),
		"revision":        u.Revision,
		"club_state":      u.ClubState,
		"event_progress":  u.EventProgress,
		"zone_pity":       u.ZonePity,
		"five_star_pity":  u.FiveStarPity,
		"server_now":      now,
		"catalog_version": state.Catalog,
	})
}

func playerLogin(c *gin.Context) {
	var p struct {
		Username string `json:"username"`
		Password string `json:"password"`
	}
	if err := c.ShouldBindJSON(&p); err != nil {
		fail(c, 400, "登录信息格式不正确")
		return
	}
	uname := strings.ToLower(strings.TrimSpace(p.Username))
	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	ip := c.RemoteIP()
	recent := playerAttempts[ip][:0]
	for _, t := range playerAttempts[ip] {
		if now.Sub(t) < time.Minute {
			recent = append(recent, t)
		}
	}
	if len(recent) >= 20 {
		fail(c, 429, "尝试过于频繁，请稍后再试")
		return
	}
	u := state.PlayerUsers[uname]
	if u == nil || bcrypt.CompareHashAndPassword([]byte(u.PasswordHash), []byte(p.Password)) != nil {
		playerAttempts[ip] = append(recent, now)
		fail(c, 401, "账号或密码错误")
		return
	}
	// Garbage collect expired sessions
	for k, s := range state.PlayerSessions {
		if !s.Until.After(now) {
			delete(state.PlayerSessions, k)
		}
	}
	migrateCardKeys(u.ClubState)
	tok, exp := issuePlayerSessionLocked(u, now)
	if save() != nil {
		load()
		fail(c, 500, "会话写入失败")
		return
	}
	c.JSON(http.StatusOK, H{
		"token":           tok,
		"expires":         exp,
		"user":            userSummaryH(u),
		"revision":        u.Revision,
		"club_state":      u.ClubState,
		"event_progress":  u.EventProgress,
		"zone_pity":       u.ZonePity,
		"five_star_pity":  u.FiveStarPity,
		"server_now":      now,
		"catalog_version": state.Catalog,
	})
}

func playerLogout(c *gin.Context) {
	mu.Lock()
	defer mu.Unlock()
	syncState()
	raw := playerTokenFromHeader(c)
	if raw != "" {
		delete(state.PlayerSessions, hash("player:"+raw))
		_ = save()
	}
	c.JSON(http.StatusOK, H{"ok": true})
}

func playerMe(c *gin.Context) {
	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	u, _, ok := requirePlayerLocked(c, now)
	if !ok {
		return
	}
	c.JSON(http.StatusOK, H{
		"user":            userSummaryH(u),
		"revision":        u.Revision,
		"server_now":      now,
		"catalog_version": state.Catalog,
	})
}

func playerGetState(c *gin.Context) {
	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	u, _, ok := requirePlayerLocked(c, now)
	if !ok {
		return
	}
	c.Header("Cache-Control", "no-store")
	c.JSON(http.StatusOK, H{
		"user":            userSummaryH(u),
		"revision":        u.Revision,
		"club_state":      u.ClubState,
		"event_progress":  u.EventProgress,
		"zone_pity":       u.ZonePity,
		"five_star_pity":  u.FiveStarPity,
		"server_now":      now,
		"catalog_version": state.Catalog,
	})
}

func toInt64Any(v any, def int64) int64 {
	switch x := v.(type) {
	case int64:
		return x
	case int:
		return int64(x)
	case float64:
		return int64(x)
	case json.Number:
		if n, err := x.Int64(); err == nil {
			return n
		}
	case string:
		if n, err := strconv.ParseInt(x, 10, 64); err == nil {
			return n
		}
	}
	return def
}

func playerPutState(c *gin.Context) {
	var p struct {
		Revision  int            `json:"revision"`
		ClubState map[string]any `json:"club_state"`
	}
	if err := c.ShouldBindJSON(&p); err != nil || p.ClubState == nil {
		fail(c, 400, "存档数据格式不正确")
		return
	}
	rawCheck, err := json.Marshal(p.ClubState)
	if err != nil || len(rawCheck) > 1<<20 {
		fail(c, 413, "存档体积超过限制")
		return
	}

	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	u, _, ok := requirePlayerLocked(c, now)
	if !ok {
		return
	}
	if p.Revision != 0 && p.Revision != u.Revision {
		fail(c, 409, "云端版本已更新，请重新登录")
		return
	}
	if ifMatch := strings.TrimSpace(c.GetHeader("If-Match")); ifMatch != "" && ifMatch != strconv.Itoa(u.Revision) {
		fail(c, 409, "云端存档已被其他设备更新，请刷新同步")
		return
	}
	// Releasing a player requires a current snapshot. A legacy client may
	// still save tactics, but cannot replace a newer inventory after a draw.
	if !validInventory(u.ClubState, p.ClubState, p.Revision > 0 || c.GetHeader("If-Match") != "") {
		fail(c, 409, "账号球员清单已变化，请重新同步")
		return
	}
	reconcileShirtNumbers(p.ClubState)
	p.ClubState["home_venue"] = careerGround(u.ClubID, homeVenue(u.ClubState))
	mergeFirstWin(u.ClubState, p.ClubState)
	// Visits are server-issued. A normal save can neither grant nor remove one.
	p.ClubState["venue_passes"] = u.ClubState["venue_passes"]
	u.ClubState = p.ClubState
	u.ClubState["initialized"] = true
	if u.ClubLocked && u.ClubID != "" {
		// 俱乐部锁定后禁止客户端篡改所属俱乐部与联赛
		u.ClubState["club_selected"] = true
		u.ClubState["user_club_id"] = u.ClubID
		u.ClubState["user_league_id"] = u.LeagueID
		u.ClubState["user_club_name_cn"] = u.ClubName
	} else {
		u.ClubState["club_selected"] = false
		u.ClubState["club_locked"] = false
		u.ClubState["user_club_id"] = ""
		if cn, ok := p.ClubState["user_club_name_cn"].(string); ok && strings.TrimSpace(cn) != "" && len([]rune(cn)) <= 24 {
			u.ClubName = strings.TrimSpace(cn)
		}
	}
	u.ZonePity = int(toInt64Any(p.ClubState["zone_pity"], int64(u.ZonePity)))
	u.FiveStarPity = int(toInt64Any(p.ClubState["five_star_pity"], int64(u.FiveStarPity)))
	u.Revision++
	if save() != nil {
		load()
		fail(c, 500, "存档保存失败")
		return
	}
	c.JSON(http.StatusOK, H{
		"ok":             true,
		"revision":       u.Revision,
		"club_name":      u.ClubName,
		"first_win_ten":  u.ClubState["first_win_ten"],
		"zone_pity":      u.ZonePity,
		"five_star_pity": u.FiveStarPity,
		"server_now":     now,
	})
}

func cryptoIntn(n int64) int64 {
	if n <= 1 {
		return 0
	}
	v, err := rand.Int(rand.Reader, big.NewInt(n))
	if err != nil {
		return mrand.Int63n(n)
	}
	return v.Int64()
}

func seedMarketValue(ovr, star int) int64 {
	base := 2500.0
	diff := ovr - 58
	if diff > 0 {
		for i := 0; i < diff; i++ {
			base *= 1.135
		}
	}
	mul := 1.0
	if star == 5 {
		mul = 1.35
	} else if star == 4 {
		mul = 1.12
	}
	return int64(base*mul/100.0+0.5) * 100
}

func appendLedger(cs map[string]any, category string, delta, balanceAfter int64, now time.Time) {
	entry := map[string]any{
		"date_str":      now.Format("2006-01-02 15:04"),
		"category":      category,
		"delta_eur":     delta,
		"balance_after": balanceAfter,
	}
	var hist []any
	if existing, ok := cs["ledger_history"].([]any); ok {
		hist = append([]any{entry}, existing...)
	} else {
		hist = []any{entry}
	}
	if len(hist) > 40 {
		hist = hist[:40]
	}
	cs["ledger_history"] = hist
}

func seedCardToMap(c SeedCard) map[string]any {
	mv := seedMarketValue(c.OVR, c.Star)
	stats := c.Stats
	if stats == nil {
		stats = map[string]int{}
	}
	return map[string]any{
		"id":               c.ID,
		"name_cn":          c.NameCN,
		"name_en":          c.NameEN,
		"club_cn":          c.ClubCN,
		"league_cn":        c.LeagueCN,
		"pos":              c.Pos,
		"zone":             c.Zone,
		"age":              c.Age,
		"height_cm":        c.HeightCm,
		"weight_kg":        c.WeightKg,
		"foot":             c.Foot,
		"ovr":              c.OVR,
		"star":             c.Star,
		"series":           "普通",
		"card_file":        c.CardFile,
		"skills":           c.Skills,
		"ai_traits":        c.AITraits,
		"stats":            stats,
		"energy":           100.0,
		"level":            1,
		"fame":             max(80, (c.OVR-55)*90),
		"market_value_eur": mv,
	}
}

func formCardToMap(itemID string, f *Form) map[string]any {
	numID := 700000 + int(cryptoIntn(290000))
	stats := map[string]int{}
	if len(f.V) >= 30 {
		// Map V01..V30 (mapping.go visible order!) accurately into UE5 FPlayerMatchStats keys.
		keys := []string{
			"finishing", "shot_power", "long_shot", "heading", "positioning",
			"short_pass", "long_pass", "through_pass", "crossing", "",
			"ball_control", "dribbling", "", "agility", "speed",
			"burst", "stamina", "strength", "tackling", "marking",
			"interception", "", "gk_reach", "gk_reflexes", "gk_awareness",
			"", "foot_power", "def_awareness", "def_engagement", "gk_saving",
		}
		for i, k := range keys {
			if k == "" {
				continue
			}
			stats[k] = int(f.V[i] + 0.5)
		}
		stats["first_touch"] = int(f.V[10] + 0.5)
		stats["balance"] = int(f.V[13] + 0.5)
		stats["jumping"] = int(f.V[3] + 0.5)
		stats["sliding"] = int(f.V[18] + 0.5)
		stats["vision"] = int(f.V[7] + 0.5)
		stats["gk_catching"] = int(f.V[29] + 0.5)
	}
	return map[string]any{
		"id":               numID,
		"server_card_id":   itemID,
		"name_cn":          f.Name,
		"name_en":          f.English,
		"club_cn":          f.Club,
		"league_cn":        f.Series,
		"pos":              f.Pos,
		"zone":             f.Zone,
		"age":              f.Age,
		"height_cm":        f.Height,
		"weight_kg":        f.Weight,
		"foot":             f.Foot,
		"ovr":              f.OVR,
		"star":             f.Stars,
		"series":           f.Series,
		"card_file":        "",
		"art_key":          f.Asset,
		"skills":           f.Innate,
		"ai_traits":        f.AI,
		"stats":            stats,
		"energy":           100.0,
		"level":            1,
		"fame":             max(200, (f.OVR-55)*90),
		"market_value_eur": int64(max(10000, f.ValueEUR)),
	}
}

func playerGachaPull(c *gin.Context) {
	var p struct {
		FreeOnly       bool   `json:"free_only"`
		PoolID         string `json:"pool_id"`
		Count          int    `json:"count"`
		Zone           string `json:"zone"` // ATT | MID | DEF | GK
		IdempotencyKey string `json:"idempotency_key"`
	}
	if err := c.ShouldBindJSON(&p); err != nil {
		fail(c, 400, "招募请求格式错误")
		return
	}
	if p.PoolID == "" {
		p.PoolID = "normal"
	}
	if p.Count != 1 && p.Count != 10 {
		fail(c, 400, "仅支持单抽或十抽")
		return
	}
	if p.IdempotencyKey == "" {
		p.IdempotencyKey = c.GetHeader("X-Idempotency-Key")
	}

	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	u, _, ok := requirePlayerLocked(c, now)
	if !ok {
		return
	}

	reqHash := hash("gacha", p.PoolID, p.Count, p.Zone)
	if p.FreeOnly {
		reqHash = hash(reqHash, "free")
	}
	if p.IdempotencyKey != "" {
		if prev, exists := u.Receipts[p.IdempotencyKey]; exists {
			if prev.Hash != reqHash {
				fail(c, 409, "请求键冲突，请重试")
				return
			}
			c.JSON(http.StatusOK, prev.Result)
			return
		}
	}

	cs := u.ClubState
	balance := toInt64Any(cs["balance_eur"], 380000)
	ownedRaw, _ := cs["owned_players"].([]any)
	free := p.PoolID == "normal" && p.Count == 10 && cs["first_win_ten"] == "ready"
	if p.FreeOnly && !free {
		fail(c, 409, "首胜十连已使用或尚未到账，请同步存档")
		return
	}

	applyOwned := func(cardMap map[string]any) (bool, int64) {
		cid := toInt64Any(cardMap["id"], 0)
		sid, _ := cardMap["server_card_id"].(string)
		for idx, existing := range ownedRaw {
			em, ok := existing.(map[string]any)
			if !ok {
				continue
			}
			esid, _ := em["server_card_id"].(string)
			match := (sid != "" && esid == sid) || (sid == "" && esid == "" && cid > 0 && toInt64Any(em["id"], -1) == cid && em["name_cn"] == cardMap["name_cn"])
			if match {
				mv := toInt64Any(cardMap["market_value_eur"], 16000)
				refund := max(int64(1500), mv/8)
				curOVR := int(toInt64Any(em["ovr"], 70))
				curLvl := int(toInt64Any(em["level"], 1))
				em["ovr"] = min(99, curOVR+1)
				em["level"] = min(30, curLvl+1)
				ownedRaw[idx] = em
				return true, refund
			}
		}
		ownedRaw = append(ownedRaw, cardMap)
		return false, 0
	}

	results := []H{}
	if p.PoolID == "normal" {
		cost := int64(10000)
		if p.Count == 10 {
			cost = 90000
			if free {
				cost = 0
			}
		}
		if !free && balance < cost {
			fail(c, 400, "余额不足")
			return
		}
		if free {
			cs["first_win_ten"] = "spent"
		}
		targetZone := strings.ToUpper(p.Zone)
		if targetZone != "ATT" && targetZone != "MID" && targetZone != "DEF" && targetZone != "GK" {
			targetZone = "ATT"
		}
		balance -= cost
		appendLedger(cs, fmt.Sprintf("普通卡池%d连抽 %s", p.Count, targetZone), -cost, balance, now)
		zones := []string{"ATT", "MID", "DEF", "GK"}

		for i := 0; i < p.Count; i++ {
			var rolledZone string
			zonePityHit := false
			if u.ZonePity >= 9 {
				rolledZone = targetZone
				zonePityHit = true
			} else {
				if cryptoIntn(100) < 34 {
					rolledZone = targetZone
				} else {
					rolledZone = zones[cryptoIntn(4)]
				}
			}
			if rolledZone == targetZone {
				u.ZonePity = 0
			} else {
				u.ZonePity++
			}

			fiveChance := int64(45) // 4.5% out of 1000
			if u.FiveStarPity >= 39 {
				fiveChance = 1000
			} else if u.FiveStarPity >= 30 {
				fiveChance = 140
			}
			sRoll := cryptoIntn(1000)
			star := 2
			fivePityHit := false
			if sRoll < fiveChance {
				star = 5
				if u.FiveStarPity >= 39 {
					fivePityHit = true
				}
				u.FiveStarPity = 0
			} else {
				u.FiveStarPity++
				rem := sRoll - fiveChance
				if rem < 160 {
					star = 4
				} else if rem < 480 {
					star = 3
				} else if rem < 800 {
					star = 2
				} else {
					star = 1
				}
			}

			var cands []SeedCard
			for _, sc := range normalPoolSeed {
				if sc.Zone == rolledZone && sc.Star == star {
					cands = append(cands, sc)
				}
			}
			if len(cands) == 0 {
				for _, sc := range normalPoolSeed {
					if sc.Zone == rolledZone {
						cands = append(cands, sc)
					}
				}
			}
			if len(cands) == 0 {
				cands = normalPoolSeed
			}
			drawn := cands[cryptoIntn(int64(len(cands)))]
			cm := seedCardToMap(drawn)
			isDup, refundEur := applyOwned(cm)
			if isDup && refundEur > 0 {
				balance += refundEur
				appendLedger(cs, fmt.Sprintf("重复卡补偿 %s", drawn.NameCN), refundEur, balance, now)
			}
			results = append(results, H{
				"player":                   cm,
				"is_duplicate":             isDup,
				"triggered_zone_pity":      zonePityHit,
				"triggered_five_star_pity": fivePityHit,
				"duplicate_refund_eur":     refundEur,
			})
		}
	} else {
		// Limited pool authoritative exact U = 10,000,000 draw (Doc 27).
		it := state.Items[p.PoolID]
		if it == nil || it.Kind != "pools" || it.Disabled || it.Ended || len(it.Versions) == 0 {
			fail(c, 404, "限时卡池不存在或已下线")
			return
		}
		if it.Paused {
			fail(c, 409, "该限时卡池当前已暂停")
			return
		}
		v := it.Versions[len(it.Versions)-1]
		if now.Before(v.Start) || !now.Before(v.End) {
			fail(c, 409, "该限时卡池不在开放时间内")
			return
		}
		cost := v.Price
		if p.Count == 10 {
			if v.Ten > 0 {
				cost = v.Ten
			} else {
				cost = v.Price * 10
			}
		}
		if balance < cost {
			fail(c, 400, "余额不足")
			return
		}
		balance -= cost
		appendLedger(cs, fmt.Sprintf("限时卡池 %s %d连抽", v.Name, p.Count), -cost, balance, now)

		targetUnits := int64(0)
		for _, t := range v.Targets {
			targetUnits += int64(t.Units)
		}
		ordWeight := int64(0)
		for _, o := range v.Ordinary {
			ordWeight += int64(o.Units)
		}
		remUnits := int64(10000000) - targetUnits

		for i := 0; i < p.Count; i++ {
			roll := cryptoIntn(10000000)
			var pickedID string
			var pickedForm *Form
			acc := int64(0)
			for _, t := range v.Targets {
				acc += int64(t.Units)
				if roll < acc {
					pickedID = t.ID
					pickedForm = card(t)
					break
				}
			}
			if pickedForm == nil && len(v.Ordinary) > 0 && ordWeight > 0 && remUnits > 0 {
				ordRoll := cryptoIntn(ordWeight)
				oAcc := int64(0)
				for _, o := range v.Ordinary {
					oAcc += int64(o.Units)
					if ordRoll < oAcc {
						pickedID = o.ID
						pickedForm = card(o)
						break
					}
				}
			}
			if pickedForm == nil {
				fail(c, 500, "卡池配置异常，已取消本次招募")
				return
			}
			cm := formCardToMap(pickedID, pickedForm)
			isDup, refundEur := applyOwned(cm)
			if isDup && refundEur > 0 {
				balance += refundEur
				appendLedger(cs, fmt.Sprintf("重复卡补偿 (%s)", pickedForm.Name), refundEur, balance, now)
			}
			results = append(results, H{
				"player":                   cm,
				"is_duplicate":             isDup,
				"triggered_zone_pity":      false,
				"triggered_five_star_pity": false,
				"duplicate_refund_eur":     refundEur,
			})
		}
	}

	cs["balance_eur"] = balance
	cs["owned_players"] = ownedRaw
	cs["zone_pity"] = u.ZonePity
	cs["five_star_pity"] = u.FiveStarPity
	u.ClubState = cs
	u.Revision++

	resp := H{
		"ok":             true,
		"pool_id":        p.PoolID,
		"count":          p.Count,
		"results":        results,
		"balance_eur":    balance,
		"first_win_ten":  cs["first_win_ten"],
		"zone_pity":      u.ZonePity,
		"five_star_pity": u.FiveStarPity,
		"revision":       u.Revision,
		"server_now":     now,
	}
	if p.IdempotencyKey != "" {
		u.Receipts[p.IdempotencyKey] = PlayerReceipt{Hash: reqHash, Result: resp, At: now}
	}
	if save() != nil {
		load()
		fail(c, 500, "招募结算写入失败，请重试")
		return
	}
	c.JSON(http.StatusOK, resp)
}

// A shoot-out decides the result, never goals scored, margin or clean sheets.
type eventShootout struct {
	For     *int `json:"for"`
	Against *int `json:"against"`
}

func playerEventSettle(c *gin.Context) {
	eventID := c.Param("id")
	var p struct {
		StageID        string         `json:"stage_id"`
		GoalsFor       int            `json:"goals_for"`
		GoalsAgainst   int            `json:"goals_against"`
		Shootout       *eventShootout `json:"shootout,omitempty"`
		Completed      bool           `json:"completed"`
		IdempotencyKey string         `json:"idempotency_key"`
	}
	if err := c.ShouldBindJSON(&p); err != nil || p.StageID == "" {
		fail(c, 400, "结算请求格式不正确")
		return
	}
	if p.IdempotencyKey == "" {
		p.IdempotencyKey = c.GetHeader("X-Idempotency-Key")
	}

	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	u, _, ok := requirePlayerLocked(c, now)
	if !ok {
		return
	}
	reqHash := hash("event_settle", eventID, p.StageID, p.GoalsFor, p.GoalsAgainst, p.Completed)
	if p.GoalsFor < 0 || p.GoalsAgainst < 0 {
		fail(c, 400, "比分无效")
		return
	}
	won, lost := p.GoalsFor > p.GoalsAgainst, p.GoalsFor < p.GoalsAgainst
	if pk := p.Shootout; pk != nil {
		if !p.Completed || p.GoalsFor != p.GoalsAgainst || pk.For == nil || pk.Against == nil {
			fail(c, 400, "点球决胜需要已完成的平局及双方的点球比分")
			return
		}
		a, b := *pk.For, *pk.Against
		high, low := a, b
		if high < low {
			high, low = low, high
		}
		// The series stops as soon as a team is out of reach. After
		// five kicks each, only one goal can separate the teams.
		if low < 0 || high == low || high-low > 3 || (high == 5 && high-low > 2) || (high > 5 && high-low != 1) {
			fail(c, 400, "无效的点球决胜比分")
			return
		}
		won, lost = a > b, a < b
		reqHash = hash("event_shootout", reqHash, a, b)
	}
	if p.IdempotencyKey != "" {
		if prev, exists := u.Receipts[p.IdempotencyKey]; exists {
			if prev.Hash != reqHash {
				fail(c, 409, "请求键冲突")
				return
			}
			c.JSON(http.StatusOK, prev.Result)
			return
		}
	}

	it := state.Items[eventID]
	if it == nil || it.Kind != "events" || it.Disabled || len(it.Versions) == 0 {
		fail(c, 404, "活动不存在或已下线")
		return
	}
	v := it.Versions[len(it.Versions)-1]
	if now.Before(v.Start) {
		fail(c, 409, "活动尚未开放")
		return
	}
	if it.Ended {
		fail(c, 409, "活动已结束")
		return
	}
	var st *Stage
	for i := range v.Stages {
		if v.Stages[i].ID == p.StageID {
			st = &v.Stages[i]
			break
		}
	}
	if st == nil {
		fail(c, 404, "关卡不存在")
		return
	}
	evProg := u.EventProgress[eventID]
	if evProg == nil {
		evProg = map[string]*StageProgress{}
		u.EventProgress[eventID] = evProg
	}
	// Check prereqs
	for _, reqID := range st.Requires {
		if evProg[reqID] == nil || !evProg[reqID].Cleared {
			fail(c, 409, "前置关卡尚未通关")
			return
		}
	}
	sp := evProg[st.ID]
	if sp == nil {
		sp = &StageProgress{}
		evProg[st.ID] = sp
	}
	if st.Attempts > 0 && sp.Attempts >= st.Attempts {
		fail(c, 409, "已达本关最大挑战次数")
		return
	}
	sp.Attempts++

	passed := p.Completed
	if st.Condition == "获胜" && !won {
		passed = false
	} else if st.Condition == "不败" && lost {
		passed = false
	}
	if st.Goals > 0 && p.GoalsFor < st.Goals {
		passed = false
	}
	if st.Margin > 0 && (p.GoalsFor-p.GoalsAgainst) < st.Margin {
		passed = false
	}
	if st.Against != nil && p.GoalsAgainst > *st.Against {
		passed = false
	}

	rewardEur := int64(0)
	firstNow := false
	repeatNow := false
	allNow := false
	if passed {
		sp.Cleared = true
		if !sp.FirstClaimed {
			sp.FirstClaimed = true
			firstNow = true
			rewardEur += int64(st.First)
		} else if sp.RepeatClaimed < st.Limit {
			sp.RepeatClaimed++
			repeatNow = true
			rewardEur += int64(st.Repeat)
		}
		// Check all-clear bonus once across event
		allCleared := true
		alreadyAll := false
		for _, s := range v.Stages {
			pg := evProg[s.ID]
			if pg == nil || !pg.Cleared {
				allCleared = false
			}
			if pg != nil && pg.AllClaimed {
				alreadyAll = true
			}
		}
		if allCleared && !alreadyAll {
			sp.AllClaimed = true
			allNow = true
			rewardEur += int64(v.Bonus)
		}
	}

	cs := u.ClubState
	if won && p.Completed && (cs["first_win_ten"] == nil || cs["first_win_ten"] == "") && toInt64Any(cs["total_matches_won"], 0) == 0 {
		cs["first_win_ten"] = "ready"
	}
	balance := toInt64Any(cs["balance_eur"], 380000) + rewardEur
	cs["balance_eur"] = balance
	if rewardEur > 0 {
		appendLedger(cs, fmt.Sprintf("活动奖励 %s · %s", v.Name, st.Name), rewardEur, balance, now)
	}
	u.ClubState = cs
	u.Revision++

	// Keep receipts immutable when later matches mutate the same live stage.
	// StageProgress contains only value fields.
	progress := make(map[string]StageProgress, len(evProg))
	for key, stage := range evProg {
		if stage != nil {
			progress[key] = *stage
		}
	}

	resp := H{
		"ok":             true,
		"event_id":       eventID,
		"stage_id":       st.ID,
		"passed":         passed,
		"first_clear":    firstNow,
		"repeat_reward":  repeatNow,
		"all_clear":      allNow,
		"reward_eur":     rewardEur,
		"balance_eur":    balance,
		"first_win_ten":  cs["first_win_ten"],
		"stage_progress": progress[p.StageID],
		"event_progress": progress,
		"revision":       u.Revision,
		"server_now":     now,
	}
	if p.IdempotencyKey != "" {
		u.Receipts[p.IdempotencyKey] = PlayerReceipt{Hash: reqHash, Result: resp, At: now}
	}
	if save() != nil {
		load()
		fail(c, 500, "活动结算写入失败")
		return
	}
	c.JSON(http.StatusOK, resp)
}
