package main

import (
	"strings"
	"time"

	"github.com/gin-gonic/gin"
)

func seriesAdmin(c *gin.Context, path, user string) bool {
	if c.Request.Method != "POST" {
		return false
	}
	if path == "/local-cards/rescan" {
		if !allowed(user, "asset.write") {
			fail(c, 403, "缺少素材权限")
			return true
		}
		idx, err := rescanLocalCards(resolveUEContentPath("Data/card_art.tsv"))
		if err != nil {
			fail(c, 400, err.Error())
			return true
		}
		state.Logs = append(state.Logs, H{
			"time":   time.Now().UTC(),
			"user":   user,
			"action": path,
			"reason": "重读客户端卡图索引",
			"receipt": H{
				"request_id": id(),
				"count":      len(idx.Items),
				"elapsed_ms": idx.ElapsedMs,
			},
		})
		_ = save()
		c.JSON(200, localSummary())
		return true
	}
	parts := strings.Split(strings.Trim(path, "/"), "/")
	if len(parts) == 2 && parts[0] == "series" {
		if !allowed(user, "asset.write") {
			fail(c, 403, "缺少素材权限")
			return true
		}
		spec, ok := findSeries(parts[1])
		if !ok {
			fail(c, 404, "系列不存在")
			return true
		}
		var req struct {
			Meta   SeriesMeta `json:"meta"`
			Reason string     `json:"reason"`
		}
		if c.ShouldBindJSON(&req) != nil {
			fail(c, 400, "格式错误")
			return true
		}
		if msg := validateSeriesMeta(&req.Meta); msg != "" {
			fail(c, 422, msg)
			return true
		}
		if state.SeriesConfigs == nil {
			state.SeriesConfigs = map[string]*SeriesMeta{}
		}
		merged := mergeSeriesMeta(spec.DefaultMeta, &req.Meta)
		state.SeriesConfigs[spec.Key] = &merged
		state.Catalog++
		state.Logs = append(state.Logs, H{
			"time":    time.Now().UTC(),
			"user":    user,
			"action":  path,
			"reason":  strings.TrimSpace(req.Reason),
			"receipt": H{"request_id": id(), "series": spec.Key, "config": merged, "catalog_version": state.Catalog},
		})
		if save() != nil {
			load()
			fail(c, 500, "存储失败")
			return true
		}
		c.JSON(200, H{"series": spec.Key, "config": merged, "catalog_version": state.Catalog})
		return true
	}
	if len(parts) == 3 && parts[0] == "assets" && parts[2] == "meta" {
		if !allowed(user, "asset.write") {
			fail(c, 403, "缺少素材权限")
			return true
		}
		assetID := parts[1]
		if !assetExists(assetID) {
			fail(c, 404, "素材不存在")
			return true
		}
		var req struct {
			Series     string      `json:"series"`
			ArtMode    string      `json:"art_mode"`
			LayoutKey  string      `json:"layout_key"`
			OvrSafe    *OvrSafe    `json:"ovr_safe"`
			SeriesMeta *SeriesMeta `json:"series_meta"`
			Reason     string      `json:"reason"`
		}
		if c.ShouldBindJSON(&req) != nil {
			fail(c, 400, "格式错误")
			return true
		}
		if req.OvrSafe != nil && !req.OvrSafe.valid() {
			fail(c, 422, "ovr_safe 坐标越界")
			return true
		}
		if msg := validateSeriesMeta(req.SeriesMeta); msg != "" {
			fail(c, 422, msg)
			return true
		}
		if state.AssetMeta == nil {
			state.AssetMeta = map[string]*AssetMeta{}
		}
		existing := state.AssetMeta[assetID]
		if existing == nil {
			existing = &AssetMeta{ID: assetID, Name: assetDisplayName(assetID)}
			if entry, ok := specialCard(assetID); ok {
				existing = &entry
			} else if _, isLocal := lookupLocalCard(assetID); isLocal {
				existing.SourceKind = "local_index"
				existing.Series = "普通"
				existing.Category = "active"
				existing.Purpose = "card"
			} else {
				existing.SourceKind = "admin_upload"
				existing.Purpose = assetPurposeFromKey(assetID)
			}
		}
		if req.Series != "" {
			if assetPurposeFromKey(assetID) == "card" && req.Series != seriesFromKey(assetID) {
				fail(c, 400, "卡面系列由客户端索引指定")
				return true
			}
			spec, ok := findSeries(req.Series)
			if !ok {
				fail(c, 400, "无效的卡牌系列")
				return true
			}
			existing.Series = spec.Key
			existing.Category = spec.Category
		}
		if req.ArtMode != "" {
			if req.ArtMode != "FULL_ART" && req.ArtMode != "COMPOSITE" {
				fail(c, 400, "art_mode 无效")
				return true
			}
			existing.ArtMode = req.ArtMode
		}
		if req.LayoutKey != "" {
			existing.LayoutKey = req.LayoutKey
		}
		if req.OvrSafe != nil {
			s := *req.OvrSafe
			existing.OvrSafe = &s
		}
		if req.SeriesMeta != nil {
			base := effectiveSeriesMeta(existing.Series)
			if existing.SeriesMeta != nil {
				base = mergeSeriesMeta(base, existing.SeriesMeta)
			}
			merged := mergeSeriesMeta(base, req.SeriesMeta)
			if req.OvrSafe != nil {
				merged.OvrSafe = *req.OvrSafe
			}
			existing.SeriesMeta = &merged
			existing.OvrSafe = &merged.OvrSafe
			existing.LayoutKey = merged.LayoutKey
			existing.ArtMode = merged.ArtMode
		}
		state.AssetMeta[assetID] = existing
		state.Catalog++
		state.Logs = append(state.Logs, H{
			"time":    time.Now().UTC(),
			"user":    user,
			"action":  path,
			"reason":  strings.TrimSpace(req.Reason),
			"receipt": H{"request_id": id(), "asset": assetID, "meta": existing, "catalog_version": state.Catalog},
		})
		if save() != nil {
			load()
			fail(c, 500, "存储失败")
			return true
		}
		entry, _ := buildAssetMetaEntry(assetID, refCountMap())
		c.JSON(200, H{"meta": entry, "catalog_version": state.Catalog})
		return true
	}
	return false
}
