package main

import (
	"crypto/rand"
	"crypto/sha256"
	"encoding/json"
	"fmt"
	"github.com/gin-gonic/gin"
	"gorm.io/driver/postgres"
	"gorm.io/gorm"
	"net/http"
	"os"
	"strconv"
	"strings"
	"sync"
	"time"
	"yfootball/internal/coord"
)

type H = gin.H
type Target struct {
	ID         string
	Rev, Units int
}
type Form struct {
	AllPack []Reward
	Player
	Price, Ten                             int64
	Sort                                   int
	Rules                                  string
	Ordinary                               []Target
	Name, Series, Code, Asset, Pos, Skills string
	D, V                                   []float64
	Targets                                []Target
	Stages                                 []Stage
	Bonus, Value                           int
	Start, End, Notice                     time.Time
}
type Item struct {
	ID, Kind                string
	Edit, Control           int
	Draft                   *Form
	Versions                []Form
	Paused, Ended, Disabled bool
}
type Receipt struct {
	Hash   string
	Result H
}
type State struct {
	Outbox        []Notice
	Sessions      map[string]Session
	Tickets       map[string]ticket
	Catalog       int64
	Uploads       map[string]*Upload
	Accounts       map[string]*Account
	PlayerUsers    map[string]*PlayerUser
	PlayerSessions map[string]PlayerSession
	Items          map[string]*Item
	Assets        map[string]string
	AssetMeta     map[string]*AssetMeta
	SeriesConfigs map[string]*SeriesMeta
	Logs          []H
	Receipts      map[string]Receipt
}
type Session struct {
	User          string
	Until         time.Time
	Refresh, CSRF string
}

var sessions = map[string]Session{}
var mu sync.Mutex
var db *gorm.DB
var state State

