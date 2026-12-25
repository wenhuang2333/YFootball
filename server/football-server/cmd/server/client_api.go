package main

import (
	"fmt"
	"math"
	"net/http"
	"sort"
	"strconv"
	"strings"
	"time"

	"github.com/gin-gonic/gin"
)

// Public read-only client API (/api/v1/*).
// Never exposes drafts, disabled items, unannounced content, private originals, or 232 deep arrays.
func registerClientAPI(r *gin.Engine) {
	g := r.Group("/api/v1")
	g.GET("/meta", clientMeta)
	g.GET("/cards", clientCards)
	g.GET("/cards/:id", clientCardDetail)
	g.GET("/pools", clientPools)
	g.GET("/pools/:id", clientPoolDetail)
	g.GET("/events", clientEvents)
	g.GET("/events/:id", clientEventDetail)
	g.GET("/media/:id", clientMedia)
	registerPlayerAPI(g)
	if len(leaguesV2) == 0 {
		initLeagueV2Catalog()
	}
	registerLeagueV2API(g)
}

func clientMeta(c *gin.Context) {
	mu.Lock()
	syncState()
	now := time.Now().UTC()
	cat := state.Catalog
	bySeries, byPurpose := buildAssetCounts()
	local := localSummary()
	sc := seriesCatalogPayload()
	mu.Unlock()
	c.Header("Cache-Control", "public, max-age=10")
	c.JSON(http.StatusOK, H{
		"server_now":      now,
		"catalog_version": cat,
		"series":          sc["items"],
		"series_counts":   bySeries,
		"purpose_counts":  byPurpose,
		"local_cards":     local,
	})
}

func publicMediaURL(assetID string, w int) string {
	if assetID == "" {
		return ""
	}
	return fmt.Sprintf("/api/v1/media/%s?w=%d", assetID, w)
}

