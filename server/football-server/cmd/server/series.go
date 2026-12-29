package main

import (
	"fmt"
	"slices"
	"strings"
)

type OvrSafe struct {
	L float64 `json:"l"`
	T float64 `json:"t"`
	R float64 `json:"r"`
	B float64 `json:"b"`
}

func (s OvrSafe) valid() bool {
	return s.L >= 0 && s.T >= 0 && s.R <= 1 && s.B <= 1 && s.R-s.L >= 0.08 && s.B-s.T >= 0.08
}

type SeriesMeta struct {
	ArtMode     string         `json:"art_mode,omitempty"`
	LayoutKey   string         `json:"layout_key,omitempty"`
	OvrSafe     OvrSafe        `json:"ovr_safe"`
	ShowPos     bool           `json:"show_pos"`
	Ink         string         `json:"ink,omitempty"`
	Effect      string         `json:"effect,omitempty"`
	AccentTheme string         `json:"accent_theme,omitempty"`
	Reserved    map[string]any `json:"reserved,omitempty"`
}

type AssetMeta struct {
	ID         string      `json:"asset_id"`
	Name       string      `json:"name"`
	RelPath    string      `json:"rel_path,omitempty"`
	Folder     string      `json:"folder,omitempty"`
	ClubHint   string      `json:"club_hint,omitempty"`
	SourceKind string      `json:"source_kind"` // local_index | admin_upload
	Category   string      `json:"category"`    // active | history | system
	Series     string      `json:"series"`
	Purpose    string      `json:"purpose"` // card | event | banner | portrait | badge
	Width      int         `json:"width,omitempty"`
	Height     int         `json:"height,omitempty"`
	Bytes      int64       `json:"bytes,omitempty"`
	SHA        string      `json:"sha,omitempty"`
	Status     string      `json:"status"`
	ArtMode    string      `json:"art_mode,omitempty"`
	LayoutKey  string      `json:"layout_key,omitempty"`
	OvrSafe    *OvrSafe    `json:"ovr_safe,omitempty"`
	SeriesMeta *SeriesMeta `json:"series_meta,omitempty"`
	RefCount   int         `json:"ref_count,omitempty"`
	MTime      int64       `json:"mtime,omitempty"`
}

type SeriesSpec struct {
	Key         string     `json:"key"`
	Label       string     `json:"label"`
	Category    string     `json:"category"`    // active | history
	SourceKind  string     `json:"source_kind"` // local_index | admin_upload
	History     bool       `json:"history"`
	AcademyOK   bool       `json:"academy_ok"`
	DefaultMeta SeriesMeta `json:"default_meta"`
}

var (
	normalSafe = OvrSafe{L: 0.130, T: 0.105, R: 0.335, B: 0.255}
	doc29Safe  = OvrSafe{L: 0.055, T: 0.045, R: 0.300, B: 0.245}

	validEffects = []string{"none", "edge-glow", "shimmer", "holo"}
	validThemes  = []string{"neutral", "lime-navy", "pink-violet", "indigo", "deep-purple", "navy-gold", "royal-holo"}
	validArtMode = []string{"FULL_ART", "COMPOSITE"}

	seriesSpecs = []SeriesSpec{
		{
			Key: "普通", Label: "普通卡", Category: "active", SourceKind: "local_index", History: false, AcademyOK: false,
			DefaultMeta: SeriesMeta{ArtMode: "FULL_ART", LayoutKey: "league_full_art", OvrSafe: normalSafe, ShowPos: false, Ink: "white", Effect: "none", AccentTheme: "neutral"},
		},
		{
			Key: "Moment", Label: "Moment", Category: "active", SourceKind: "local_index", History: false, AcademyOK: true,
			DefaultMeta: SeriesMeta{ArtMode: "FULL_ART", LayoutKey: "moment_full_art", OvrSafe: doc29Safe, ShowPos: false, Ink: "white", Effect: "edge-glow", AccentTheme: "lime-navy"},
		},
		{
			Key: "Critical", Label: "Critical", Category: "active", SourceKind: "local_index", History: false, AcademyOK: true,
			DefaultMeta: SeriesMeta{ArtMode: "FULL_ART", LayoutKey: "critical_full_art", OvrSafe: doc29Safe, ShowPos: false, Ink: "white", Effect: "shimmer", AccentTheme: "pink-violet"},
		},
		{
			Key: "Time", Label: "Time", Category: "history", SourceKind: "local_index", History: true, AcademyOK: false,
			DefaultMeta: SeriesMeta{ArtMode: "FULL_ART", LayoutKey: "time_full_art", OvrSafe: doc29Safe, ShowPos: false, Ink: "white", Effect: "edge-glow", AccentTheme: "indigo"},
		},
		{
			Key: "History", Label: "History", Category: "history", SourceKind: "local_index", History: true, AcademyOK: false,
			DefaultMeta: SeriesMeta{ArtMode: "FULL_ART", LayoutKey: "history_full_art", OvrSafe: doc29Safe, ShowPos: false, Ink: "white", Effect: "shimmer", AccentTheme: "deep-purple"},
		},
		{
			Key: "Glory", Label: "Glory", Category: "history", SourceKind: "local_index", History: true, AcademyOK: false,
			DefaultMeta: SeriesMeta{ArtMode: "FULL_ART", LayoutKey: "glory_full_art", OvrSafe: doc29Safe, ShowPos: false, Ink: "white", Effect: "shimmer", AccentTheme: "navy-gold"},
		},
		{
			Key: "King", Label: "King", Category: "history", SourceKind: "local_index", History: true, AcademyOK: false,
			DefaultMeta: SeriesMeta{ArtMode: "FULL_ART", LayoutKey: "king_full_art", OvrSafe: doc29Safe, ShowPos: false, Ink: "white", Effect: "holo", AccentTheme: "royal-holo"},
		},
	}
)

