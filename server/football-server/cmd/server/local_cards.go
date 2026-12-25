package main

import (
	"bytes"
	"crypto/sha256"
	"encoding/json"
	"fmt"
	"image"
	_ "image/jpeg"
	_ "image/png"
	"io/fs"
	"net/http"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/gen2brain/webp"
	"github.com/gin-gonic/gin"
	"golang.org/x/image/draw"
	_ "golang.org/x/image/webp"
)

type LocalCard struct {
	ID       string `json:"id"`
	RelPath  string `json:"rel_path"`
	Folder   string `json:"folder"`
	Name     string `json:"name"`
	ClubHint string `json:"club_hint,omitempty"`
	Bytes    int64  `json:"bytes"`
	MTime    int64  `json:"mtime"`
}

type LocalIndex struct {
	Root      string            `json:"root"`
	IndexedAt time.Time         `json:"indexed_at"`
	TotalSize int64             `json:"total_size"`
	ElapsedMs int64             `json:"elapsed_ms"`
	Skipped   int               `json:"skipped"`
	Folders   map[string]int    `json:"folders"`
	Items     []LocalCard       `json:"items"`
	byID      map[string]int    `json:"-"`
}

var (
	localMu       sync.RWMutex
	localIdx      = LocalIndex{Folders: map[string]int{}, byID: map[string]int{}}
	localCacheSem = make(chan struct{}, 4)
	thumbLocksMu  sync.Mutex
	thumbLocks    = map[string]*sync.Mutex{}

	excludedCardDirs = map[string]bool{
		"code":  true,
		"样板与模板": true,
		"空模板":   true,
	}
)

func localCardRoot() string {
	if env := strings.TrimSpace(os.Getenv("LOCAL_CARD_DIR")); env != "" {
		return env
	}
	// Resolve relative to current working dir (football-server/) when present.
	candidates := []string{
		filepath.Join("..", "..", "card", "普通卡"),
		filepath.Join("..", "card", "普通卡"),
	}
	for _, c := range candidates {
		if st, err := os.Stat(c); err == nil && st.IsDir() {
			abs, err := filepath.Abs(c)
			if err == nil {
				return abs
			}
			return c
		}
	}
	return ""
}

func localCardKey(rel string) string {
	return fmt.Sprintf("%x", sha256.Sum256([]byte("local:"+filepath.ToSlash(rel))))
}

func isImageExt(name string) bool {
	switch strings.ToLower(filepath.Ext(name)) {
	case ".jpg", ".jpeg", ".png", ".webp":
		return true
	}
	return false
}

func initLocalCards() {
	// Skip auto-scanning in isolated temp directories unless explicitly set via env.
	if os.Getenv("LOCAL_CARD_DIR") == "" {
		cwd, _ := os.Getwd()
		if !strings.Contains(cwd, "football-server") {
			return
		}
	}
	root := localCardRoot()
	if root == "" {
		return
	}
	cacheFile := filepath.Join("data", "local-cards-index.json")
	if b, err := os.ReadFile(cacheFile); err == nil {
		var cached LocalIndex
		if json.Unmarshal(b, &cached) == nil && cached.Root == root && len(cached.Items) > 0 {
			cached.byID = make(map[string]int, len(cached.Items))
			for idx, item := range cached.Items {
				cached.byID[item.ID] = idx
			}
			localMu.Lock()
			localIdx = cached
			localMu.Unlock()
			return
		}
	}
	_, _ = rescanLocalCards(root)
}