func clientCards(c *gin.Context) {
	page, limit := parsePage(c)
	series := c.Query("series")
	category := c.Query("category")
	folder := c.Query("folder")
	source := c.Query("source") // "" | "published" | "local_index"
	q := strings.ToLower(strings.TrimSpace(c.Query("q")))

	mu.Lock()
	syncState()
	cat := state.Catalog
	now := time.Now().UTC()
	out := []H{}
	total := 0
	skip := page * limit

	if source == "" || source == "published" {
		ids := []string{}
		for k, it := range state.Items {
			if it.Kind != "players" || it.Disabled || len(it.Versions) == 0 {
				continue
			}
			ids = append(ids, k)
		}
		sort.Strings(ids)
		for _, k := range ids {
			it := state.Items[k]
			v := it.Versions[len(it.Versions)-1]
			catKind := "active"
			if v.History {
				catKind = "history"
			}
			if series != "" && v.Series != series {
				continue
			}
			if category != "" && catKind != category {
				continue
			}
			if folder != "" {
				continue
			}
			if q != "" && !strings.Contains(strings.ToLower(v.Name+" "+v.English+" "+v.Code+" "+v.Club+" "+v.Series+" "+k), q) {
				continue
			}
			if total >= skip && len(out) < limit {
				meta := resolveCardMeta(v)
				out = append(out, H{
					"id":           k,
					"revision":     len(it.Versions),
					"source_kind":  "published",
					"series":       v.Series,
					"category":     catKind,
					"name":         v.Name,
					"english":      v.English,
					"club":         v.Club,
					"nation":       v.Nation,
					"season":       v.Season,
					"code":         v.Code,
					"pos":          v.Pos,
					"zone":         v.Zone,
					"stars":        v.Stars,
					"ovr":          v.OVR,
					"ovr_kind":     "base_ovr",
					"art_mode":     meta.ArtMode,
					"layout_key":   meta.LayoutKey,
					"ovr_safe":     meta.OvrSafe,
					"series_meta":  meta,
					"art_url":      publicMediaURL(v.Asset, 360),
					"detail_url":   publicMediaURL(v.Asset, 720),
					"reveal_url":   publicMediaURL(v.Asset, 1440),
					"thumb_url":    publicMediaURL(v.Asset, 180),
					"academy_ok":   v.Academy,
				})
			}
			total++
		}
	}

	if (source == "" || source == "local_index") && (series == "" || series == "普通") && (category == "" || category == "active") {
		localMu.RLock()
		eff := effectiveSeriesMeta("普通")
		for _, lc := range localIdx.Items {
			if folder != "" && lc.Folder != folder {
				continue
			}
			if q != "" && !strings.Contains(strings.ToLower(lc.Name+" "+lc.RelPath+" "+lc.ClubHint+" "+lc.Folder+" "+lc.ID), q) {
				continue
			}
			if total >= skip && len(out) < limit {
				meta := eff
				if custom := state.AssetMeta[lc.ID]; custom != nil {
					meta = mergeSeriesMeta(eff, custom.SeriesMeta)
					if custom.OvrSafe != nil && custom.OvrSafe.valid() {
						meta.OvrSafe = *custom.OvrSafe
					}
					if custom.LayoutKey != "" {
						meta.LayoutKey = custom.LayoutKey
					}
					if custom.ArtMode != "" {
						meta.ArtMode = custom.ArtMode
					}
				}
				out = append(out, H{
					"id":          lc.ID,
					"source_kind": "local_index",
					"series":      "普通",
					"category":    "active",
					"folder":      lc.Folder,
					"rel_path":    lc.RelPath,
					"name":        lc.Name,
					"club":        lc.ClubHint,
					"ovr":         nil,
					"ovr_kind":    "unlinked",
					"art_mode":    meta.ArtMode,
					"layout_key":  meta.LayoutKey,
					"ovr_safe":    meta.OvrSafe,
					"series_meta": meta,
					"thumb_url":   publicMediaURL(lc.ID, 180),
					"art_url":     publicMediaURL(lc.ID, 360),
					"detail_url":  publicMediaURL(lc.ID, 720),
					"reveal_url":  publicMediaURL(lc.ID, 1440),
				})
			}
			total++
		}
		localMu.RUnlock()
	}
	mu.Unlock()
	next := ""
	if (page+1)*limit < total {
		next = strconv.Itoa(page + 1)
	}
	c.Header("Cache-Control", "public, max-age=10")
	c.JSON(http.StatusOK, H{
		"items":           out,
		"total":           total,
		"page":            page,
		"limit":           limit,
		"next_page":       next,
		"catalog_version": cat,
		"server_now":      now,
	})
}