func findSeries(key string) (SeriesSpec, bool) {
	for _, s := range seriesSpecs {
		if s.Key == key {
			return s, true
		}
	}
	return SeriesSpec{}, false
}

func effectiveSeriesMeta(series string) SeriesMeta {
	spec, ok := findSeries(series)
	if !ok {
		spec = seriesSpecs[0]
	}
	meta := spec.DefaultMeta
	if state.SeriesConfigs != nil {
		if custom := state.SeriesConfigs[spec.Key]; custom != nil {
			meta = mergeSeriesMeta(meta, custom)
		}
	}
	return meta
}

func mergeSeriesMeta(base SeriesMeta, patch *SeriesMeta) SeriesMeta {
	if patch == nil {
		return base
	}
	if patch.ArtMode != "" {
		base.ArtMode = patch.ArtMode
	}
	if patch.LayoutKey != "" {
		base.LayoutKey = patch.LayoutKey
	}
	if patch.OvrSafe.valid() {
		base.OvrSafe = patch.OvrSafe
	}
	base.ShowPos = patch.ShowPos
	if patch.Ink != "" {
		base.Ink = patch.Ink
	}
	if patch.Effect != "" {
		base.Effect = patch.Effect
	}
	if patch.AccentTheme != "" {
		base.AccentTheme = patch.AccentTheme
	}
	if patch.Reserved != nil {
		base.Reserved = patch.Reserved
	}
	return base
}

func validateSeriesMeta(m *SeriesMeta) string {
	if m == nil {
		return ""
	}
	if m.ArtMode != "" && !slices.Contains(validArtMode, m.ArtMode) {
		return "art_mode 须为 FULL_ART 或 COMPOSITE"
	}
	if m.Ink != "" && m.Ink != "white" && m.Ink != "black" {
		return "ink 须为 white 或 black"
	}
	if m.Effect != "" && !slices.Contains(validEffects, m.Effect) {
		return "effect 无效"
	}
	if m.AccentTheme != "" && !slices.Contains(validThemes, m.AccentTheme) {
		return "accent_theme 无效"
	}
	if (m.OvrSafe != (OvrSafe{})) && !m.OvrSafe.valid() {
		return "ovr_safe 须满足 0≤l<r≤1、0≤t<b≤1 且宽高 ≥0.08"
	}
	if len(m.LayoutKey) > 64 {
		return "layout_key 过长"
	}
	return ""
}

func seriesCatalogPayload() H {
	list := make([]H, 0, len(seriesSpecs))
	for _, s := range seriesSpecs {
		eff := effectiveSeriesMeta(s.Key)
		list = append(list, H{
			"key":          s.Key,
			"label":        s.Label,
			"category":     s.Category,
			"source_kind":  s.SourceKind,
			"history":      s.History,
			"academy_ok":   s.AcademyOK,
			"default_meta": s.DefaultMeta,
			"config":       eff,
		})
	}
	return H{"items": list, "effects": validEffects, "themes": validThemes, "art_modes": validArtMode}
}

func seriesFromKey(k string) string {
	if m, ok := specialCard(k); ok {
		return m.Series
	}
	if m := state.AssetMeta[k]; m != nil && m.Series != "" {
		return m.Series
	}
	if _, ok := lookupLocalCard(k); ok {
		return "普通"
	}
	if strings.HasSuffix(k, "-event") || strings.HasSuffix(k, "-banner") || strings.HasSuffix(k, "-portrait") || strings.HasSuffix(k, "-badge") {
		return ""
	}
	return "Moment"
}

