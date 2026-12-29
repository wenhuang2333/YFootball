package main

import (
	"encoding/json"
	"fmt"
	"math"
	"net/http"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"time"

	"github.com/gin-gonic/gin"
)

type LeagueV2 struct {
	LeagueID      string         `json:"league_id"`
	NameCN        string         `json:"name_cn"`
	ShortCN       string         `json:"short_cn"`
	NameEN        string         `json:"name_en"`
	Country       string         `json:"country"`
	CountryCode   string         `json:"country_code"`
	Continent     string         `json:"continent"`
	Tier          int            `json:"tier"`
	SubID         string         `json:"sub_id"`
	TopID         string         `json:"top_id"`
	TeamCount     int            `json:"team_count"`
	Matchdays     int            `json:"matchdays"`
	AutoRel       int            `json:"auto_rel"`
	RelPlayoff    bool           `json:"rel_playoff"`
	AutoPro       int            `json:"auto_pro"`
	ProPlayoff    []int          `json:"pro_playoff"`
	UCLSpots      int            `json:"ucl_spots"`
	UELSpots      int            `json:"uel_spots"`
	UECLSpots     int            `json:"uecl_spots"`
	ACLEliteSpots int            `json:"acl_elite_spots"`
	ACL2Spots     int            `json:"acl2_spots"`
	Cadence       string         `json:"cadence"`
	UECrest       string         `json:"ue_crest"`
	Stats         map[string]any `json:"stats"`
}

type ClubV2 struct {
	TeamID           string  `json:"team_id"`
	NameCN           string  `json:"name_cn"`
	NameEN           string  `json:"name_en"`
	LeagueID         string  `json:"league_id"`
	LeagueCN         string  `json:"league_cn"`
	OrigLeagueID     string  `json:"orig_league_id"`
	UECrest          string  `json:"ue_crest"`
	SquadCount       int     `json:"squad_count"`
	SquadMeanOVR     float64 `json:"squad_mean_ovr"`
	Best11OVR        float64 `json:"best11_ovr"`
	StarRating       int     `json:"star_rating"`
	RosterStatus     string  `json:"roster_status"`
	IsPlaceholder    bool    `json:"is_placeholder"`
	Season1CompBadge string  `json:"season1_comp_badge"`
	Selectable       bool    `json:"selectable"`
}

type RosterPlayerV2 struct {
	ID              int            `json:"id"`
	TeamID          string         `json:"team_id"`
	NameCN          string         `json:"name_cn"`
	NameEN          string         `json:"name_en"`
	ClubCN          string         `json:"club_cn"`
	LeagueCN        string         `json:"league_cn"`
	Pos             string         `json:"pos"`
	Zone            string         `json:"zone"`
	Age             int            `json:"age"`
	HeightCm        int            `json:"height_cm"`
	WeightKg        int            `json:"weight_kg"`
	Foot            string         `json:"foot"`
	OVR             int            `json:"ovr"`
	Star            int            `json:"star"`
	Skills          []string       `json:"skills"`
	AITraits        []string       `json:"ai_traits"`
	Stats           map[string]int `json:"stats"`
	CardFile        string         `json:"card_file"`
	IsPlaceholder   bool           `json:"is_placeholder"`
	PlaceholderNote string         `json:"placeholder_note,omitempty"`
}

type LeagueRoundV2 struct {
	Round    int        `json:"round"`
	Name     string     `json:"name"`
	Matchday int        `json:"matchday"`
	Matches  [][]string `json:"matches"`
}

type CupRoundV2 struct {
	Round    int        `json:"round"`
	Name     string     `json:"name"`
	Stage    string     `json:"stage"`
	Matchday int        `json:"matchday"`
	Matches  [][]string `json:"matches"`
}

type CupV2 struct {
	CompID      string       `json:"comp_id"`
	NameCN      string       `json:"name_cn"`
	NameEN      string       `json:"name_en"`
	Country     string       `json:"country"`
	Type        string       `json:"type"`
	Mode        string       `json:"mode"`
	TeamCount   int          `json:"team_count"`
	Teams       []string     `json:"teams"`
	EastTeams   []string     `json:"east_teams"`
	WestTeams   []string     `json:"west_teams"`
	RoundsCount int          `json:"rounds_count"`
	Format      string       `json:"format"`
	UECrest     string       `json:"ue_crest"`
	Rounds      []CupRoundV2 `json:"rounds"`
}