func clientCardDetail(c *gin.Context) {
	k := c.Param("id")
	mu.Lock()
	syncState()
	now := time.Now().UTC()
	cat := state.Catalog
	if it := state.Items[k]; it != nil && it.Kind == "players" && !it.Disabled && len(it.Versions) > 0 {
		ver := len(it.Versions)
		if reqVer, err := strconv.Atoi(c.Query("version")); err == nil && reqVer >= 1 && reqVer <= len(it.Versions) {
			ver = reqVer
		}
		v := it.Versions[ver-1]
		meta := resolveCardMeta(v)
		catKind := "active"
		if v.History {
			catKind = "history"
		}
		out := H{
			"id":              k,
			"revision":        ver,
			"source_kind":     "published",
			"series":          v.Series,
			"category":        catKind,
			"history":         v.History,
			"academy_ok":      v.Academy,
			"name":            v.Name,
			"english":         v.English,
			"person":          v.Person,
			"nation":          v.Nation,
			"club":            v.Club,
			"season":          v.Season,
			"code":            v.Code,
			"intro":           v.Intro,
			"pos":             v.Pos,
			"zone":            v.Zone,
			"familiar":        v.Familiar,
			"stars":           v.Stars,
			"foot":            v.Foot,
			"height":          v.Height,
			"weight":          v.Weight,
			"age":             v.Age,
			"weak":            v.Weak,
			"usage":           v.Usage,
			"health":          v.Health,
			"stability":       v.Stability,
			"ovr":             v.OVR,
			"ovr_kind":        "base_ovr",
			"value_eur":       v.ValueEUR,
			"salary":          v.Salary,
			"V":               v.V, // L1 visible 30 only; D (232) deliberately omitted
			"innate_skills":   v.Innate,
			"learn_skills":    v.Learn,
			"ai_traits":       v.AI,
			"cap":             v.Cap,
			"points_x2":       v.Points,
			"growth_mul_bp":   v.Mul,
			"vis_growth_bp":   v.Growth,
			"art_mode":        meta.ArtMode,
			"layout_key":      meta.LayoutKey,
			"ovr_safe":        meta.OvrSafe,
			"series_meta":     meta,
			"thumb_url":       publicMediaURL(v.Asset, 180),
			"art_url":         publicMediaURL(v.Asset, 360),
			"detail_url":      publicMediaURL(v.Asset, 720),
			"reveal_url":      publicMediaURL(v.Asset, 1440),
			"catalog_version": cat,
			"server_now":      now,
		}
		mu.Unlock()
		c.Header("Cache-Control", "public, max-age=15")
		c.JSON(http.StatusOK, out)
		return
	}
	if lc, ok := lookupLocalCard(k); ok {
		eff := effectiveSeriesMeta("普通")
		if custom := state.AssetMeta[k]; custom != nil {
			eff = mergeSeriesMeta(eff, custom.SeriesMeta)
			if custom.OvrSafe != nil && custom.OvrSafe.valid() {
				eff.OvrSafe = *custom.OvrSafe
			}
			if custom.LayoutKey != "" {
				eff.LayoutKey = custom.LayoutKey
			}
			if custom.ArtMode != "" {
				eff.ArtMode = custom.ArtMode
			}
		}
		mu.Unlock()
		c.Header("Cache-Control", "public, max-age=30")
		c.JSON(http.StatusOK, H{
			"id":              lc.ID,
			"source_kind":     "local_index",
			"series":          "普通",
			"category":        "active",
			"folder":          lc.Folder,
			"rel_path":        lc.RelPath,
			"name":            lc.Name,
			"club":            lc.ClubHint,
			"ovr":             nil,
			"ovr_kind":        "unlinked",
			"art_mode":        eff.ArtMode,
			"layout_key":      eff.LayoutKey,
			"ovr_safe":        eff.OvrSafe,
			"series_meta":     eff,
			"thumb_url":       publicMediaURL(lc.ID, 180),
			"art_url":         publicMediaURL(lc.ID, 360),
			"detail_url":      publicMediaURL(lc.ID, 720),
			"reveal_url":      publicMediaURL(lc.ID, 1440),
			"catalog_version": cat,
			"server_now":      now,
		})
		return
	}
	mu.Unlock()
	fail(c, 404, "未找到卡片")
}

func clientPools(c *gin.Context) {
	mu.Lock()
	syncState()
	now := time.Now().UTC()
	cat := state.Catalog
	items := []H{}
	for k, it := range state.Items {
		if it.Kind != "pools" || it.Disabled || it.Ended || len(it.Versions) == 0 {
			continue
		}
		v := it.Versions[len(it.Versions)-1]
		if now.Before(v.Notice) || !now.Before(v.End) {
			continue
		}
		st := observe(v, now)
		if it.Paused {
			st = "暂停"
		}
		totalUnits := 0
		targets := []H{}
		for _, t := range v.Targets {
			totalUnits += t.Units
			if tv := card(t); tv != nil {
				meta := resolveCardMeta(*tv)
				targets = append(targets, H{
					"id":          t.ID,
					"revision":    t.Rev,
					"name":        tv.Name,
					"series":      tv.Series,
					"code":        tv.Code,
					"pos":         tv.Pos,
					"ovr":         tv.OVR,
					"ovr_kind":    "base_ovr",
					"prob_units":  t.Units,
					"art_url":     publicMediaURL(tv.Asset, 360),
					"thumb_url":   publicMediaURL(tv.Asset, 180),
					"ovr_safe":    meta.OvrSafe,
					"series_meta": meta,
				})
			}
		}
		n4 := 0
		for _, o := range v.Ordinary {
			if o.Units == 2 {
				n4++
			}
		}
		items = append(items, H{
			"id":            k,
			"version":       len(it.Versions),
			"control_rev":   it.Control,
			"state":         st,
			"paused":        it.Paused,
			"name":          v.Name,
			"intro":         v.Intro,
			"rules":         v.Rules,
			"sort":          v.Sort,
			"banner_url":    publicMediaURL(v.Asset, 1600),
			"thumb_url":     publicMediaURL(v.Asset, 640),
			"notice_at":     v.Notice,
			"start_at":      v.Start,
			"end_at":        v.End,
			"price":         v.Price,
			"ten_price":     v.Ten,
			"target_units":  totalUnits,
			"ordinary_units": 10000000 - totalUnits,
			"normal_count":  len(v.Ordinary),
			"n4":            n4,
			"n5":            len(v.Ordinary) - n4,
			"ten_any_rate":  1 - math.Pow(1-float64(totalUnits)/10000000, 10),
			"targets":       targets,
		})
	}
	sort.Slice(items, func(i, j int) bool {
		si, sj := items[i]["sort"].(int), items[j]["sort"].(int)
		if si != sj {
			return si < sj
		}
		return items[i]["end_at"].(time.Time).Before(items[j]["end_at"].(time.Time))
	})
	mu.Unlock()
	c.Header("Cache-Control", "no-store")
	c.JSON(http.StatusOK, H{"items": items, "catalog_version": cat, "server_now": now})
}

