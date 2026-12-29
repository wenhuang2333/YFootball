package main

import (
	"fmt"
	"github.com/gin-gonic/gin"
	"strings"
	"time"
)

type Binding struct {
	ID, Asset string
	Version   int
}

func binding(c *gin.Context, path, user string) bool {
	if path != "/imports/bind" && path != "/imports/bind-preview" {
		return false
	}
	if c.Request.Method != "POST" || !allowed(user, "asset.write") || !allowed(user, "player.commit") {
		fail(c, 403, "需要素材与卡片提交权限")
		return true
	}
	var p struct {
		Rows           []Binding
		Digest, Reason string
	}
	if c.ShouldBindJSON(&p) != nil || len(p.Rows) == 0 || len(p.Rows) > 100 {
		fail(c, 400, "每批 1–100 条")
		return true
	}
	key := user + "/bind/" + c.GetHeader("X-Idempotency-Key")
	if c.GetHeader("X-Idempotency-Key") == "" {
		fail(c, 400, "缺少幂等键")
		return true
	}
	if r, ok := state.Receipts[key]; ok {
		if r.Hash != hash(p) {
			fail(c, 409, "请求键冲突")
		} else {
			c.JSON(200, r.Result)
		}
		return true
	}
	seen := map[string]bool{}
	diff := []H{}
	for j, x := range p.Rows {
		i := state.Items[x.ID]
		if seen[x.ID] || i == nil || i.Kind != "players" || i.Disabled || i.Draft != nil || x.Version <= 0 || len(i.Versions) != x.Version || !assetExists(x.Asset) || len(x.Asset) != 64 {
			fail(c, 409, fmt.Sprintf("第 %d 行存在草稿、重复、版本冲突或无效卡面", j+1))
			return true
		}
		seen[x.ID] = true
		v := i.Versions[x.Version-1]
		if v.Series != "" && v.Series != seriesFromKey(x.Asset) {
			fail(c, 409, "卡面系列与球员不一致")
			return true
		}
		diff = append(diff, H{"name": v.Name, "code": v.Code, "from": v.Asset, "to": x.Asset, "id": x.ID, "revision": x.Version + 1})
	}
	d := hash(user, p.Rows, diff)
	if path == "/imports/bind-preview" {
		c.JSON(200, H{"digest": d, "diff": diff})
		return true
	}
	if d != p.Digest || strings.TrimSpace(p.Reason) == "" {
		fail(c, 409, "请核对预览并填写原因")
		return true
	}
	for _, x := range p.Rows {
		i := state.Items[x.ID]
		v := i.Versions[x.Version-1]
		if v.Series != "" && v.Series != seriesFromKey(x.Asset) {
			fail(c, 409, "卡面系列与球员不一致")
			return true
		}
		v.Asset = x.Asset
		i.Versions = append(i.Versions, v)
		i.Edit++
		i.Control++
	}
	state.Catalog++
	for _, row := range p.Rows {
		announce(state.Items[row.ID])
	}
	result := H{"catalog_version": state.Catalog, "request_id": key, "diff": diff}
	state.Receipts[key] = Receipt{hash(p), result}
	state.Logs = append(state.Logs, H{"user": user, "action": "imports/bind", "reason": p.Reason, "time": time.Now(), "receipt": result})
	if save() != nil {
		load()
		fail(c, 500, "存储失败")
		return true
	}
	c.JSON(200, result)
	return true
}