type StandingsRowV2 struct {
	TeamID string `json:"team_id"`
	NameCN string `json:"name_cn"`
	Played int    `json:"played"`
	Won    int    `json:"won"`
	Drawn  int    `json:"drawn"`
	Lost   int    `json:"lost"`
	GF     int    `json:"gf"`
	GA     int    `json:"ga"`
	Points int    `json:"points"`
	Zone   string `json:"zone,omitempty"`
}

type SeasonPairRule struct {
	TopID string
	SubID string
}

var (
	leaguesV2     []LeagueV2
	leaguesV2Map  = map[string]LeagueV2{}
	clubsV2       []ClubV2
	clubsV2Map    = map[string]ClubV2{}
	rostersV2Map  = map[string][]RosterPlayerV2{}
	cupsV2        []CupV2
	cupsV2Map     = map[string]CupV2{}
	leagueSchedV2 = map[string][]LeagueRoundV2{}
	maxMatchdayV2 = 91
	crestRootV2   string
	qual2026V2    = map[string][]string{}
)

func resolveUEContentPath(rel string) string {
	candidates := []string{
		os.Getenv("YF_UE_CONTENT_DIR"),
		"../../YFootball2027Unreal/Content",
		"../../../YFootball2027Unreal/Content",
		"YFootball2027Unreal/Content",
	}
	for _, base := range candidates {
		if base == "" {
			continue
		}
		p := filepath.Join(base, rel)
		if abs, err := filepath.Abs(p); err == nil {
			if _, err := os.Stat(abs); err == nil {
				return abs
			}
		}
	}
	return ""
}

func initLeagueV2Catalog() {
	catPath := resolveUEContentPath("Data/clubs_catalog.json")
	if catPath != "" {
		if raw, err := os.ReadFile(catPath); err == nil {
			var doc struct {
				Leagues        []LeagueV2          `json:"leagues"`
				Clubs          []ClubV2            `json:"clubs"`
				Qualifications map[string][]string `json:"qualifications_2026_27"`
			}
			if json.Unmarshal(raw, &doc) == nil {
				leaguesV2 = doc.Leagues
				clubsV2 = doc.Clubs
				qual2026V2 = doc.Qualifications
				leaguesV2Map = map[string]LeagueV2{}
				for _, l := range leaguesV2 {
					leaguesV2Map[l.LeagueID] = l
				}
				clubsV2Map = map[string]ClubV2{}
				for _, c := range clubsV2 {
					clubsV2Map[c.TeamID] = c
				}
			}
		}
	}

	rosPath := resolveUEContentPath("Data/club_rosters.json")
	if rosPath != "" {
		if raw, err := os.ReadFile(rosPath); err == nil {
			var doc struct {
				Rosters map[string][]RosterPlayerV2 `json:"rosters"`
			}
			if json.Unmarshal(raw, &doc) == nil {
				rostersV2Map = doc.Rosters
			}
		}
	}

	schedPath := resolveUEContentPath("Data/season_schedules_v2.json")
	if schedPath != "" {
		if raw, err := os.ReadFile(schedPath); err == nil {
			var doc struct {
				MaxMatchday     int                        `json:"max_matchday"`
				LeagueSchedules map[string][]LeagueRoundV2 `json:"league_schedules"`
				Cups            []CupV2                    `json:"cups"`
			}
			if json.Unmarshal(raw, &doc) == nil {
				if doc.MaxMatchday > 0 {
					maxMatchdayV2 = doc.MaxMatchday
				}
				leagueSchedV2 = doc.LeagueSchedules
				cupsV2 = doc.Cups
				cupsV2Map = map[string]CupV2{}
				for _, cp := range cupsV2 {
					cupsV2Map[cp.CompID] = cp
				}
			}
		}
	}

	crestRootV2 = resolveUEContentPath("UI/Crests")
}

func registerLeagueV2API(g *gin.RouterGroup) {
	g.GET("/leagues", apiListLeaguesV2)
	g.GET("/leagues/:id/clubs", apiListLeagueClubsV2)
	g.GET("/clubs/:id", apiGetClubV2)
	g.GET("/competitions", apiListCompetitionsV2)
	g.GET("/static/clubs/:id", apiStaticClubCrest)
	g.GET("/static/leagues/:id", apiStaticLeagueCrest)

	g.POST("/player/select-club", playerSelectClub)
	g.POST("/player/reset-club", playerResetClub)
	g.GET("/player/season", playerGetSeason)
	g.POST("/player/season/advance-day", playerAdvanceMatchday)
}