func rescanLocalCards(root string) (LocalIndex, error) {
	if root == "" {
		root = localCardRoot()
	}
	if root == "" {
		return LocalIndex{}, fmt.Errorf("未找到 card/普通卡 目录，可设置 LOCAL_CARD_DIR")
	}
	start := time.Now()
	items := make([]LocalCard, 0, 30000)
	folders := map[string]int{}
	var totalSize int64
	skipped := 0

	err := filepath.WalkDir(root, func(p string, d fs.DirEntry, err error) error {
		if err != nil {
			skipped++
			return nil
		}
		name := d.Name()
		if d.IsDir() {
			if p == root {
				return nil
			}
			if strings.HasPrefix(name, ".") || excludedCardDirs[name] {
				return filepath.SkipDir
			}
			return nil
		}
		if strings.HasPrefix(name, ".") || !isImageExt(name) {
			skipped++
			return nil
		}
		rel, err := filepath.Rel(root, p)
		if err != nil {
			skipped++
			return nil
		}
		rel = filepath.ToSlash(rel)
		// Exclude root-level fallback portrait files (e.g. 默认肖像.png).
		if !strings.Contains(rel, "/") {
			skipped++
			return nil
		}
		info, err := d.Info()
		if err != nil || !info.Mode().IsRegular() {
			skipped++
			return nil
		}
		folder := strings.SplitN(rel, "/", 2)[0]
		playerName, clubHint := parsePlayerFileName(name)
		items = append(items, LocalCard{
			ID:       localCardKey(rel),
			RelPath:  rel,
			Folder:   folder,
			Name:     playerName,
			ClubHint: clubHint,
			Bytes:    info.Size(),
			MTime:    info.ModTime().Unix(),
		})
		folders[folder]++
		totalSize += info.Size()
		return nil
	})
	if err != nil {
		return LocalIndex{}, err
	}
	sort.Slice(items, func(i, j int) bool {
		if items[i].Folder != items[j].Folder {
			return items[i].Folder < items[j].Folder
		}
		return items[i].Name < items[j].Name || (items[i].Name == items[j].Name && items[i].RelPath < items[j].RelPath)
	})
	byID := make(map[string]int, len(items))
	for i, it := range items {
		byID[it.ID] = i
	}
	idx := LocalIndex{
		Root:      root,
		IndexedAt: time.Now().UTC(),
		TotalSize: totalSize,
		ElapsedMs: time.Since(start).Milliseconds(),
		Skipped:   skipped,
		Folders:   folders,
		Items:     items,
		byID:      byID,
	}
	localMu.Lock()
	localIdx = idx
	localMu.Unlock()

	if os.MkdirAll("data", 0700) == nil {
		if raw, e := json.Marshal(idx); e == nil {
			tmp := filepath.Join("data", "local-cards-index.tmp")
			if os.WriteFile(tmp, raw, 0600) == nil {
				_ = os.Rename(tmp, filepath.Join("data", "local-cards-index.json"))
			}
		}
	}
	return idx, nil
}

func lookupLocalCard(id string) (LocalCard, bool) {
	localMu.RLock()
	defer localMu.RUnlock()
	idx, ok := localIdx.byID[id]
	if !ok {
		return LocalCard{}, false
	}
	return localIdx.Items[idx], true
}

func localSummary() H {
	localMu.RLock()
	defer localMu.RUnlock()
	return H{
		"root":       localIdx.Root,
		"count":      len(localIdx.Items),
		"bytes":      localIdx.TotalSize,
		"size_label": formatBytes(localIdx.TotalSize),
		"folders":    localIdx.Folders,
		"skipped":    localIdx.Skipped,
		"indexed_at": localIdx.IndexedAt,
		"elapsed_ms": localIdx.ElapsedMs,
	}
}

func lockForThumb(key string) *sync.Mutex {
	thumbLocksMu.Lock()
	defer thumbLocksMu.Unlock()
	m, ok := thumbLocks[key]
	if !ok {
		m = &sync.Mutex{}
		thumbLocks[key] = m
	}
	return m
}

func serveLocalCard(c *gin.Context, card LocalCard, cacheControl string) {
	wStr := c.DefaultQuery("w", "360")
	localMu.RLock()
	rootPath := localIdx.Root
	localMu.RUnlock()
	if rootPath == "" {
		fail(c, 404, "本地卡面目录未配置")
		return
	}
	root, err := os.OpenRoot(rootPath)
	if err != nil {
		fail(c, 500, "无法打开本地卡面目录")
		return
	}
	defer root.Close()

	if wStr == "original" {
		f, err := root.Open(filepath.FromSlash(card.RelPath))
		if err != nil {
			fail(c, 404, "卡面文件缺失")
			return
		}
		defer f.Close()
		var sniff [512]byte
		n, _ := f.Read(sniff[:])
		if _, err = f.Seek(0, 0); err != nil {
			fail(c, 500, "读取失败")
			return
		}
		c.Header("Cache-Control", cacheControl)
		c.Header("X-Content-Type-Options", "nosniff")
		c.DataFromReader(http.StatusOK, card.Bytes, http.DetectContentType(sniff[:n]), f, nil)
		return
	}

	w := 360
	switch wStr {
	case "180":
		w = 180
	case "360":
		w = 360
	case "720":
		w = 720
	case "1440":
		w = 1440
	}

	cacheDir := filepath.Join("data", "cache")
	cachePath := filepath.Join(cacheDir, fmt.Sprintf("%s-%d.webp", card.ID, w))
	c.Header("Cache-Control", cacheControl)
	c.Header("X-Content-Type-Options", "nosniff")
	if st, err := os.Stat(cachePath); err == nil && st.Size() > 0 && st.ModTime().Unix() >= card.MTime {
		c.File(cachePath)
		return
	}

	// Singleflight per (card, width) to avoid duplicate transcoding under scroll bursts.
	lock := lockForThumb(fmt.Sprintf("%s:%d", card.ID, w))
	lock.Lock()
	defer lock.Unlock()

	if st, err := os.Stat(cachePath); err == nil && st.Size() > 0 && st.ModTime().Unix() >= card.MTime {
		c.File(cachePath)
		return
	}

	select {
	case localCacheSem <- struct{}{}:
		defer func() { <-localCacheSem }()
	case <-c.Request.Context().Done():
		c.Status(499)
		return
	}

	raw, err := root.ReadFile(filepath.FromSlash(card.RelPath))
	if err != nil {
		fail(c, 404, "卡面文件缺失")
		return
	}
	src, _, err := image.Decode(bytes.NewReader(raw))
	if err != nil {
		fail(c, 422, "图像无法解码")
		return
	}
	sb := src.Bounds()
	sw, sh := sb.Dx(), sb.Dy()
	if sw < 1 || sh < 1 {
		fail(c, 422, "图像尺寸无效")
		return
	}
	tw := min(w, sw)
	th := max(1, tw*sh/sw)
	dst := image.NewRGBA(image.Rect(0, 0, tw, th))
	if tw <= 360 {
		draw.BiLinear.Scale(dst, dst.Bounds(), src, sb, draw.Src, nil)
	} else {
		draw.CatmullRom.Scale(dst, dst.Bounds(), src, sb, draw.Src, nil)
	}
	var buf bytes.Buffer
	if err := webp.Encode(&buf, dst); err != nil {
		fail(c, 500, "WebP 编码失败")
		return
	}
	if os.MkdirAll(cacheDir, 0700) == nil {
		tmp := fmt.Sprintf("%s.%d.tmp", cachePath, time.Now().UnixNano())
		if os.WriteFile(tmp, buf.Bytes(), 0600) == nil {
			_ = os.Rename(tmp, cachePath)
		}
	}
	c.Data(http.StatusOK, "image/webp", buf.Bytes())
}

