package main

import (
	"github.com/gin-gonic/gin"
	"net/url"
	"strconv"
	"strings"
	"time"
)

// Only accept the reason in a header so it does not end up in browser history.
func supportRead(c *gin.Context, path, user string) bool {
	if !strings.HasPrefix(path, "/users/") || c.Request.Method != "GET" {
		return false
	}
	if !allowed(user, "support.read") {
		fail(c, 403, "无客服查询权限")
		return true
	}
	reason, err := url.PathUnescape(c.GetHeader("X-Query-Reason"))
	parts := strings.Split(strings.Trim(path, "/"), "/")
	if err != nil || len(parts) < 3 || parts[2] != "saves" || strings.TrimSpace(reason) == "" || len(reason) > 1024 {
		fail(c, 400, "请提供查询原因与账号")
		return true
	}
	snap, ok := snapshot()
	if !ok {
		fail(c, 503, "存档读取源不可用")
		return true
	}
	u, exists := snap.Users[parts[1]]
	rid := id()
	audit := H{"request_id": rid, "subject": hash(parts[1])[:12], "found": exists}
	state.Logs = append(state.Logs, H{"time": time.Now(), "user": user, "action": "support/" + strings.Join(parts[2:], "/"), "reason": reason, "receipt": audit})
	if save() != nil {
		load()
		fail(c, 500, "审计失败，禁止读取")
		return true
	}
	c.Header("Cache-Control", "private, no-store")
	c.Header("X-Request-ID", rid)
	if !exists {
		fail(c, 404, "未找到账号")
		return true
	}
	if len(parts) == 3 {
		items := []H{}
		for _, s := range u.Saves {
			items = append(items, H{"id": s.ID, "cards": len(s.Cards), "batches": len(s.Batches), "attempts": len(s.Attempts)})
		}
		c.JSON(200, H{"items": items, "as_of": snap.AsOf})
		return true
	}
	for _, s := range u.Saves {
		if s.ID != parts[3] {
			continue
		}
		if len(parts) == 5 && parts[4] == "players" {
			n, _ := strconv.Atoi(c.Query("cursor"))
			n = max(0, min(n, len(s.Cards)))
			limit, _ := strconv.Atoi(c.DefaultQuery("limit", "24"))
			end := min(n+max(1, min(limit, 100)), len(s.Cards))
			next := ""
			if end < len(s.Cards) {
				next = strconv.Itoa(end)
			}
			c.JSON(200, H{"items": s.Cards[n:end], "next_cursor": next})
			return true
		}
		if len(parts) == 7 && parts[4] == "gacha" && parts[5] == "batches" {
			for _, batch := range s.Batches {
				if batch.ID == parts[6] {
					c.JSON(200, batch)
					return true
				}
			}
		}
		if len(parts) == 6 && parts[4] == "event-attempts" {
			for _, a := range s.Attempts {
				if a.ID == parts[5] {
					c.JSON(200, a)
					return true
				}
			}
		}
	}
	fail(c, 404, "未找到该账号下的存档或记录")
	return true
}