func clientPoolDetail(c *gin.Context) {
	k := c.Param("id")
	page, limit := parsePage(c)
	q := strings.ToLower(strings.TrimSpace(c.Query("q")))

	mu.Lock()
	syncState()
	now := time.Now().UTC()
	it := state.Items[k]
	if it == nil || it.Kind != "pools" || it.Disabled || len(it.Versions) == 0 {
		mu.Unlock()
		fail(c, 404, "卡池不存在")
		return
	}
	v := it.Versions[len(it.Versions)-1]
	// Hide unannounced pools from players (Doc 27 §1.1).
	if now.Before(v.Notice) {
		mu.Unlock()
		fail(c, 404, "卡池不存在")
		return
	}
	st := observe(v, now)
	if it.Ended {
		st = "已结束"
	} else if it.Paused {
		st = "暂停"
	}
	totalUnits, n4, weight := 0, 0, 0
	targets := []H{}
	for _, t := range v.Targets {
		totalUnits += t.Units
		if tv := card(t); tv != nil {
			meta := resolveCardMeta(*tv)
			targets = append(targets, H{
				"id":          t.ID,
				"revision":    t.Rev,
				"name":        tv.Name,
				"series":      tv.Series,
				"code":        tv.Code,
				"pos":         tv.Pos,
				"ovr":         tv.OVR,
				"ovr_kind":    "base_ovr",
				"prob_units":  t.Units,
				"art_url":     publicMediaURL(tv.Asset, 360),
				"ovr_safe":    meta.OvrSafe,
				"series_meta": meta,
			})
		}
	}
	ordList := []H{}
	ordTotal := 0
	skip := page * limit
	for _, o := range v.Ordinary {
		weight += o.Units
		if o.Units == 2 {
			n4++
		}
		ov := card(o)
		if ov == nil {
			continue
		}
		if q != "" && !strings.Contains(strings.ToLower(ov.Name+" "+ov.Code+" "+ov.Pos+" "+o.ID), q) {
			continue
		}
		if ordTotal >= skip && len(ordList) < limit {
			ordList = append(ordList, H{
				"id":       o.ID,
				"revision": o.Rev,
				"name":     ov.Name,
				"pos":      ov.Pos,
				"stars":    ov.Stars,
				"ovr":      ov.OVR,
				"weight":   o.Units,
				"art_url":  publicMediaURL(ov.Asset, 180),
			})
		}
		ordTotal++
	}
	rem := 10000000 - totalUnits
	out := H{
		"id":              k,
		"version":         len(it.Versions),
		"control_rev":     it.Control,
		"state":           st,
		"paused":          it.Paused,
		"ended":           it.Ended,
		"name":            v.Name,
		"intro":           v.Intro,
		"rules":           v.Rules,
		"banner_url":      publicMediaURL(v.Asset, 1600),
		"notice_at":       v.Notice,
		"start_at":        v.Start,
		"end_at":          v.End,
		"price":           v.Price,
		"ten_price":       v.Ten,
		"U":               10000000,
		"target_units":    totalUnits,
		"ordinary_units":  rem,
		"weight":          weight,
		"n4":              n4,
		"n5":              len(v.Ordinary) - n4,
		"four_star_frac":  fmt.Sprintf("%d/%d", 2*rem, 10000000*weight),
		"five_star_frac":  fmt.Sprintf("%d/%d", rem, 10000000*weight),
		"ten_any_rate":    1 - math.Pow(1-float64(totalUnits)/10000000, 10),
		"targets":         targets,
		"ordinary":        ordList,
		"ordinary_total":  ordTotal,
		"page":            page,
		"limit":           limit,
		"catalog_version": state.Catalog,
		"server_now":      now,
	}
	mu.Unlock()
	c.Header("Cache-Control", "no-store")
	c.JSON(http.StatusOK, out)
}

