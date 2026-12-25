package main

import (
	"crypto/subtle"
	"encoding/json"
	"github.com/gin-gonic/gin"
	"os"
	"sort"
	"strconv"
	"strings"
	"time"
	"yfootball/internal/coord"
)

func summary(v Form) H {
	total := 0
	for _, t := range v.Targets {
		total += t.Units
	}
	return H{"History": v.History, "TargetCount": len(v.Targets), "Total": total, "NormalCount": len(v.Ordinary), "StagesCount": len(v.Stages), "Name": v.Name, "Person": v.Person, "Club": v.Club, "Nation": v.Nation, "Season": v.Season, "Series": v.Series, "Code": v.Code, "Pos": v.Pos, "OVR": v.OVR, "Stars": v.Stars, "Asset": v.Asset, "ArtMode": v.ArtMode, "LayoutKey": v.LayoutKey, "Start": v.Start, "End": v.End, "Notice": v.Notice, "Sort": v.Sort, "Price": v.Price, "Ten": v.Ten, "Value": v.Value}
}
func index() H {
	items := H{}
	for k, i := range state.Items {
		versions := make([]H, len(i.Versions))
		for j, v := range i.Versions {
			versions[j] = summary(v)
		}
		x := H{"ID": k, "Kind": i.Kind, "Edit": i.Edit, "Control": i.Control, "Paused": i.Paused, "Ended": i.Ended, "Disabled": i.Disabled, "Versions": versions, "Brief": true}
		if i.Draft != nil {
			x["Draft"] = summary(*i.Draft)
		}
		items[k] = x
	}
	return items
}

// Private, server-to-server projection. Never expose this route through the admin proxy.
func catalog(c *gin.Context) {
	key := os.Getenv("GAME_SERVICE_KEY")
	if len(key) < 32 || subtle.ConstantTimeCompare([]byte(c.GetHeader("Authorization")), []byte("Bearer "+key)) != 1 {
		fail(c, 401, "服务凭据无效")
		return
	}
	mu.Lock()
	defer mu.Unlock()
	syncState()
	now := time.Now().UTC()
	kind := c.Param("kind")
	k := c.Query("id")
	if !strings.Contains(" players pools events rules ", " "+kind+" ") {
		fail(c, 404, "类型无效")
		return
	}
	if k != "" {
		i := state.Items[k]
		if i == nil || i.Kind != kind || len(i.Versions) == 0 {
			fail(c, 404, "记录不存在")
			return
		}
		n, _ := strconv.Atoi(c.DefaultQuery("version", strconv.Itoa(len(i.Versions))))
		if n < 1 || n > len(i.Versions) {
			fail(c, 404, "版本不存在")
			return
		}
		v := i.Versions[n-1]
		cacheKey := "published:" + hash(kind, k, n, state.Catalog)
		body := coord.Get(cacheKey)
		if body == "" || !json.Valid([]byte(body)) {
			body = encoded(v)
			if len(body) < 2<<20 {
				coord.Put(cacheKey, body, 5*time.Minute)
			}
		}
		snapshot := json.RawMessage(body)
		digest := hash(snapshot)
		open := !i.Disabled && !i.Paused && !i.Ended && n == len(i.Versions)
		if kind == "events" || kind == "pools" {
			open = open && observe(v, now) == "开放中"
		}
		c.JSON(200, H{"id": k, "version": n, "control_rev": i.Control, "active": open, "catalog_version": state.Catalog, "server_now": now, "snapshot": snapshot, "digest": digest})
		return
	}
	ids := []string{}
	for key, i := range state.Items {
		if i.Kind != kind || i.Disabled || i.Ended || len(i.Versions) == 0 || key <= c.Query("cursor") {
			continue
		}
		v := i.Versions[len(i.Versions)-1]
		if kind == "pools" || kind == "events" {
			if now.Before(v.Notice) || !now.Before(v.End) {
				continue
			}
		}
		ids = append(ids, key)
	}
	sort.Strings(ids)
	next := ""
	if len(ids) > 24 {
		ids = ids[:24]
		next = ids[23]
	}
	out := []H{}
	for _, k := range ids {
		i := state.Items[k]
		v := i.Versions[len(i.Versions)-1]
		x := summary(v)
		x["id"] = k
		x["version"] = len(i.Versions)
		x["paused"] = i.Paused
		out = append(out, x)
	}
	c.JSON(200, H{"items": out, "next_cursor": next, "catalog_version": state.Catalog, "server_now": now})
}