func apiStaticClubCrest(c *gin.Context) {
	if crestRootV2 == "" {
		c.Status(404)
		return
	}
	id := strings.TrimSuffix(filepath.Base(c.Param("id")), ".png")
	id = strings.TrimSuffix(id, ".webp")
	p := filepath.Join(crestRootV2, "clubs", id+".png")
	if _, err := os.Stat(p); err != nil {
		c.Status(404)
		return
	}
	c.Header("Cache-Control", "public, max-age=86400")
	c.File(p)
}

func apiStaticLeagueCrest(c *gin.Context) {
	if crestRootV2 == "" {
		c.Status(404)
		return
	}
	id := strings.TrimSuffix(filepath.Base(c.Param("id")), ".png")
	id = strings.TrimSuffix(id, ".webp")
	p := filepath.Join(crestRootV2, "leagues", id+".png")
	if _, err := os.Stat(p); err != nil {
		c.Status(404)
		return
	}
	c.Header("Cache-Control", "public, max-age=86400")
	c.File(p)
}

func apiListLeaguesV2(c *gin.Context) {
	includeAll := c.Query("all") == "1"
	out := []H{}
	for _, l := range leaguesV2 {
		if !includeAll && l.Tier != 1 {
			continue
		}
		out = append(out, H{
			"league_id":       l.LeagueID,
			"name_cn":         l.NameCN,
			"short_cn":        l.ShortCN,
			"name_en":         l.NameEN,
			"country":         l.Country,
			"country_code":    l.CountryCode,
			"continent":       l.Continent,
			"tier":            l.Tier,
			"sub_id":          l.SubID,
			"top_id":          l.TopID,
			"team_count":      l.TeamCount,
			"matchdays":       l.Matchdays,
			"auto_rel":        l.AutoRel,
			"rel_playoff":     l.RelPlayoff,
			"auto_pro":        l.AutoPro,
			"pro_playoff":     l.ProPlayoff,
			"ucl_spots":       l.UCLSpots,
			"uel_spots":       l.UELSpots,
			"uecl_spots":      l.UECLSpots,
			"acl_elite_spots": l.ACLEliteSpots,
			"acl2_spots":      l.ACL2Spots,
			"cadence":         l.Cadence,
			"logo_url":        fmt.Sprintf("/api/v1/static/leagues/%s.png", l.LeagueID),
			"stats":           l.Stats,
		})
	}
	c.JSON(http.StatusOK, H{"items": out, "total": len(out)})
}

func apiListLeagueClubsV2(c *gin.Context) {
	lid := c.Param("id")
	l, ok := leaguesV2Map[lid]
	if !ok {
		fail(c, 404, "未找到该联赛")
		return
	}
	out := []H{}
	for _, cl := range clubsV2 {
		if cl.LeagueID != lid {
			continue
		}
		out = append(out, H{
			"team_id":            cl.TeamID,
			"name_cn":            cl.NameCN,
			"name_en":            cl.NameEN,
			"league_id":          cl.LeagueID,
			"league_cn":          cl.LeagueCN,
			"logo_url":           fmt.Sprintf("/api/v1/static/clubs/%s.png", cl.TeamID),
			"squad_count":        cl.SquadCount,
			"squad_mean_ovr":     cl.SquadMeanOVR,
			"best11_ovr":         cl.Best11OVR,
			"star_rating":        cl.StarRating,
			"roster_status":      cl.RosterStatus,
			"is_placeholder":     cl.IsPlaceholder,
			"season1_comp_badge": cl.Season1CompBadge,
			"selectable":         cl.Selectable,
		})
	}
	sort.Slice(out, func(i, j int) bool {
		return out[i]["best11_ovr"].(float64) > out[j]["best11_ovr"].(float64)
	})
	c.JSON(http.StatusOK, H{"league": l, "items": out, "total": len(out)})
}

func apiGetClubV2(c *gin.Context) {
	tid := c.Param("id")
	cl, ok := clubsV2Map[tid]
	if !ok {
		fail(c, 404, "未找到该俱乐部")
		return
	}
	roster := rostersV2Map[tid]
	c.JSON(http.StatusOK, H{
		"club":     cl,
		"logo_url": fmt.Sprintf("/api/v1/static/clubs/%s.png", cl.TeamID),
		"roster":   roster,
	})
}