func buildAssetMetaEntry(id string, refs map[string]int) (AssetMeta, bool) {
	if lc, ok := lookupLocalCard(id); ok {
		eff := effectiveSeriesMeta("普通")
		meta := AssetMeta{
			ID:         lc.ID,
			Name:       lc.Name,
			RelPath:    lc.RelPath,
			Folder:     lc.Folder,
			ClubHint:   lc.ClubHint,
			SourceKind: "local_index",
			Category:   "active",
			Series:     "普通",
			Purpose:    "card",
			Bytes:      lc.Bytes,
			MTime:      lc.MTime,
			Status:     "READY",
			ArtMode:    eff.ArtMode,
			LayoutKey:  eff.LayoutKey,
			OvrSafe:    &eff.OvrSafe,
			SeriesMeta: &eff,
			RefCount:   refs[lc.ID],
		}
		if custom := state.AssetMeta[id]; custom != nil {
			merged := mergeSeriesMeta(eff, custom.SeriesMeta)
			if custom.OvrSafe != nil && custom.OvrSafe.valid() {
				merged.OvrSafe = *custom.OvrSafe
			}
			if custom.LayoutKey != "" {
				merged.LayoutKey = custom.LayoutKey
			}
			if custom.ArtMode != "" {
				merged.ArtMode = custom.ArtMode
			}
			meta.ArtMode = merged.ArtMode
			meta.LayoutKey = merged.LayoutKey
			meta.OvrSafe = &merged.OvrSafe
			meta.SeriesMeta = &merged
			if custom.Width > 0 {
				meta.Width = custom.Width
				meta.Height = custom.Height
			}
		}
		return meta, true
	}
	rawName := state.Assets[id]
	if rawName == "" {
		return AssetMeta{}, false
	}
	purpose := assetPurposeFromKey(id)
	series := ""
	cat := "system"
	if purpose == "card" {
		series = "Moment"
		cat = "active"
	}
	meta := AssetMeta{
		ID:         id,
		Name:       rawName,
		SourceKind: "admin_upload",
		Category:   cat,
		Series:     series,
		Purpose:    purpose,
		Status:     "READY",
		RefCount:   refs[id],
	}
	if custom := state.AssetMeta[id]; custom != nil {
		if custom.Series != "" {
			meta.Series = custom.Series
		}
		if custom.Category != "" {
			meta.Category = custom.Category
		}
		meta.Width = custom.Width
		meta.Height = custom.Height
		meta.Bytes = custom.Bytes
		meta.SHA = custom.SHA
		meta.ArtMode = custom.ArtMode
		meta.LayoutKey = custom.LayoutKey
		meta.OvrSafe = custom.OvrSafe
		meta.SeriesMeta = custom.SeriesMeta
	}
	if purpose == "card" {
		if spec, ok := findSeries(meta.Series); ok {
			meta.Category = spec.Category
		}
		eff := effectiveSeriesMeta(meta.Series)
		merged := mergeSeriesMeta(eff, meta.SeriesMeta)
		if meta.OvrSafe != nil && meta.OvrSafe.valid() {
			merged.OvrSafe = *meta.OvrSafe
		}
		if meta.LayoutKey != "" {
			merged.LayoutKey = meta.LayoutKey
		}
		if meta.ArtMode != "" {
			merged.ArtMode = meta.ArtMode
		}
		meta.ArtMode = merged.ArtMode
		meta.LayoutKey = merged.LayoutKey
		meta.OvrSafe = &merged.OvrSafe
		meta.SeriesMeta = &merged
	}
	return meta, true
}