func clientEvents(c *gin.Context) {
	mu.Lock()
	syncState()
	now := time.Now().UTC()
	cat := state.Catalog
	items := []H{}
	counts := H{"active": 0, "notice": 0, "paused": 0}
	for k, it := range state.Items {
		if it.Kind != "events" || it.Disabled || it.Ended || len(it.Versions) == 0 {
			continue
		}
		v := it.Versions[len(it.Versions)-1]
		if now.Before(v.Notice) || !now.Before(v.End) {
			continue
		}
		st := observe(v, now)
		if it.Paused {
			st = "暂停"
			counts["paused"] = counts["paused"].(int) + 1
		} else if st == "开放中" {
			counts["active"] = counts["active"].(int) + 1
		} else if st == "预告" {
			counts["notice"] = counts["notice"].(int) + 1
		}
		items = append(items, H{
			"id":           k,
			"version":      len(it.Versions),
			"control_rev":  it.Control,
			"state":        st,
			"paused":       it.Paused,
			"name":         v.Name,
			"intro":        v.Intro,
			"sort":         v.Sort,
			"cover_url":    publicMediaURL(v.Asset, 1600),
			"thumb_url":    publicMediaURL(v.Asset, 640),
			"notice_at":    v.Notice,
			"start_at":     v.Start,
			"end_at":       v.End,
			"stages_count": len(v.Stages),
			"bonus":        v.Bonus,
			"all_pack":     v.AllPack,
		})
	}
	sort.Slice(items, func(i, j int) bool {
		si, sj := items[i]["sort"].(int), items[j]["sort"].(int)
		if si != sj {
			return si < sj
		}
		return items[i]["end_at"].(time.Time).Before(items[j]["end_at"].(time.Time))
	})
	mu.Unlock()
	c.Header("Cache-Control", "no-store")
	c.JSON(http.StatusOK, H{"items": items, "counts": counts, "catalog_version": cat, "server_now": now})
}