func apiListCompetitionsV2(c *gin.Context) {
	out := []H{}
	for _, cp := range cupsV2 {
		out = append(out, H{
			"comp_id":      cp.CompID,
			"name_cn":      cp.NameCN,
			"name_en":      cp.NameEN,
			"country":      cp.Country,
			"type":         cp.Type,
			"mode":         cp.Mode,
			"team_count":   cp.TeamCount,
			"rounds_count": cp.RoundsCount,
			"format":       cp.Format,
			"logo_url":     fmt.Sprintf("/api/v1/static/leagues/%s.png", cp.CompID),
			"teams":        cp.Teams,
		})
	}
	c.JSON(http.StatusOK, H{"items": out, "total": len(out)})
}

func zoneLabelForRank(l LeagueV2, rank int) string {
	if l.Tier == 1 {
		if l.UCLSpots > 0 {
			if rank <= l.UCLSpots {
				return "UCL"
			}
			if rank <= l.UCLSpots+l.UELSpots {
				return "UEL"
			}
			if rank <= l.UCLSpots+l.UELSpots+l.UECLSpots {
				return "UECL"
			}
		}
		if l.ACLEliteSpots > 0 {
			if rank <= l.ACLEliteSpots {
				return "ACLE"
			}
			if rank <= l.ACLEliteSpots+l.ACL2Spots {
				return "ACL2"
			}
		}
		if rank > l.TeamCount-l.AutoRel {
			return "REL"
		}
		if l.RelPlayoff && rank == l.TeamCount-l.AutoRel {
			return "REL_PLAYOFF"
		}
		return ""
	}
	// Tier 2
	if rank <= l.AutoPro {
		return "PRO"
	}
	if len(l.ProPlayoff) == 2 && rank >= l.ProPlayoff[0] && rank <= l.ProPlayoff[1] {
		return "PRO_PLAYOFF"
	}
	return ""
}

func buildInitialClubStateForSelection(cl ClubV2, l LeagueV2, roster []RosterPlayerV2) map[string]any {
	owned := make([]any, 0, len(roster))
	for _, p := range roster {
		owned = append(owned, map[string]any{
			"id":               p.ID,
			"team_id":          p.TeamID,
			"name_cn":          p.NameCN,
			"name_en":          p.NameEN,
			"club_cn":          p.ClubCN,
			"league_cn":        p.LeagueCN,
			"pos":              p.Pos,
			"zone":             p.Zone,
			"age":              p.Age,
			"height_cm":        p.HeightCm,
			"weight_kg":        p.WeightKg,
			"foot":             p.Foot,
			"ovr":              p.OVR,
			"base_ovr":         p.OVR,
			"star":             p.Star,
			"level":            1,
			"exp":              0,
			"max_level":        10 + 5*p.Star,
			"skill_points":     0,
			"card_file":        p.CardFile,
			"skills":           p.Skills,
			"ai_traits":        p.AITraits,
			"stats":            p.Stats,
			"is_placeholder":   p.IsPlaceholder,
			"placeholder_note": p.PlaceholderNote,
		})
	}
	// 统一初始资金、工资与设施等级（按用户决策 A9）
	standings := map[string][]StandingsRowV2{}
	for _, lg := range leaguesV2 {
		rows := []StandingsRowV2{}
		for _, c := range clubsV2 {
			if c.LeagueID == lg.LeagueID {
				rows = append(rows, StandingsRowV2{TeamID: c.TeamID, NameCN: c.NameCN})
			}
		}
		sort.Slice(rows, func(i, j int) bool { return rows[i].TeamID < rows[j].TeamID })
		standings[lg.LeagueID] = rows
	}
	activeCups := []string{}
	for _, cp := range cupsV2 {
		for _, tid := range cp.Teams {
			if tid == cl.TeamID {
				activeCups = append(activeCups, cp.CompID)
				break
			}
		}
	}
	return map[string]any{
		"initialized":       true,
		"club_selected":     true,
		"club_locked":       true,
		"first_win_ten":     "",
		"user_club_id":      cl.TeamID,
		"user_league_id":    l.LeagueID,
		"user_club_name_cn": cl.NameCN,
		"user_league_cn":    l.NameCN,
		"user_comp_badge":   cl.Season1CompBadge,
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
		"active_cups":       activeCups,
		"standings":         standings,
		"owned_players":     owned,
		"season_log":        []string{},
	}
}