func resolveCardMeta(v Form) SeriesMeta {
	base := effectiveSeriesMeta(v.Series)
	if v.SeriesMeta != nil {
		base = mergeSeriesMeta(base, v.SeriesMeta)
	}
	if v.Asset != "" && state.AssetMeta != nil {
		if am := state.AssetMeta[v.Asset]; am != nil {
			if am.SeriesMeta != nil {
				base = mergeSeriesMeta(base, am.SeriesMeta)
			}
			if am.OvrSafe != nil && am.OvrSafe.valid() && v.OvrSafe == nil {
				base.OvrSafe = *am.OvrSafe
			}
			if am.LayoutKey != "" && v.LayoutKey == "" {
				base.LayoutKey = am.LayoutKey
			}
			if am.ArtMode != "" && v.ArtMode == "" {
				base.ArtMode = am.ArtMode
			}
		}
	}
	if v.ArtMode != "" {
		base.ArtMode = v.ArtMode
	}
	if v.LayoutKey != "" {
		base.LayoutKey = v.LayoutKey
	}
	if v.OvrSafe != nil && v.OvrSafe.valid() {
		base.OvrSafe = *v.OvrSafe
	}
	if v.Ink != "" {
		base.Ink = v.Ink
	}
	if base.ArtMode == "" {
		base.ArtMode = "FULL_ART"
	}
	if !base.OvrSafe.valid() {
		if v.Series == "普通" {
			base.OvrSafe = normalSafe
		} else {
			base.OvrSafe = doc29Safe
		}
	}
	if base.Ink == "" {
		base.Ink = "white"
	}
	if base.Effect == "" {
		base.Effect = "none"
	}
	return base
}

func assetPurposeFromKey(k string) string {
	for _, p := range []string{"event", "banner", "portrait", "badge"} {
		if strings.HasSuffix(k, "-"+p) {
			return p
		}
	}
	return "card"
}

func buildAssetCounts() (map[string]int, map[string]int) {
	bySeries := map[string]int{}
	for _, s := range seriesSpecs {
		bySeries[s.Key] = 0
	}
	byPurpose := map[string]int{"card": 0, "event": 0, "banner": 0, "portrait": 0, "badge": 0}

	localMu.RLock()
	bySeries["普通"] += len(localIdx.Items)
	byPurpose["card"] += len(localIdx.Items) + len(specialCards)
	for _, m := range specialCards {
		bySeries[m.Series]++
	}
	localMu.RUnlock()

	for k := range state.Assets {
		p := assetPurposeFromKey(k)
		if p == "card" {
			continue
		}
		byPurpose[p]++

	}
	return bySeries, byPurpose
}

func assetExists(k string) bool {
	if k == "" {
		return false
	}
	if _, ok := specialCard(k); ok {
		return true
	}
	if state.Assets[k] != "" && assetPurposeFromKey(k) != "card" {
		return true
	}
	_, ok := lookupLocalCard(k)
	return ok
}

func assetDisplayName(k string) string {
	if m, ok := specialCard(k); ok {
		return m.Name
	}
	if v := state.Assets[k]; v != "" {
		return v
	}
	if lc, ok := lookupLocalCard(k); ok {
		return lc.RelPath
	}
	return ""
}

func refCountMap() map[string]int {
	counts := map[string]int{}
	for _, item := range state.Items {
		seen := map[string]bool{}
		for _, v := range item.Versions {
			if v.Asset != "" && !seen[v.Asset] {
				counts[v.Asset]++
				seen[v.Asset] = true
			}
			for _, st := range v.Stages {
				for _, ak := range []string{st.Asset, st.Badge} {
					if ak != "" && !seen[ak] {
						counts[ak]++
						seen[ak] = true
					}
				}
			}
		}
		if item.Draft != nil && item.Draft.Asset != "" && !seen[item.Draft.Asset] {
			counts[item.Draft.Asset]++
		}
	}
	return counts
}

func parsePlayerFileName(base string) (name, club string) {
	noExt := base
	if i := strings.LastIndex(base, "."); i > 0 {
		noExt = base[:i]
	}
	if i := strings.LastIndex(noExt, "_"); i > 0 && i < len(noExt)-1 {
		return strings.TrimSpace(noExt[:i]), strings.TrimSpace(noExt[i+1:])
	}
	return strings.TrimSpace(noExt), ""
}

func formatBytes(n int64) string {
	switch {
	case n >= 1<<30:
		return fmt.Sprintf("%.2f GB", float64(n)/(1<<30))
	case n >= 1<<20:
		return fmt.Sprintf("%.1f MB", float64(n)/(1<<20))
	case n >= 1<<10:
		return fmt.Sprintf("%.0f KB", float64(n)/(1<<10))
	default:
		return fmt.Sprintf("%d B", n)
	}
}