func queryAssetsPaginated(series, category, sourceKind, folder, purpose, q string, page, limit int) (items []AssetMeta, total int, bySeries, byPurpose map[string]int) {
	limit = max(1, min(limit, 100))
	page = max(0, page)
	qLower := strings.ToLower(strings.TrimSpace(q))
	refs := refCountMap()
	bySeries, byPurpose = buildAssetCounts()

	matched := make([]AssetMeta, 0, limit)
	skip := page * limit
	add := func(m AssetMeta) {
		if series != "" && m.Series != series {
			return
		}
		if category != "" && m.Category != category {
			return
		}
		if sourceKind != "" && m.SourceKind != sourceKind {
			return
		}
		if folder != "" && m.Folder != folder {
			return
		}
		if purpose != "" && m.Purpose != purpose {
			return
		}
		if qLower != "" {
			hay := strings.ToLower(m.Name + " " + m.RelPath + " " + m.ClubHint + " " + m.Folder + " " + m.Series + " " + m.ID)
			if !strings.Contains(hay, qLower) {
				return
			}
		}
		if total >= skip && len(matched) < limit {
			matched = append(matched, m)
		}
		total++
	}

	// Admin-uploaded assets first so newly uploaded special cards appear right at the top.
	if sourceKind == "" || sourceKind == "admin_upload" {
		ids := make([]string, 0, len(state.Assets))
		for k := range state.Assets {
			ids = append(ids, k)
		}
		sort.Strings(ids)
		for _, k := range ids {
			if m, ok := buildAssetMetaEntry(k, refs); ok {
				add(m)
			}
		}
	}

	// Local-indexed normal cards (fast zero-copy scan over pre-sorted slice).
	if (sourceKind == "" || sourceKind == "local_index") &&
		(series == "" || series == "普通") &&
		(category == "" || category == "active") &&
		(purpose == "" || purpose == "card") {
		localMu.RLock()
		eff := effectiveSeriesMeta("普通")
		for _, lc := range localIdx.Items {
			if folder != "" && lc.Folder != folder {
				continue
			}
			if qLower != "" {
				hay := strings.ToLower(lc.Name + " " + lc.RelPath + " " + lc.ClubHint + " " + lc.Folder + " " + lc.ID)
				if !strings.Contains(hay, qLower) {
					continue
				}
			}
			if total >= skip && len(matched) < limit {
				meta := AssetMeta{
					ID:         lc.ID,
					Name:       lc.Name,
					RelPath:    lc.RelPath,
					Folder:     lc.Folder,
					ClubHint:   lc.ClubHint,
					SourceKind: "local_index",
					Category:   "active",
					Series:     "普通",
					Purpose:    "card",
					Bytes:      lc.Bytes,
					MTime:      lc.MTime,
					Status:     "READY",
					ArtMode:    eff.ArtMode,
					LayoutKey:  eff.LayoutKey,
					OvrSafe:    &eff.OvrSafe,
					SeriesMeta: &eff,
					RefCount:   refs[lc.ID],
				}
				if custom := state.AssetMeta[lc.ID]; custom != nil {
					merged := mergeSeriesMeta(eff, custom.SeriesMeta)
					if custom.OvrSafe != nil && custom.OvrSafe.valid() {
						merged.OvrSafe = *custom.OvrSafe
					}
					if custom.LayoutKey != "" {
						merged.LayoutKey = custom.LayoutKey
					}
					if custom.ArtMode != "" {
						merged.ArtMode = custom.ArtMode
					}
					meta.ArtMode = merged.ArtMode
					meta.LayoutKey = merged.LayoutKey
					meta.OvrSafe = &merged.OvrSafe
					meta.SeriesMeta = &merged
				}
				matched = append(matched, meta)
			}
			total++
		}
		localMu.RUnlock()
	}
	return matched, total, bySeries, byPurpose
}

func parsePage(c *gin.Context) (int, int) {
	page, _ := strconv.Atoi(c.DefaultQuery("page", "0"))
	limit, _ := strconv.Atoi(c.DefaultQuery("limit", "24"))
	return max(0, page), max(1, min(limit, 100))
}