func bindClubToUserLocked(u *PlayerUser, leagueID, clubID, choice string) error {
	l, ok := leaguesV2Map[leagueID]
	if !ok || l.Tier != 1 {
		return fmt.Errorf("请选择五大联赛或中超联赛（可选：113/119/116/110/122/130）")
	}
	cl, ok := clubsV2Map[clubID]
	if !ok || cl.LeagueID != leagueID || !cl.Selectable {
		return fmt.Errorf("所选俱乐部不属于该联赛或不可选")
	}
	if choice == "" {
		choice = homeVenue(u.ClubState)
	}
	if !knownVenue(choice) {
		return fmt.Errorf("未知主场")
	}
	squad, err := starterSquad()
	if err != nil {
		return err
	}
	u.LeagueID = l.LeagueID
	u.ClubID = cl.TeamID
	u.ClubName = cl.NameCN
	u.ClubLocked = true
	venue := careerGround(clubID, choice)
	initial := buildInitialClubStateForSelection(cl, l, squad)
	mergeFirstWin(u.ClubState, initial)
	u.ClubState = initial
	u.ClubState["home_venue"] = venue
	u.ZonePity = 0
	u.FiveStarPity = 0
	u.Revision++
	return nil
}

func playerSelectClub(c *gin.Context) {
	var p struct {
		HomeVenue string `json:"home_venue"`
		LeagueID  string `json:"league_id"`
		ClubID    string `json:"club_id"`
	}
	if err := c.ShouldBindJSON(&p); err != nil {
		fail(c, 400, "选队参数格式不正确")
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
	if u.ClubLocked && u.ClubID != "" {
		fail(c, 409, "本存档已绑定俱乐部并锁定；如需更换球队，请新建账号或先重置存档")
		return
	}
	if err := bindClubToUserLocked(u, strings.TrimSpace(p.LeagueID), strings.TrimSpace(p.ClubID), p.HomeVenue); err != nil {
		fail(c, 400, err.Error())
		return
	}
	if save() != nil {
		load()
		fail(c, 500, "存档写入失败")
		return
	}
	c.JSON(http.StatusOK, H{
		"ok":         true,
		"user":       userSummaryH(u),
		"revision":   u.Revision,
		"club_state": u.ClubState,
		"server_now": now,
	})
}

func playerResetClub(c *gin.Context) {
	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	u, _, ok := requirePlayerLocked(c, now)
	if !ok {
		return
	}
	u.LeagueID = ""
	u.ClubID = ""
	u.ClubName = "未选定俱乐部"
	u.ClubLocked = false
	venue := homeVenue(u.ClubState)
	initial := defaultClubState(u.ClubName)
	mergeFirstWin(u.ClubState, initial)
	u.ClubState = initial
	u.ClubState["home_venue"] = venue
	u.Revision++
	if save() != nil {
		load()
		fail(c, 500, "存档重置失败")
		return
	}
	c.JSON(http.StatusOK, H{"ok": true, "user": userSummaryH(u), "revision": u.Revision, "club_state": u.ClubState})
}

func userSummaryH(u *PlayerUser) H {
	return H{
		"username":      u.Username,
		"club_name":     u.ClubName,
		"club_id":       u.ClubID,
		"league_id":     u.LeagueID,
		"club_locked":   u.ClubLocked,
		"club_selected": u.ClubLocked && u.ClubID != "",
		"created_at":    u.CreatedAt,
	}
}

func decodeStandingsFromState(cs map[string]any) map[string][]StandingsRowV2 {
	out := map[string][]StandingsRowV2{}
	if raw, ok := cs["standings"]; ok && raw != nil {
		if b, err := json.Marshal(raw); err == nil {
			_ = json.Unmarshal(b, &out)
		}
	}
	for _, lg := range leaguesV2 {
		if len(out[lg.LeagueID]) == 0 {
			rows := []StandingsRowV2{}
			for _, cl := range clubsV2 {
				if cl.LeagueID == lg.LeagueID {
					rows = append(rows, StandingsRowV2{TeamID: cl.TeamID, NameCN: cl.NameCN})
				}
			}
			sort.Slice(rows, func(i, j int) bool { return rows[i].TeamID < rows[j].TeamID })
			out[lg.LeagueID] = rows
		}
	}
	return out
}

func sortStandingsWithZones(l LeagueV2, rows []StandingsRowV2) []StandingsRowV2 {
	out := make([]StandingsRowV2, len(rows))
	copy(out, rows)
	sort.Slice(out, func(i, j int) bool {
		if out[i].Points != out[j].Points {
			return out[i].Points > out[j].Points
		}
		gdi := out[i].GF - out[i].GA
		gdj := out[j].GF - out[j].GA
		if gdi != gdj {
			return gdi > gdj
		}
		if out[i].GF != out[j].GF {
			return out[i].GF > out[j].GF
		}
		return out[i].TeamID < out[j].TeamID
	})
	for i := range out {
		out[i].Zone = zoneLabelForRank(l, i+1)
	}
	return out
}

func detGoals(seed uint64, homeOVR, awayOVR float64, home bool) int {
	base := 1.18
	if home {
		base = 1.36
	}
	lam := base * (1.0 + (homeOVR-awayOVR)/30.0)
	if lam < 0.25 {
		lam = 0.25
	}
	if lam > 3.8 {
		lam = 3.8
	}
	// deterministic xorshift64* Knuth Poisson
	x := seed ^ 0x9E3779B97F4A7C15
	if x == 0 {
		x = 0x123456789ABCDEF
	}
	lim := math.Exp(-lam)
	p := 1.0
	k := 0
	for {
		k++
		x ^= x >> 12
		x ^= x << 25
		x ^= x >> 27
		u := float64((x*0x2545F4914F6CDD1D)>>11) / float64(1<<53)
		p *= u
		if p <= lim || k >= 8 {
			return k - 1
		}
	}
}

func hashStr64(s string) uint64 {
	var h uint64 = 14695981039346656037
	for i := 0; i < len(s); i++ {
		h ^= uint64(s[i])
		h *= 1099511628211
	}
	return h
}

func clubBest11OVR(tid string) float64 {
	if cl, ok := clubsV2Map[tid]; ok && cl.Best11OVR > 0 {
		return cl.Best11OVR
	}
	return 60.0
}

func playerGetSeason(c *gin.Context) {
	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	u, _, ok := requirePlayerLocked(c, now)
	if !ok {
		return
	}
	if u.ClubID == "" || u.LeagueID == "" {
		fail(c, 409, "尚未选择联赛与俱乐部")
		return
	}
	lid := u.LeagueID
	lg := leaguesV2Map[lid]
	md := int(toInt64Any(u.ClubState["matchday"], 1))
	seasonNo := int(toInt64Any(u.ClubState["season_no"], 1))
	standings := decodeStandingsFromState(u.ClubState)
	curTbl := sortStandingsWithZones(lg, standings[lid])

	// Find player's upcoming fixture
	var nextFix H
	for _, rnd := range leagueSchedV2[lid] {
		if rnd.Matchday >= md {
			for _, m := range rnd.Matches {
				if len(m) == 2 && (m[0] == u.ClubID || m[1] == u.ClubID) {
					h, a := m[0], m[1]
					nextFix = H{
						"comp_id":   lid,
						"comp_name": lg.NameCN,
						"round":     rnd.Name,
						"matchday":  rnd.Matchday,
						"home_id":   h,
						"home_cn":   clubsV2Map[h].NameCN,
						"away_id":   a,
						"away_cn":   clubsV2Map[a].NameCN,
						"is_home":   h == u.ClubID,
					}
					break
				}
			}
			if nextFix != nil {
				break
			}
		}
	}
	// Active cups involving user club
	activeCups := []H{}
	for _, cp := range cupsV2 {
		involved := false
		for _, t := range cp.Teams {
			if t == u.ClubID {
				involved = true
				break
			}
		}
		if !involved {
			continue
		}
		activeCups = append(activeCups, H{
			"comp_id":  cp.CompID,
			"name_cn":  cp.NameCN,
			"type":     cp.Type,
			"format":   cp.Format,
			"logo_url": fmt.Sprintf("/api/v1/static/leagues/%s.png", cp.CompID),
		})
	}
	c.JSON(http.StatusOK, H{
		"season_no":    seasonNo,
		"matchday":     md,
		"max_matchday": maxMatchdayV2,
		"league":       lg,
		"club":         clubsV2Map[u.ClubID],
		"standings":    curTbl,
		"next_fixture": nextFix,
		"active_cups":  activeCups,
	})
}

func playerAdvanceMatchday(c *gin.Context) {
	var p struct {
		HomeGoals *int `json:"home_goals"`
		AwayGoals *int `json:"away_goals"`
	}
	_ = c.ShouldBindJSON(&p)

	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	u, _, ok := requirePlayerLocked(c, now)
	if !ok {
		return
	}
	if u.ClubID == "" || u.LeagueID == "" {
		fail(c, 409, "尚未选择联赛与俱乐部")
		return
	}
	md := int(toInt64Any(u.ClubState["matchday"], 1))
	seasonNo := int(toInt64Any(u.ClubState["season_no"], 1))
	standings := decodeStandingsFromState(u.ClubState)
	results := []string{}

	// Simulate all 12 leagues fixtures occurring on matchday md
	for _, lg := range leaguesV2 {
		lid := lg.LeagueID
		rowIdx := map[string]int{}
		for i, r := range standings[lid] {
			rowIdx[r.TeamID] = i
		}
		for _, rnd := range leagueSchedV2[lid] {
			if rnd.Matchday != md {
				continue
			}
			for mi, m := range rnd.Matches {
				if len(m) != 2 {
					continue
				}
				h, a := m[0], m[1]
				ih, okH := rowIdx[h]
				ia, okA := rowIdx[a]
				if !okH || !okA {
					continue
				}
				var gh, ga int
				if (h == u.ClubID || a == u.ClubID) && p.HomeGoals != nil && p.AwayGoals != nil {
					gh, ga = *p.HomeGoals, *p.AwayGoals
				} else {
					sBase := hashStr64(fmt.Sprintf("%s:%d:%d:%s:%d", u.Username, seasonNo, md, lid, mi))
					gh = detGoals(sBase, clubBest11OVR(h), clubBest11OVR(a), true)
					ga = detGoals(sBase^0x5A5A5A5A, clubBest11OVR(a), clubBest11OVR(h), false)
				}
				standings[lid][ih].Played++
				standings[lid][ia].Played++
				standings[lid][ih].GF += gh
				standings[lid][ih].GA += ga
				standings[lid][ia].GF += ga
				standings[lid][ia].GA += gh
				if gh > ga {
					standings[lid][ih].Won++
					standings[lid][ih].Points += 3
					standings[lid][ia].Lost++
				} else if gh < ga {
					standings[lid][ia].Won++
					standings[lid][ia].Points += 3
					standings[lid][ih].Lost++
				} else {
					standings[lid][ih].Drawn++
					standings[lid][ih].Points++
					standings[lid][ia].Drawn++
					standings[lid][ia].Points++
				}
				if h == u.ClubID || a == u.ClubID {
					results = append(results, fmt.Sprintf("第%d日 %s %s %d-%d %s", md, lg.ShortCN, clubsV2Map[h].NameCN, gh, ga, clubsV2Map[a].NameCN))
				}
			}
		}
	}

	nextMD := md + 1
	var seasonSummary []string
	if nextMD > maxMatchdayV2 {
		// Season end: run promotion / relegation + cross-tier playoffs across all 6 countries (strictly conserved slots!)
		pairs := []SeasonPairRule{
			{"113", "337"}, {"119", "340"}, {"116", "346"},
			{"110", "310"}, {"122", "343"}, {"130", "330"},
		}
		for _, pr := range pairs {
			topL := leaguesV2Map[pr.TopID]
			subL := leaguesV2Map[pr.SubID]
			topTbl := sortStandingsWithZones(topL, standings[pr.TopID])
			subTbl := sortStandingsWithZones(subL, standings[pr.SubID])

			relegated := []string{}
			promoted := []string{}
			// Direct relegation & promotion
			for i := 0; i < topL.AutoRel && i < len(topTbl); i++ {
				relegated = append(relegated, topTbl[len(topTbl)-1-i].TeamID)
			}
			for i := 0; i < subL.AutoPro && i < len(subTbl); i++ {
				promoted = append(promoted, subTbl[i].TeamID)
			}
			// Playoffs (conserved 1 slot max)
			if topL.RelPlayoff && len(topTbl) > topL.AutoRel && len(subTbl) >= 3 {
				// Germany (16th vs BL2 3rd) or France (16th vs L2 3rd-5th winner)
				top16 := topTbl[len(topTbl)-1-topL.AutoRel].TeamID
				challenger := subTbl[2].TeamID
				if pr.TopID == "122" && len(subTbl) >= 5 {
					s1 := hashStr64(fmt.Sprintf("%s:%d:fra_po1", u.Username, seasonNo))
					w45 := subTbl[3].TeamID
					if detGoals(s1, clubBest11OVR(subTbl[4].TeamID), clubBest11OVR(subTbl[3].TeamID), false) > detGoals(s1^1, clubBest11OVR(subTbl[3].TeamID), clubBest11OVR(subTbl[4].TeamID), true) {
						w45 = subTbl[4].TeamID
					}
					s2 := hashStr64(fmt.Sprintf("%s:%d:fra_po2", u.Username, seasonNo))
					if detGoals(s2, clubBest11OVR(w45), clubBest11OVR(subTbl[2].TeamID), false) > detGoals(s2^1, clubBest11OVR(subTbl[2].TeamID), clubBest11OVR(w45), true) {
						challenger = w45
					}
				}
				sPo := hashStr64(fmt.Sprintf("%s:%d:%s_relpo", u.Username, seasonNo, pr.TopID))
				if detGoals(sPo, clubBest11OVR(challenger), clubBest11OVR(top16), false) > detGoals(sPo^7, clubBest11OVR(top16), clubBest11OVR(challenger), true) {
					relegated = append(relegated, top16)
					promoted = append(promoted, challenger)
					seasonSummary = append(seasonSummary, fmt.Sprintf("%s 附加赛：%s 击败 %s 升入%s", topL.Country, clubsV2Map[challenger].NameCN, clubsV2Map[top16].NameCN, topL.ShortCN))
				}
			} else if len(subL.ProPlayoff) == 2 && len(subTbl) >= subL.ProPlayoff[1] {
				// Internal lower-division playoff (ENG/ESP/ITA): winner takes 1 slot
				pIdx := subL.ProPlayoff[0] - 1
				winner := subTbl[pIdx].TeamID
				sPo := hashStr64(fmt.Sprintf("%s:%d:%s_propo", u.Username, seasonNo, pr.SubID))
				for k := subL.ProPlayoff[0]; k < subL.ProPlayoff[1]; k++ {
					cand := subTbl[k].TeamID
					if detGoals(sPo+uint64(k), clubBest11OVR(cand), clubBest11OVR(winner), false) > detGoals(sPo+uint64(k)+99, clubBest11OVR(winner), clubBest11OVR(cand), true) {
						winner = cand
					}
				}
				promoted = append(promoted, winner)
			}

			// Track user club promotion/relegation
			relSet := map[string]bool{}
			for _, id := range relegated {
				relSet[id] = true
				if id == u.ClubID {
					u.LeagueID = pr.SubID
					u.ClubState["user_league_id"] = pr.SubID
					u.ClubState["user_league_cn"] = subL.NameCN
					seasonSummary = append(seasonSummary, fmt.Sprintf("⚠ 本队降入 %s", subL.NameCN))
				}
			}
			proSet := map[string]bool{}
			for _, id := range promoted {
				proSet[id] = true
				if id == u.ClubID {
					u.LeagueID = pr.TopID
					u.ClubState["user_league_id"] = pr.TopID
					u.ClubState["user_league_cn"] = topL.NameCN
					seasonSummary = append(seasonSummary, fmt.Sprintf("🎉 本队升入 %s", topL.NameCN))
				}
			}
			// Reset tables with conserved swap
			newTop := []StandingsRowV2{}
			newSub := []StandingsRowV2{}
			for _, r := range topTbl {
				if relSet[r.TeamID] {
					newSub = append(newSub, StandingsRowV2{TeamID: r.TeamID, NameCN: r.NameCN})
				} else {
					newTop = append(newTop, StandingsRowV2{TeamID: r.TeamID, NameCN: r.NameCN})
				}
			}
			for _, r := range subTbl {
				if proSet[r.TeamID] {
					newTop = append(newTop, StandingsRowV2{TeamID: r.TeamID, NameCN: r.NameCN})
				} else {
					newSub = append(newSub, StandingsRowV2{TeamID: r.TeamID, NameCN: r.NameCN})
				}
			}
			standings[pr.TopID] = newTop
			standings[pr.SubID] = newSub
		}
		seasonNo++
		nextMD = 1
		u.ClubState["season_no"] = seasonNo
		u.ClubState["season_year"] = int(toInt64Any(u.ClubState["season_year"], 2026)) + 1
	}

	u.ClubState["matchday"] = nextMD
	u.ClubState["standings"] = standings
	u.Revision++
	if save() != nil {
		load()
		fail(c, 500, "赛季推进保存失败")
		return
	}
	curLg := leaguesV2Map[u.LeagueID]
	c.JSON(http.StatusOK, H{
		"ok":             true,
		"season_no":      seasonNo,
		"matchday":       nextMD,
		"results":        results,
		"season_summary": seasonSummary,
		"standings":      sortStandingsWithZones(curLg, standings[u.LeagueID]),
		"revision":       u.Revision,
	})
}
