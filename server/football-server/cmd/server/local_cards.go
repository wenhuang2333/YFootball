package main

import (
	"bufio"
	"fmt"
	"log"
	"os"
	"path"
	"sort"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/gin-gonic/gin"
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
	Root      string         `json:"root"`
	IndexedAt time.Time      `json:"indexed_at"`
	TotalSize int64          `json:"total_size"`
	ElapsedMs int64          `json:"elapsed_ms"`
	Skipped   int            `json:"skipped"`
	Folders   map[string]int `json:"folders"`
	Items     []LocalCard    `json:"items"`
	byID      map[string]int `json:"-"`
}

var (
	localMu      sync.RWMutex
	localIdx     LocalIndex
	specialCards map[string]AssetMeta
)

// The server can list and bind cards using the shipping index alone.
// Only parse identifiers and names. Never resolve or open an artwork path.
func initLocalCards() {
	if _, err := rescanLocalCards(resolveUEContentPath("Data/card_art.tsv")); err != nil {
		log.Printf("card catalog unavailable: %v", err)
	}
}
func rescanLocalCards(file string) (LocalIndex, error) {
	start := time.Now()
	idx := LocalIndex{Root: "card_art.tsv", Folders: map[string]int{}, byID: map[string]int{}}
	special := map[string]AssetMeta{}
	f, err := os.Open(file)
	if err != nil {
		return LocalIndex{}, err
	}
	defer f.Close()
	scanner := bufio.NewScanner(f)
	for scanner.Scan() {
		parts := strings.Split(scanner.Text(), "\t")
		if len(parts) != 4 {
			return LocalIndex{}, fmt.Errorf("卡图索引格式错误")
		}
		id, series, rel := parts[0], parts[1], parts[2]
		if strings.HasPrefix(id, "blank-") {
			continue
		}
		spec, ok := findSeries(series)
		if len(id) != 64 || !ok {
			return LocalIndex{}, fmt.Errorf("卡图编号或系列无效")
		}
		if series != "普通" {
			special[id] = AssetMeta{ID: id, Series: series, Name: path.Base(rel), RelPath: rel, Category: spec.Category,
				Purpose: "card", SourceKind: "local_index", Status: "READY"}
			continue
		}
		rel = strings.TrimPrefix(rel, "普通卡/")
		folder, _, _ := strings.Cut(rel, "/")
		name, club := parsePlayerFileName(path.Base(rel))
		idx.Items = append(idx.Items, LocalCard{ID: id, Name: name, ClubHint: club, RelPath: rel, Folder: folder})
		idx.Folders[folder]++
	}
	if err := scanner.Err(); err != nil {
		return LocalIndex{}, err
	}
	if len(idx.Items) == 0 {
		return LocalIndex{}, fmt.Errorf("卡图索引为空")
	}
	sort.Slice(idx.Items, func(i, j int) bool { return idx.Items[i].RelPath < idx.Items[j].RelPath })
	for i, item := range idx.Items {
		idx.byID[item.ID] = i
	}
	idx.IndexedAt = time.Now().UTC()
	idx.ElapsedMs = time.Since(start).Milliseconds()
	localMu.Lock()
	localIdx, specialCards = idx, special
	localMu.Unlock()
	return idx, nil
}

func specialCard(id string) (AssetMeta, bool) {
	localMu.RLock()
	defer localMu.RUnlock()
	m, ok := specialCards[id]
	return m, ok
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
		"count":      len(localIdx.Items) + len(specialCards),
		"bytes":      localIdx.TotalSize,
		"size_label": formatBytes(localIdx.TotalSize),
		"folders":    localIdx.Folders,
		"skipped":    localIdx.Skipped,
		"indexed_at": localIdx.IndexedAt,
		"elapsed_ms": localIdx.ElapsedMs,
	}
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
	local, indexed := specialCard(id)
	if !indexed && (rawName == "" || assetPurposeFromKey(id) == "card") {
		return AssetMeta{}, false
	}
	purpose := assetPurposeFromKey(id)
	meta := AssetMeta{
		ID:         id,
		Name:       rawName,
		SourceKind: "admin_upload",
		Category:   "system",

		Purpose:  purpose,
		Status:   "READY",
		RefCount: refs[id],
	}
	if indexed {
		meta = local
		meta.RefCount = refs[id]
	}
	if custom := state.AssetMeta[id]; custom != nil {
		if !indexed && custom.Series != "" {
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

	if sourceKind == "" || sourceKind == "local_index" {
		localMu.RLock()
		ids := make([]string, 0, len(specialCards))
		for k := range specialCards {
			ids = append(ids, k)
		}
		localMu.RUnlock()
		sort.Strings(ids)
		for _, k := range ids {
			if m, ok := buildAssetMetaEntry(k, refs); ok {
				add(m)
			}
		}
	}
	if sourceKind == "" || sourceKind == "admin_upload" {
		ids := make([]string, 0, len(state.Assets))
		for k := range state.Assets {
			if assetPurposeFromKey(k) == "card" {
				continue
			}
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
