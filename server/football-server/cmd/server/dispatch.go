package main

import (
	"context"
	"log"
	"net/url"
	"os"
	"time"
	"yfootball/internal/coord"
	"yfootball/internal/transcode"
)

func syncState() {
	if db == nil {
		return
	}
	var current int64
	if e := db.Raw("SELECT revision FROM ops_state WHERE id=1").Row().Scan(&current); e != nil {
		panic(e)
	}
	if current != generation {
		load()
	}
}
func worker(stop <-chan struct{}) {
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	wake := coord.Wake(ctx, "results")
	changed := coord.Wake(ctx, "state")
	for {
		select {
		case <-stop:
			return
		case <-wake:
		case <-changed:
		case <-time.After(time.Second):
		}
		dispatch()
	}
}
func dispatch() {
	mu.Lock()
	defer mu.Unlock()
	defer func() {
		if recover() != nil {
			log.Print("media reconciliation postponed")
		}
	}()
	syncState()
	relay()
	for _, u := range state.Uploads {
		if u.Status != "QUEUED" {
			continue
		}
		if u.Attempt == "" {
			u.Attempt = id()
			if save() != nil {
				load()
				return
			}
		}
		job := transcode.Job{ID: u.ID, Attempt: u.Attempt, Purpose: u.Purpose, SHA: u.SHA}
		result, done := job.Result()
		if !done {
			if err := job.Submit(); err != nil {
				log.Print("cannot write job manifest")
			}
			continue
		}
		expected := u.SHA
		if u.Purpose != "card" {
			expected += "-" + u.Purpose
		}
		required := map[string]int{"card": 4, "portrait": 1, "badge": 1, "event": 2, "banner": 2}
		if result.Error != "" || result.Asset != expected || len(result.Variants) != required[u.Purpose] {
			u.Error = result.Error
			if u.Error == "" {
				u.Error = "转码结果不一致"
			}
			u.Status = "FAILED"
		} else {
			u.Asset = result.Asset
			u.Variants = result.Variants
			u.Status = "READY"
			state.Assets[u.Asset] = url.PathEscape(u.Name)
			if state.AssetMeta == nil {
				state.AssetMeta = map[string]*AssetMeta{}
			}
			maxW, maxH := 0, 0
			for _, vr := range result.Variants {
				if vr.Width > maxW {
					maxW, maxH = vr.Width, vr.Height
				}
			}
			series := u.Series
			cat := u.Category
			if u.Purpose == "card" && series == "" {
				series = "Moment"
				cat = "active"
			}
			if u.Purpose != "card" && cat == "" {
				cat = "system"
			}
			meta := &AssetMeta{
				ID:         u.Asset,
				Name:       url.PathEscape(u.Name),
				SourceKind: "admin_upload",
				Category:   cat,
				Series:     series,
				Purpose:    u.Purpose,
				Width:      maxW,
				Height:     maxH,
				Bytes:      int64(u.Bytes),
				SHA:        u.SHA,
				Status:     "READY",
				ArtMode:    "FULL_ART",
				LayoutKey:  u.LayoutKey,
				SeriesMeta: u.SeriesMeta,
			}
			if u.Purpose == "card" {
				eff := effectiveSeriesMeta(series)
				merged := mergeSeriesMeta(eff, u.SeriesMeta)
				if u.LayoutKey != "" {
					merged.LayoutKey = u.LayoutKey
				}
				meta.LayoutKey = merged.LayoutKey
				meta.ArtMode = merged.ArtMode
				meta.OvrSafe = &merged.OvrSafe
				meta.SeriesMeta = &merged
			}
			state.AssetMeta[u.Asset] = meta
		}
		state.Logs = append(state.Logs, H{"time": time.Now(), "action": "assets/" + u.Status, "user": u.User, "receipt": H{"request_id": job.ID, "asset": u.Asset}})
		if save() != nil {
			load()
			return
		}
		job.Clean()
		if u.Status == "READY" {
			os.Remove("data/stage-" + job.ID)
		}
	}
}

type Notice struct {
	Domain, ID       string
	Version, Control int
	Catalog          int64
}

func announce(i *Item) {
	if coord.Client == nil {
		return
	}
	state.Outbox = append(state.Outbox, Notice{i.Kind, i.ID, len(i.Versions), i.Control, state.Catalog})
}
func relay() {
	if coord.Client == nil || len(state.Outbox) == 0 {
		return
	}
	n := 0
	for _, event := range state.Outbox[:min(64, len(state.Outbox))] {
		if !coord.Emit(hash(event), encoded(event)) {
			break
		}
		n++
	}
	if n > 0 {
		state.Outbox = state.Outbox[n:]
		if save() != nil {
			load()
		}
	}
}