func clientEventDetail(c *gin.Context) {
	k := c.Param("id")
	mu.Lock()
	syncState()
	now := time.Now().UTC()
	it := state.Items[k]
	if it == nil || it.Kind != "events" || it.Disabled || len(it.Versions) == 0 {
		mu.Unlock()
		fail(c, 404, "活动不存在")
		return
	}
	v := it.Versions[len(it.Versions)-1]
	if now.Before(v.Notice) {
		mu.Unlock()
		fail(c, 404, "活动不存在")
		return
	}
	st := observe(v, now)
	if it.Ended {
		st = "已结束"
	} else if it.Paused {
		st = "暂停"
	}
	stages := []H{}
	for _, s := range v.Stages {
		squad := []H{}
		for _, sl := range s.Squad {
			tv := card(Target{ID: sl.ID, Rev: sl.Rev})
			name, series, art := "", "", ""
			var meta SeriesMeta
			if tv != nil {
				name = tv.Name
				series = tv.Series
				art = publicMediaURL(tv.Asset, 180)
				meta = resolveCardMeta(*tv)
			}
			// L1 opponent projection: visible V (30) only, never D (232).
			squad = append(squad, H{
				"id":          sl.ID,
				"revision":    sl.Rev,
				"name":        name,
				"series":      series,
				"pos":         sl.Pos,
				"x":           sl.X,
				"y":           sl.Y,
				"level":       sl.Level,
				"bt":          sl.BT,
				"stars":       sl.Stars,
				"energy":      sl.Energy,
				"arrow":       sl.Arrow,
				"fit":         sl.Fit,
				"ovr":         sl.OVR,
				"ovr_kind":    "stage_ovr",
				"score":       sl.Score,
				"V":           sl.V,
				"skills":      sl.Skills,
				"traits":      sl.Traits,
				"art_url":     art,
				"ovr_safe":    meta.OvrSafe,
				"series_meta": meta,
			})
		}
		stages = append(stages, H{
			"id":          s.ID,
			"name":        s.Name,
			"description": s.Description,
			"team":        s.Team,
			"kit":         s.Kit,
			"cover_url":   publicMediaURL(s.Asset, 640),
			"badge_url":   publicMediaURL(s.Badge, 256),
			"formation":   s.Formation,
			"power":       s.Power,
			"tactics":     s.Tactics,
			"captain":     s.Captain,
			"kicker":      s.Kicker,
			"minutes":     s.Minutes,
			"difficulty":  s.Difficulty,
			"stadium":     s.Stadium,
			"weather":     s.Weather,
			"time_of_day": s.TimeOfDay,
			"home":        s.Home,
			"extra":       s.Extra,
			"daily":       s.Daily,
			"attempts":    s.Attempts,
			"condition":   s.Condition,
			"goals":       s.Goals,
			"margin":      s.Margin,
			"against":     s.Against,
			"requires":    s.Requires,
			"first":       s.First,
			"repeat":      s.Repeat,
			"limit":       s.Limit,
			"first_pack":  s.FirstPack,
			"repeat_pack": s.RepeatPack,
			"squad":       squad,
			"analysis":    s.Analysis,
		})
	}
	out := H{
		"id":              k,
		"version":         len(it.Versions),
		"control_rev":     it.Control,
		"state":           st,
		"paused":          it.Paused,
		"ended":           it.Ended,
		"name":            v.Name,
		"intro":           v.Intro,
		"rules":           v.Rules,
		"cover_url":       publicMediaURL(v.Asset, 1600),
		"notice_at":       v.Notice,
		"start_at":        v.Start,
		"end_at":          v.End,
		"bonus":           v.Bonus,
		"all_pack":        v.AllPack,
		"stages":          stages,
		"catalog_version": state.Catalog,
		"server_now":      now,
	}
	mu.Unlock()
	c.Header("Cache-Control", "no-store")
	c.JSON(http.StatusOK, out)
}

func isPubliclyReferencedAsset(assetID string, now time.Time) bool {
	if _, ok := lookupLocalCard(assetID); ok {
		return true
	}
	for _, it := range state.Items {
		if it.Disabled || len(it.Versions) == 0 {
			continue
		}
		v := it.Versions[len(it.Versions)-1]
		if (it.Kind == "pools" || it.Kind == "events") && now.Before(v.Notice) {
			continue
		}
		if v.Asset == assetID {
			return true
		}
		for _, st := range v.Stages {
			if st.Asset == assetID || st.Badge == assetID {
				return true
			}
		}
	}
	return false
}

func clientMedia(c *gin.Context) {
	k := c.Param("id")
	mu.Lock()
	syncState()
	now := time.Now().UTC()
	lc, isLocal := lookupLocalCard(k)
	if isLocal {
		mu.Unlock()
		serveLocalCard(c, lc, "public, max-age=86400")
		return
	}
	if state.Assets[k] == "" || !isPubliclyReferencedAsset(k, now) {
		mu.Unlock()
		fail(c, 404, "资源不可用")
		return
	}
	mu.Unlock()
	serveUploadedImage(c, k, "public, max-age=86400")
}
