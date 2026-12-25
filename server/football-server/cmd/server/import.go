package main

import (
	"github.com/gin-gonic/gin"
	"strings"
	"time"
)

// New editions only. Existing records must go through a versioned revision.
func playerImport(c *gin.Context, path, user string) bool {
	if path != "/players/import-preview" && path != "/players/import" {
		return false
	}
	commit := path == "/players/import"
	if c.Request.Method != "POST" || !allowed(user, "content.edit") || commit && !allowed(user, "player.commit") {
		fail(c, 403, "缺少导入权限")
		return true
	}
	var req struct {
		Rows           []Form
		Reason, Digest string
	}
	if c.ShouldBindJSON(&req) != nil || len(req.Rows) < 1 || len(req.Rows) > 200 {
		fail(c, 400, "每批导入 1–200 张，检查数据格式")
		return true
	}
	key := c.GetHeader("X-Idempotency-Key")
	if key == "" {
		fail(c, 400, "需要幂等键")
		return true
	}
	key = user + "/import/" + key
	requestHash := hash(req)
	if old, ok := state.Receipts[key]; ok {
		if old.Hash != requestHash {
			fail(c, 409, "请求键冲突")
		} else {
			c.JSON(200, old.Result)
		}
		return true
	}
	rows := []H{}
	issues := []H{}
	people := map[string]bool{}
	editions := map[[3]string]bool{}
	for j := range req.Rows {
		v := &req.Rows[j]
		v.Stages = nil
		v.Ordinary = nil
		v.Targets = nil
		if v.Series == "普通" && v.Stars >= 1 && v.Stars <= 5 && v.Cap == 0 && v.Growth == nil {
			v.Cap = 10 + 5*v.Stars
			v.Points = v.Stars + 1
			v.Mul = []int{0, 7500, 8800, 10000, 11500, 13000}[v.Stars]
			v.Growth = make([]int, 30)
			for n := range v.Growth {
				v.Growth[n] = 10000
			}
		}
		_, msg := check(&Item{Kind: "players"}, v, time.Now())
		if v.Asset != "" && !allowed(user, "asset.write") {
			msg = "关联素材需要 asset.write"
		}
		identity := [3]string{v.Person, v.Series, v.Code}
		if old, ok := people[v.Person]; ok && old != v.History || editions[identity] {
			msg = "同批人物身份冲突或重复发行"
		}
		if msg != "" {
			issues = append(issues, H{"line": j + 1, "name": v.Name, "error": msg})
			continue
		}
		people[v.Person] = v.History
		editions[identity] = true
		rows = append(rows, H{"Name": v.Name, "Code": v.Code, "Series": v.Series, "Person": v.Person, "OVR": v.OVR, "Stars": v.Stars})
	}
	digest := hash("player-import-v1", user, req.Rows, rows)
	if !commit {
		c.JSON(200, H{"rows": rows, "issues": issues, "digest": digest})
		return true
	}
	if len(issues) > 0 || req.Digest != digest || strings.TrimSpace(req.Reason) == "" {
		fail(c, 409, "请修复冲突、重新核对并填写导入原因")
		return true
	}
	for n, v := range req.Rows {
		k := id()
		state.Items[k] = &Item{ID: k, Kind: "players", Versions: []Form{v}, Edit: 1, Control: 1}
		rows[n]["ID"] = k
	}
	state.Catalog++
	for _, row := range rows {
		announce(state.Items[row["ID"].(string)])
	}
	out := H{"request_id": key, "rows": rows, "catalog_version": state.Catalog}
	state.Receipts[key] = Receipt{requestHash, out}
	state.Logs = append(state.Logs, H{"time": time.Now(), "action": path, "user": user, "reason": req.Reason, "receipt": out})
	if save() != nil {
		load()
		fail(c, 500, "批次保存失败")
		return true
	}
	c.JSON(200, out)
	return true
}