func id() string           { b := make([]byte, 16); rand.Read(b); return fmt.Sprintf("%x", b) }
func hash(a ...any) string { b, _ := json.Marshal(a); return fmt.Sprintf("%x", sha256.Sum256(b)) }
func load() {
	raw, readErr := os.ReadFile("data/state.json")
	if db == nil && readErr != nil && !os.IsNotExist(readErr) {
		panic(readErr)
	}
	if db != nil {
		var s string
		if err := db.Raw("select payload::text,revision from ops_state where id=1").Row().Scan(&s, &generation); err != nil {
			panic(err)
		}
		raw = []byte(s)
		persisted = map[string]string{}
		auditCount = 0
	}
	state = State{Sessions: map[string]Session{}, Tickets: map[string]ticket{}, Uploads: map[string]*Upload{}, Accounts: map[string]*Account{}, PlayerUsers: map[string]*PlayerUser{}, PlayerSessions: map[string]PlayerSession{}, Items: map[string]*Item{}, Assets: map[string]string{}, AssetMeta: map[string]*AssetMeta{}, SeriesConfigs: map[string]*SeriesMeta{}, Receipts: map[string]Receipt{}}
	if len(raw) > 0 {
		if err := json.Unmarshal(raw, &state); err != nil {
			panic(err)
		}
	}
	if state.PlayerUsers == nil {
		state.PlayerUsers = map[string]*PlayerUser{}
	}
	if state.PlayerSessions == nil {
		state.PlayerSessions = map[string]PlayerSession{}
	}
	if state.AssetMeta == nil {
		state.AssetMeta = map[string]*AssetMeta{}
	}
	if state.SeriesConfigs == nil {
		state.SeriesConfigs = map[string]*SeriesMeta{}
	}
	sessions = state.Sessions
	tickets = state.Tickets
}
func save() error {
	state.Sessions = sessions
	state.Tickets = tickets
	b, err := json.Marshal(state)
	if err != nil {
		return err
	}
	if db != nil {
		if err := project(b); err != nil {
			return err
		}
		coord.Notify("state", strconv.FormatInt(generation, 10))
		return nil
	}
	if err = os.WriteFile("data/tmp", b, 0600); err != nil {
		return err
	}
	return os.Rename("data/tmp", "data/state.json")
}
func changes(before, after any) H {
	decode := func(v any) H { b, _ := json.Marshal(v); var m H; json.Unmarshal(b, &m); return m }
	a, b := decode(before), decode(after)
	out := H{}
	for k, v := range b {
		if hash(a[k]) != hash(v) {
			out[k] = []any{a[k], v}
		}
	}
	return out
}
func fail(c *gin.Context, n int, s string) { c.JSON(n, H{"error": s}) }
func handle(c *gin.Context) {
	mu.Lock()
	locked := true
	defer func() {
		if locked {
			mu.Unlock()
		}
	}()
	syncState()
	now := time.Now().UTC()
	path := c.Param("path")
	c.Header("Cache-Control", "private, no-store")
	token := hash(strings.TrimPrefix(c.GetHeader("Authorization"), "Bearer "))
	if c.Request.Method == "PUT" && strings.HasPrefix(path, "/staging/") {
		staging(c, strings.TrimPrefix(path, "/staging/"))
		return
	}
	if path == "/auth/config" && c.Request.Method == "GET" {
		c.JSON(200, H{"local": localTest(), "user": rootName()})
		return
	}
	if auth(c, path, token, now) {
		return
	}
	s := sessions[token]
	if !s.Until.After(now) || !validSession(s) {
		fail(c, 401, "请重新登录")
		return
	}
	if c.Request.Method != "GET" && c.GetHeader("X-Idempotency-Key") != "" {
		release, ok := coord.Lease("request:"+hash(s.User, c.GetHeader("X-Idempotency-Key")), 30*time.Second)
		if !ok {
			fail(c, 409, "请求处理中，请按原键查回执")
			return
		}
		defer release()
	}
	if supportRead(c, path, s.User) || playerImport(c, path, s.User) || binding(c, path, s.User) || uploads(c, path, s.User) || seriesAdmin(c, path, s.User) {
		return
	}
	if c.Request.Method == "GET" {
		if read(c, path, s.User, now) {
			return
		}
		if (allowed(s.User, "content.read") || allowed(s.User, "asset.write")) && strings.HasPrefix(path, "/assets/") {
			k := strings.TrimPrefix(path, "/assets/")
			if assetExists(k) {
				mu.Unlock()
				locked = false
				serveImage(c, k)
				return
			}
		}
		fail(c, 404, "不存在")
		return
	}
	if c.Request.Method != "POST" && c.Request.Method != "PUT" {
		fail(c, 405, "不支持的请求方法")
		return
	}
	publishPreview := strings.HasSuffix(path, "/preview") && allowed(s.User, needs(strings.TrimSuffix(path, "preview")+"publish")) && allowed(s.User, "content.read")
	if !allowed(s.User, needs(path)) && !publishPreview {
		fail(c, 403, "只读账号")
		return
	}
	key := c.GetHeader("X-Idempotency-Key")
	if key == "" || len(key) > 256 {
		fail(c, 400, "缺少幂等键")
		return
	}
	key = s.User + "/" + key
	var p struct {
		Change         Change
		Form           Form
		Observe        time.Time
		Reason, Digest string
	}
	if path == "/assets" {
		fail(c, 415, "请先以 JSON 申请上传授权")
		return
	}
	if c.ShouldBindJSON(&p) != nil {
		fail(c, 400, "表单格式错误，请检查时间与整数")
		return
	}
	rev := c.GetHeader("If-Match")
	h := hash(path, p, rev, s.User)
	if r, ok := state.Receipts[key]; ok {
		if r.Hash != h {
			fail(c, 409, "请求键已使用")
			return
		}
		cacheKey := "receipt:" + hash(key, h)
		if body := coord.Get(cacheKey); body != "" && json.Valid([]byte(body)) && hash(r.Result) == hash(json.RawMessage(body)) {
			c.Data(200, "application/json", []byte(body))
		} else {
			c.JSON(200, r.Result)
		}
		return
	}
	result := H{"request_id": key}
	if path == "/accounts" {
		if strings.TrimSpace(p.Reason) == "" {
			fail(c, 400, "请填写改权原因")
			return
		}
		before := accounts()[p.Change.User]
		if msg := change(p.Change); msg != "" {
			fail(c, 400, msg)
			return
		}
		result["account"] = p.Change.User
		result["before"] = before
		result["after"] = accounts()[p.Change.User]
	} else if path == "/support" {
		if strings.TrimSpace(p.Reason) == "" || p.Form.Name == "" {
			fail(c, 400, "请填写账号与原因")
			return
		}
		snap, ok := snapshot()
		if !ok {
			fail(c, 503, "游戏存档读取源尚未接入")
			return
		}
		u, ok := snap.Users[p.Form.Name]
		result["subject"] = hash(p.Form.Name)[:12]
		result["found"] = ok
		if ok {
			b, _ := json.MarshalIndent(u.Saves, "", "  ")
			result["summary"] = string(b)
		} else {
			result["summary"] = "未找到账号"
		}
	} else {
		parts := strings.Split(strings.Trim(path, "/"), "/")
		if len(parts) != 3 {
			fail(c, 404, "路径错误")
			return
		}
		kind, k, action := parts[0], parts[1], parts[2]
		if kind != "players" && kind != "pools" && kind != "events" && kind != "rules" {
			fail(c, 404, "类型错误")
			return
		}
		i := state.Items[k]
		if i == nil && action == "draft" && k == "new" {
			i = &Item{Kind: kind, ID: id()}
		}
		if i == nil || i.Kind != kind {
			fail(c, 404, "记录不存在")
			return
		}
		version := len(i.Versions)
		expected := i.Edit
		control := action != "draft" && action != "preview" && action != "publish"
		if control {
			expected = i.Control
		}
		if rev != strconv.Itoa(expected) {
			fail(c, 409, "版本冲突，请刷新并核对最新记录")
			return
		}
		if action != "draft" && action != "preview" && strings.TrimSpace(p.Reason) == "" {
			fail(c, 400, "请填写操作原因")
			return
		}
		var before any
		if i.Draft != nil {
			before = i.Draft
		} else if version > 0 {
			before = i.Versions[version-1]
		}
		switch action {
		case "disable":
			if kind != "players" || version == 0 || i.Disabled || len(references(k, now)) > 0 {
				fail(c, 409, "已停用或仍有档期引用")
				return
			}
			i.Disabled = true
			i.Control++
		case "draft":
			if kind == "players" {
				p.Form.D = nil
				p.Form.V = nil
				p.Form.OVR = 0
				p.Form.ValueEUR = 0
				p.Form.Salary = 0
			}
			if kind == "pools" {
				p.Form.Ordinary = nil
			}
			if kind == "events" {
				for j := range p.Form.Stages {
					p.Form.Stages[j].Power = 0
					p.Form.Stages[j].Analysis = nil
					for n := range p.Form.Stages[j].Squad {
						x := &p.Form.Stages[j].Squad[n]
						x.D = nil
						x.V = nil
						x.Score = 0
						x.OVR = 0
					}
				}
			}
			if i.Disabled {
				fail(c, 409, "已停用")
				return
			}
			i.Draft = &p.Form
			i.Edit++
		case "preview", "publish":
			if i.Disabled || i.Draft == nil {
				fail(c, 409, "请先保存草稿")
				return
			}
			candidate := *i.Draft
			summary, msg := check(i, &candidate, now)
			if msg != "" {
				fail(c, 422, msg)
				return
			}
			digest := hash("v2", s.User, i, summary, candidate)
			if action == "preview" {
				out := H{"summary": summary, "digest": digest, "candidate": candidate, "references": references(i.ID, now)}
				if kind == "events" || kind == "pools" {
					at := p.Observe
					if at.IsZero() {
						at = now
					}
					out["state"] = observe(candidate, at)
				}
				if kind == "players" {
					out["levels"] = []H{candidate.simulate(1, 0), candidate.simulate(candidate.Cap, 0), candidate.grow(levelCap(candidate.Cap, candidate.Stars, 5, 13850), 5, candidate.Pos, fameThreshold[4+2*candidate.Stars])}
				}
				c.JSON(200, out)
				return
			}
			if digest != p.Digest {
				fail(c, 409, "预览失效")
				return
			}
			if kind == "players" && candidate.Asset != "" && (version == 0 || candidate.Asset != i.Versions[version-1].Asset) && !allowed(s.User, "asset.write") {
				fail(c, 403, "绑定卡面需要素材权限")
				return
			}
			if kind == "rules" && version > 0 && i.Versions[0].Name != i.Draft.Name {
				fail(c, 400, "参数名不可变")
				return
			}
			if version > 0 && (kind == "pools" || kind == "events") && (i.Ended || !now.Before(i.Versions[version-1].End)) {
				fail(c, 409, "已结束，请复制新建")
				return
			}
			i.Versions = append(i.Versions, candidate)
			i.Draft = nil
			i.Edit++
			i.Control++
		default:
			if version == 0 || (kind != "pools" && kind != "events") || i.Ended || !now.Before(i.Versions[version-1].End) {
				fail(c, 409, "档期不可操作")
				return
			}
			v := i.Versions[version-1]
			switch action {
			case "schedule-preview", "reschedule", "extend":
				next, pre, msg := schedulePreview(i, p.Form, p.Reason, s.User, now)
				if msg != "" {
					fail(c, 409, msg)
					return
				}
				if action == "schedule-preview" {
					c.JSON(200, pre)
					return
				}
				if p.Digest != pre["digest"] {
					fail(c, 409, "请重新预览档期")
					return
				}
				i.Versions = append(i.Versions, next)
				i.Edit++
			case "pause":
				if i.Paused {
					fail(c, 409, "已暂停")
					return
				}
				i.Paused = true
			case "resume":
				if !i.Paused || !available(v) {
					fail(c, 409, "未暂停或引用已失效")
					return
				}
				i.Paused = false
			case "end":
				i.Ended = true
			default:
				fail(c, 404, "命令错误")
				return
			}
			i.Control++
		}
		var after any
		if i.Draft != nil {
			after = i.Draft
		} else if len(i.Versions) > 0 {
			after = i.Versions[len(i.Versions)-1]
		}
		result["changes"] = changes(before, after)
		if action == "publish" || control {
			state.Catalog++
			announce(i)
			result["catalog_version"] = state.Catalog
		}
		state.Items[i.ID] = i
		result["ID"] = i.ID
		result["Edit"] = i.Edit
		result["version"] = len(i.Versions)
		result["control_rev"] = i.Control
		result["ended"] = i.Ended
		result["paused"] = i.Paused
	}
	audit := H{}
	for k, v := range result {
		if k != "summary" {
			audit[k] = v
		}
	}
	state.Logs = append(state.Logs, H{"time": now, "user": s.User, "action": path, "reason": p.Reason, "receipt": audit})
	if path != "/support" {
		state.Receipts[key] = Receipt{h, result}
	}
	if save() != nil {
		load()
		fail(c, 500, "存储失败")
		return
	}
	if path != "/support" {
		if body := encoded(result); len(body) < 65536 {
			coord.Put("receipt:"+hash(key, h), body, 10*time.Minute)
		}
	}
	c.JSON(200, result)
}
func main() {
	coord.Init()
	if !localTest() && len(os.Getenv("ADMIN_PASSWORD")) < 12 && len(os.Args) == 1 {
		panic("ADMIN_PASSWORD must contain at least 12 bytes")
	}
	os.MkdirAll("data", 0700)
	if d := os.Getenv("DATABASE_URL"); d != "" {
		var err error
		db, err = gorm.Open(postgres.Open(d))
		if err != nil {
			panic(err)
		}
	}
	load()
	if len(os.Args) > 1 {
		if len(os.Args) != 3 || os.Args[1] != "backup" {
			panic("usage: server backup DIRECTORY")
		}
		if err := backup(os.Args[2]); err != nil {
			panic(err)
		}
		return
	}
	initLocalCards()
	initStandardPoolSeed()
	initLeagueV2Catalog()
	ensureDemoPlayerIfLocal()
	go worker(nil)
	r := gin.New()
	r.Use(gin.Recovery())
	r.MaxMultipartMemory = 16 << 20
	r.Use(func(c *gin.Context) { c.Request.Body = http.MaxBytesReader(c.Writer, c.Request.Body, 17<<20); c.Next() })
	r.Any("/admin/api/v1/*path", handle)
	registerClientAPI(r)
	r.GET("/internal/catalog/:kind", catalog)
	addr := os.Getenv("LISTEN_ADDR")
	if addr == "" {
		addr = "127.0.0.1:12344"
	}
	server := http.Server{Handler: r, Addr: addr, ReadHeaderTimeout: 10 * time.Second, ReadTimeout: 2 * time.Minute, WriteTimeout: 2 * time.Minute, IdleTimeout: 60 * time.Second}
	panic(server.ListenAndServe())
}
