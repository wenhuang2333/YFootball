package main

import (
	"crypto/sha256"
	"fmt"
	"github.com/gin-gonic/gin"
	"io"
	"yfootball/internal/transcode"

	"os"
	"regexp"
	"slices"
	"sort"
	"strings"
	"time"
)

type Upload struct {
	Attempt                                                   string
	ID, User, Name, Purpose, SHA, Batch, Status, Error, Asset string
	Series, Category, LayoutKey                               string
	SeriesMeta                                                *SeriesMeta
	Bytes                                                     int
	Expires                                                   time.Time
	Variants                                                  []Variant
}
type Variant = transcode.Variant
type ticket struct {
	ID    string
	Until time.Time
}

var tickets = map[string]ticket{}

func issueTicket(u *Upload) H {
	for k, x := range tickets {
		if x.ID == u.ID {
			delete(tickets, k)
		}
	}
	t := id()
	u.Expires = time.Now().Add(10 * time.Minute)
	tickets[hash(t)] = ticket{u.ID, u.Expires}
	return H{"upload_id": u.ID, "put_url": "/admin/api/v1/staging/" + t, "expires_at": u.Expires}
}
func staging(c *gin.Context, k string) {
	k = hash(k)
	t, ok := tickets[k]
	if !ok || time.Now().After(t.Until) {
		fail(c, 403, "上传授权已过期")
		return
	}
	u := state.Uploads[t.ID]
	if u == nil || u.Status != "PENDING" {
		fail(c, 409, "上传状态失效")
		return
	}
	b, e := io.ReadAll(io.LimitReader(c.Request.Body, int64(u.Bytes+1)))
	if e != nil || len(b) != u.Bytes || fmt.Sprintf("%x", sha256.Sum256(b)) != u.SHA {
		fail(c, 422, "文件长度或 SHA-256 不一致")
		return
	}
	if os.WriteFile("data/stage-"+u.ID, b, 0600) != nil {
		fail(c, 500, "上传写入失败")
		return
	}
	delete(tickets, k)
	u.Status = "STAGED"
	if save() != nil {
		load()
		fail(c, 500, "上传状态写入失败")
		return
	}
	c.Status(204)
}
func uploads(c *gin.Context, path, user string) bool {
	if !(strings.HasPrefix(path, "/uploads/") || path == "/assets" && c.Request.Method == "POST" && strings.HasPrefix(c.ContentType(), "application/json") || path == "/imports") {
		return false
	}
	if !allowed(user, "asset.write") {
		fail(c, 403, "缺少素材权限")
		return true
	}
	if path == "/imports" && c.Request.Method == "GET" {
		out := []Upload{}
		for _, u := range state.Uploads {
			if u.User == user {
				out = append(out, *u)
			}
		}
		sort.Slice(out, func(i, j int) bool { return out[i].Expires.After(out[j].Expires) })
		c.JSON(200, out)
		return true
	}
	parts := strings.Split(path, "/")
	if len(parts) == 3 && c.Request.Method == "GET" {
		u := state.Uploads[parts[2]]
		if u == nil || u.User != user {
			fail(c, 404, "上传不存在")
		} else {
			c.JSON(200, u)
		}
		return true
	}
	key := c.GetHeader("X-Idempotency-Key")
	if c.Request.Method != "POST" || key == "" {
		fail(c, 400, "请求无效")
		return true
	}
	var p Upload
	if c.ShouldBindJSON(&p) != nil {
		fail(c, 400, "上传声明无效")
		return true
	}
	receipt := user + "/upload/" + key
	h := hash(path, p)
	if r, ok := state.Receipts[receipt]; ok {
		if r.Hash != h {
			fail(c, 409, "请求键冲突")
		} else {
			c.JSON(200, r.Result)
		}
		return true
	}
	var out H
	if path == "/assets" {
		if p.Name == "" || len(p.Name) > 512 || p.Bytes <= 0 || p.Bytes > 16<<20 || !regexp.MustCompile("^[a-f0-9]{64}$").MatchString(p.SHA) || !slices.Contains([]string{"card", "event", "banner", "portrait", "badge"}, p.Purpose) {
			fail(c, 400, "文件用途、大小或哈希无效")
			return true
		}
		if msg := validateSeriesMeta(p.SeriesMeta); msg != "" {
			fail(c, 400, msg)
			return true
		}
		series := strings.TrimSpace(p.Series)
		category := "system"
		if p.Purpose == "card" {
			if series == "" {
				series = "Moment"
			}
			spec, ok := findSeries(series)
			if !ok {
				fail(c, 400, "无效的卡牌系列")
				return true
			}
			category = spec.Category
		} else {
			series = ""
		}
		u := &Upload{ID: id(), Name: p.Name, Purpose: p.Purpose, Series: series, Category: category, LayoutKey: p.LayoutKey, SeriesMeta: p.SeriesMeta, Bytes: p.Bytes, SHA: p.SHA, Batch: p.Batch, User: user, Status: "PENDING"}
		state.Uploads[u.ID] = u
		out = issueTicket(u)
	} else if len(parts) == 4 {
		u := state.Uploads[parts[2]]
		if u == nil || u.User != user {
			fail(c, 404, "上传不存在")
			return true
		}
		switch parts[3] {
		case "renew":
			if u.Status == "PENDING" {
				out = issueTicket(u)
			}
		case "complete":
			if u.Status == "STAGED" {
				u.Attempt = id()
				u.Status = "QUEUED"
			}
			if u.Status != "PENDING" {
				out = H{"upload_id": u.ID, "status": u.Status}
			}
		case "retry":
			if u.Status == "FAILED" {
				u.Error = ""
				u.Attempt = id()
				u.Status = "QUEUED"
				out = H{"upload_id": u.ID}
			}
		}
	}
	if out == nil {
		fail(c, 409, "当前任务状态不支持此操作")
		return true
	}
	state.Receipts[receipt] = Receipt{h, out}
	if save() != nil {
		load()
		fail(c, 500, "记录任务失败")
		return true
	}
	c.JSON(200, out)
	return true
}
