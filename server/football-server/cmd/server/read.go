package main

import (
	"encoding/json"
	"fmt"
	"github.com/gin-gonic/gin"
	"os"
	"sort"
	"strconv"
	"strings"
	"time"
	"yfootball/internal/coord"
)

type Batch struct {
	ID, Pool                string
	Version, Draws, Targets int
}
type Attempt struct {
	ID, Event, Stage        string
	Version                 int
	Passed, First, Rewarded bool
}
type Save struct {
	ID       string
	Cards    []Target
	Batches  []Batch
	Attempts []Attempt
}
type User struct {
	Active []time.Time
	Saves  []Save
}
type Snapshot struct {
	AsOf         time.Time
	Users        map[string]User
	FailedImages int
}

func snapshot() (Snapshot, bool) {
	var s Snapshot
	b, e := os.ReadFile("data/game.json")
	returnSnapshot := e == nil && json.Unmarshal(b, &s) == nil && !s.AsOf.IsZero() && s.Users != nil
	return s, returnSnapshot
}
func metrics(s Snapshot) H {
	days := make([]int, 30)
	pools := map[string][2]int{}
	events := map[string][4]int{}
	day := (s.AsOf.Unix() + 28800) / 86400
	for _, u := range s.Users {
		seen := map[int64]bool{}
		for _, t := range u.Active {
			n := day - (t.Unix()+28800)/86400
			if n >= 0 && n < 30 && !seen[n] {
				days[29-n]++
				seen[n] = true
			}
		}
		for _, save := range u.Saves {
			for _, b := range save.Batches {
				k := fmt.Sprintf("%s/V%d", b.Pool, b.Version)
				m := pools[k]
				m[0] += b.Targets
				m[1] += b.Draws
				pools[k] = m
			}
			for _, a := range save.Attempts {
				k := fmt.Sprintf("%s/V%d", a.Event, a.Version)
				m := events[k]
				m[0]++
				if a.Passed {
					m[1]++
				}
				if a.First {
					m[2]++
				}
				if a.Rewarded {
					m[3]++
				}
				events[k] = m
			}
		}
	}
	return H{"asOf": s.AsOf, "days": days, "users": len(s.Users), "failed": s.FailedImages, "pools": pools, "events": events}
}
func dashboard(c *gin.Context, user string, now time.Time) {
	out := H{"items": H{}, "assets": H{}, "now": now, "user": user, "rights": rights(user), "dict": dictionary()}
	if allowed(user, "content.read") {
		out["items"] = index()
		out["normal"] = normal()
	}
	if allowed(user, "asset.write") || allowed(user, "content.read") {
		out["assets"] = state.Assets
		bySeries, byPurpose := buildAssetCounts()
		out["series_counts"] = bySeries
		out["purpose_counts"] = byPurpose
		out["local_cards"] = localSummary()
		out["series"] = seriesCatalogPayload()
	}
	if allowed(user, "audit.read") {
		out["logs"] = state.Logs[max(0, len(state.Logs)-24):]
	}
	if allowed(user, "access.manage") {
		out["accounts"] = accounts()
		out["permissions"] = permissions
		queued, failed := 0, 0
		for _, u := range state.Uploads {
			if u.Status == "QUEUED" {
				queued++
			}
			if u.Status == "FAILED" {
				failed++
			}
		}
		pulse, e := os.Stat("data/jobs/heartbeat")
		online := e == nil && time.Since(pulse.ModTime()) < 15*time.Second
		out["services"] = H{"redis": coord.Status(), "transcoder": online, "pending": queued, "failed": failed, "outbox": len(state.Outbox)}
	}
	if allowed(user, "backup.read") {
		var report H
		if b, e := os.ReadFile("data/backup-status.json"); e == nil && json.Unmarshal(b, &report) == nil {
			out["backup"] = report
		}
	}
	if allowed(user, "metrics.read") {
		if s, ok := snapshot(); ok {
			out["metrics"] = metrics(s)
		}
	}
	c.JSON(200, out)
}
func read(c *gin.Context, path, user string, now time.Time) bool {
	if path == "/series" && (allowed(user, "asset.write") || allowed(user, "content.read")) {
		bySeries, byPurpose := buildAssetCounts()
		out := seriesCatalogPayload()
		out["counts"] = bySeries
		out["purpose_counts"] = byPurpose
		out["local_cards"] = localSummary()
		c.JSON(200, out)
		return true
	}
	if path == "/local-cards" && (allowed(user, "asset.write") || allowed(user, "content.read")) {
		page, limit := parsePage(c)
		items, total, _, _ := queryAssetsPaginated("普通", "active", "local_index", c.Query("folder"), "card", c.Query("q"), page, limit)
		next := ""
		if (page+1)*limit < total {
			next = strconv.Itoa(page + 1)
		}
		c.JSON(200, H{"items": items, "total": total, "page": page, "limit": limit, "next_cursor": next, "local_cards": localSummary()})
		return true
	}
	if path == "/assets" && (allowed(user, "asset.write") || allowed(user, "content.read")) {
		page, limit := parsePage(c)
		if c.Query("cursor") != "" && c.Query("page") == "" {
			if n, err := strconv.Atoi(c.Query("cursor")); err == nil {
				page = max(0, n)
			}
		}
		items, total, bySeries, byPurpose := queryAssetsPaginated(
			c.Query("series"),
			c.Query("category"),
			c.Query("source_kind"),
			c.Query("folder"),
			c.Query("purpose"),
			c.Query("q"),
			page,
			limit,
		)
		next := ""
		if (page+1)*limit < total {
			next = strconv.Itoa(page + 1)
		}
		c.JSON(200, H{
			"items":          items,
			"total":          total,
			"page":           page,
			"limit":          limit,
			"next_cursor":    next,
			"series_counts":  bySeries,
			"purpose_counts": byPurpose,
			"local_cards":    localSummary(),
			"series":         seriesCatalogPayload(),
		})
		return true
	}
	if strings.HasPrefix(path, "/assets/") && strings.HasSuffix(path, "/meta") && (allowed(user, "asset.write") || allowed(user, "content.read")) {
		assetID := strings.TrimSuffix(strings.TrimPrefix(path, "/assets/"), "/meta")
		if entry, ok := buildAssetMetaEntry(assetID, refCountMap()); ok {
			c.JSON(200, entry)
		} else {
			fail(c, 404, "素材不存在")
		}
		return true
	}
	if strings.HasPrefix(path, "/receipts/") {
		k := user + "/" + strings.TrimPrefix(path, "/receipts/")
		r, ok := state.Receipts[k]
		if !ok {
			fail(c, 404, "未找到回执")
		} else {
			c.JSON(200, r.Result)
		}
		return true
	}
	if path == "/dashboard" {
		dashboard(c, user, now)
		return true
	}
	if path == "/me" {
		c.JSON(200, H{"user": user, "permissions": rights(user), "server_now": now})
		return true
	}
	if path == "/admins" && allowed(user, "access.manage") {
		c.JSON(200, accounts())
		return true
	}
	if path == "/backups" && allowed(user, "backup.read") {
		var report H
		b, e := os.ReadFile("data/backup-status.json")
		if e != nil || json.Unmarshal(b, &report) != nil {
			fail(c, 404, "无演练报告")
		} else {
			c.JSON(200, report)
		}
		return true
	}
	if path == "/audit" && allowed(user, "audit.read") {
		limit, _ := strconv.Atoi(c.DefaultQuery("limit", "24"))
		limit = max(1, min(limit, 100))
		cursor, _ := strconv.Atoi(c.DefaultQuery("cursor", strconv.Itoa(len(state.Logs))))
		cursor = min(cursor, len(state.Logs))
		rows := []H{}
		for cursor > 0 && len(rows) < limit {
			cursor--
			l := state.Logs[cursor]
			if strings.Contains(strings.ToLower(encoded(l)), strings.ToLower(c.Query("q"))) {
				rows = append(rows, l)
			}
		}
		c.JSON(200, H{"items": rows, "next_cursor": cursor})
		return true
	}
	if !allowed(user, "content.read") {
		return false
	}
	parts := strings.Split(strings.Trim(path, "/"), "/")
	if len(parts) == 3 && parts[0] == "assets" && parts[2] == "references" {
		refs := []H{}
		for _, x := range state.Items {
			for j, v := range x.Versions {
				if strings.Contains(encoded(v), parts[1]) {
					refs = append(refs, H{"ID": x.ID, "Name": v.Name, "Revision": j + 1})
				}
			}
		}
		c.JSON(200, refs)
		return true
	}
	if len(parts) == 2 && parts[0] == "lookups" && (parts[1] == "persons" || parts[1] == "clubs") {
		out := H{}
		for _, x := range state.Items {
			if x.Kind == "players" && len(x.Versions) > 0 {
				v := x.Versions[len(x.Versions)-1]
				if parts[1] == "clubs" {
					if v.Club != "" {
						out[v.Club] = v.Club
					}
				} else {
					out[v.Person] = summary(v)
				}
			}
		}
		c.JSON(200, out)
		return true
	}
	if len(parts) == 2 && parts[0] == "lookups" {
		c.JSON(200, dictionary()[parts[1]])
		return true
	}
	if len(parts) > 1 {
		x := state.Items[parts[1]]
		if x == nil || x.Kind != parts[0] {
			return false
		}
		if len(parts) == 2 {
			c.JSON(200, x)
			return true
		}
		switch parts[2] {
		case "references":
			c.JSON(200, references(x.ID, now))
		case "draft":
			c.JSON(200, H{"draft": x.Draft, "edit_rev": x.Edit, "base_version": len(x.Versions)})
		case "versions":
			if len(parts) == 4 {
				v, _ := strconv.Atoi(parts[3])
				if v < 1 || v > len(x.Versions) {
					fail(c, 404, "版本不存在")
				} else {
					c.JSON(200, x.Versions[v-1])
				}
			} else {
				c.JSON(200, x.Versions)
			}
		case "entries":
			if len(x.Versions) > 0 {
				c.JSON(200, x.Versions[len(x.Versions)-1].Ordinary)
			} else {
				c.JSON(200, normal())
			}
		case "metrics":
			if !allowed(user, "metrics.read") {
				return false
			}
			s, ok := snapshot()
			if !ok {
				fail(c, 503, "统计源未接入")
				return true
			}
			all := metrics(s)
			v := c.DefaultQuery("version", strconv.Itoa(len(x.Versions)))
			k := x.ID + "/V" + v
			if x.Kind == "pools" {
				c.JSON(200, all["pools"].(map[string][2]int)[k])
			} else {
				c.JSON(200, all["events"].(map[string][4]int)[k])
			}
		default:
			return false
		}
		return true
	}
	if !strings.Contains(" players pools events rules calendar ", " "+parts[0]+" ") {
		return false
	}
	limit, _ := strconv.Atoi(c.DefaultQuery("limit", "24"))
	limit = max(1, min(100, limit))
	ids := []string{}
	from, _ := time.Parse(time.RFC3339, c.Query("from"))
	to, _ := time.Parse(time.RFC3339, c.Query("to"))
	for k, x := range state.Items {
		if k <= c.Query("cursor") {
			continue
		}
		v := x.Draft
		if len(x.Versions) > 0 {
			v = &x.Versions[len(x.Versions)-1]
		}
		if parts[0] == "calendar" {
			if len(x.Versions) == 0 || x.Kind != "events" && x.Kind != "pools" || !v.End.After(from) || !to.IsZero() && !v.Start.Before(to) {
				continue
			}
		} else if x.Kind != parts[0] {
			continue
		}
		if strings.Contains(strings.ToLower(v.Name+v.Code+v.Series), strings.ToLower(c.Query("q"))) {
			ids = append(ids, k)
		}
	}
	sort.Strings(ids)
	next := ""
	if len(ids) > limit {
		ids = ids[:limit]
		next = ids[limit-1]
	}
	out := []*Item{}
	for _, k := range ids {
		out = append(out, state.Items[k])
	}
	c.JSON(200, H{"items": out, "next_cursor": next})
	return true
}
