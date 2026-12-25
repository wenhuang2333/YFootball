package main

import (
	"github.com/gin-gonic/gin"
	"golang.org/x/crypto/bcrypt"
	"net/http"
	"net/url"
	"os"
	"regexp"
	"slices"
	"strings"
	"time"
	"yfootball/internal/coord"
)

func localTest() bool {
	addr := os.Getenv("LISTEN_ADDR")
	return os.Getenv("ADMIN_PASSWORD") == "" && os.Getenv("DATABASE_URL") == "" && (addr == "" || strings.HasPrefix(addr, "127.0.0.1:"))
}
func rootName() string {
	if localTest() {
		return "111"
	}
	return "admin"
}
func rootPassword() string {
	if localTest() {
		return "111"
	}
	return os.Getenv("ADMIN_PASSWORD")
}

type Account struct {
	Permissions []string
	Disabled    bool
	Password    string
	Revision    int
}

var permissions = strings.Fields("metrics.read content.read content.edit asset.write player.commit pool.publish event.publish support.read rules.publish access.manage audit.read backup.read")
var attempts = map[string][]time.Time{}

type Change struct {
	User, Password string
	Permissions    []string
	Disabled       bool
	Revision       int
}

func allowed(user, permission string) bool {
	a := state.Accounts[user]
	return user == rootName() && rootPassword() != "" || a != nil && !a.Disabled && slices.Contains(a.Permissions, permission)
}
func rights(user string) []string {
	if user == rootName() {
		return permissions
	}
	return state.Accounts[user].Permissions
}
func accounts() H {
	out := H{rootName(): H{"Permissions": permissions}}
	for k, a := range state.Accounts {
		out[k] = H{"Permissions": a.Permissions, "Disabled": a.Disabled, "Revision": a.Revision}
	}
	return out
}
func change(p Change) string {
	if p.User == "111" || p.User == "admin" || !regexp.MustCompile("^[a-zA-Z0-9_.-]{3,48}$").MatchString(p.User) {
		return "保留账号或账号格式错误"
	}
	a := state.Accounts[p.User]
	if a == nil {
		a = &Account{}
	}
	if a.Revision != p.Revision {
		return "账号版本已变更"
	}
	for _, v := range p.Permissions {
		if !slices.Contains(permissions, v) {
			return "无效授权"
		}
	}
	if p.Password != "" || a.Password == "" {
		if len(p.Password) < 12 || len(p.Password) > 72 {
			return "密码需为 12–72 字节"
		}
		b, e := bcrypt.GenerateFromPassword([]byte(p.Password), 12)
		if e != nil {
			return "口令处理失败"
		}
		a.Password = string(b)
	}
	a.Disabled = p.Disabled
	a.Revision++
	a.Permissions = p.Permissions
	state.Accounts[p.User] = a
	for k, v := range sessions {
		if v.User == p.User {
			delete(sessions, k)
		}
	}
	return ""
}
func needs(path string) string {
	if path == "/accounts" {
		return "access.manage"
	}
	if path == "/support" {
		return "support.read"
	}
	if path == "/assets" {
		return "asset.write"
	}
	if strings.HasSuffix(path, "/draft") || strings.HasSuffix(path, "/preview") {
		return "content.edit"
	}
	switch strings.Split(strings.TrimPrefix(path, "/"), "/")[0] {
	case "players":
		return "player.commit"
	case "pools":
		return "pool.publish"
	case "events":
		return "event.publish"
	case "rules":
		return "rules.publish"
	}
	return "access.manage"
}
func validSession(v Session) bool {
	if v.User == rootName() {
		return true
	}
	a := state.Accounts[v.User]
	return a != nil && !a.Disabled
}
func issue(c *gin.Context, user string) {
	t, r, csrf := id(), id(), id()
	sessions[hash(t)] = Session{user, time.Now().Add(30 * time.Minute), hash(r), hash(csrf)}
	if save() != nil {
		load()
		fail(c, 409, "会话写入冲突，请重试")
		return
	}
	coord.Put("refresh:"+hash(r), hash(t), 8*time.Hour)
	c.SetSameSite(http.SameSiteStrictMode)
	c.SetCookie("yf_refresh", r, 28800, "/admin/api/v1/auth", "", c.Request.TLS != nil || os.Getenv("SECURE_COOKIE") == "1", true)
	c.JSON(200, H{"token": t, "user": user, "csrf": csrf, "rights": rights(user), "expires": sessions[hash(t)].Until})
}
func auth(c *gin.Context, path, token string, now time.Time) bool {
	if c.Request.Method != "POST" {
		return false
	}
	if origin := c.GetHeader("Origin"); origin != "" {
		u, e := url.Parse(origin)
		if e != nil || u.Host != c.Request.Host {
			fail(c, 403, "请求来源无效")
			return true
		}
	}
	if path == "/auth/login" {
		for k, s := range sessions {
			if !now.Before(s.Until.Add(450 * time.Minute)) {
				delete(sessions, k)
			}
		}
		var p struct{ User, Password string }
		c.ShouldBindJSON(&p)
		k := c.RemoteIP()
		recent := attempts[k][:0]
		for _, t := range attempts[k] {
			if now.Sub(t) < time.Minute {
				recent = append(recent, t)
			}
		}
		if len(recent) >= 10 || coord.Limited(hash(k, p.User)) {
			fail(c, 429, "请稍后登录")
			return true
		}
		a := state.Accounts[p.User]
		if !(p.User == rootName() && p.Password != "" && p.Password == rootPassword() || a != nil && !a.Disabled && bcrypt.CompareHashAndPassword([]byte(a.Password), []byte(p.Password)) == nil) {
			attempts[k] = append(recent, now)
			fail(c, 401, "账号或密码错误")
			return true
		}
		issue(c, p.User)
		return true
	}
	if path == "/auth/refresh" || path == "/auth/logout" {
		cookie, _ := c.Cookie("yf_refresh")
		// Cache only the lookup index. Revocation and expiry always come from the current session map.
		candidates := sessions
		if k := coord.Get("refresh:" + hash(cookie)); k != "" {
			if v, ok := sessions[k]; ok && v.Refresh == hash(cookie) {
				candidates = map[string]Session{k: v}
			}
		}
		for k, v := range candidates {
			if validSession(v) && v.Refresh == hash(cookie) && v.CSRF == hash(c.GetHeader("X-CSRF")) && now.Before(v.Until.Add(450*time.Minute)) {
				if path == "/auth/logout" && k != token {
					continue
				}
				delete(sessions, k)
				if path == "/auth/refresh" {
					issue(c, v.User)
				} else {
					if save() != nil {
						load()
						fail(c, 409, "注销冲突，请重试")
						return true
					}
					c.SetCookie("yf_refresh", "", -1, "/admin/api/v1/auth", "", false, true)
					c.JSON(200, H{})
				}
				return true
			}
		}
		fail(c, 401, "会话已失效")
		return true
	}
	return false
}
