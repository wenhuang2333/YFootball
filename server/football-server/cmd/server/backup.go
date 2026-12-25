package main

import (
	"crypto/sha256"
	"encoding/json"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
	"time"
)

func copyChecked(from, to string) error {
	src, e := os.Open(from)
	if e != nil {
		return e
	}
	defer src.Close()
	dest, e := os.OpenFile(to, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if e != nil {
		return e
	}
	h := sha256.New()
	_, e = io.Copy(io.MultiWriter(dest, h), src)
	closeErr := dest.Close()
	if e != nil {
		return e
	}
	if closeErr != nil {
		return closeErr
	}
	check, e := os.Open(to)
	if e != nil {
		return e
	}
	defer check.Close()
	b := sha256.New()
	if _, e = io.Copy(b, check); e != nil {
		return e
	}
	if string(b.Sum(nil)) != string(h.Sum(nil)) {
		return fmt.Errorf("hash mismatch: %s", filepath.Base(to))
	}
	return nil
}
func backup(root string) (err error) {
	start := time.Now().UTC()
	report := H{"started": start, "items": len(state.Items), "assets": len(state.Assets)}
	defer func() {
		report["verified"] = err == nil
		report["elapsed_ms"] = time.Since(start).Milliseconds()
		os.WriteFile("data/backup-status.json", []byte(encoded(report)), 0600)
	}()
	dir := filepath.Join(root, start.Format("20060102T150405Z")+"-"+id()[:8])
	if err = os.MkdirAll(dir, 0700); err != nil {
		return err
	}
	snapshot := state
	snapshot.Sessions = map[string]Session{}
	snapshot.Tickets = map[string]ticket{}
	if err = os.WriteFile(filepath.Join(dir, "state.json"), []byte(encoded(snapshot)), 0600); err != nil {
		return err
	}
	files := map[string]bool{"state.json": true}
	for k := range state.Assets {
		original := strings.Split(k, "-")[0]
		if len(original) != 64 || filepath.Base(k) != k {
			return fmt.Errorf("invalid key")
		}
		files[original] = true
		widths := []int{180, 360, 720, 1440}
		if strings.HasSuffix(k, "-banner") || strings.HasSuffix(k, "-event") {
			widths = []int{640, 1600}
		} else if strings.HasSuffix(k, "-badge") {
			widths = []int{256}
		} else if strings.HasSuffix(k, "-portrait") {
			widths = []int{512}
		}
		for _, w := range widths {
			files[fmt.Sprintf("%s%d.webp", k, w)] = true
		}
	}
	for _, u := range state.Uploads {
		if u.Status != "READY" && u.Status != "PENDING" {
			files["stage-"+u.ID] = true
		}
	}
	temp, e := os.MkdirTemp("", "yf-restore-")
	if e != nil {
		return e
	}
	defer os.RemoveAll(temp)
	for name := range files {
		f := filepath.Join(dir, name)
		if name != "state.json" {
			if err = copyChecked(filepath.Join("data", name), f); err != nil {
				return err
			}
		}
		if err = copyChecked(f, filepath.Join(temp, name)); err != nil {
			return err
		}
	}
	b, e := os.ReadFile(filepath.Join(temp, "state.json"))
	if e != nil {
		return e
	}
	var restored State
	if e = json.Unmarshal(b, &restored); e != nil {
		return e
	}
	if len(restored.Items) != len(state.Items) || len(restored.Assets) != len(state.Assets) {
		return fmt.Errorf("restore mismatch")
	}
	report["files"] = len(files)
	report["snapshot"] = filepath.Base(dir)
	return nil
}
